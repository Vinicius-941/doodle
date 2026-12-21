struct StoreJob {
    HANDLE worker=nullptr;
    ~StoreJob(){if(worker)CloseHandle(worker);}
    void process(Packet& in,Packet& out,GPU& gpu){
        int op=in.u();string id=in.s();
        if(op==0){
            out.u(fs::exists("shop/url.txt"));
            ifstream f("shop/current/list.tsv");
            string row;
            while(getline(f,row)){
                if(row.size()>4096)continue;
                string v[6];istringstream fields(row);bool ok=true;
                for(auto& s:v)if(!getline(fields,s,'\t'))ok=false;
                if(!ok||!doodle::ProgramContext::validProgramId(v[0]))continue;
                for(int j=0;j<5;++j)out.s(v[j]);
                out.u(strtoul(v[5].c_str(),nullptr,10));
            }
        }else if(op==3){
            if(!worker)throw runtime_error("Loja");
            DWORD code=0;if(!GetExitCodeProcess(worker,&code))code=1;
            if(code==STILL_ACTIVE){out.u(0);return;}
            CloseHandle(worker);worker=nullptr;
            out.u(code?2:1);gpu.reset();
        }else{
            if(worker||!fs::exists("shop/url.txt"))throw runtime_error("Configure shop/url.txt");
            if(op==2&&!doodle::ProgramContext::validProgramId(id))throw runtime_error("ID");
            wstring exe=fs::absolute("packages.exe").wstring();
            wstring args=L"\""+exe+L"\" online";
            if(op==2)args+=L" "+wstring(id.begin(),id.end());
            STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION info{};
            if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&info))throw runtime_error("Loja");
            CloseHandle(info.hThread);worker=info.hProcess;
        }
    }
};