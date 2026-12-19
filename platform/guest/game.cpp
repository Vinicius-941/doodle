#include "runtime.h"
#include "platform_bindings.h"
#include "render_bindings.h"
#include "audio_bindings.h"
#include "physics.h"
#include "bytecode.h"
#include "debugger_cli.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <unistd.h>
namespace console {
using namespace doodle;
using namespace doodle::platform;
using Args=std::vector<Value>;

struct GameIO : Saves,Input,Time,Audio {
    Vec3 listener{},right{1,0,0};
    bool read(const string&,string& data) override {data=rpc(SaveRead).bytes;return !data.empty();}
    bool write(const string&,const string& data) override {rpc(SaveWrite,Packet{data});return true;}
    bool erase(const string&) override {return false;}
    void poll()override {}
    bool held(Button b,unsigned p=0)const override{return !p && (ui::held&(1u<<b));}
    bool justPressed(Button b,unsigned p=0)const override{return !p && (ui::pressed&(1u<<b));}
    GamepadAxes axes(unsigned p=0)const override{
        if(p)return {};
        return {double(held(BTN_RIGHT)-held(BTN_LEFT)),double(held(BTN_UP)-held(BTN_DOWN)),
                double(held(BTN_R)-held(BTN_L)),0};
    }
    void vibrate(unsigned,double,double)override {}
    double monotonicSeconds()const override{return ui::now;}
    double frameDeltaSeconds()const override{return ui::dt;}
    int64_t unixSeconds()const override{return ui::utc+(ui::cfg.manual?ui::cfg.correction:0);}
    int utcOffsetMinutes()const override{return ui::cfg.offset;}
    string localDateTime()const override{
        time_t t=unixSeconds()+ui::cfg.offset*60;tm civil{};gmtime_r(&t,&civil);
        char buf[40];strftime(buf,sizeof buf,"%Y-%m-%d %H:%M",&civil);return buf;
    }
    bool configureCivilTime(int,bool,const string&)override{return false;}
    int submit(const AudioEvent& e)override{
        Vec3 d=Vec3{e.x,e.y,e.z}-listener;
        double pan=d.dot(right);
        Packet msg;msg.u(unsigned(e.kind));msg.s(e.asset);msg.put(e.value);msg.put(e.durationSeconds);
        msg.put(pan);msg.put(0.0);msg.put(sqrt(max(0.,d.dot(d)-pan*pan)));msg.put(e.range);
        msg.u(e.loop);msg.u(e.voiceId);msg.u(ui::cfg.volume[0]*ui::cfg.volume[e.loop?1:2]);
        return rpc(bus::Audio,msg).u();
    }
};
struct CommandIn:streambuf {
    ostringstream* output;
    string line;
    int_type underflow() override {
        line=query(Debug,output->str()).s()+"\n";output->str("");
        setg(line.data(),line.data(),line.data()+line.size());return traits_type::to_int_type(line[0]);
    }
};
#include "voxels.h"
static void setupVideo(VM& vm,int scale) {
    // A regular atlas, either a single animation frame or a culled row-major map.
    for(bool grid:{false,true})vm.addNative(grid?"draw_tilemap":"draw_frame",[scale,grid](Instance&,Args& a){
        if(a.size()!=(grid?9:8))throw runtime_error("atlas: argumentos insuficientes ou extras");
        const auto& file=std::get<string>(a.at(0));
        int cols=voxelInt(a.at(1),1,1024),rows=voxelInt(a.at(2),1,1024);
        int offset=grid?5:4;
        double x=argNum(a,offset)*scale,y=argNum(a,offset+1)*scale;
        double w=argNum(a,offset+2)*scale,h=argNum(a,offset+3)*scale;
        if(!(w>0&&h>0&&isfinite(w)&&isfinite(h)&&isfinite(x)&&isfinite(y))||file.size()>512)
            throw runtime_error("atlas: dimensoes invalidas");
        int visible=0;
        auto emit=[&](double left,double top,const Value& item){
            if(left>=640||top>=360||left+w<=0||top+h<=0)return;
            int index=voxelInt(item,-1,cols*rows-1);
            if(index<0)return;
            if(++visible>16384)throw runtime_error("atlas: mais de 16384 sprites visiveis");
            Draw d{Image};d.x=left;d.y=top;d.w=w;d.h=h;
            d.align=2;d.color=index;d.other=(cols<<16)|rows;
            draw(d,file);
        };
        if(grid){
            const Array& tiles=voxelArray(a.at(3));int stride=voxelInt(a.at(4),1,65535);
            if(tiles.size()%stride)throw runtime_error("tilemap: linha incompleta");
            size_t n=tiles.size()/stride;
            auto first=[](double origin,double step,double limit){return size_t(clamp(floor(-origin/step),0.,limit));};
            for(size_t j=first(y,h,n);j<n&&y+j*h<360;++j)
                for(size_t i=first(x,w,stride);i<size_t(stride)&&x+i*w<640;++i)
                    emit(x+i*w,y+j*h,tiles[j*stride+i]);
        }else emit(x,y,a.at(3));
        return Value(double(visible));
    });
    vm.addNative("voxel_column",voxelColumn);
    vm.addNative("draw_voxels",drawVoxels);
    registerRenderBindings(vm,[](const string& file){return query(Exists,file).u()!=0;},
      [scale](const RenderCommand& c) {
        Draw d{static_cast<Cmd>(int(c.kind))};
        if(c.kind==RenderCommand::Kind::Line)d.kind=Line;
        d.x=c.x*scale;d.y=c.y*scale;d.w=c.width*scale;d.h=c.height*scale;d.color=c.color;
        d.alpha=c.alpha;d.alpha2=c.secondAlpha;d.other=c.secondColor;
        if(d.kind==Text){d.h=c.textSize*scale;d.w=0;}
        draw(d,c.textOrAsset);
      }, [scale](const string& s,double n){Packet b;b.s(s);b.put(n*scale);return rpc(Measure,b).get<double>()/scale;});
    for(string name:{"camera_set","camera_set_ortho","light_ambient","light_directional","light_point",
        "fog_set","light_spot","draw_mesh","draw_mesh_mix","draw_terrain","shader_set"}) {
        vm.addNative(name,[name](Instance&,Args& a){
            screen->put(Draw{ThreeD});screen->s(name);screen->u(a.size());
            for(auto& v:a)screen->val(v);
            return Value(true);
        });
    }
    vm.addNative("heightmap_read",[](Instance&,Args&a){return query(Heightmap,toString(a.at(0))).readVal();});
}
void runDoo(){
    GameIO io;
    VM vm;
    std::vector<shared_ptr<Instance>> scene;
    vm.scene=&scene;
    double timeScale=1.0,fps=0;
    RuntimeBindingServices services{io,io,io,[&]{return ui::dt*timeScale;},[&]{return timeScale;},[&](double n){timeScale=n;}};
    registerRuntimeBindings(vm,[]{return ProgramContext::game(active);},services);
    registerPhysics(vm);
    auto tracker=make_shared<AudioSourceTracker>(io);
    registerBasicAudioBindings(vm,io);registerAudioSourceBindings(vm,tracker);
    setupVideo(vm,active=="quadrado"||active=="doo-craft"||active=="test-3d"?2:1);
    vm.addNative("frame_rate",[&](Instance&,Args&a){
        if(!a.empty()){auto n=argNum(a,0);if(!isfinite(n)||n<0||(n>0&&n<.01))throw runtime_error("invalid FPS");fps=n;}
        return Value(fps);
    });
    vm.addNative("language",[](Instance&,Args&){return Value(string(ui::cfg.english?"en":"pt-BR"));});
    vm.addNative("region",[](Instance&,Args&){static const char* names[]={"BR","US","PT","GB"};return Value(string(names[ui::cfg.region]));});
    vm.addNative("ram_limit",[](Instance&,Args&){return Value(double(ram::Capacity));});
    vm.addNative("ram_used",[](Instance&,Args&){return Value(double(ram::stats().used));});
    vm.addNative("ram_peak",[](Instance&,Args&){return Value(double(ram::stats().peak));});
    vm.addNative("button_check_released",[](Instance&,Args& a){
        double n=argNum(a,0);if(!(n>=0&&n<NBUTTONS&&n==floor(n)))throw runtime_error("button");
        return Value(bool(released&(1u<<unsigned(n))));
    });
    vm.addNative("pad_connected",[](Instance&,Args&){return Value(bool(pads));});
    for(string name:{"direction_x","stick_x","direction_y","stick_y"})
        vm.addNative(name,[&io,name](Instance&,Args&){return Value(name.back()=='x'?io.axes().leftX:io.axes().leftY);});
    vm.addNative("audio_listener",[&io](Instance&,Args& a){
        io.listener=argVec(a,0);
        double yaw=a.size()>1?argNum(a,1):0;io.right={cos(yaw),0,-sin(yaw)};return Value();
    });
    vm.addNative("audio_play_at",[&io](Instance&,Args& a){
        AudioEvent e;e.kind=AudioEvent::Kind::Asset;e.asset=toString(a.at(0));Vec3 v=argVec(a,1);
        e.x=v.x;e.y=v.y;e.z=v.z;e.range=max(.001,argNum(a,2));e.value=a.size()>3?argNum(a,3):1;
        return Value(double(io.submit(e)));
    });
    std::map<string,shared_ptr<ObjectDef>> objects;
    vm.addNative("instance_create",[&](Instance&,Args& a){
        auto def=objects.at(toString(a.at(0)));
        auto inst=vm.instantiate(def);
        if(a.size()>1)if(auto pos=inst->field("position"))*pos=argVec(a,1);
        scene.push_back(inst);vm.call(*inst,"create");return Value(Ref{inst});
    });
    ostringstream output;CommandIn commands;commands.output=&output;istream input(&commands);
    if(debugging)attachInteractiveDebugger(vm,input,output);
    {
        auto code=query(Enter,active);
        auto defs=loadBytecode(code.bytes,vm,false,active);
        for(auto& d:defs)objects[d->name]=d;
        if(defs.empty())throw runtime_error("empty game");
        auto root=vm.instantiate(defs.front());scene.push_back(root);vm.call(*root,"create");
    }
    ui::pressed=0;ui::held=0;
    tick();
    while(!scene.empty()&&scene.front()->alive&&!(ui::held&(1u<<BTN_HOME))){
        const double start=ui::now;
        double begin=clockNow();
        if(timeScale>0)tickAlarms(vm,scene);
        for(size_t i=0,n=scene.size();i<n;i++)if(scene[i]->alive)vm.call(*scene[i],"step");
        physicsStep(vm,scene,ui::dt*timeScale);
        double drawn=clockNow();logicMs=(drawn-begin)*1000;
        for(size_t i=0,n=scene.size();i<n;i++)if(scene[i]->alive)vm.call(*scene[i],"draw");
        for(size_t i=0,n=scene.size();i<n;i++)if(!scene[i]->alive)vm.call(*scene[i],"destroy");
        if(!scene.front()->alive)break;
        scene.erase(remove_if(scene.begin(),scene.end(),[](auto& i){return !i->alive;}),scene.end());
        tracker->update();drawMs=(clockNow()-drawn)*1000;present();
        if(paused){
            double pauseStart=clockNow();
            while(paused && !(ui::held&(1u<<BTN_HOME))){
                ui::clear(0xfffae8);
                ui::text(ui::cfg.english?"Paused":"Pausa",320,108,38,0x613700);
                ui::text(ui::cfg.english?"A   Resume       HOME   Exit":"A   Continuar       HOME   Sair",320,181,22,0x854900);
                ui::text("F3   Monitor       F12   PNG",320,225,17,0x965600);
                usleep(16000);tick();present();
            }
            pauseSeconds+=clockNow()-pauseStart;ui::pressed=0;tick();ui::dt=.016;continue;
        }
        tick();
        if(fps>0){
            double rem=1/fps-(ui::now-start);
            while(rem>0){
                usleep(useconds_t(min(.05,rem)*1e6));tick();rem=1/fps-(ui::now-start);
            }
        }
        ui::dt=clamp(ui::now-start,.000001,.25);
    }
    for(auto&i:scene)if(i->alive)vm.call(*i,"destroy");
}
}
