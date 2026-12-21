struct LiveLink {
    HANDLE process=nullptr,sendPipe=nullptr,receivePipe=nullptr;
    string buffer,user,room,arena;
    Uint64 next=0,lastPing=0;
    int latency=-1;
    std::deque<string> events;
    static void release(HANDLE& h){if(h)CloseHandle(h);h=nullptr;}
    void close(){
        release(sendPipe);release(receivePipe);release(process);
        buffer.clear();arena.clear();room.clear();user.clear();events.clear();latency=-1;
    }
    ~LiveLink(){close();}
    bool start(const string& id){
        if(!doodle::ProgramContext::validProgramId(id))return false;
        if(process)return true;
        if(SDL_GetTicks64()<next)return false;
        next=SDL_GetTicks64()+3000;
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        HANDLE in=nullptr,out=nullptr;
        if(!CreatePipe(&in,&sendPipe,&sa,65536)||!CreatePipe(&receivePipe,&out,&sa,65536)||
           !SetHandleInformation(sendPipe,HANDLE_FLAG_INHERIT,0)||!SetHandleInformation(receivePipe,HANDLE_FLAG_INHERIT,0)){
            release(in);release(out);close();return false;
        }
        auto exe=fs::absolute("packages.exe").wstring();
        auto cmd=L"\""+exe+L"\" live "+wstring(id.begin(),id.end());
        STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdInput=in;si.hStdOutput=out;si.hStdError=out;
        PROCESS_INFORMATION pi{};
        bool ok=CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
        release(in);release(out);
        if(!ok){close();return false;}
        CloseHandle(pi.hThread);process=pi.hProcess;return true;
    }
    void poll(){
        if(!process)return;
        if(WaitForSingleObject(process,0)!=WAIT_TIMEOUT){close();return;}
        DWORD avail=0,n=0;char bytes[8192];
        if(!PeekNamedPipe(receivePipe,nullptr,0,nullptr,&avail,nullptr)){close();return;}
        if(avail&&ReadFile(receivePipe,bytes,std::min<DWORD>(avail,sizeof bytes),&n,nullptr))buffer.append(bytes,n);
        size_t pos;
        while((pos=buffer.find('\n'))!=string::npos){
            string row=buffer.substr(0,pos);buffer.erase(0,pos+1);
            if(!row.empty()&&row.back()=='\r')row.pop_back();
            auto split=row.find('\t');if(split==string::npos)continue;
            auto tag=row.substr(0,split),val=row.substr(split+1);
            if(tag=="user")user=val;
            else if(tag=="arena")arena=val;
            else if(tag=="room"){room=val;if(room.empty())arena.clear();}
            else if(tag=="offline"){close();return;}
            else if(tag=="ping")latency=int(SDL_GetTicks64()-lastPing);
            else{
                if(events.size()>=64)events.pop_front();
                events.push_back(tag=="event"?val:tag+"\t"+val);
            }
        }
        if(buffer.size()>65536)close();
    }
    void handle(Packet& a,Packet& b,const string& id){
        auto op=a.s(),key=a.s(),arg=a.s();poll();
        if(id.empty())throw runtime_error("jogo");
        if(op=="online_connect"){b.s(start(id)?"1":"0");return;}
        if(op=="online_username"){b.s(user);return;}
        if(op=="online_connected"){b.s(user.empty()?"0":"1");return;}
        if(op=="arena_state"){b.s(arena);return;}
        if(op=="room_id"){b.s(room);return;}
        if(op=="network_latency"){b.s(to_string(latency));return;}
        if(op=="network_receive"){b.s(events.empty()?"":events.front());if(!events.empty())events.pop_front();return;}
        if(!process||user.empty()||op.size()>32||key.size()>64||arg.size()>1024||
           (op+key+arg).find_first_of("\r\n\t")!=string::npos){b.s("0");return;}
        const auto now=SDL_GetTicks64();
        if(op=="network_send"&&now<rate){b.s("0");return;}
        if(op=="network_send")rate=now+30;
        if(op=="network_ping")lastPing=now;
        string line=op+"\t"+key+"\t"+arg+"\n";DWORD n=0;
        bool ok=WriteFile(sendPipe,line.data(),DWORD(line.size()),&n,nullptr)&&n==line.size();
        b.s(ok?"1":"0");
    }
    Uint64 rate=0;
};
