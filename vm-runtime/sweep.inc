    vm.addNative("sweep_convex2",[](Instance&,Args& a)->Value{
        auto p=listOf(a.at(0)),q=listOf(a.at(1)); Vec3 d=argVec(a,2);d.z=0;
        for(auto poly:{p,q}) {
            require(poly->size()>=3 && poly->size()<=64);
            double area=0;
            for(size_t i=0;i<poly->size();++i){
                auto x=argVec(*poly,i),y=argVec(*poly,(i+1)%poly->size());
                area+=x.x*y.y-x.y*y.x;
            }
            require(abs(area)>1e-10);
        }
        double entry=0,exit=1,depth=1e100; Vec3 normal{},push{};
        for(auto poly:{p,q})for(size_t i=0;i<poly->size();++i){
            auto x=argVec(*poly,i),y=argVec(*poly,(i+1)%poly->size());
            Vec3 n{x.y-y.y,y.x-x.x,0};
            double len=sqrt(n.dot(n));if(len<1e-10)continue;n=n*(1/len);
            auto project=[&](auto shape){
                double lo=1e100,hi=-lo;
                for(auto& v:*shape){double t=get<Vec3>(v).dot(n);lo=min(lo,t);hi=max(hi,t);}
                return make_pair(lo,hi);
            };
            auto A=project(p), B=project(q);
            double l=B.first-A.second,r=B.second-A.first,v=n.dot(d);
            if(-l<depth){depth=-l;push=n*(-1);}
            if(r<depth){depth=r;push=n;}
            if(abs(v)<1e-12){if(l>0||r<0)return Value();continue;}
            l/=v;r/=v;if(l>r)swap(l,r);
            if(l>entry){entry=l;normal=n*(v>0?-1:1);}
            exit=min(exit,r);if(exit<entry)return Value();
        }
        if(entry==0)normal=push;
        auto hit=make_shared<Struct>();hit->m["time"]=Value(entry);hit->m["depth"]=Value(max(0.,depth));hit->m["normal"]=Value(normal);
        double nearest=1e100;Vec3 point{};
        for(auto& v:*p){auto x=get<Vec3>(v)+d*entry;if(x.dot(normal)<nearest){nearest=x.dot(normal);point=x;}}
        hit->m["point"]=Value(point);return Value(hit);
    });
    vm.addNative("sweep_sphere",[](Instance&,Args& a)->Value{
        Vec3 p=argVec(a,0),d=argVec(a,2),q=argVec(a,3),m=p+q*(-1);
        double r=argNum(a,1),s=argNum(a,4);require(r>=0&&s>=0);
        double A=d.dot(d),B=m.dot(d),C=m.dot(m)-(r+s)*(r+s),t=0;
        if(C>0){
            double det=B*B-A*C;if(A<=0||B>=0||det<0)return Value();
            t=C/(-B+sqrt(det));if(t>1)return Value();
        }
        Vec3 n=m+d*t;double len=sqrt(n.dot(n));n=len>0?n*(1/len):Vec3{0,1,0};
        auto hit=make_shared<Struct>();hit->m["time"]=Value(t);hit->m["normal"]=Value(n);
        hit->m["point"]=Value(q+n*s);hit->m["depth"]=Value(max(0.,r+s-len));return Value(hit);
    });