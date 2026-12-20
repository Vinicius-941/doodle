#include "gpu.h"
#include "linux_render3d.h"
#include "sdl_surface_pixels.h"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_opengl.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <climits>
#include <filesystem>
#include <map>
#include <set>
#include <tuple>

namespace {
constexpr int width = 640, height = 360;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
using Font = std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)>;
using Context = std::function<doodle::ProgramContext()>;
using Resources = doodle::platform::Resources;

template<class T> T proc(const char* name) {
    auto ptr = SDL_GL_GetProcAddress(name);
    if (!ptr) ptr = SDL_GL_GetProcAddress((std::string(name)+"EXT").c_str());
    if (!ptr) throw std::runtime_error(std::string("OpenGL FBO indisponível: ") + name);
    return reinterpret_cast<T>(ptr);
}

struct Texture {
    GLuint id = 0;
    int w = 0, h = 0;
    Texture() = default;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    ~Texture() { if (id) glDeleteTextures(1, &id); }
    void allocate(int x, int y, const void* data, bool repeat = false) {
        w = x; h = y;
        if (!id) glGenTextures(1,&id);
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
    }
    void upload(SDL_Surface* surface, bool repeat = false) {
        auto pixels = doodle::sdl::packedRgba(surface);
        allocate(surface->w,surface->h,pixels.data(),repeat);
    }
    void quad(float x, float y, float w, float h, bool flip = false,float l=0,float t=0,float r=1,float b=1) const {
        if (!id || !w || !h) return;
        const float top=flip?b:t, bottom=flip?t:b;
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,id);
        glBegin(GL_QUADS);
        glTexCoord2f(l,top); glVertex2f(x,y);
        glTexCoord2f(r,top); glVertex2f(x+w,y);
        glTexCoord2f(r,bottom); glVertex2f(x+w,y+h);
        glTexCoord2f(l,bottom); glVertex2f(x,y+h);
        glEnd();
        glDisable(GL_TEXTURE_2D);
    }
};

// The native window only displays this texture. Drawing and screenshots
// always use the console's own color and depth buffers.
struct Target {
    PFNGLGENFRAMEBUFFERSPROC gen = proc<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers");
    PFNGLBINDFRAMEBUFFERPROC bind = proc<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
    PFNGLDELETEFRAMEBUFFERSPROC remove = proc<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
    PFNGLDELETERENDERBUFFERSPROC removeDepth = proc<PFNGLDELETERENDERBUFFERSPROC>("glDeleteRenderbuffers");
    GLuint framebuffer = 0, depth = 0;
    Texture output;
    Target() {
        auto attach = proc<PFNGLFRAMEBUFFERTEXTURE2DPROC>("glFramebufferTexture2D");
        auto genDepth = proc<PFNGLGENRENDERBUFFERSPROC>("glGenRenderbuffers");
        auto bindDepth = proc<PFNGLBINDRENDERBUFFERPROC>("glBindRenderbuffer");
        auto storage = proc<PFNGLRENDERBUFFERSTORAGEPROC>("glRenderbufferStorage");
        auto attachDepth = proc<PFNGLFRAMEBUFFERRENDERBUFFERPROC>("glFramebufferRenderbuffer");
        auto status = proc<PFNGLCHECKFRAMEBUFFERSTATUSPROC>("glCheckFramebufferStatus");
        output.allocate(width,height,nullptr);
        glBindTexture(GL_TEXTURE_2D,0);
        gen(1,&framebuffer); bind(GL_FRAMEBUFFER,framebuffer);
        attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output.id,0);
        genDepth(1,&depth); bindDepth(GL_RENDERBUFFER,depth);
        storage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,width,height);
        attachDepth(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        const bool valid = status(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        bindDepth(GL_RENDERBUFFER,0);
        bind(GL_FRAMEBUFFER,0);
        if (!valid) {
            removeDepth(1,&depth); remove(1,&framebuffer);
            throw std::runtime_error("Framebuffer OpenGL de 640×360 incompleto");
        }
    }
    ~Target() {
        bind(GL_FRAMEBUFFER,0);
        removeDepth(1,&depth);
        remove(1,&framebuffer);
    }
    Surface frozen{nullptr,SDL_FreeSurface};
    void capture(const std::string& path) {
        std::vector<uint8_t> pixels(width*height*4);
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        Surface out(SDL_CreateRGBSurfaceWithFormat(0,width,height,32,SDL_PIXELFORMAT_RGBA32),SDL_FreeSurface);
        if (!out) throw std::runtime_error(SDL_GetError());
        for (int y = 0; y < height; ++y) {
            auto p = static_cast<uint8_t*>(out->pixels)+y*out->pitch;
            std::memcpy(p,&pixels[(height-1-y)*width*4],width*4);
            for (int x=3; x<width*4; x+=4) p[x] = 255;
        }
        if(path.empty()){frozen=std::move(out);return;}
        auto parent = std::filesystem::u8path(path).parent_path();
        if (!parent.empty()) std::filesystem::create_directories(parent);
        if (IMG_SavePNG(out.get(),path.c_str())) throw std::runtime_error(IMG_GetError());
    }
};

