// Included once by vm.cpp. Closures keep a weak owner and capture values.
static std::shared_ptr<Struct> recordOf(const Value& v){
    auto p=std::get_if<std::shared_ptr<Struct>>(&v);
    if(!p||!*p)throw std::runtime_error("esperado registro");
    return *p;
}
static std::shared_ptr<Array> listOf(const Value& v){
    auto p=std::get_if<std::shared_ptr<Array>>(&v);
    if(!p||!*p)throw std::runtime_error("esperada lista");
    return *p;
}
static std::shared_ptr<Instance> fnOwner(const Value& fn){
    auto obj=live(std::get<Ref>(recordOf(fn)->m.at("$owner")));
    if(!obj)throw std::runtime_error("dono da função já destruído");
    return obj;
}
Value VM::invokeD(const Value& fn,std::vector<Value> args){
    auto obj=fnOwner(fn);
    auto& r=recordOf(fn)->m;
    auto& id=std::get<std::string>(r.at("$fn"));
    auto& caps=*listOf(r.at("$captures"));
    args.insert(args.begin(),caps.begin(),caps.end());
    auto& f=obj->def->funcs.at(obj->def->funcIndex.at(id));
    if(args.size()!=size_t(f.arity))throw std::runtime_error("argumentos incompatíveis: "+id);
    return run(*obj,f,std::move(args));
}
static bool matchesD(const Value& val,std::string t){
    if(t.empty()||t=="any")return true;
    if(t.back()=='?'){if(!val.index())return true;t.pop_back();}
    if(t.size()>7&&t.substr(0,6)=="array<"&&t.back()=='>'){
        if(val.index()!=4)return false;
        for(auto& v:*listOf(val))if(!matchesD(v,t.substr(6,t.size()-7)))return false;
        return true;
    }
    static const char* types[]={"nil","bool","number","string","array","vec3","ref","record"};
    if(t=="fn")return val.index()==7&&recordOf(val)->m.count("$fn");
    return t==types[val.index()];
}
void VM::installD(){
    using Args=std::vector<Value>;
    addNative("__typed",[](Instance&,Args& a){
        auto t=std::get<std::string>(a.at(1));
        if(!matchesD(a.at(0),t))throw std::runtime_error("tipo esperado: "+t);
        return a[0];
    });
    addNative("__closure",[](Instance& self,Args& a){
        auto p=std::make_shared<Struct>();
        p->m["$owner"]=Value(Ref{self.shared_from_this()});
        p->m["$fn"]=a.at(0);
        p->m["$captures"]=Value(std::make_shared<Array>(a.begin()+1,a.end()));
        return Value(p);
    });
    addNative("invoke",[this](Instance&,Args& a){
        auto f=a.at(0);return invokeD(f,Args(a.begin()+1,a.end()));
    });
    addNative("raise",[](Instance&,Args& a)->Value{throw DooError(toString(a.at(0)));});
    addNative("attempt",[this](Instance&,Args& a){
        auto r=std::make_shared<Struct>();
        try{r->m["value"]=invokeD(a.at(0),{});r->m["ok"]=Value(true);}
        catch(const DooError& e){r->m["error"]=Value(std::string(e.what()));r->m["ok"]=Value(false);}
        catch(...){if(a.size()>1)invokeD(a[1],{});throw;}
        if(a.size()>1)invokeD(a[1],{});
        return Value(r);
    });
    for(std::string name:{"array_map","array_filter","array_reduce"}){
        addNative(name,[this,name](Instance&,Args& a){
            auto src=listOf(a.at(0));auto fn=a.at(1);
            auto dest=std::make_shared<Array>();Value acc;
            if(name=="array_reduce")acc=a.at(2);
            size_t n=src->size();
            for(size_t i=0;i<n&&i<src->size();++i){
                auto v=src->at(i);
                if(name=="array_reduce")acc=invokeD(fn,{acc,v});
                else {auto out=invokeD(fn,{v});if(name=="array_map")dest->push_back(out);else if(truthy(out))dest->push_back(v);}
            }
            return name=="array_reduce"?acc:Value(dest);
        });
    }
    addNative("task_start",[this](Instance&,Args& a){
        auto fn=a.at(0);auto who=fnOwner(fn);auto& r=recordOf(fn)->m;
        auto name=std::get<std::string>(r.at("$fn"));
        auto& f=who->def->funcs.at(who->def->funcIndex.at(name));
        auto job=std::make_shared<DTask>();job->owner=who;job->name=name;
        job->locals=*listOf(r.at("$captures"));
        job->locals.insert(job->locals.end(),a.begin()+1,a.end());
        if(job->locals.size()!=size_t(f.arity))throw std::runtime_error("task_start: argumentos inválidos");
        tasks[++lastTask]=job;return Value(double(lastTask));
    });
    addNative("task_cancel",[this](Instance&,Args& a){
        double id=argNum(a,0);if(!(id>=1&&id<=lastTask&&id==floor(id)))return Value(false);
        return Value(tasks.erase(unsigned(id))!=0);
    });
    addNative("signal",[this](Instance&,Args& a){
        auto event=std::get<std::string>(a.at(0));unsigned n=0;
        for(auto& pair:tasks)if(!event.empty()&&pair.second->event==event){pair.second->event.clear();++n;}
        return Value(double(n));
    });
    for(std::string name:{"wait_seconds","wait_event","yield_frame"}){
        addNative(name,[this,name](Instance&,Args& a){
            if(!currentTask||depth!=1)throw std::runtime_error("espera exige corpo direto da tarefa");
            if(name=="wait_seconds"){
                double delay=argNum(a,0);
                if(!(delay>=0&&std::isfinite(delay)))throw std::runtime_error("duração inválida");
                currentTask->due=taskTime+delay;
            }
            if(name=="wait_event")currentTask->event=std::get<std::string>(a.at(0));
            currentTask->sleeping=true;return Value();
        });
    }
    addNative("gc_collect",[this](Instance&,Args&){return Value(double(collectCycles()));});
}
void VM::advanceTasks(double now){
    taskTime=now;
    auto stop=lastTask;
    for(auto it=tasks.begin();it!=tasks.end()&&it->first<=stop;){
        auto id=it->first;
        auto t=it->second;auto who=t->owner.lock();
        if(!who||!who->alive)tasks.erase(id);
        else if(t->event.empty()&&t->due<=now){
            auto& f=who->def->funcs.at(who->def->funcIndex.at(t->name));
            currentTask=t.get();t->sleeping=false;
            try{run(*who,f,std::move(t->locals));}
            catch(...){currentTask=nullptr;tasks.erase(id);throw;}
            currentTask=nullptr;
            if(!t->sleeping)tasks.erase(id);
        }
        it=tasks.upper_bound(id);
    }
}
// Candidates are containers that have gained references to other containers.
// Trial deletion subtracts internal links and then traces every outside owner.
void VM::track(const Value& v){
    if(auto p=std::get_if<std::shared_ptr<Array>>(&v);p&&*p)arrays[p->get()]=*p;
    if(auto p=std::get_if<std::shared_ptr<Struct>>(&v);p&&*p)records[p->get()]=*p;
}
size_t VM::collectCycles(){
    struct Cell{Value v;long refs;bool keep=false;};
    std::map<const void*,Cell> cells;
    auto insert=[&](const auto& p){if(p)cells.emplace(p.get(),Cell{Value(p),0});};
    auto gather=[&](auto& dict){for(auto it=dict.begin();it!=dict.end();){
        if(auto p=it->second.lock()){insert(p);++it;}else it=dict.erase(it);
    }};
    gather(arrays);gather(records);
    auto visit=[](Cell& c,auto cb){
        if(c.v.index()==4){for(auto& v:*listOf(c.v))cb(v);}
        else for(auto& entry:recordOf(c.v)->m)cb(entry.second);
    };
    std::vector<Cell*> todo;
    for(auto& item:cells)todo.push_back(&item.second);
    for(size_t i=0;i<todo.size();i++)visit(*todo[i],[&](Value& v){
        size_t old=cells.size();const void* key=nullptr;
        if(v.index()==4){auto p=listOf(v);insert(p);key=p.get();}
        if(v.index()==7){auto p=recordOf(v);insert(p);key=p.get();}
        if(cells.size()!=old)todo.push_back(&cells.at(key));
    });
    for(auto c:todo)c->refs=(c->v.index()==4?std::get<std::shared_ptr<Array>>(c->v).use_count():std::get<std::shared_ptr<Struct>>(c->v).use_count())-1;
    auto edges=[&](Cell& c,auto fn){visit(c,[&](Value& v){
        if(v.index()==4)fn(cells.at(listOf(v).get()));
        if(v.index()==7)fn(cells.at(recordOf(v).get()));
    });};
    for(auto c:todo)edges(*c,[](Cell& child){--child.refs;});
    todo.clear();
    auto mark=[&](Cell& c){if(!c.keep){c.keep=true;todo.push_back(&c);}};
    for(auto& entry:cells)if(entry.second.refs>0)mark(entry.second);
    for(size_t i=0;i<todo.size();i++)edges(*todo[i],mark);
    size_t freed=0;
    for(auto& entry:cells)if(!entry.second.keep){
        auto& v=entry.second.v;
        if(v.index()==4)listOf(v)->clear();else recordOf(v)->m.clear();
        ++freed;
    }
    return freed;
}