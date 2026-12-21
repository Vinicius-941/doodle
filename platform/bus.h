#pragma once
#include "vm.h"
#include <cstdint>
#include <cstring>
#include <limits>
namespace bus {
// virtserialport, little endian, UTF-8 strings. Both endpoints run x86.
constexpr uint32_t maxPacket=32u*1024*1024;
struct Packet {
    std::string bytes;
    size_t at=0;
    template<class T> void put(T t) {
        static_assert(std::is_trivially_copyable<T>::value);
        bytes.append(reinterpret_cast<const char*>(&t),sizeof t);
    }
    template<class T> T get() {
        T t;
        if (sizeof t>bytes.size()-at) throw std::runtime_error("truncated command");
        memcpy(&t,bytes.data()+at,sizeof t);at+=sizeof t;return t;
    }
    void u(uint32_t n){put(n);}
    uint32_t u(){return get<uint32_t>();}
    void s(const std::string& str){u(str.size());bytes+=str;}
    std::string s(){auto n=u();if(n>bytes.size()-at)throw std::runtime_error("bad string");at+=n;return bytes.substr(at-n,n);}
    void val(const Value& v,int depth=0) {
        if(depth>3 || bytes.size()>maxPacket)throw std::runtime_error("graphics data too large");
        put(uint8_t(v.index()));
        switch(v.index()){
        case 0:break;
        case 1:put(uint8_t(std::get<bool>(v)));break;
        case 2:put(std::get<double>(v));break;
        case 3:s(std::get<std::string>(v));break;
        case 4:{auto a=std::get<std::shared_ptr<Array>>(v);u(a?a->size():0);if(a)for(auto& e:*a)val(e,depth+1);break;}
        case 5:put(std::get<Vec3>(v));break;
        default:throw std::runtime_error("unsupported video parameter");
        }
    }
    Value readVal(int depth=0){
        if(depth>3)throw std::runtime_error("bad nesting");
        switch(get<uint8_t>()){
        case 0:return {};
        case 1:return Value(bool(get<uint8_t>()));
        case 2:return Value(get<double>());
        case 3:return Value(s());
        case 4:{auto a=std::make_shared<Array>();auto n=u();if(n>65536)throw std::runtime_error("invalid grid");a->reserve(n);while(n--)a->push_back(readVal(depth+1));return Value(a);}
        case 5:return Value(get<Vec3>());
        default:throw std::runtime_error("bad value type");
        }
    }
};
enum Request : uint32_t {Hello=1,List,Install,Uninstall,Enter,Leave,SaveRead,SaveWrite,GetConfig,SetConfig,Video,Measure,Heightmap,Audio,Debug,Log,Quit,Exists,PauseTime,Preview,Apply,PollHome,ReadChunk,Music,DeskOp,QuickOp,ShopOp,RadioOp,TraceCost,EnvironmentAudio,CheckpointRead,CheckpointWrite,OnlineGame,SystemOp};
enum Cmd : uint8_t { Clear, Rect, Gradient, Image, Text, ThreeD, Line, Round, VoxelBatch, AtlasBatch };
#pragma pack(push,1)
struct Draw { Cmd kind; float x=0,y=0,w=0,h=0; uint32_t color=0,other=0; float alpha=1,alpha2=1; int32_t align=0; };
#pragma pack(pop)
}