void ortho() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity(); glOrtho(0,width,height,0,-1000,1000);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glShadeModel(GL_SMOOTH);
}
void color(uint32_t value, float alpha) {
    glColor4ub((value>>16)&255,(value>>8)&255,value&255,
               static_cast<GLubyte>(std::clamp(alpha,0.f,1.f)*255+0.5f));
}
int pixelSize(double size) {
    return std::isfinite(size) ? int(std::round(std::clamp(size,7.0,144.0))) : 18;
}

// Compose PT-BR accents before both measurement and rendering, including
// MinGW builds of SDL_ttf without shaping for combining characters.
std::string compose(const std::string& src) {
    static const struct Pair { unsigned char mark; const char *plain, *combined; } pairs[] = {
        {0x80,"AEIOUaeiou","ÀÈÌÒÙàèìòù"}, {0x81,"AEIOUaeiou","ÁÉÍÓÚáéíóú"},
        {0x82,"AEIOUaeiou","ÂÊÎÔÛâêîôû"}, {0x83,"AONaon","ÃÕÑãõñ"},
        {0x88,"AEIOUaeiou","ÄËÏÖÜäëïöü"}, {0xa7,"Cc","Çç"}
    };
    if (src.size()>16384) throw std::runtime_error("Texto excede 16 KiB");
    std::string out;
    out.reserve(src.size());
    for (size_t i = 0; i<src.size(); ++i) {
        if (src[i]=='\r' || src[i]=='\0') continue;
        if (src.compare(i,3,"\xEF\xBB\xBF")==0) {i+=2; continue;}
        if (static_cast<unsigned char>(src[i])==0xcc && i+1<src.size() && !out.empty()) {
            bool found = false;
            for (auto p:pairs) {
                if (static_cast<unsigned char>(src[i+1])!=p.mark) continue;
                if (auto match = std::strchr(p.plain,out.back())) {
                    out.pop_back(); out.append(p.combined+2*(match-p.plain),2);
                    ++i; found=true; break;
                }
            }
            if (found) continue;
        }
        out.push_back(src[i]);
    }
    return out;
}
}

