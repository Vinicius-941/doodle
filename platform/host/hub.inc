struct Desk {
    int who=0;
    bool interrupted=false;
    fs::path root() const {return who?fs::path("saves")/("p"+to_string(who)):fs::path("saves");}
    fs::path gallery() const {return who?fs::path("screenshots")/("p"+to_string(who)):fs::path("screenshots");}
    string shot() const {
        auto dir=gallery();fs::create_directories(dir);
        return (dir/(to_string(time(nullptr))+"-"+to_string(GetTickCount64())+".png")).generic_string();
    }
    Desk(){
        try{auto x=readRecord("saves/player.cfg");if(x.size()==1&&x[0]>='0'&&x[0]<'4')who=x[0]-'0';}catch(...){}
        fs::create_directories(root());
        interrupted=fs::exists(root()/"running.dat");
    }
    void handle(Packet& a,Packet& b){
        unsigned cmd=a.u();string id=a.s();
        if(!cmd){b.u(who);b.u(interrupted);return;}
        if(cmd==1){
            if(id.size()!=1||id[0]<'0'||id[0]>'3')throw runtime_error("Perfil");
            int old=who;who=id[0]-'0';
            try{fs::create_directories(root());persist("saves/player.cfg",id);}
            catch(...){who=old;throw;}
            interrupted=fs::exists(root()/"running.dat");return;
        }
        if(cmd==2){
            vector<string> files;
            if(fs::exists(gallery()))for(auto& e:fs::directory_iterator(gallery())){
                auto stem=e.path().stem().string();
                if(e.is_regular_file()&&!e.is_symlink()&&e.path().extension()==".png"&&stem.size()<64&&stem.find_first_not_of("0123456789-")==string::npos)
                    files.push_back(e.path().generic_string());
            }
            sort(files.rbegin(),files.rend());for(auto& f:files)b.s(f);return;
        }
        if(cmd==3){b.u(fs::exists("updates/Doodle.zip")&&fs::exists("updates/Doodle.sha256"));return;}
        if(cmd==4){
            auto exe=fs::absolute("packages.exe").wstring();
            if(_wspawnl(_P_WAIT,exe.c_str(),exe.c_str(),L"upgrade",(wchar_t*)nullptr)!=0)throw runtime_error("Falha na atualização local. Consulte updates/error.txt");
            return;
        }
        if(cmd==5){fs::remove(root()/"running.dat");interrupted=false;return;}
        if(cmd==6){
            for(auto& e:fs::directory_iterator(root())){
                auto k=e.path().stem().string();
                if(e.is_regular_file()&&!e.is_symlink()&&e.path().extension()==".sav"&&doodle::ProgramContext::validProgramId(k))b.s(k);
            }
            return;
        }
        if(!doodle::ProgramContext::validProgramId(id))throw runtime_error("ID");
        auto base=root()/(id+".sav");
        int slot=int(a.u());if(slot<0||slot>3)throw runtime_error("Slot");
        auto copy=slot?root()/("slot"+to_string(slot))/(id+".sav"):root()/(id+".sav.bak");
        if(cmd==7){
            for(auto& f:{base,copy})b.u(fs::exists(f)?uint32_t(fs::file_size(f)):0);
            return;
        }
        if(cmd==8&&slot){
            if(!fs::exists(base))throw runtime_error("Sem progresso");
            fs::create_directories(copy.parent_path());persist(copy,readRecord(base));return;
        }
        if(cmd==9){
            if(!fs::exists(copy))throw runtime_error("Sem cópia");
            auto data=readRecord(copy);
            if(fs::exists(base)){
                try{readRecord(base);}catch(...){fs::rename(base,base.wstring()+L".broken-"+to_wstring(GetTickCount64()));}
            }
            persist(base,data);return;
        }
        if(cmd==10&&slot){
            if(!fs::exists(copy))throw runtime_error("Sem cópia");
            auto archive=root()/"archive";fs::create_directories(archive);
            fs::rename(copy,archive/(id+"-"+to_string(slot)+"-"+to_string(GetTickCount64())+".bin"));return;
        }
        throw runtime_error("Operação inválida");
    }
};