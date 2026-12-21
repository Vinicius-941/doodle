struct SystemService{
    HANDLE worker=nullptr,browser=nullptr,session=nullptr;
    uint64_t refresh=0;
    int state=0;
    bool closing=false,showOffer=false,background=false;
    uint64_t next=0;
    string status,checked,account;
    static string line(const fs::path& f){ifstream in(f);string t;getline(in,t);return t.substr(0,192);}
    static bool flag(const string& f){return fs::exists(fs::path("saves")/f);}
    static void toggle(const string& f){
        auto path=fs::path("saves")/f;
        if(fs::exists(path))fs::remove(path);else ofstream(path)<<"1";
    }
    static HANDLE start(const fs::path& program,const wstring& args){
        auto exe=fs::absolute(program).wstring();wstring cmd=L"\""+exe+L"\" "+args;
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return nullptr;
        CloseHandle(pi.hThread);return pi.hProcess;
    }
    static bool finished(HANDLE& proc,DWORD& code){
        if(!proc||WaitForSingleObject(proc,0)!=WAIT_OBJECT_0)return false;
        GetExitCodeProcess(proc,&code);CloseHandle(proc);proc=nullptr;return true;
    }
    void run(int n){
        if(worker)return;
        state=n;worker=start("packages.exe",n==1?L"check-feed":L"fetch-signed");
        if(!worker)state=5;
    }
    void apply(){
        auto path=fs::path("updates")/("apply-"+to_string(GetCurrentProcessId()));
        fs::create_directories(path);
        fs::copy_file("packages.exe",path/"install.exe",fs::copy_options::overwrite_existing);
        auto h=start(path/"install.exe",L"apply-signed "+to_wstring(GetCurrentProcessId()));
        if(!h){state=5;return;}CloseHandle(h);closing=true;
    }
    void boot(bool interactive){
        fs::create_directories("updates");
        checked=line("updates/checked.txt");
        if(!interactive)return;
        if(fs::exists("updates/install-error")){state=6;return;}
        if(fs::exists("updates/pending.log")){apply();return;}
        if(fs::exists("updates/scheduled")||!flag("manual-updates")){background=true;run(1);}
    }
    void poll(bool idle){
        DWORD rc=1;
        if(finished(worker,rc)){
            if(rc)state=5;
            else if(state==1){
                status=line("updates/status.txt");checked=line("updates/checked.txt");
                if(status=="current"){state=2;fs::remove("updates/scheduled");}
                else if(status.empty()||status=="offline")state=5;
                else{state=3;showOffer=background&&!fs::exists("updates/scheduled");}
            }else if(state==4)state=7;
            background=false;
        }
        if(finished(browser,rc))refresh=0;
        finished(session,rc);
        if(!session&&!browser&&SDL_GetTicks64()>=refresh&&flag("account.key")){
           session=start("packages.exe",L"session");refresh=SDL_GetTicks64()+60000;
        }
        if(!idle||closing||SDL_GetTicks64()<next)return;
        next=SDL_GetTicks64()+500;
        if(state==7){apply();return;}
        if(state==3&&fs::exists("updates/scheduled")){
            auto when=line("updates/scheduled");
            if(when=="boot"||atoll(when.c_str())<=time(nullptr))run(4);
        }
    }
    void handle(Packet& a,Packet& b){
        unsigned op=a.u();
        if(op==1&&!worker){fs::remove("updates/install-error");background=false;run(1);}
        if(op==2&&state==3){fs::remove("updates/scheduled");run(4);}
        if(op==3||op==4||op==5){
            auto when=op==3?"boot":to_string(time(nullptr)+(op==4?3600:86400));
            ofstream("updates/scheduled")<<when;
            if(op==3)state=8;
        }
        if(op==6)toggle("manual-updates");
        if(op==7){fs::remove("updates/scheduled");if(state==8)state=3;}
        if(op==8)showOffer=false;
        if(op==9)closing=true;
        if(op>=10&&op<=14&&!browser){
            const wchar_t* modes[]={L"browse",L"login",L"create",L"account",L"recover"};
            browser=start("browser.exe",wstring(modes[op-10])+L" "+to_wstring(GetCurrentProcessId()));if(!browser)throw runtime_error("WebView2 indisponível");
        }
        if(op==21)refresh=0;
        if(op==15)toggle("quiet");
        if(op==16)toggle("developer");
        if(op==17)toggle("dim");
        if(op==18)ofstream("saves/setup.complete")<<"1";
        if(op==19)toggle("mute-ui");
        if(op==20)toggle("auto-sync");
        b.u(state);b.s(status);b.s(checked);b.u(!flag("manual-updates"));b.u(showOffer);
        auto when=line("updates/scheduled");
        b.u(when.empty()?0:when=="boot"?1:2);
        b.u(browser!=nullptr);b.u(flag("quiet"));b.u(flag("developer"));b.u(flag("dim"));
        b.u(flag("setup.complete"));b.u(flag("mute-ui"));b.u(flag("auto-sync"));
        b.s(line("saves/account.status"));b.u(flag("account.key"));
    }
    ~SystemService(){if(session)CloseHandle(session);if(worker)CloseHandle(worker);if(browser)CloseHandle(browser);}
};