struct GPU::Impl {
    SDL_Window* window;
    Resources& resources;
    Context context;
    Target target;
    std::map<int,Font> fonts;
    std::map<std::string,Texture> assets;
    std::map<std::tuple<int,int,std::string>,Texture> labels;
    std::size_t imageBytes=0;
    std::size_t textBytes = 0;
    struct Renderer {
        VM vm;
        Instance owner;
        doodle::linux_gl::Render3D canvas;
        size_t firstBinding = 0;
    };
    std::unique_ptr<Renderer> renderer;
    Impl(SDL_Window *win, Resources& res, Context ctx)
        : window(win), resources(res), context(std::move(ctx)) {
        font(18);
        setup();
    }
    void setup() {
        renderer = std::make_unique<Renderer>();
        renderer->firstBinding = renderer->vm.natives.size();
        renderer->canvas.registerBindings(renderer->vm,resources,context,
            [this](const std::string& path) { return image(path).id; },
            [this](const std::string& path,int& w,int& h,std::vector<uint32_t>& rgb) {
                auto surface = load(path);
                if (!surface) return false;
                const auto pixels = doodle::sdl::packedRgba(surface.get());
                w=surface->w; h=surface->h;
                rgb.resize(size_t(w)*h);
                for (size_t i=0; i<rgb.size(); ++i)
                    rgb[i]=(pixels[i*4]<<16)|(pixels[i*4+1]<<8)|pixels[i*4+2];
                return true;
            });
    }
    Surface load(const std::string& path) {
        doodle::platform::Bytes bytes;
        if (!resources.read(path,bytes) || bytes.empty() || bytes.size()>INT_MAX)
            return {nullptr,SDL_FreeSurface};
        auto *rw = SDL_RWFromConstMem(bytes.data(),int(bytes.size()));
        return {rw ? IMG_Load_RW(rw,1) : nullptr,SDL_FreeSurface};
    }
    Texture& image(const std::string& path) {
        if(context().isFirmware()&&path.rfind("screenshots/",0)==0){
            for(auto it=assets.begin();it!=assets.end();){
                if(it->first.find("/screenshots/")!=std::string::npos&&it->first!=context().saveNamespace()+"/"+path)it=assets.erase(it);else ++it;
            }
        }
        const std::string key = context().saveNamespace()+"/"+path;
        auto [it, fresh] = assets.try_emplace(key);
        if (fresh) {
            auto source = load(path);
            if(source){
                const auto bytes=uint64_t(source->w)*source->h*4;
                if(!context().isFirmware()){
                    if(source->w>2048||source->h>2048||imageBytes+bytes>32u*1024*1024)throw std::runtime_error("Texturas: 32 MiB / 2048 px");
                    imageBytes+=bytes;
                }
                it->second.upload(source.get(), !context().isFirmware());
            }
        }
        return it->second;
    }
    TTF_Font* font(int size) {
        auto it=fonts.find(size);
        if (it!=fonts.end()) return it->second.get();
        Font f(TTF_OpenFont("font/Nunito.ttf",size),TTF_CloseFont);
        if (!f) throw std::runtime_error(std::string("font/Nunito.ttf: ")+TTF_GetError());
        TTF_SetFontHinting(f.get(),TTF_HINTING_LIGHT);
        if (size>=18) TTF_SetFontStyle(f.get(),TTF_STYLE_BOLD);
        return fonts.emplace(size,std::move(f)).first->second.get();
    }
    int measure(const std::string& label, int size) {
        if (label.empty()) return 0;
        int w=0,h=0;
        if (TTF_SizeUTF8(font(size),label.c_str(),&w,&h))
            throw std::runtime_error(TTF_GetError());
        return w;
    }
    void text(const bus::Draw& c, std::string label) {
        if (label.empty()) return;
        int size = pixelSize(c.h);
        int available = c.w>0 ? int(std::clamp(c.w,1.f,float(width))) : 4096;
        if (textBytes>=8*1024*1024 || labels.size()>=512) {
            labels.clear(); textBytes=0;
        }
        auto [it, fresh] = labels.try_emplace(std::make_tuple(size,available,label));
        auto& t = it->second;
        if (fresh) {
            const int minimum = std::min(size,14);
            while (size>minimum && measure(label,size)>available) --size;
            if (measure(label,size)>available) {
                // Ellipsize only at Unicode character boundaries.
                std::vector<size_t> ends{0};
                for (size_t i=1; i<label.size(); ++i)
                    if ((label[i]&0xc0)!=0x80) ends.push_back(i);
                size_t first=0,last=ends.size();
                while (first+1<last) {
                    size_t mid=(first+last)/2;
                    if (measure(label.substr(0,ends[mid])+"…",size)<=available) first=mid;
                    else last=mid;
                }
                label=label.substr(0,ends[first])+"…";
                if (measure(label,size)>available) return;
            }
            Surface source(TTF_RenderUTF8_Blended(font(size),label.c_str(),{255,255,255,255}),SDL_FreeSurface);
            if (!source) throw std::runtime_error(TTF_GetError());
            t.upload(source.get()); textBytes += size_t(t.w)*t.h*4;
        }
        color(c.color,c.alpha);
        const auto x = c.align==1 ? c.x-t.w/2.f : c.align==2 ? c.x-t.w : c.x;
        t.quad(std::round(x),std::round(c.y),float(t.w),float(t.h));
    }
};

