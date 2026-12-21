// At a frame boundary the scene owns the persistent Doo object graph.
struct Checkpoint {
    Packet p;
    vector<shared_ptr<Instance>>& nodes;
    map<const void*,unsigned> seen;
    vector<Value> refs;
    explicit Checkpoint(vector<shared_ptr<Instance>>& n):nodes(n){}
    void write(const Value& v,unsigned depth=0){
        if(depth>80||p.bytes.size()>8*1024*1024)throw runtime_error("checkpoint size");
        p.put(uint8_t(v.index()));
        switch(v.index()){
        case 1:p.put(uint8_t(get<bool>(v)));break;
        case 2:p.put(get<double>(v));break;
        case 3:p.s(get<string>(v));break;
        case 5:p.put(get<Vec3>(v));break;
        case 6:{auto obj=get<Ref>(v).p.lock();p.u(find(nodes.begin(),nodes.end(),obj)-nodes.begin());break;}
        case 4:case 7:{
            bool arr=v.index()==4;
            const void* key=arr?(const void*)get<shared_ptr<Array>>(v).get():(const void*)get<shared_ptr<Struct>>(v).get();
            if(!key)throw runtime_error("null graph");
            auto entry=seen.emplace(key,seen.size());
            p.u(entry.first->second);if(!entry.second)return;
            if(arr){auto& a=*get<shared_ptr<Array>>(v);p.u(a.size());for(auto& x:a)write(x,depth+1);}
            else{auto& m=get<shared_ptr<Struct>>(v)->m;p.u(m.size());for(auto& x:m){p.s(x.first);write(x.second,depth+1);}}
        }}
    }
    Value read(unsigned depth=0){
        if(depth>80)throw runtime_error("checkpoint depth");
        auto type=p.get<uint8_t>();
        switch(type){
        case 0:return Value{};
        case 1:return Value(bool(p.get<uint8_t>()));
        case 2:return Value(p.get<double>());
        case 3:return Value(p.s());
        case 5:return Value(p.get<Vec3>());
        case 6:{auto i=p.u();return i<nodes.size()?Value(Ref{nodes[i]}):Value(Ref{});}
        case 4:case 7:{
            auto i=p.u();if(i<refs.size()&&refs[i].index()==type)return refs[i];
            auto n=p.u();if(i!=refs.size()||n>p.bytes.size()-p.at)throw runtime_error("checkpoint reference");
            if(type==4){auto a=make_shared<Array>();refs.emplace_back(a);a->reserve(n);while(n--)a->push_back(read(depth+1));return Value(a);}
            auto m=make_shared<Struct>();refs.emplace_back(m);while(n--){auto key=p.s();m->m[key]=read(depth+1);}return Value(m);
        }}
        throw runtime_error("checkpoint type");
    }
};
