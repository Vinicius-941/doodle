#include "doodle_versions.h"
#include "runtime.h"
#include "linux/devices.h"
#include <sys/wait.h>
#include <sys/reboot.h>
#include <sys/mman.h>
#include <sys/utsname.h>
#include <pthread.h>
#include <signal.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <unistd.h>
#include <fcntl.h>

namespace console {
int channel=-1,freeKb;
bool debugging=false,monitor=false,watch=false,debugBreak=false;
unsigned released,pads;
string requestGame,active;
Packet* screen=nullptr;
using namespace doodle;
static unsigned physical=0;
static void sendAll(const void* data,size_t n) {
    auto p=static_cast<const char*>(data);
    while(n) {
        auto k=write(channel,p,min(n,size_t(4096)));
        if(k<0&&errno==EINTR)continue;
        if(k<=0)throw runtime_error("virtio write");
        p+=k;n-=k;
    }
}
static void readAll(void* data,size_t n) {
    auto p=static_cast<char*>(data);
    while(n) {
        auto k=read(channel,p,n);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)throw runtime_error("virtio read");
        p+=k;n-=k;
    }
}
Packet rpc(Request op,const Packet& a) {
    if(a.bytes.size()>maxPacket)throw runtime_error("request too large");
    uint32_t h[2]={op,uint32_t(a.bytes.size())};
    sendAll(h,sizeof h);
    if(h[1])sendAll(a.bytes.data(),h[1]);
    readAll(h,sizeof h);
    if(h[1]>maxPacket)throw runtime_error("bad response length");
    Packet b;
    try {b.bytes.resize(h[1]);}
    catch(...) { // a rejected game allocation must not desynchronise the next request
        char skip[1024];while(h[1]){auto n=min(sizeof skip,size_t(h[1]));readAll(skip,n);h[1]-=n;}throw;
    }
    if(h[1])readAll(b.bytes.data(),h[1]);
    if(h[0])throw runtime_error(b.bytes);
    return b;
}
Packet query(Request op,const string& value){Packet a;a.s(value);return rpc(op,a);}
void logLine(const string& msg){query(Log,msg);}
void draw(const Draw& c,const string& label){
    screen->put(c);
    if(c.kind==Text||c.kind==Image)screen->s(label);
}
bool paused=false,closing=false;
double gcMs=0,physicsMs=0;
unsigned liveObjects=0;
double logicMs=0,drawMs=0,pauseSeconds=0;
double clockNow(){
    timespec t{}; clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec+t.tv_nsec*1e-9;
}
void tick(){
    double t=clockNow();
    ui::dt=ui::now?clamp(t-ui::now,.000001,.20):.016;
    ui::now=t;
}
static void mem(const char* stage){
    FILE* f=fopen("/proc/meminfo","r"); if(!f)return;
    char buf[128];int total=0,swap=0;
    while(fgets(buf,sizeof buf,f)){
        sscanf(buf,"MemTotal: %d",&total);sscanf(buf,"MemAvailable: %d",&freeKb);sscanf(buf,"SwapTotal: %d",&swap);
    }
    fclose(f);
    if(stage)printf("%s total_linux=%d KiB available=%d KiB swap=%d KiB\n",stage,total,freeKb,swap);
}
void listAll(){
    auto p=rpc(List);
    ui::storageUsed=p.u();
    for(auto* dest:{&ui::library,&ui::catalog}) {
        vector<ui::Game> items;
        for(uint32_t n=p.u();n;n--){
            ui::Game g;g.id=p.s();g.title=p.s();g.description=p.s();g.version=p.s();g.installed=p.u();g.bytes=p.u();
            items.push_back(std::move(g));
        }
        dest->swap(items);
    }
}
static int zoneDefault;
void startServices(){
    auto b=rpc(Hello);requestGame=b.s();debugging=b.u();ui::utc=b.get<int64_t>();
    ui::cfg.offset=zoneDefault=int32_t(b.u());
    ui::initDesk();
    loadPlayer();
    listAll();
}
void loadPlayer(){
    ui::cfg=ui::Config{};ui::cfg.offset=zoneDefault;ui::loadActivity("");
    auto c=rpc(GetConfig);
    if(!c.bytes.empty()){
        try{
            auto temp=ui::cfg;
            if(c.u()!=3)throw runtime_error("config version");
            auto flags=c.u();
            temp.english=flags&1;temp.large=flags&2;temp.contrast=flags&4;temp.reduce=flags&8;
            temp.manual=flags&16;temp.twelve=flags&32;
            temp.region=c.u();temp.vision=c.u();temp.offset=int32_t(c.u());temp.correction=c.get<int64_t>();
            for(auto& v:temp.volume){v=c.u();if(v<0||v>100)throw runtime_error("volume");}
            unsigned mask=0;
            for(int& k:temp.keys){k=c.u();if(k<0||k>=NBUTTONS||(mask&(1u<<k)))throw runtime_error("keys");mask|=1u<<k;}
            if(temp.keys[BTN_HOME]!=BTN_HOME||temp.offset < -840||temp.offset>840||temp.vision<0||temp.vision>3||temp.region<0||temp.region>3||temp.correction < -4102444800LL||temp.correction>4102444800LL)throw runtime_error("range");
            ui::cfg=temp;ui::loadActivity(c.bytes.substr(c.at));
        }catch(...){ui::error="Preferências restauradas";}
    }
}
void present(){
    using namespace ui;
    static double sample=-1;
    auto info=ram::stats();
    if(sample<0||now-sample>1){mem(nullptr);sample=now;}
    if(monitor&&!active.empty()&&!paused){
        char status[160];
        rect(8,6,624,51,0x211707,.95);
        snprintf(status,sizeof status,"64 MiB   •   Linux ~%.1f/32   •   Doo %.2f/32   •   Pico %.2f MiB",(32768-freeKb)/1024.,info.used/1048576.,info.peak/1048576.);
        text(status,18,9,16,0xffde62,0,604);
        snprintf(status,sizeof status,"VM + pilha + dados   |   %u blocos   |   %u recusas   %s",unsigned(info.live),unsigned(info.failures),info.failures?ram::reason(info.failure):"");
        text(status,18,31,14,0xfff8e3,0,604);
    }
    auto& p=*screen;
    p.put(physicsMs);p.put(gcMs);p.u(liveObjects);p.u(info.allocations);p.u(info.largestFree);
    p.put(logicMs);p.put(drawMs);p.put(ui::now);p.u(info.used);p.u(info.peak);p.u(freeKb);
    Packet b=rpc(Video,p);p.bytes.clear();
    physical=b.u();pads=b.u();ui::utc=b.get<int64_t>();
    unsigned mapped=physical&(1u<<BTN_HOME);
    for(int i=0;i<NBUTTONS;i++) if(physical&(1u<<cfg.keys[i]))mapped|=1u<<i;
    pressed=mapped&~held;released=held&~mapped;held=mapped;
    monitor=b.u();paused=b.u();watch=b.u();debugBreak=b.u();
    if(b.u()) {if(active.empty()) {rpc(Quit);reboot(RB_AUTOBOOT);} else {ui::held|=(1u<<BTN_HOME);paused=false;closing=true;}}
}
static void* gameThread(void*) {
    int result=0;
    try {
        ram::Scope on;
        Packet frame;screen=&frame;
        runDoo();
    }catch(const HomeRequested&){result=0;
    }catch(const std::exception& e){
        ram::Scope off;
        auto info=ram::stats();
        string cause=info.failures?"32 MiB: "+string(ram::reason(info.failure))+" ("+to_string(info.lastRejected)+" bytes)":string(e.what()).substr(0,260);
        logLine("ERROR "+cause); result=info.failures?32:2;
    }catch(...){result=3;}
    const auto info=ram::stats();
    printf("Doo pid=%d peak=%u failures=%u status=%d\n",getpid(),unsigned(info.peak),unsigned(info.failures),result);
    if(!result){Packet elapsed;elapsed.put(pauseSeconds);rpc(PauseTime,elapsed);}
    _exit(result);
}
void runGame(const string& id){
    active=id;double started=clockNow();
    fflush(nullptr);
    const pid_t pid=fork();
    if(pid<0){active.clear();throw runtime_error("fork");}
    if(!pid){
        int fd=open("/dev/mem",O_RDWR|O_CLOEXEC);
        auto base=mmap(nullptr,ram::Capacity,PROT_READ|PROT_WRITE,MAP_SHARED,fd,ram::Capacity);
        close(fd);
        if(base==MAP_FAILED)_exit(4);
        memset(base,0,ram::Capacity);
        if(!ram::initialize(base))_exit(5);
        constexpr size_t stackBytes=1024*1024;
        void* stack=ram::reserveStack(stackBytes);
        pthread_attr_t attr;pthread_t thread;
        if(!stack||pthread_attr_init(&attr)||pthread_attr_setstack(&attr,stack,stackBytes)||
           pthread_create(&thread,&attr,gameThread,nullptr))_exit(6);
        for(;;)pause();
    }
    int status=0;while(waitpid(pid,&status,0)<0&&errno==EINTR){}
    Packet msg;msg.u(status);double idle=rpc(Leave,msg).get<double>();
    if(!status)ui::recordPlay(id,max(0.,clockNow()-started-idle));
    active.clear();
    if(status!=0)ui::initDesk();
    if(status!=0)ui::error=WIFEXITED(status)&&WEXITSTATUS(status)==32?"RAM  •  32 MiB":ui::cfg.english?"Game interrupted":"Jogo interrompido";
    ui::pressed=0;ui::held=(1u<<NBUTTONS)-1;tick();
    mem("home");
}
}
namespace ui {
using namespace console;
Config cfg;
std::vector<Game> library,catalog;
uint32_t storageUsed;
double now,dt;
int64_t utc;
unsigned pressed,held;
string error;
void clear(int rgb){Draw c{Clear};c.color=rgb;draw(c);}
void rect(double x,double y,double w,double h,int rgb,double alpha){
    Draw c{Rect};c.x=x;c.y=y;c.w=w;c.h=h;c.color=rgb;c.alpha=alpha;draw(c);
}
void image(string path,double x,double y,double w,double h,double alpha){
    Draw c{Image};c.x=x;c.y=y;c.w=w;c.h=h;c.alpha=alpha;c.align=1;draw(c,path);
}
void text(string label,double x,double top,int size,int rgb,int align,int maxWidth,double alpha){
    Draw c{Text};c.x=x;c.y=top;c.h=size;c.color=rgb;c.align=align;c.w=maxWidth;c.alpha=alpha;draw(c,label);
}
void tone(int hz,int ms){Packet b;b.u(0);b.s("");b.put(double(hz));b.put(ms*.001);for(int i=0;i<4;i++)b.put(0.);b.u(0);b.u(0);b.u(cfg.volume[0]*cfg.volume[3]);rpc(Audio,b);}
void saveConfig(){
    Packet c;c.u(3);c.u(cfg.english+2*cfg.large+4*cfg.contrast+8*cfg.reduce+16*cfg.manual+32*cfg.twelve);
    c.u(cfg.region);c.u(cfg.vision);c.u(cfg.offset);c.put(cfg.correction);
    for(int v:cfg.volume)c.u(v);
    for(int k:cfg.keys)c.u(k);
    c.bytes+=ui::saveActivity();
    try{rpc(SetConfig,c);}catch(const exception& e){error=e.what();}
}
void launch(string id){requestGame=id;}
static bool update(Request op,string id){
    try{query(op,id);listAll();return true;}
    catch(const exception&e){error=e.what();return false;}
}
bool install(string id){return update(Install,id);}
bool removeGame(string id){return update(Uninstall,id);}
}
int main(){
    using namespace console;
    setvbuf(stdout,nullptr,_IONBF,0);
    utsname sys{};uname(&sys);printf("Doodle OS " DOODLE_SYSTEM " %s %s %s PID=%d\n",sys.sysname,sys.release,sys.machine,getpid());
    try {
        if(doodle_devices()!=0)throw runtime_error(strerror(errno));
        // sysfs can publish dev_t while virtio_console is still registering the port.
        for(int n=0;n<500;++n){
            channel=open("/dev/vport0p1",O_RDWR);
            if(channel>=0 || (errno!=ENXIO&&errno!=ENODEV&&errno!=EINTR&&errno!=EAGAIN))break;
            usleep(10000);
        }
        if(channel<0)throw runtime_error(strerror(errno));
        mem("boot");startServices();mem("menu");
        Packet frame;screen=&frame;
        for(;;) {
            tick();
            if(!requestGame.empty()){
                string id;id.swap(requestGame);runGame(id);
            }
            ui::frame();
            present();
            double wait=.016666-(clockNow()-ui::now);
            if(wait>0)usleep(useconds_t(wait*1e6));
        }
    }catch(const exception& e){printf("Doodle init: %s\n",e.what());}
    reboot(RB_AUTOBOOT);
    for(;;)pause();
}