GPU::GPU(SDL_Window* window, Resources& resources, Context context)
    : impl(std::make_unique<Impl>(window,resources,std::move(context))) {}
GPU::~GPU() = default;

unsigned GPU::triangles() const { return impl->renderer->canvas.triangles(); }
void GPU::reset() {
    impl->renderer->canvas.endFrame();
    impl->renderer.reset();
    impl->labels.clear();
    impl->assets.clear();impl->imageBytes=0;
    impl->textBytes=0;
    impl->setup();
}

void GPU::begin(double now) {
    impl->target.bind(GL_FRAMEBUFFER,impl->target.framebuffer);
    glViewport(0,0,width,height);
    glDepthMask(GL_TRUE); glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    impl->renderer->canvas.beginFrame(now);
    ortho();
}

double GPU::measure(const std::string& label, double size) {
    return impl->measure(compose(label),pixelSize(size));
}

Value GPU::three(const std::string& name,std::vector<Value>& args) {
    auto& r=*impl->renderer;
    const auto it=r.vm.nativeIndex.find(name);
    // Only slots registered by Render3D itself are valid device calls.
    if (it==r.vm.nativeIndex.end() || it->second<0 || size_t(it->second)<r.firstBinding)
        throw std::runtime_error("Comando 3D inválido: "+name);
    Value result=r.vm.natives.at(it->second)(r.owner,args);
    r.canvas.endFrame();
    ortho();
    return result;
}

