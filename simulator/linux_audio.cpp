#include "linux_audio.h"
#include <algorithm>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace {
std::uint16_t u16(const std::vector<std::uint8_t>& b,std::size_t i){return std::uint16_t(b[i])|(std::uint16_t(b[i+1])<<8);}
std::uint32_t u32(const std::vector<std::uint8_t>& b,std::size_t i){return std::uint32_t(b[i])|(std::uint32_t(b[i+1])<<8)|(std::uint32_t(b[i+2])<<16)|(std::uint32_t(b[i+3])<<24);}
}
LinuxAudio::LinuxAudio(doodle::platform::Resources& r):resources(r) {
    SDL_AudioSpec wanted{}; wanted.freq=48000; wanted.format=AUDIO_F32SYS; wanted.channels=2; wanted.samples=1024; wanted.callback=&LinuxAudio::callback; wanted.userdata=this;
    device=SDL_OpenAudioDevice(nullptr,0,&wanted,&spec,0);
    // Graphics and game execution remain usable on systems with no audio device.
    if(!device) return;
    if(spec.format!=AUDIO_F32SYS||spec.channels!=2){SDL_CloseAudioDevice(device);device=0;throw std::runtime_error("SDL audio device must support float stereo");}
    SDL_PauseAudioDevice(device,0);
}
void LinuxAudio::selectOutput(const char* name){
    SDL_AudioSpec desired{},actual{};
    desired.freq=48000;desired.format=AUDIO_F32SYS;desired.channels=2;desired.samples=1024;
    desired.callback=&LinuxAudio::callback;desired.userdata=this;
    auto next=SDL_OpenAudioDevice(name,0,&desired,&actual,0);
    if(!next)throw std::runtime_error(SDL_GetError());
    if(device)SDL_CloseAudioDevice(device);
    device=next;spec=actual;SDL_PauseAudioDevice(device,0);
}
LinuxAudio::~LinuxAudio(){if(device)SDL_CloseAudioDevice(device);}
void LinuxAudio::callback(void* p,Uint8* stream,int bytes){auto*self=static_cast<LinuxAudio*>(p);self->mix(reinterpret_cast<float*>(stream),std::size_t(bytes)/(sizeof(float)*2));}
void LinuxAudio::stopMusic(){
    if(device)SDL_LockAudioDevice(device);
    queued=front=0;level=target=increment=0;
    if(device)SDL_UnlockAudioDevice(device);
    music.close();music.clear();
}
void LinuxAudio::startMusic(std::ifstream input,float volume,bool loop){
    std::vector<uint8_t> h(44);
    if(!device||!input.read((char*)h.data(),44)||std::memcmp(h.data(),"RIFF",4)||std::memcmp(h.data()+8,"WAVEfmt ",8)
       ||u32(h,16)!=16||u16(h,20)!=1||u16(h,22)!=2||u32(h,24)!=48000||u16(h,34)!=16||std::memcmp(h.data()+36,"data",4))
        throw std::runtime_error("music_stream requer WAV PCM estéreo 48 kHz 16 bits com cabeçalho de 44 bytes");
    input.seekg(0,std::ios::end);
    if(input.tellg()!=std::streamoff(44)+u32(h,40)||!u32(h,40)||u32(h,40)%4)throw std::runtime_error("WAV incompleto");
    input.seekg(44);stopMusic();music=std::move(input);repeat=loop;fadeMusic(volume,0);pumpMusic();
}
void LinuxAudio::fadeMusic(float volume,float seconds){
    if(!device)return;
    SDL_LockAudioDevice(device);target=std::clamp(volume,0.f,1.f);
    if(seconds<=0)level=target;
    increment=std::abs(target-level)/std::max(1.f,seconds*48000.f);
    SDL_UnlockAudioDevice(device);
}
void LinuxAudio::pumpMusic(){
    if(!device||!music.is_open())return;
    int16_t buf[8192];
    for(int pass=0;pass<4;++pass){
        SDL_LockAudioDevice(device);unsigned room=unsigned(ring.size())-queued;SDL_UnlockAudioDevice(device);
        if(room<2048)break;
        music.read((char*)buf,2*std::min(8192u,room));
        unsigned n=unsigned(music.gcount()/4)*2;
        SDL_LockAudioDevice(device);
        for(unsigned i=0;i<n;i++)ring[(front+queued++)%ring.size()]=buf[i]/32768.f;
        SDL_UnlockAudioDevice(device);
        if(!music){if(repeat){music.clear();music.seekg(44);}else{music.close();break;}}
    }
}
void LinuxAudio::mix(float*out,std::size_t frames){
    std::fill(out,out+frames*2,0.f);
    for(size_t k=0;k<frames*2&&queued;k++){
        if(k%2==0)level=level<target?std::min(target,level+increment):std::max(target,level-increment);
        out[k]=ring[front]*level*master;front=(front+1)%ring.size();--queued;
    }
for(auto it=voices.begin();it!=voices.end();){auto&v=it->second;std::size_t f=0;const float l=v.gain*float(std::sqrt((1-v.pan)*.5)),r=v.gain*float(std::sqrt((1+v.pan)*.5));for(;f<frames&&v.cursor<v.samples.size();++f,++v.cursor){float s=v.samples[v.cursor]*master;out[f*2]+=s*l;out[f*2+1]+=s*r;}if(v.cursor>=v.samples.size()&&v.loop)v.cursor=0;if(v.cursor>=v.samples.size())it=voices.erase(it);else ++it;}for(std::size_t i=0;i<frames*2;++i)out[i]=std::clamp(out[i],-1.f,1.f);}
bool LinuxAudio::loadVoice(const doodle::platform::AudioEvent&e,Voice&v){doodle::platform::Bytes bytes;if(!resources.read(e.asset,bytes))return false;try{Wav w=parseWav(std::string(bytes.begin(),bytes.end()));if(w.format.size()<18)return false;const auto tag=u16(w.format,0);const auto channels=u16(w.format,2);const auto rate=u32(w.format,4);const auto bits=u16(w.format,14);if(tag!=1||(channels!=1&&channels!=2)||(bits!=8&&bits!=16)||rate<4000||rate>192000)return false;std::size_t stride=channels*(bits/8),count=w.data.size()/stride;if(!count)return false;const auto outputCount=std::size_t(double(count)*spec.freq/rate);v.samples.reserve(outputCount+1);for(std::size_t j=0;j<outputCount;++j){const auto i=std::min(count-1,std::size_t(double(j)*rate/spec.freq));double sum=0;for(int c=0;c<channels;++c){auto at=i*stride+c*(bits/8);sum+=bits==8?(int(w.data[at])-128)/128.0:std::int16_t(std::uint16_t(w.data[at])|(std::uint16_t(w.data[at+1])<<8))/32768.0;}v.samples.push_back(float(sum/channels));}return true;}catch(...){return false;}}
int LinuxAudio::submit(const doodle::platform::AudioEvent&e){if(!device)return 0;SDL_LockAudioDevice(device);int id=0;switch(e.kind){case doodle::platform::AudioEvent::Kind::MasterVolume:master=float(std::clamp(e.value,0.0,1.0));break;case doodle::platform::AudioEvent::Kind::Stop:{int target=e.voiceId?e.voiceId:int(e.value);if(target==0)voices.clear();else voices.erase(target);break;}case doodle::platform::AudioEvent::Kind::SpatialUpdate:{auto it=voices.find(e.voiceId);if(it!=voices.end()){double range=std::max(.001,e.range),dist=std::hypot(e.x,e.z);it->second.gain=std::clamp(e.value,0.0,1.0)*std::max(0.0,1.0-dist/range);it->second.pan=std::clamp(e.x/range,-1.0,1.0);}break;}case doodle::platform::AudioEvent::Kind::Tone:case doodle::platform::AudioEvent::Kind::Asset:{Voice v;v.loop=e.loop;v.gain=float(std::clamp(e.value==0&&e.kind==doodle::platform::AudioEvent::Kind::Tone?1.0:e.value,0.0,1.0));if(e.kind==doodle::platform::AudioEvent::Kind::Tone){v.gain=e.y;double hz=std::clamp(e.value,20.0,20000.0);auto n=std::size_t(std::max(1.0,e.durationSeconds*spec.freq));v.samples.resize(n);for(std::size_t i=0;i<n;++i)v.samples[i]=float(.18*std::sin(6.283185307179586*hz*i/spec.freq));}else if(!loadVoice(e,v)){SDL_UnlockAudioDevice(device);return 0;}if(e.range>0){double dist=std::hypot(e.x,e.z);v.gain*=std::max(0.0,1.0-dist/e.range);v.pan=std::clamp(e.x/e.range,-1.0,1.0);}id=nextId++;voices.emplace(id,std::move(v));break;}}SDL_UnlockAudioDevice(device);return id;}
