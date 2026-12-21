namespace data05 {
using namespace std;
using Args=vector<Value>;
static void require(bool valid){if(!valid)throw runtime_error("dados inválidos ou excedem o limite");}
static string quote(const string& s){
    string o="\"";
    for(unsigned char c:s){
        if(c=='"'||c=='\\')o+='\\';
        if(c<32){char hex[8];snprintf(hex,sizeof hex,"\\u%04x",c);o+=hex;}
        else o+=char(c);
    }
    return o+"\"";
}
static void encode(const Value& v,string& o,set<const void*>& parents){
    require(parents.size()<48&&o.size()<=4194304);
    if(v.index()==0)o+="null";
    else if(v.index()==1)o+=get<bool>(v)?"true":"false";
    else if(v.index()==2){double x=get<double>(v);require(isfinite(x));char buf[64];snprintf(buf,sizeof buf,"%.17g",x);o+=buf;}
    else if(v.index()==3)o+=quote(get<string>(v));
    else if(v.index()==4){
        auto a=listOf(v);require(parents.insert(a.get()).second);o+='[';bool comma=false;
        for(auto& x:*a){if(comma)o+=',';comma=true;encode(x,o,parents);}o+=']';parents.erase(a.get());
    }else if(v.index()==7){
        auto a=recordOf(v);require(parents.insert(a.get()).second);o+='{';bool comma=false;
        for(auto& x:a->m){if(comma)o+=',';comma=true;o+=quote(x.first)+":";encode(x.second,o,parents);}o+='}';parents.erase(a.get());
    }else throw runtime_error("converta vetores ou referências antes de serializar");
}
struct Parser {
    const string& s;size_t i=0;
    char peek(){while(i<s.size()&&string(" \t\n\r").find(s[i])!=string::npos)i++;return i<s.size()?s[i]:0;}
    bool take(char x){if(peek()!=x)return false;++i;return true;}
    unsigned hex(){
        unsigned v=0;for(int k=0;k<4;k++){
            unsigned c=s.at(i++);require(isxdigit(c));v=v*16+(isdigit(c)?c-'0':tolower(c)-'a'+10);
        }return v;
    }
    string text(){
        require(take('"'));string out;
        for(;;){
            unsigned char c=s.at(i++);if(c=='"')break;require(c>=32);
            if(c!='\\'){out+=char(c);continue;}
            char e=s.at(i++);auto k=string("\"\\/bfnrt").find(e);
            if(k!=string::npos){out+="\"\\/\b\f\n\r\t"[k];continue;}
            require(e=='u');unsigned v=hex();
            if(v>=0xd800&&v<0xdc00){
                require(s.compare(i,2,"\\u")==0);i+=2;unsigned low=hex();require(low>=0xdc00&&low<=0xdfff);
                v=65536+(v-0xd800)*1024+low-0xdc00;
            }
            require(v<0xd800||v>=0xe000);
            if(v<128)out+=char(v);else{
                if(v<2048)out+=char(192|(v>>6));else{
                    if(v<65536)out+=char(224|(v>>12));else{out+=char(240|(v>>18));out+=char(128|((v>>12)&63));}
                    out+=char(128|((v>>6)&63));
                }out+=char(128|(v&63));
            }
        }return out;
    }
    Value parse(int d=0){
        require(d<48);char c=peek();
        if(c=='"')return Value(text());
        if(take('[')){auto a=make_shared<Array>();if(!take(']')){do a->push_back(parse(d+1));while(take(','));require(take(']'));}return Value(a);}
        if(take('{')){auto a=make_shared<Struct>();if(!take('}')){do{auto k=text();require(take(':'));require(a->m.emplace(k,parse(d+1)).second);}while(take(','));require(take('}'));}return Value(a);}
        if(s.compare(i,4,"true")==0){i+=4;return Value(true);}
        if(s.compare(i,5,"false")==0){i+=5;return Value(false);}
        if(s.compare(i,4,"null")==0){i+=4;return Value();}
        auto digits=[&]{size_t j=i;while(i<s.size()&&s[i]>='0'&&s[i]<='9')++i;require(i>j);};
        size_t start=i;if(c=='-')++i;
        if(s.at(i)=='0')++i;else digits();
        if(i<s.size()&&s[i]=='.'){++i;digits();}
        if(i<s.size()&&(s[i]=='e'||s[i]=='E')){++i;if(s.at(i)=='+'||s.at(i)=='-')++i;digits();}
        double v=stod(s.substr(start,i-start));require(isfinite(v));return Value(v);
    }
};
static int index(double x,int max=4194304){require(x>=0&&x<=max&&floor(x)==x);return int(x);}
static void setup(VM& vm){
    for(bool binary:{false,true}){
        vm.addNative(binary?"data_pack":"json_encode",[binary](Instance&,Args& a){
            set<const void*> stack;string out;encode(a.at(0),out,stack);require(out.size()<=4194304);
            if(binary){
                string h="DD01";for(int i=0;i<4;i++)h+=char(out.size()>>(8*i));out=h+out;
            }return Value(std::move(out));
        });
        vm.addNative(binary?"data_unpack":"json_decode",[binary](Instance&,Args& a){
            const auto& s=get<string>(a.at(0));Parser p{s};
            if(binary){
                require(s.size()>=8&&s.substr(0,4)=="DD01");unsigned n=0;
                for(int i=0;i<4;i++)n|=unsigned((unsigned char)s[4+i])<<(8*i);
                require(n==s.size()-8);p.i=8;
            }
            require(s.size()-p.i<=4194304);auto v=p.parse();p.peek();require(p.i==s.size());return v;
        });
    }
    vm.addNative("buffer_new",[](Instance&,Args& a){auto b=make_shared<Struct>();b->m["bytes"]=Value(string(index(argNum(a,0)),0));return Value(b);});
    for(int w:{1,2,4})for(bool put:{false,true}){
        vm.addNative(string(put?"buffer_write_u":"buffer_read_u")+to_string(w*8),[w,put](Instance&,Args& a){
            auto& s=get<string>(recordOf(a.at(0))->m.at("bytes"));int k=index(argNum(a,1));require(size_t(k+w)<=s.size());
            unsigned n=0;
            if(put){double x=argNum(a,2);require(x>=0&&x<ldexp(1.,8*w)&&x==floor(x));n=unsigned(x);}
            for(int j=0;j<w;++j)if(put)s[k+j]=char(n>>(8*j));else n|=unsigned((unsigned char)s[k+j])<<(8*j);
            return Value(double(n));
        });
    }
    vm.addNative("set_new",[](Instance&,Args&){return Value(make_shared<Struct>());});
    for(string op:{"set_add","set_has","set_remove"})vm.addNative(op,[op](Instance&,Args& a){
        auto& m=recordOf(a.at(0))->m;auto k=get<string>(a.at(1));
        return Value(op=="set_add"?m.emplace(k,Value(true)).second:op=="set_has"?m.count(k)>0:m.erase(k)>0);
    });
    vm.addNative("queue_take",[](Instance&,Args& a){auto p=listOf(a.at(0));if(p->empty())return Value();Value x=std::move(p->front());p->erase(p->begin());return x;});
    vm.addNative("array_sort",[](Instance&,Args& a){
        auto p=listOf(a.at(0));if(p->empty())return Value();
        size_t type=p->front().index();require(type==2||type==3);
        for(auto& v:*p)require(v.index()==type&&(type!=2||isfinite(get<double>(v))));
        sort(p->begin(),p->end(),[type](auto& x,auto& y){return type==2?get<double>(x)<get<double>(y):get<string>(x)<get<string>(y);});return Value();
    });
    vm.addNative("quat_axis",[](Instance&,Args& a){
        Vec3 n=argVec(a,0);double len=sqrt(n.dot(n)),h=argNum(a,1)*.5;require(len>0);
        auto q=make_shared<Struct>();q->m["v"]=Value(n*(sin(h)/len));q->m["w"]=Value(cos(h));return Value(q);
    });
    vm.addNative("quat_rotate",[](Instance&,Args& a){
        auto& q=recordOf(a.at(0))->m;auto u=get<Vec3>(q.at("v")),v=argVec(a,1);double w=get<double>(q.at("w"));
        Vec3 c{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        return Value(u*(2*u.dot(v))+v*(w*w-u.dot(u))+c*(2*w));
    });
    vm.addNative("mat4_mul",[](Instance&,Args& a){
        auto x=listOf(a.at(0)),y=listOf(a.at(1)),out=make_shared<Array>();require(x->size()==16&&y->size()==16);
        for(int i=0;i<16;i++){double v=0;for(int j=0;j<4;j++)v+=argNum(*x,4*(i/4)+j)*argNum(*y,4*j+i%4);out->emplace_back(v);}return Value(out);
    });
#include "sweep.inc"
    vm.addNative("noise2",[](Instance&,Args& a){
        double x=argNum(a,0),y=argNum(a,1);require(abs(x)<1e9&&abs(y)<1e9);
        unsigned seed=a.size()>2?index(argNum(a,2),2147483647):0;
        auto at=[&](int i,int j){unsigned h=unsigned(i)*0x9e3779b9u+unsigned(j)*0x85ebca6bu+seed;h=(h^(h>>16))*0x7feb352du;h=(h^(h>>15))*0x846ca68bu;return double(h^(h>>16))/4294967295.;};
        int i=int(floor(x)),j=int(floor(y));x-=i;y-=j;x=x*x*(3-2*x);y=y*y*(3-2*y);
        return Value((1-y)*((1-x)*at(i,j)+x*at(i+1,j))+y*((1-x)*at(i,j+1)+x*at(i+1,j+1)));
    });
}
}