unsigned GPU::textureBytes()const{return unsigned(impl->imageBytes);}
void GPU::atlas(bus::Packet& stream,const std::string& file,unsigned count){
    if(count>16384||count*sizeof(bus::Draw)>stream.bytes.size()-stream.at)throw std::runtime_error("Atlas");
    if(!count)return;
    auto& t=impl->image(file);
    if(!t.id){stream.at+=count*sizeof(bus::Draw);return;}
    const auto start=stream.at;
    for(unsigned i=0;i<count;i++){
        auto c=stream.get<bus::Draw>();unsigned cols=c.other>>16,rows=c.other&65535;
        if(!cols||!rows||t.w%cols||t.h%rows||c.color>=cols*rows)throw std::runtime_error("Atlas incompatível");
    }
    stream.at=start;
    glColor4f(1,1,1,1);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,t.id);glBegin(GL_QUADS);
    for(unsigned i=0;i<count;i++){
        auto c=stream.get<bus::Draw>();unsigned cols=c.other>>16,rows=c.other&65535;
        float u=float(c.color%cols)/cols,v=float(c.color/cols)/rows,dx=.5f/t.w,dy=.5f/t.h;
        float l=u+dx,r=u+1.f/cols-dx,top=v+dy,bottom=v+1.f/rows-dy;
        glTexCoord2f(l,top);glVertex2f(c.x,c.y);
        glTexCoord2f(r,top);glVertex2f(c.x+c.w,c.y);
        glTexCoord2f(r,bottom);glVertex2f(c.x+c.w,c.y+c.h);
        glTexCoord2f(l,bottom);glVertex2f(c.x,c.y+c.h);
    }
    glEnd();glDisable(GL_TEXTURE_2D);
}
void GPU::draw(const bus::Draw& c,const std::string& label) {
    float x=c.x,y=c.y,w=c.w,h=c.h;
    if (!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(w)||!std::isfinite(h)||
        !std::isfinite(c.alpha)||!std::isfinite(c.alpha2))
        throw std::runtime_error("Parâmetro de vídeo inválido");
    switch (c.kind) {
    case bus::Clear:
        glClearColor(((c.color>>16)&255)/255.f,((c.color>>8)&255)/255.f,(c.color&255)/255.f,1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT); break;
    case bus::Round:{
        const float r=std::min({float(c.other),float(w*.5),float(h*.5)});
        color(c.color,c.alpha);glBegin(GL_TRIANGLE_FAN);
        glVertex2f(x+w*.5,y+h*.5);
        for(int corner=0;corner<4;++corner){
            float cx=x+((corner==0||corner==3)?w-r:r),cy=y+(corner<2?h-r:r);
            for(int k=0;k<=16;++k){double a=(corner+k/16.)*1.57079632679;
                glVertex2f(cx+r*std::cos(a),cy+r*std::sin(a));}
        }
        glVertex2f(x+w,y+h-r);glEnd();break;}
    case bus::Gradient:
    case bus::Rect:
        color(c.color,c.alpha); glBegin(GL_QUADS);
        glVertex2f(x,y); glVertex2f(x+w,y);
        if (c.kind==bus::Gradient) color(c.other,c.alpha2);
        glVertex2f(x+w,y+h); glVertex2f(x,y+h); glEnd(); break;
    case bus::Line:
        color(c.color,c.alpha); glBegin(GL_LINES);
        glVertex2f(x,y); glVertex2f(x+w,y+h); glEnd(); break;
    case bus::Image: {
        auto& t=impl->image(label);
        if (!t.id) return;
        if(c.align==2){
            unsigned cols=c.other>>16, rows=c.other&65535;
            if(!cols||!rows||cols>unsigned(t.w)||rows>unsigned(t.h)||c.color>=cols*rows||t.w%cols||t.h%rows)
                throw std::runtime_error("Grade incompatível com a textura");
            float u=float(c.color%cols)/cols,v=float(c.color/cols)/rows;
            float du=.5f/t.w,dv=.5f/t.h;
            color(0xffffff,c.alpha);
            t.quad(x,y,w,h,false,u+du,v+dv,u+1.f/cols-du,v+1.f/rows-dv);
            break;
        }
        if (c.align==1) {
            const float scale=std::min(w/t.w,h/t.h);
            w=scale*t.w; h=scale*t.h; x-=w/2; y-=h/2;
        }
        color(0xffffff,c.alpha); t.quad(x,y,w,h); break;
    }
    case bus::Text:
        impl->text(c,compose(label)); break;
    default: throw std::runtime_error("Comando de vídeo desconhecido");
    }
}

void GPU::freeze(){
    auto& t=impl->target;t.bind(GL_FRAMEBUFFER,t.framebuffer);
    try{t.capture("");}catch(...){t.frozen.reset();}
    t.bind(GL_FRAMEBUFFER,0);
}
void GPU::snapshot(const std::string& path){
    if(!impl->target.frozen||IMG_SavePNG(impl->target.frozen.get(),path.c_str()))throw std::runtime_error("PNG");
}
void GPU::present(const std::string& capturePng) {
    impl->renderer->canvas.endFrame();
    if (!capturePng.empty()) impl->target.capture(capturePng);
    impl->target.bind(GL_FRAMEBUFFER,0);
    int w=0,h=0;
    SDL_GL_GetDrawableSize(impl->window,&w,&h);
    if (!w || !h) return;
    const double scale=std::min(double(w)/width,double(h)/height);
    const int vw=int(std::round(width*scale)),vh=int(std::round(height*scale));
    glViewport((w-vw)/2,(h-vh)/2,vw,vh);
    glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND);
    ortho();
    color(0xffffff,1); impl->target.output.quad(0,0,width,height,true);
    SDL_GL_SwapWindow(impl->window);
}
