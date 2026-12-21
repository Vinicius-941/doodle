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
    double monotonicSeconds()const override{return ui::now-pauseSeconds;}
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
        const auto cursor=screen->bytes.size();
        if(grid){screen->put(Draw{AtlasBatch});screen->s(file);}
        auto emit=[&](double left,double top,const Value& item){
            if(left>=640||top>=360||left+w<=0||top+h<=0)return;
            int index=voxelInt(item,-1,cols*rows-1);
            if(index<0)return;
            if(++visible>16384)throw runtime_error("atlas: mais de 16384 sprites visiveis");
            Draw d{Image};d.x=left;d.y=top;d.w=w;d.h=h;
            d.align=2;d.color=index;d.other=(cols<<16)|rows;
            if(grid)screen->put(d);else draw(d,file);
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
        if(grid){Draw head{AtlasBatch};head.color=visible;memcpy(&screen->bytes[cursor],&head,sizeof head);}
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
#include "checkpoint.inc"
void runDoo(){
    GameIO io;
    VM vm;
    vm.traceCosts=rpc(TraceCost).u()!=0;
    unsigned measured=0;
    double tokens=65536.,refill=clockNow();
    const double rate=24000000.;
    vm.addNative("cpu_rate",[&](Instance&,Args&){return Value(rate);});
    vm.addNative("cpu_last_frame",[&](Instance&,Args&){return Value(double(measured));});
    std::vector<shared_ptr<Instance>> scene;
    vm.scene=&scene;
    vm.pollBreak=[&,last=clockNow()]()mutable{
        double current=clockNow();
        tokens=min(131072.,tokens+max(0.,current-refill)*rate)-65536.;
        refill=current;
        if(tokens<0)usleep(unsigned(min(10000.,-tokens*1000000./rate)));
        double t=clockNow();if(t-last<.08)return;
        last=t;if(rpc(PollHome).u())throw HomeRequested{};
    };
    double fixed=0,accrued=0,alpha=0;
    vm.addNative("physics_rate",[&](Instance&,Args& a){
        if(!a.empty()){
            double hz=argNum(a,0);
            if(!std::isfinite(hz)||hz<0||hz>1000||(hz>0&&hz<1))throw runtime_error("physics_rate: 0 ou 1 a 1000 Hz");
            fixed=hz?1./hz:0;accrued=alpha=0;
        }
        return Value(fixed?1./fixed:0.);
    });
    vm.addNative("physics_alpha",[&](Instance&,Args&){return Value(alpha);});
    double timeScale=1.0,fps=0;
    RuntimeBindingServices services{io,io,io,[&]{return ui::dt*timeScale;},[&]{return timeScale;},[&](double n){timeScale=n;}};
    registerRuntimeBindings(vm,[]{return ProgramContext::game(active);},services);
    registerPhysics(vm);
    auto tracker=make_shared<AudioSourceTracker>(io);
    registerBasicAudioBindings(vm,io);registerAudioSourceBindings(vm,tracker);
    vm.addNative("asset_read",[](Instance&,Args& a){
        Packet p;p.s(std::get<string>(a.at(0)));double offset=argNum(a,1),amount=argNum(a,2);
        if(!(offset>=0&&offset<=2048000000&&amount>=0&&amount<=262144))throw runtime_error("asset_read: intervalo");
        p.u(unsigned(offset));p.u(unsigned(amount));return Value(rpc(ReadChunk,p).bytes);
    });
    for(string name:{"music_stream","music_fade","music_stop"})vm.addNative(name,[name](Instance&,Args& a){
        unsigned mode=name=="music_stream"?0:name=="music_fade"?1:2;
        Packet p;p.s(mode==0?std::get<string>(a.at(0)):"assets/");p.u(mode);
        double gain=mode==2?0:argNum(a,mode==0?1:0);
        p.put(gain*ui::cfg.volume[0]*ui::cfg.volume[1]/10000.);
        p.put(mode==1?argNum(a,1):0.);p.u(mode==0&&a.size()>2&&truthy(a[2]));
        rpc(Music,p);return Value();
    });
    setupVideo(vm,active=="quadrado"||active=="doo-craft"||active=="test-3d"?2:1);
    vm.addNative("frame_rate",[&](Instance&,Args&a){
        if(!a.empty()){auto n=argNum(a,0);if(!isfinite(n)||n<0||(n>0&&n<.01))throw runtime_error("invalid FPS");fps=n;}
        return Value(fps);
    });
    for(string op:{"online_connect","online_connected","online_username","achievement_unlock","achievement_progress","leaderboard_submit","leaderboard_read","room_create","room_join","room_match","room_leave","room_list","room_id","network_send","network_receive","network_ping","network_latency","arena_state"})vm.addNative(op,[op](Instance&,Args& a){
        Packet p;p.s(op);
        string key=a.empty()?"":toString(a[0]),arg=a.size()<2?"0":toString(a[1]);
        if(key.size()>64||arg.size()>1024)return Value(false);
        p.s(key);p.s(arg);
        auto v=rpc(OnlineGame,p).s();
        if(op=="arena_state"){
            auto values=make_shared<Array>();istringstream in(v);int number;
            while(in>>number)values->emplace_back(double(number));
            return Value(values);
        }
        if(op=="online_username"||op=="room_id"||op=="network_receive")return Value(v);
        if(op=="network_latency")return Value(double(atoi(v.c_str())));
        return Value(v=="1");
    });
    vm.addNative("language",[](Instance&,Args&){return Value(string(ui::cfg.english?"en":"pt-BR"));});
    vm.addNative("region",[](Instance&,Args&){static const char* names[]={"BR","US","PT","GB"};return Value(string(names[ui::cfg.region]));});
    vm.addNative("ram_largest_free",[](Instance&,Args&){return Value(double(ram::stats().largestFree));});
    vm.addNative("input_unit",[&io](Instance&,Args&){auto v=io.axes();double dist=max(1.,hypot(v.leftX,v.leftY));return Value(Vec3{v.leftX/dist,v.leftY/dist,0});});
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
    vm.addNative("audio_environment",[](Instance&,Args& a){
        Packet p;p.put(argNum(a,0));p.put(argNum(a,1));rpc(EnvironmentAudio,p);return Value();
    });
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
    uint64_t buildId=14695981039346656037ULL;
    if(debugging)attachInteractiveDebugger(vm,input,output);
    {
        auto code=query(Enter,active);
        for(unsigned char ch:code.bytes)buildId=(buildId^ch)*1099511628211ULL;
        auto defs=loadBytecode(code.bytes,vm,false,active);
        for(auto& d:defs)objects[d->name]=d;
        if(defs.empty())throw runtime_error("empty game");
        Packet saved;if(!debugging&&!watch)saved=rpc(CheckpointRead);
        if(!debugging&&!watch&&!saved.bytes.empty()&&saved.get<uint64_t>()==buildId){
            Checkpoint c(scene);c.p=std::move(saved);
            auto count=c.p.u();if(!count||count>65536)throw runtime_error("checkpoint count");
            while(count--){auto inst=vm.instantiate(objects.at(c.p.s()));inst->alive=c.p.u()!=0;scene.push_back(inst);}
            for(auto& inst:scene)for(auto& v:inst->fields)v=c.read();
            if(scene.front()->def->funcIndex.count("on_resume"))vm.call(*scene.front(),"on_resume");
        }else{auto root=vm.instantiate(defs.front());scene.push_back(root);vm.call(*root,"create");}
    }
    ui::pressed=0;ui::held=0;
    tick();
    double nextCheck=0,nextGc=0;
    while(!scene.empty()&&scene.front()->alive&&!(ui::held&(1u<<BTN_HOME))){
        unsigned beginning=vm.pollCounter;
        if(debugBreak)vm.debugger.requestStep();
        const double start=ui::now;
        if(watch&&start>=nextCheck){
            nextCheck=start+.35;
            try{
                auto data=rpc(Preview);
                if(!data.bytes.empty()){
                    if(vm.pendingTasks())throw runtime_error("tarefas ativas, recarga cancelada");
                    auto defs=loadBytecode(data.bytes,vm,false,active);
                    decltype(objects) replacement;
                    for(auto& d:defs)replacement[d->name]=d;
                    for(auto& obj:scene){
                        auto it=replacement.find(obj->def->name);
                        if(it==replacement.end()||it->second->fields!=obj->def->fields||
                           it->second->kinds!=obj->def->kinds||it->second->uses!=obj->def->uses)
                            throw runtime_error("estrutura mudou, reinicie o jogo");
                    }
                    rpc(Apply);
                    for(auto& obj:scene)obj->def=replacement.at(obj->def->name);
                    objects.swap(replacement);
                }
            }catch(const std::exception& e){
                logLine(string("reload cancelado: ")+e.what());
            }
        }
        double begin=clockNow();
        vm.advanceTasks(ui::now);double gcStart=clockNow();
        if(start>=nextGc){vm.collectCycles();nextGc=start+1.;}
        gcMs=(clockNow()-gcStart)*1000;
        if(timeScale>0)tickAlarms(vm,scene);
        for(size_t i=0,n=scene.size();i<n;i++)if(scene[i]->alive)vm.call(*scene[i],"step");
        double physicalStart=clockNow();
        if(!fixed)physicsStep(vm,scene,ui::dt*timeScale);
        else{
            double quantum=fixed;
            accrued=min(quantum*8,accrued+max(0.,ui::dt*timeScale));
            for(int n=0;n<8&&accrued>=quantum;n++){
                accrued-=quantum;
                for(size_t i=0,k=scene.size();i<k;i++)if(scene[i]->alive&&scene[i]->def->funcIndex.count("fixed_step"))
                    vm.call(*scene[i],"fixed_step");
                physicsStep(vm,scene,quantum);
                if(quantum!=fixed)break;
            }
            alpha=fixed?clamp(accrued/fixed,0.,1.):0;
        }
        double drawn=clockNow();physicsMs=(drawn-physicalStart)*1000;logicMs=std::max(0.,(physicalStart-begin)*1000-gcMs);liveObjects=scene.size();
        for(size_t i=0,n=scene.size();i<n;i++)if(scene[i]->alive)vm.call(*scene[i],"draw");
        for(size_t i=0,n=scene.size();i<n;i++)if(!scene[i]->alive)vm.call(*scene[i],"destroy");
        if(!scene.front()->alive)break;
        scene.erase(remove_if(scene.begin(),scene.end(),[](auto& i){return !i->alive;}),scene.end());
        tracker->update();drawMs=(clockNow()-drawn)*1000;
        measured=vm.pollCounter-beginning;
        if(monitor){
            ui::rect(8,106,624,22,0x211707,.95);
            ui::text("Doo   "+to_string(measured)+" ops   /   24 M ops/s     •     "+to_string(screen->bytes.size()/1024)+" KiB",18,107,14,0xffde62,0,604);
        }
        present();
        if((ui::pressed&(1u<<BTN_HOME))&&!paused){
            Packet pause;pause.u(1);rpc(QuickOp,pause);paused=true;ui::pressed=0;
        }
        if(paused){
            double pauseStart=clockNow();
            if(scene.front()->def->funcIndex.count("on_suspend"))vm.call(*scene.front(),"on_suspend");
            if(!debugging&&!watch)try{
                Checkpoint c(scene);c.p.put(buildId);c.p.u(scene.size());
                for(auto& inst:scene){c.p.s(inst->def->name);c.p.u(inst->alive);}
                for(auto& inst:scene)for(auto& v:inst->fields)c.write(v);
                if(c.p.bytes.size()<=8*1024*1024)rpc(CheckpointWrite,std::move(c.p));
            }catch(const exception&){Packet msg;msg.s("Checkpoint unavailable");rpc(Log,msg);}
            if(!ui::quickMenu()){pauseSeconds+=clockNow()-pauseStart;break;}
            rpc(CheckpointWrite);
            if(scene.front()->def->funcIndex.count("on_resume"))vm.call(*scene.front(),"on_resume");
            ui::held&=~(1u<<BTN_HOME);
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
    if(vm.traceCosts){
        Packet trace;
        for(auto& e:vm.costs){trace.s(e.first);trace.put(e.second.calls);trace.put(e.second.ops);}
        rpc(TraceCost,trace);
    }
}
}
