#include "doodle_versions.h"
#include "qemu_link.h"
#include "disk.h"
#include "gpu.h"
#include "directory_resources.h"
#include "linux_audio.h"
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <deque>
#include <windows.h>
#include <process.h>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <chrono>
#include <numeric>
#include <cmath>
#include <ctime>
using namespace std;
using namespace bus;
namespace fs=std::filesystem;
static string readRecord(fs::path path){
    bool exists=false;
    for(auto file:{path,fs::path(path.wstring()+L".bak")}){
        if(!fs::exists(file))continue;
        exists=true;
        ifstream in(file,ios::binary);uint64_t hash=0;
        if(!in.read((char*)&hash,8))continue;
        string s((istreambuf_iterator<char>(in)),{});
        uint64_t h=14695981039346656037ULL;for(unsigned char c:s)h=(h^c)*1099511628211ULL;
        if(hash==h)return s;
    }
    if(exists)throw runtime_error("Dados corrompidos, cópias preservadas");
    return {};
}
static void persist(fs::path file,const string& s){
    auto tmp=file.wstring()+L".tmp",bak=file.wstring()+L".bak";
    uint64_t h=14695981039346656037ULL;for(unsigned char c:s)h=(h^c)*1099511628211ULL;
    ofstream out(tmp.c_str(),ios::binary);out.write((char*)&h,8);out<<s;out.close();
    if(!out||readRecord(tmp)!=s)throw runtime_error("Gravação incompleta");
    if(fs::exists(file)){
        try { readRecord(file);
            ifstream old(file,ios::binary);uint64_t expected=0;old.read((char*)&expected,8);
            uint64_t check=14695981039346656037ULL;char c;while(old.get(c))check=(check^(unsigned char)c)*1099511628211ULL;
            if(check==expected)fs::copy_file(file,bak,fs::copy_options::overwrite_existing);
        }catch(...){throw runtime_error("Falha no backup");}
    }
    if(!MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw runtime_error("Falha ao salvar");
}
#include <sstream>
#include "system.inc"
#include "live.inc"
#include "hub.inc"
#include "network.inc"
#include "radios.inc"
struct Media: doodle::platform::Resources{
    string id;
    bool read(const string& path,doodle::platform::Bytes& data) override{
        if(id.empty()&&path.rfind("firmware/",0)&&path.rfind("games/",0)&&path.rfind("shop/current/",0)&&path.rfind("screenshots/",0)&&path.rfind("catalog/",0))return false;
        return doodle::platform::DirectoryResources(id.empty()?fs::path("."):fs::path("games")/id).read(path,data);
    }
    vector<doodle::platform::ResourceEntry> list(const string&)override{return {};}
};
struct Controls{
    SDL_GameController* pad=nullptr;
    bool debugBreak=false,quit=false,monitor=false,shot=false,togglePause=false;
    unsigned key=0;
    void poll(){
        SDL_Event e;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT)quit=true;
            if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_F3)monitor=!monitor;
            if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_F12)shot=true;
            if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_F4)togglePause=true;
            if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_F6)debugBreak=true;
            if(e.type==SDL_CONTROLLERDEVICEADDED&&!pad)pad=SDL_GameControllerOpen(e.cdevice.which);
            if(pad&&!SDL_GameControllerGetAttached(pad)){SDL_GameControllerClose(pad);pad=nullptr;}
        }
        auto k=SDL_GetKeyboardState(nullptr);
        int keys[]={82,81,80,79,29,27,4,22,20,26,40,42,41};
        int buttons[]={11,12,13,14,0,1,2,3,-1,-1,6,4,5};
        key=0;
        for(int i=0;i<13;i++)if(k[keys[i]]||(pad&&(buttons[i]<0?SDL_GameControllerGetAxis(pad,SDL_GameControllerAxis(i-4))>15000:SDL_GameControllerGetButton(pad,SDL_GameControllerButton(buttons[i])))))key|=1u<<i;
    }
};
int wmain(int argc,wchar_t** argv){
    bool hidden=false,debug=false,profile=false,watch=false;string updateHash;
    int limit=0;string launch;map<int,unsigned> keys;map<int,string> captures;
    try{
        wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,32768);fs::current_path(fs::path(exe).parent_path());
        if(argc==3&&wstring(argv[1])==L"--install"){
            hidden=true;Disk disk;disk.install(fs::path(argv[2]).u8string());return 0;
        }
        if(fs::is_directory("catalog")){
            for(const auto& item:fs::directory_iterator("catalog"))if(item.path().extension()==".dgame"){
                auto tool=fs::absolute("packages.exe").wstring();
                _wspawnl(_P_WAIT,tool.c_str(),tool.c_str(),L"scan",(wchar_t*)nullptr);
                break;
            }
        }
        for(int i=1;i<argc;i++){
            wstring arg=argv[i];
            if(arg==L"--watch")watch=true;
            if(arg==L"--profile")profile=true;
            if(arg==L"--debug")debug=true;
            if(arg==L"--launch"&&i+1<argc)launch=fs::path(argv[++i]).u8string();
            if(arg==L"--script"&&i+1<argc){
                hidden=true;ifstream in{fs::path(argv[++i])};int f;unsigned mask;string file;
                while(in>>f>>mask>>file){keys[f]=mask;if(file!="-")captures[f]=file;limit=max(limit,f);}
                if(!limit)throw runtime_error("script");
            }
        }
        if(!hidden&&!debug&&GetConsoleWindow()){DWORD ids[2];if(GetConsoleProcessList(ids,2)==1)ShowWindow(GetConsoleWindow(),SW_HIDE);}
        ofstream log("console.log");log<<unitbuf;
        SDL_SetMainReady();
        if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)!=0)throw runtime_error(SDL_GetError());
        SDL_InitSubSystem(SDL_INIT_AUDIO);IMG_Init(IMG_INIT_PNG);if(TTF_Init())throw runtime_error(TTF_GetError());
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
        auto window=SDL_CreateWindow("Doodle " DOODLE_CONSOLE " | Emulador " DOODLE_EMULATOR,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,540,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN));
        if(!window||!SDL_GL_CreateContext(window))throw runtime_error(SDL_GetError());
        SDL_GL_SetSwapInterval(0);
        if(auto icon=IMG_Load("firmware/doodle.png")){SDL_SetWindowIcon(window,icon);SDL_FreeSurface(icon);}
        fs::create_directories("saves");
        SystemService systemService;systemService.boot(!hidden&&!debug&&launch.empty()&&!(argc==2&&wstring(argv[1])==L"--updated"));
        if(systemService.closing)return 0;
        LiveLink live;Desk desk;Radios radios;StoreJob storeJob;bool swallowHome=false;uint64_t homeSince=0;Disk disk;Media media;Controls controls;
        if(!launch.empty()&&doodle::ProgramContext::validProgramId(launch)&&fs::exists(fs::path("catalog")/launch))disk.install(launch);
        LinuxAudio audio(media);
        GPU gpu(window,media,[&]{return media.id.empty()?doodle::ProgramContext::firmware():doodle::ProgramContext::game(media.id);});
        QemuLink link;int frame=0;bool done=false;
        auto last=SDL_GetTicks64();
        auto stamp=[](){return double(SDL_GetPerformanceCounter())*1000/SDL_GetPerformanceFrequency();};
        double prev=0,elapsed=0,avFrame=0,avLogic=0,avCmd=0,avVideo=0,logicSum=0,drawSum=0,videoSum=0;
        unsigned samples=0,oldMask=0;
        double idle=0;
        bool paused=false;
        ofstream csv;
        vector<double> timings;
        auto report=[&]{
            if(timings.empty())return;
            sort(timings.begin(),timings.end());
            size_t n=timings.size();
            double avg=accumulate(timings.begin(),timings.end(),0.)/n;
            ofstream result("performance.json");
            result<<"{\"game\":\""<<media.id<<"\",\"samples\":"<<n<<",\"mean_ms\":"<<avg
                  <<",\"median_ms\":"<<(timings[(n-1)/2]+timings[n/2])/2<<",\"p95_ms\":"<<timings[(95*n+99)/100-1]
                  <<",\"fps\":"<<1000/avg<<",\"width\":640,\"height\":360,\"hidden\":"<<(hidden?"true":"false")<<"}\n";
            timings.clear();
        };
        auto resetTiming=[&]{prev=elapsed=avFrame=avLogic=avCmd=avVideo=logicSum=drawSum=videoSum=samples=0;};
        controls.monitor=profile||debug;
        while(!done){
            if(!link.ready(12)){
                controls.poll();if(controls.quit)break;
                if(SDL_GetTicks64()-last>60000)throw runtime_error("Linux sem resposta. Consulte boot.log");
                continue;
            }
            last=SDL_GetTicks64();
            uint32_t h[2];link.read(h,8);if(h[1]>maxPacket)throw runtime_error("packet size");
            Packet a,b;a.bytes.resize(h[1]);link.read(a.bytes.data(),h[1]);
            auto op=Request(h[0]);h[0]=0;
            auto save=desk.root()/(media.id+".sav");
            try {
                switch(op){
                case TraceCost:{
                    b.u(profile);
                    if(profile&&!media.id.empty()&&!a.bytes.empty()){
                        ofstream trace("functions.tsv");trace<<"function\tcalls\texclusive_opcodes\n";
                        while(a.at<a.bytes.size()){
                            auto name=a.s();for(auto& ch:name)if((unsigned char)ch<32)ch='_';
                            auto calls=a.get<uint64_t>();auto ops=a.get<uint64_t>();
                            trace<<"doo:"<<name<<"\t"<<calls<<"\t"<<ops<<"\n";
                        }
                    }
                    break;}
                case RadioOp:if(!media.id.empty())throw runtime_error("firmware");radios.process(a,b,audio);break;
                case ShopOp:if(!media.id.empty())throw runtime_error("firmware");storeJob.process(a,b,gpu);break;
                case SystemOp:
                    if(!media.id.empty())throw runtime_error("firmware");
                    systemService.handle(a,b);break;
                case OnlineGame:live.handle(a,b,media.id);break;
                case DeskOp:if(!media.id.empty())throw runtime_error("firmware");desk.handle(a,b);break;
                case QuickOp:{
                    if(media.id.empty())throw runtime_error("game");
                    auto n=a.u();
                    if(n==2&&paused)gpu.snapshot(desk.shot());
                    else if(n==3)controls.monitor=!controls.monitor;
                    else if(n<=1){swallowHome=true;paused=n;audio.pause(paused);if(paused)gpu.freeze();resetTiming();}
                    break;}
                case Hello:{b.s(launch);b.u(debug);time_t t=time(nullptr);b.put(int64_t(t));tm local=*localtime(&t);b.u(int((_mkgmtime(&local)-t)/60));log<<"Linux connected\n";break;}
                case List:b.u(disk.used());for(bool catalog:{false,true}){auto items=disk.list(catalog);b.u(items.size());for(auto& g:items){b.s(g.id);b.s(g.title);b.s(g.description);b.s(g.version);b.u(g.installed);b.u(g.bytes);}}break;
                case Install:case Uninstall:{auto id=a.s();if(op==Install)disk.install(id);else disk.remove(id);log<<frame<<" disk "<<op<<" "<<id<<" used="<<disk.used()<<endl;gpu.reset();break;}
                case Enter:{auto id=a.s();b.bytes=disk.launch(id);
                    if(fs::exists(fs::path("saves/auto-sync"))&&fs::exists(desk.root()/(id+".sav"))){
                        auto exe=fs::absolute("packages.exe").wstring();
                        wstring key(id.begin(),id.end()),op=L"pull";
                        if(desk.who)op+=L"p"+to_wstring(desk.who);
                        _wspawnl(_P_WAIT,exe.c_str(),exe.c_str(),L"cloud",op.c_str(),key.c_str(),(wchar_t*)nullptr);
                    }
                    media.id=id;homeSince=0;try{persist(desk.root()/"running.dat",id);}catch(...){}resetTiming();gpu.reset();log<<frame<<" enter "<<id<<"\n";break;}
                case PollHome:controls.poll();
                    if(!(controls.key&4096))homeSince=0;else if(!homeSince)homeSince=SDL_GetTicks64();
                    b.u(controls.quit||(homeSince&&SDL_GetTicks64()-homeSince>2200));break;
                case Preview:{
                    if(!watch||media.id.empty()||media.id!=launch)throw runtime_error("watch desativado");
                    auto signal=fs::path("catalog")/media.id;signal+=".reload";
                    if(fs::exists(signal)){
                        fs::remove(signal);
                        b.bytes=disk.preview(media.id,updateHash);
                    }
                    break;}
                case Apply:{
                    if(!watch||updateHash.empty()||media.id!=launch)throw runtime_error("Sem candidato");
                    gpu.reset();disk.install(media.id,updateHash);updateHash.clear();
                    log<<"reload ok "<<media.id<<"\n";break;}
                case PauseTime:idle=a.get<double>();break;
                case Leave:{live.close();swallowHome=false;
                    if(fs::exists(fs::path("saves/auto-sync"))&&fs::exists(save)&&doodle::ProgramContext::validProgramId(media.id)){
                        auto exe=fs::absolute("packages.exe").wstring();
                        wstring key(media.id.begin(),media.id.end()),op=L"auto";
                        if(desk.who)op+=L"p"+to_wstring(desk.who);
                        _wspawnl(_P_DETACH,exe.c_str(),exe.c_str(),L"cloud",op.c_str(),key.c_str(),(wchar_t*)nullptr);
                    }
                    if(a.bytes.size()>=4&&a.bytes[0]==0&&a.bytes[1]==0){error_code ec;fs::remove(desk.root()/"running.dat",ec);}report();b.put(idle);idle=0;log<<frame<<" home status="<<a.u()<<endl;audio.stopMusic();audio.environment(0,0);media.id.clear();paused=false;audio.pause(false);resetTiming();gpu.reset();doodle::platform::AudioEvent e;e.kind=decltype(e.kind)::Stop;audio.submit(e);break;}
                case CheckpointRead:case CheckpointWrite:{
                    if(media.id.empty())throw runtime_error("namespace");
                    auto path=desk.root()/(media.id+".resume");
                    try{
                        auto data=readRecord(save);uint64_t h=14695981039346656037ULL;
                        for(unsigned char ch:data)h=(h^ch)*1099511628211ULL;
                        if(op==CheckpointWrite){
                            if(a.bytes.empty())persist(path,"");
                            else if(a.bytes.size()<=8*1024*1024){Packet p;p.put(h);p.bytes+=a.bytes;persist(path,p.bytes);}
                        }else{
                            Packet p{readRecord(path)};
                            if(!p.bytes.empty()){
                                persist(path,"");
                                if(p.get<uint64_t>()==h)b.bytes=p.bytes.substr(8);
                            }
                        }
                    }catch(const exception& e){log<<"checkpoint "<<e.what()<<endl;}
                    break;
                }
                case SaveRead:case SaveWrite:if(media.id.empty())throw runtime_error("namespace");
                    if(op==SaveRead)b.bytes=readRecord(save);else {persist(save,a.bytes);log<<"save "<<media.id<<" "<<a.bytes.size()<<endl;}break;
                case GetConfig:try{b.bytes=readRecord(desk.root()/"system.cfg");}catch(...){b.bytes="bad";}break;
                case SetConfig:persist(desk.root()/"system.cfg",a.bytes);log<<"config saved\n";break;
                case ReadChunk:case Music:{
                    if(media.id.empty())throw runtime_error("sem jogo");
                    doodle::platform::DirectoryResources files(fs::path("games")/media.id);
                    auto file=a.s();if(file.rfind("assets/",0)!=0)throw runtime_error("use assets/");
                    if(op==ReadChunk){
                        auto in=files.openAsset(file);auto offset=a.u(),count=a.u();
                        if(count>262144)throw runtime_error("bloco excede 256 KiB");
                        in.seekg(offset);b.bytes.resize(count);in.read(b.bytes.data(),count);b.bytes.resize(size_t(in.gcount()));
                    }else{
                        auto action=a.u();auto gain=a.get<double>(),seconds=a.get<double>();
                        if(!std::isfinite(gain)||!std::isfinite(seconds))throw runtime_error("volume inválido");
                        if(action==0)audio.startMusic(files.openAsset(file),float(gain),a.u()!=0);
                        else if(action==1)audio.fadeMusic(float(gain),float(seconds));
                        else audio.stopMusic();
                    }
                    break;}
                case Exists:{doodle::platform::Bytes data;b.u(media.read(a.s(),data));break;}
                case Measure:{auto s=a.s();b.put(gpu.measure(s,a.get<double>()));break;}
                case Heightmap:{vector<Value> args{Value(a.s())};b.val(gpu.three("heightmap_read",args));break;}
                case EnvironmentAudio:{
                    auto send=a.get<double>(),speed=a.get<double>();
                    if(!isfinite(send)||!isfinite(speed))throw runtime_error("Invalid audio environment");
                    audio.environment(send,speed);break;}
                case Audio:{
                    doodle::platform::AudioEvent e;e.kind=decltype(e.kind)(a.u());e.asset=a.s();e.value=a.get<double>();e.durationSeconds=clamp(a.get<double>(),0.,30.);
                    e.x=a.get<double>();e.y=a.get<double>();e.z=a.get<double>();e.range=a.get<double>();e.loop=a.u();e.voiceId=a.u();
                    double gain=a.u()/10000.;
                    if(e.kind==decltype(e.kind)::Tone)e.y=gain;else if(e.kind!=decltype(e.kind)::Stop)e.value*=gain;
                    int v=audio.submit(e);b.u(v);if(e.kind==decltype(e.kind)::Asset||e.kind==decltype(e.kind)::Tone)log<<"audio voice="<<v<<" x="<<e.x<<endl;break;}
                case Log:log<<a.s()<<endl;break;
                case Debug:{cout<<a.s()<<flush;string line;if(!getline(cin,line))line="q";b.s(line);break;}
                case Quit:done=true;break;
                case Video:{
                    ++frame;controls.poll();audio.pumpMusic();
                    if(frame==5&&!hidden)ofstream("updates/boot-ok")<<"ok";
                    systemService.poll(media.id.empty()&&!storeJob.worker&&!desk.task.valid()&&!systemService.browser);
                    if(systemService.closing)controls.quit=true;
                    double received=stamp();unsigned meshes=0,sprites=0;
                    if(a.bytes.size()<64)throw runtime_error("frame");
                    a.at=a.bytes.size()-64;double physics=a.get<double>(),gc=a.get<double>();auto objects=a.u(),allocations=a.u(),largest=a.u();double logic=a.get<double>(),cmd=a.get<double>();double now=a.get<double>();auto used=a.u(),peak=a.u(),avail=a.u();a.at=0;
                    gpu.begin(now);
                    while(a.at<a.bytes.size()-64){
                        auto c=a.get<Draw>();
                        if(c.kind==AtlasBatch){
                            auto file=a.s();if(c.color>16384||sprites>16384-c.color)throw runtime_error("Sprite budget");
                            sprites+=c.color;gpu.atlas(a,file,c.color);continue;
                        }
                        if(c.kind==VoxelBatch){
                            unsigned n=a.u();if(n>256||c.color>32768||meshes+c.color>32768)throw runtime_error("voxel budget");
                            vector<vector<Value>> mats(n);
                            for(auto& args:mats){
                                string path=a.s();bool model=path.size()>4&&path.substr(path.size()-4)==".obj";
                                args={model?Value(path):Value(0.),Value(Vec3{}),Value(Vec3{}),Value(1.),Value(double(0xffffff))};
                                if(!model)args.emplace_back(path);
                            }
                            for(unsigned k=0;k<c.color;k++){
                                unsigned pos=a.u();auto& args=mats.at(a.get<uint8_t>());
                                args[1]=Vec3{(pos&1023)+.5,(pos>>20)+.5,((pos>>10)&1023)+.5};
                                gpu.three("draw_mesh",args);
                            }
                            meshes+=c.color;continue;
                        }
                        if(c.kind==Image&&++sprites>16384)throw runtime_error("Sprite budget");
                        if(c.kind==ThreeD){auto name=a.s();if(name.rfind("draw_",0)==0&&++meshes>32768)throw runtime_error("3D budget");vector<Value> args;for(unsigned n=a.u();n;n--)args.push_back(a.readVal());gpu.three(name,args);}
                        else gpu.draw(c,(c.kind==Image||c.kind==Text)?a.s():string());
                    }
                    string cap=captures.count(frame)?captures[frame]:"";if(controls.shot){
                        fs::create_directories("screenshots");
                        cap=desk.shot();controls.shot=false;
                    }
                    if((controls.monitor||(hidden&&(keys[frame]&8192)))&&!media.id.empty()&&!paused){
                        bus::Draw bar{bus::Rect};bar.x=8;bar.y=57;bar.w=624;bar.h=49;bar.color=0x211707;bar.alpha=.95;gpu.draw(bar,"");
                        bus::Draw label{bus::Text};label.x=18;label.y=57;label.h=16;label.color=0xffde62;label.w=604;
                        char buf[192];
                        snprintf(buf,sizeof buf,"%.1f FPS    %.1f ms     Step %.1f     Draw %.1f     Host %.1f ms",avFrame?1000/avFrame:0,avFrame,avLogic,avCmd,avVideo);
                        gpu.draw(label,buf);label.y=81;label.h=14;label.color=0xfff8e3;
                        snprintf(buf,sizeof buf,"3D %u    Tri %u    Sprites %u    Tex %.1f/32 MiB    Audio %u/32",meshes,gpu.triangles(),sprites,gpu.textureBytes()/1048576.,audio.voiceCount());
                        gpu.draw(label,buf);
                    }
                    gpu.present(cap);
                    double end=stamp(),ms=prev?end-prev:0,video=end-received;prev=end;
                    if((profile||controls.monitor)&&!media.id.empty()&&!paused&&ms>0){
                        elapsed+=ms;++samples;logicSum+=logic+physics+gc;drawSum+=cmd;videoSum+=video;
                        if(elapsed>=400){
                            avFrame=elapsed/samples;avLogic=logicSum/samples;avCmd=drawSum/samples;avVideo=videoSum/samples;
                            elapsed=logicSum=drawSum=videoSum=samples=0;
                        }
                        if(profile){
                            if(timings.size()<1000000)timings.push_back(ms);
                            if(!csv.is_open()){csv.open("performance.csv");csv<<"frame,game,ms,step_ms,draw_ms,host_ms,bytes,meshes,triangles,sprites,ram,peak,physics_ms,gc_ms,objects,allocations,largest_free\n";}
                            csv<<frame<<','<<media.id<<','<<ms<<','<<logic<<','<<cmd<<','<<video<<','<<a.bytes.size()<<','<<meshes<<','<<gpu.triangles()<<','<<sprites<<','<<used<<','<<peak<<','<<physics<<','<<gc<<','<<objects<<','<<allocations<<','<<largest<<'\n';
                        }
                    }
                    if(frame==1||!cap.empty()||frame%100==0)log<<frame<<" t="<<now<<" "<<media.id<<" bytes="<<used<<" peak="<<peak<<" availableKiB="<<avail<<" "<<cap<<endl;
                    unsigned mask=hidden?keys[frame]:controls.key;
                    if(!(mask&4096))swallowHome=false;
                    if(swallowHome)mask&=~4096u;
                    bool chord=(mask&3072)==3072;
                    if(!media.id.empty()&&(controls.togglePause||(chord&&(oldMask&3072)!=3072)||(mask&16384))){
                        paused=!paused;if(paused)gpu.freeze();audio.pause(paused);resetTiming();mask&=4096;
                    }
                    controls.togglePause=false;oldMask=hidden?keys[frame]:controls.key;
                    if(systemService.browser)mask=0;
                    b.u(mask&8191);b.u(controls.pad!=nullptr);b.put(int64_t(time(nullptr)));b.u(controls.monitor||(mask&8192)||(!media.id.empty()&&SystemService::flag("developer")));b.u(paused);b.u(watch&&media.id==launch&&!media.id.empty());b.u(debug&&controls.debugBreak);controls.debugBreak=false;b.u(controls.quit||frame==limit);
                    if(frame==limit||controls.quit)controls.quit=true;
                    break;}
                default:throw runtime_error("request");
                }
            }catch(const exception& e){h[0]=1;b.bytes=e.what();log<<"device error "<<op<<" "<<e.what()<<endl;}
            h[1]=b.bytes.size();link.write(h,8);if(h[1])link.write(b.bytes.data(),h[1]);
        }
        return 0;
    }catch(const exception&e){ofstream("failure.log")<<e.what();cerr<<e.what()<<endl;if(!hidden)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Doodle " DOODLE_CONSOLE " | Emulador " DOODLE_EMULATOR,e.what(),nullptr);return 1;}
}
