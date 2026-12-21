#include <future>
struct Desk {
    std::future<int> task;
    unsigned taskCode=0;
    int who=0;
    bool interrupted=false;
    fs::path root() const {return who?fs::path("saves")/("p"+to_string(who)):fs::path("saves");}
    fs::path gallery() const {return who?fs::path("screenshots")/("p"+to_string(who)):fs::path("screenshots");}
    string shot() const {
        auto dir=gallery();fs::create_directories(dir);
        return (dir/(to_string(time(nullptr))+"-"+to_string(GetTickCount64())+".png")).generic_string();
    }
    Desk(){
        try{auto x=readRecord("saves/player.cfg");if(x.size()==1&&x[0]>='0'&&x[0]<'8')who=x[0]-'0';}catch(...){}
        fs::create_directories(root());
        interrupted=fs::exists(root()/"running.dat");
    }
    void handle(Packet& a,Packet& b){
        unsigned cmd=a.u();string id=a.s();
        if(!cmd){b.u(who);b.u(interrupted);return;}
        if(cmd==11){
            for(int i=0;i<8;++i){
                string data;
                try{data=readRecord(fs::path("saves")/("identity"+to_string(i)+".cfg"));}catch(...){}
                if(data.size()<3||data.size()>50||data[0]<'0'||data[0]>'7'||data[1]<'0'||data[1]>'7')data="";
                b.s(data);b.u(i<4||i==who||!data.empty()||fs::exists(fs::path("saves")/("p"+to_string(i))));
            }
            return;
        }
        if(cmd==12){
            int i=int(a.u());if(i<0||i>7||id.size()<3||id.size()>50||id[0]<'0'||id[0]>'7'||id[1]<'0'||id[1]>'7')throw runtime_error("Perfil");
            persist(fs::path("saves")/("identity"+to_string(i)+".cfg"),id);return;
        }
        if(cmd==1){
            if(id.size()!=1||id[0]<'0'||id[0]>'7')throw runtime_error("Perfil");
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
        if(cmd==3){b.u(fs::exists("updates/Doodle.zip")&&fs::exists("updates/Doodle.manifest"));return;}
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
        if(cmd==20){b.u(fs::exists(fs::path("saves/account.key")));return;}
        if(cmd==21||cmd==22){
            auto file=fs::path("shop/automatic.cfg");
            if(cmd==22){if(fs::exists(file))fs::remove(file);else persist(file,"on");}
            b.u(fs::exists(file));return;
        }
        if(cmd==23){
            if(!task.valid())throw runtime_error("Operação ausente");
            if(task.wait_for(chrono::milliseconds(0))!=future_status::ready){b.u(0);return;}
            int status=task.get();if(status&&taskCode==26)throw runtime_error("Servidor de atualização indisponível.");if(status)throw runtime_error("Confira a conta e a conexão com o portal.");
            b.u(1);
            if(taskCode==24){
                b.u(fs::exists(fs::path("saves/auto-sync")));ifstream f(root()/"online.txt");string row;
                for(int i=0;i<300&&getline(f,row);++i)if(!row.empty())b.s(row);
                b.s("");
            }
            if(taskCode==15){ifstream file(fs::path("saves/link.txt"));string code;file>>code;b.s(code);}
            return;
        }
        if(cmd==25){
            auto file=fs::path("saves/auto-sync");if(fs::exists(file))fs::remove(file);else ofstream(file)<<"1";return;
        }
        if(cmd==26||cmd==24||(cmd>=15&&cmd<=19)){
            if(task.valid())throw runtime_error("Operação em andamento");
            if(id.empty())id="profile";
            if(!doodle::ProgramContext::validProgramId(id))throw runtime_error("ID");
            auto whoNow=readRecord("saves/player.cfg");
            if((whoNow.empty()?0:whoNow[0]-'0')!=who)throw runtime_error("Perfil alterado");
            auto exe=fs::absolute("packages.exe").wstring();wstring key(id.begin(),id.end());
            taskCode=cmd;
            task=async(launch::async,[exe,key,cmd](){
                return int(_wspawnl(_P_WAIT,exe.c_str(),exe.c_str(),L"cloud",to_wstring(cmd).c_str(),key.c_str(),(wchar_t*)nullptr));
            });
            return;
        }
        if(!doodle::ProgramContext::validProgramId(id))throw runtime_error("ID");
        auto base=root()/(id+".sav");
        if(cmd==13||cmd==14){
            auto player=readRecord("saves/player.cfg");
            if(!player.empty()&&player!=to_string(who))throw runtime_error("Perfil alterado");
            fs::create_directories("transfer");
            auto exe=fs::absolute("packages.exe").wstring();wstring key(id.begin(),id.end());
            auto file=fs::absolute(fs::path("transfer")/(id+".dsave")).wstring();
            if(cmd==13&&fs::exists(file))throw runtime_error("Mova o .dsave anterior de transfer/");
            if(cmd==14&&!fs::exists(file))throw runtime_error("Arquivo ausente: transfer/"+id+".dsave");
            auto result=_wspawnl(_P_WAIT,exe.c_str(),exe.c_str(),L"save",cmd==13?L"export":L"import",key.c_str(),file.c_str(),L"default",L"--replace",(wchar_t*)nullptr);
            if(result!=0)throw runtime_error("Falha ao transferir .dsave");
            return;
        }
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