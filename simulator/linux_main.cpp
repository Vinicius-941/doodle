// SDL2/OpenGL Linux host. The Windows simulator remains a separate adapter.
#include "source_host_support.h"
#include "../engine/platform_bindings.h"
#include "../engine/render_bindings.h"
#include "../engine/audio_bindings.h"
#include "../engine/system_bindings.h"
#include "../engine/runtime_lifecycle.h"
#include "../engine/installed_games.h"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <SDL_opengl.h>
#include "linux_render3d.h"
#include "linux_audio.h"
#include "linux_time.h"
#include "curl_network.h"
#include "openssl_signatures.h"
#include "sdl_store.h"
#include "local_file.h"
#include "../engine/local_catalog.h"
#include "../engine/file_saves.h"
#include "bytecode.h"
#include "vm_memory.h"
#include "../sdk/physics.h"

#include <chrono>
#include <array>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <deque>
#include <iostream>
#include <optional>

namespace fs = std::filesystem;

class LinuxInput final : public doodle::platform::Input {
public:
    LinuxInput() {
        for (int i = 0; i < SDL_NumJoysticks(); ++i) {
            if (SDL_IsGameController(i)) openController(i);
            if (controllerCount() == controllers.size()) break;
        }
    }
    ~LinuxInput() override {
        for (auto* controller : controllers) if (controller) SDL_GameControllerClose(controller);
    }
    void poll() override {
        previous = current;
        controllerPrevious = controllerCurrent;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) quit = true;
            if (event.type == SDL_KEYDOWN && event.key.repeat == 0) current.insert(event.key.keysym.sym);
            if (event.type == SDL_KEYUP) current.erase(event.key.keysym.sym);
            if (event.type == SDL_CONTROLLERDEVICEADDED) openController(event.cdevice.which);
            if (event.type == SDL_CONTROLLERDEVICEREMOVED) closeController(event.cdevice.which);
        }
        for (std::size_t player = 0; player < controllers.size(); ++player) {
            auto* controller = controllers[player];
            if (!controller || !SDL_GameControllerGetAttached(controller)) continue;
            for (int button = 0; button < NBUTTONS; ++button)
                controllerCurrent[player][button] = SDL_GameControllerGetButton(controller, controllerButton(static_cast<Button>(button))) != 0;
        }
    }
    bool held(Button b, unsigned player = 0) const override {
        return player < controllers.size() && (controllerCurrent[player][b] || (player == 0 && isDown(key(b))));
    }
    bool justPressed(Button b, unsigned player = 0) const override {
        if (player >= controllers.size()) return false;
        const bool gamepadPressed = controllerCurrent[player][b] && !controllerPrevious[player][b];
        return gamepadPressed || (player == 0 && isDown(key(b)) && !wasDown(key(b)));
    }
    doodle::platform::GamepadAxes axes(unsigned player = 0) const override {
        if (player >= controllers.size() || !controllers[player] || !SDL_GameControllerGetAttached(controllers[player])) return {};
        auto axis = [&](SDL_GameControllerAxis id) {
            const double value = SDL_GameControllerGetAxis(controllers[player], id) / 32767.0;
            const double deadzone = 8000.0 / 32767.0;
            if (std::abs(value) <= deadzone) return 0.0;
            return std::copysign((std::abs(value) - deadzone) / (1.0 - deadzone), value);
        };
        return {axis(SDL_CONTROLLER_AXIS_LEFTX), -axis(SDL_CONTROLLER_AXIS_LEFTY),
                axis(SDL_CONTROLLER_AXIS_RIGHTX), -axis(SDL_CONTROLLER_AXIS_RIGHTY)};
    }
    void vibrate(unsigned, double, double) override {}
    bool connected(unsigned player = 0) const { return player < controllers.size() && controllers[player] && SDL_GameControllerGetAttached(controllers[player]); }
    bool quit = false;
private:
    static SDL_GameControllerButton controllerButton(Button b) {
        switch (b) {
            case BTN_UP: return SDL_CONTROLLER_BUTTON_DPAD_UP;
            case BTN_DOWN: return SDL_CONTROLLER_BUTTON_DPAD_DOWN;
            case BTN_LEFT: return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
            case BTN_RIGHT: return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
            case BTN_A: return SDL_CONTROLLER_BUTTON_A;
            case BTN_B: return SDL_CONTROLLER_BUTTON_B;
            case BTN_X: return SDL_CONTROLLER_BUTTON_X;
            case BTN_Y: return SDL_CONTROLLER_BUTTON_Y;
            case BTN_L: return SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
            case BTN_R: return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
            case BTN_START: return SDL_CONTROLLER_BUTTON_START;
            case BTN_SELECT: return SDL_CONTROLLER_BUTTON_BACK;
            case BTN_HOME: return SDL_CONTROLLER_BUTTON_GUIDE;
            default: return SDL_CONTROLLER_BUTTON_INVALID;
        }
    }
    std::size_t controllerCount() const {
        return static_cast<std::size_t>(std::count_if(controllers.begin(), controllers.end(), [](auto* p) { return p != nullptr; }));
    }
    void openController(int deviceIndex) {
        if (deviceIndex < 0 || !SDL_IsGameController(deviceIndex)) return;
        for (auto* controller : controllers) if (controller && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == SDL_JoystickGetDeviceInstanceID(deviceIndex)) return;
        for (auto& controller : controllers) if (!controller) { controller = SDL_GameControllerOpen(deviceIndex); if (controller) break; }
    }
    void closeController(SDL_JoystickID instanceId) {
        for (auto& controller : controllers) if (controller && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == instanceId) {
            const auto slot = static_cast<std::size_t>(&controller - controllers.data());
            SDL_GameControllerClose(controller); controller = nullptr;
            controllerCurrent[slot].fill(false); controllerPrevious[slot].fill(false);
            break;
        }
    }
    static SDL_Keycode key(Button b) {
        switch (b) {
            case BTN_UP: return SDLK_UP; case BTN_DOWN: return SDLK_DOWN;
            case BTN_LEFT: return SDLK_LEFT; case BTN_RIGHT: return SDLK_RIGHT;
            case BTN_A: return SDLK_z;
            case BTN_B: return SDLK_x;
            case BTN_X: return SDLK_a;
            case BTN_Y: return SDLK_s;
            case BTN_L: return SDLK_q; case BTN_R: return SDLK_w;
            case BTN_START: return SDLK_RETURN; case BTN_SELECT: return SDLK_BACKSPACE;
            case BTN_HOME: return SDLK_ESCAPE; default: return SDLK_UNKNOWN;
        }
    }
    bool isDown(SDL_Keycode code) const { return current.count(code) != 0; }
    bool wasDown(SDL_Keycode code) const { return previous.count(code) != 0; }
    std::array<SDL_GameController*, 2> controllers{};
    std::array<std::array<bool, NBUTTONS>, 2> controllerCurrent{}, controllerPrevious{};
    std::set<SDL_Keycode> current, previous;
};

struct SdlGuard { ~SdlGuard() { SDL_Quit(); } };
struct GlWindowGuard {
    SDL_Window* window=nullptr; SDL_GLContext context=nullptr;
    ~GlWindowGuard() { if(context) SDL_GL_DeleteContext(context); if(window) SDL_DestroyWindow(window); }
};

class LinuxDisplay final : public doodle::platform::Display {
public:
    LinuxDisplay(SDL_Window* window, std::function<doodle::ProgramContext()> context,
                 doodle::platform::Resources& resources, const std::string& root)
        : window(window), context(std::move(context)), resources(resources) {
        int flags = IMG_INIT_PNG | IMG_INIT_JPG;
        if ((IMG_Init(flags) & IMG_INIT_PNG) == 0) throw std::runtime_error("SDL_image PNG init failed");
        if (TTF_Init() != 0) throw std::runtime_error(std::string("SDL_ttf: ") + TTF_GetError());
        std::vector<std::string> candidates = {root + "/assets/fonts/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
#if defined(_WIN32)
        candidates.push_back("C:/Windows/Fonts/segoeui.ttf");
        candidates.push_back("C:/Windows/Fonts/arial.ttf");
#endif
        for (const auto& path : candidates) if ((font = TTF_OpenFont(path.c_str(), 16))) break;
        if (!font) std::fprintf(stderr, "SDL_ttf font not found; text falls back to simple block marks\n");
        glViewport(0, 0, 960, 540);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 320, 180, 0, -1000, 1000);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST); glClearColor(0, 0, 0, 1);
    }
    ~LinuxDisplay() override {
        for (auto& item : textures) glDeleteTextures(1, &item.second);
        if (font) TTF_CloseFont(font); TTF_Quit(); IMG_Quit();
    }
    void begin() { glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); }
    void resize() { int w=0,h=0; SDL_GL_GetDrawableSize(window,&w,&h); glViewport(0,0,w,h); glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,320,180,0,-1000,1000);glMatrixMode(GL_MODELVIEW);glLoadIdentity(); }
    void present(const std::vector<doodle::platform::RenderCommand>&) override { SDL_GL_SwapWindow(window); }
    bool assetExists(const std::string& path) {
        doodle::platform::Bytes bytes; return resources.read(path, bytes);
    }
    unsigned loadTexture(const std::string& path) { return texture(path); }
    bool loadPixels(const std::string& path, int& width, int& height, std::vector<std::uint32_t>& rgb) {
        doodle::platform::Bytes bytes; if(!resources.read(path,bytes))return false;
        SDL_RWops* rw=SDL_RWFromConstMem(bytes.data(),int(bytes.size()));SDL_Surface* image=IMG_Load_RW(rw,1);if(!image)return false;
        SDL_Surface* pixels=SDL_ConvertSurfaceFormat(image,SDL_PIXELFORMAT_ARGB8888,0);SDL_FreeSurface(image);if(!pixels)return false;
        width=pixels->w;height=pixels->h;rgb.resize(std::size_t(width)*height);
        if(SDL_MUSTLOCK(pixels))SDL_LockSurface(pixels);
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            const auto* row=reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(pixels->pixels)+std::size_t(y)*pixels->pitch);
            const auto px=row[x];Uint8 r,g,b,a;SDL_GetRGBA(px,pixels->format,&r,&g,&b,&a);rgb[std::size_t(y)*width+x]=(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|b;
        }
        if(SDL_MUSTLOCK(pixels))SDL_UnlockSurface(pixels);SDL_FreeSurface(pixels);return true;
    }
    double measure(const std::string& text, double size) {
        if (!font) return text.size() * size * .55;
        TTF_SetFontSize(font, std::max(8, int(std::round(size * 1.5))));
        int width = 0, height = 0; TTF_SizeUTF8(font, text.c_str(), &width, &height);
        return width / 1.5;
    }
    void draw(const doodle::platform::RenderCommand& c) {
        using Kind = doodle::platform::RenderCommand::Kind;
        if (c.kind == Kind::Clear) { color(c.color, c.alpha); glClearColor(r(c.color), g(c.color), b(c.color), float(c.alpha)); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); return; }
        if (c.kind == Kind::Rectangle) { color(c.color, c.alpha); glBegin(GL_QUADS); glVertex2d(c.x,c.y); glVertex2d(c.x+c.width,c.y); glVertex2d(c.x+c.width,c.y+c.height); glVertex2d(c.x,c.y+c.height); glEnd(); return; }
        if (c.kind == Kind::Gradient) { glBegin(GL_QUADS); vertex(c.x,c.y,c.color,c.alpha); vertex(c.x+c.width,c.y,c.color,c.alpha); vertex(c.x+c.width,c.y+c.height,c.secondColor,c.secondAlpha); vertex(c.x,c.y+c.height,c.secondColor,c.secondAlpha); glEnd(); return; }
        if (c.kind == Kind::Image) { drawImage(c); return; }
        if (c.kind == Kind::Text) { drawText(c); return; }
        if (c.kind == Kind::Line) { color(c.color,c.alpha); glBegin(GL_LINES); glVertex2d(c.x,c.y); glVertex2d(c.x+c.width,c.y+c.height); glEnd(); }
    }
private:
    SDL_Window* window; std::function<doodle::ProgramContext()> context; doodle::platform::Resources& resources;
    TTF_Font* font = nullptr; std::unordered_map<std::string, GLuint> textures;
    static float r(std::uint32_t c) { return float((c >> 16) & 255) / 255; }
    static float g(std::uint32_t c) { return float((c >> 8) & 255) / 255; }
    static float b(std::uint32_t c) { return float(c & 255) / 255; }
    static void color(std::uint32_t c,double a) { glColor4f(r(c),g(c),b(c),float(std::clamp(a,0.0,1.0))); }
    static void vertex(double x,double y,std::uint32_t c,double a) { color(c,a); glVertex2d(x,y); }
    GLuint texture(const std::string& path) {
        auto key = context().id() + ":" + path; auto found = textures.find(key); if (found != textures.end()) return found->second;
        doodle::platform::Bytes bytes; if (!resources.read(path, bytes)) return 0;
        SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), int(bytes.size())); SDL_Surface* image = IMG_Load_RW(rw, 1);
        if (!image) return 0;
        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(image, SDL_PIXELFORMAT_ABGR8888, 0); SDL_FreeSurface(image);
        GLuint id = 0; glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,rgba->w,rgba->h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba->pixels); SDL_FreeSurface(rgba);
        textures[key] = id; return id;
    }
    void drawImage(const doodle::platform::RenderCommand& c) {
        GLuint id = texture(c.textOrAsset); if (!id) return;
        glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,id); glColor4f(1,1,1,float(c.alpha)); glBegin(GL_QUADS);
        glTexCoord2f(0,0); glVertex2d(c.x,c.y); glTexCoord2f(1,0); glVertex2d(c.x+c.width,c.y);
        glTexCoord2f(1,1); glVertex2d(c.x+c.width,c.y+c.height); glTexCoord2f(0,1); glVertex2d(c.x,c.y+c.height);
        glEnd(); glDisable(GL_TEXTURE_2D);
    }
    void drawText(const doodle::platform::RenderCommand& c) {
        if (!font) return;
        TTF_SetFontSize(font, std::max(8,int(std::round(c.textSize*1.5))));
        SDL_Color col{Uint8((c.color>>16)&255),Uint8((c.color>>8)&255),Uint8(c.color&255),Uint8(std::clamp(c.alpha,0.0,1.0)*255)};
        SDL_Surface* surface = TTF_RenderUTF8_Blended(font,c.textOrAsset.c_str(),col); if (!surface) return;
        GLuint id=0; glGenTextures(1,&id); glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,surface->w,surface->h,0,GL_BGRA,GL_UNSIGNED_BYTE,surface->pixels);
        const double h = c.textSize*1.1;
        glColor4f(1,1,1,float(c.alpha)); glBegin(GL_QUADS);
        glTexCoord2f(0,0); glVertex2d(c.x,c.y); glTexCoord2f(1,0); glVertex2d(c.x+surface->w/1.5,c.y);
        glTexCoord2f(1,1); glVertex2d(c.x+surface->w/1.5,c.y+h); glTexCoord2f(0,1); glVertex2d(c.x,c.y+h); glEnd();
        glDeleteTextures(1,&id); glDisable(GL_TEXTURE_2D); SDL_FreeSurface(surface);
    }
};

static std::vector<std::string> installedGames(const fs::path& root) {
    return doodle::scanInstalledGames(root / "games", true);
}

int main(int argc, char** argv) {
    try {
        char* executableBase = SDL_GetBasePath();
        fs::path root = executableBase ? fs::u8path(executableBase) : fs::u8path(DOODLE_ROOT);
        if (executableBase) SDL_free(executableBase);
        fs::path explicitCatalog; bool smoke = false;
        for (int i=1;i<argc;++i) { std::string a=argv[i]; if (a=="--root" && i+1<argc) root=fs::u8path(argv[++i]); else if(a=="--catalog"&&i+1<argc) explicitCatalog=fs::u8path(argv[++i]); else if(a=="--smoke") smoke=true; else if(a=="--help") { std::cout<<"doodle [--root PATH] [--catalog PATH] [--smoke]\nKeyboard: arrows, Z/X/A/S, Enter, Backspace, Esc=HOME.\nGamepads: up to two SDL-compatible controllers (D-pad, A/B/X/Y, Start/Back/Guide).\n"; return 0; } else throw std::invalid_argument("unknown argument: "+a); }
        root = fs::absolute(root).lexically_normal();
        if (!explicitCatalog.empty() && explicitCatalog.is_relative()) explicitCatalog = root / explicitCatalog;
        if (SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS|SDL_INIT_GAMECONTROLLER)!=0) throw std::runtime_error(SDL_GetError());
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)!=0) std::cerr<<"audio device unavailable: "<<SDL_GetError()<<"\n";
        SdlGuard sdlGuard;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1); SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
        SDL_Window* window=SDL_CreateWindow("Doodle",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,540,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|SDL_WINDOW_SHOWN);
        if(!window) throw std::runtime_error(SDL_GetError()); SDL_GLContext gl=SDL_GL_CreateContext(window); if(!gl) throw std::runtime_error(SDL_GetError()); SDL_GL_SetSwapInterval(0);
        GlWindowGuard windowGuard{window,gl};

        auto firmwareFiles=doodle::simulator::sources(root/"firmware"); auto prefabs=doodle::simulator::sources(root/"sdk"/"prefabs");
        auto ids=installedGames(root); std::map<std::string,std::vector<SourceFile>> gameSource;
        std::vector<SourceFile> allBindings=firmwareFiles; allBindings.insert(allBindings.end(),prefabs.begin(),prefabs.end());
        for(const auto& id:ids) { gameSource[id]=doodle::simulator::sources(root/"games"/id); allBindings.insert(allBindings.end(),gameSource[id].begin(),gameSource[id].end()); }
        doodle::RuntimeLifecycle lifecycle; auto currentContext=[&]{return lifecycle.session().current();};
        VM vm; std::map<std::string,std::shared_ptr<ObjectDef>> objects;
        auto savePath = smoke ? fs::temp_directory_path()/("doodle-linux-smoke-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".sav") : root/"saves"/"portable.sav";
        doodle::simulator::ContextResources resources(root,currentContext); doodle::platform::FileSaves saves(savePath); LinuxInput input; LinuxAudio audio(resources); LinuxTime time; doodle::platform::CurlNetwork network; doodle::crypto::OpenSslSignatureVerifier signatures;
        if (!smoke) {
            auto migrate = [&](const fs::path& legacy, const std::string& nameSpace) {
                std::string existing;
                if (saves.read(nameSpace, existing)) return;
                std::ifstream in(legacy, std::ios::binary);
                if (!in) return;
                std::string data((std::istreambuf_iterator<char>(in)), {});
                saves.write(nameSpace, data);
            };
            migrate(root/"saves"/"sistema.sav", "firmware:sistema");
            for (const auto& id : ids) migrate(root/"saves"/(id+".sav"), "game:"+id);
        }
        const fs::path packageCatalog = !explicitCatalog.empty() ? explicitCatalog
            : fs::exists(root/"catalogo"/"catalogo.txt") ? root/"catalogo" : root/"store-backend"/"loja";
        std::string defaultStoreUrl = fs::exists(packageCatalog/"catalogo.txt")
            ? doodle::local_file::uriFromPath(packageCatalog) : std::string("http://localhost:8080");
        doodle::simulator::SdlStore store(defaultStoreUrl, root/"games", root/"cache"/"loja-download", root/"loja.pub", network, signatures);
        LinuxDisplay display(window,currentContext,resources,root.string()); doodle::platform::Services services{resources,saves,input,display,audio,time,network,signatures};
        registerPhysics(vm);
        doodle::simulator::registerHeadlessNatives(vm,allBindings,&objects);
        vm.addNative("game_list",[&ids](Instance&,std::vector<Value>&){auto a=std::make_shared<Array>(); for(const auto& id:ids)a->push_back(Value(id)); return Value(a);});
        vm.addNative("game_title",[](Instance&,std::vector<Value>&a){return Value(a.empty()?std::string():toString(a[0]));});
        double simulationScale=1.0;
        doodle::platform::RuntimeBindingServices runtime{saves,input,time,
            [&]{return time.frameDeltaSeconds()*simulationScale;},
            [&]{return simulationScale;},
            [&](double value){simulationScale=std::max(0.0,value);}};
        doodle::platform::registerRuntimeBindings(vm,currentContext,runtime);
        vm.addNative("button_key",[](Instance&,std::vector<Value>&a){
            if(a.empty()||!std::holds_alternative<double>(a[0]))throw std::runtime_error("button_key espera um botão");
            const int index=static_cast<int>(std::get<double>(a[0]));if(index<0||index>=NBUTTONS)throw std::runtime_error("botão inválido");
            static const SDL_Keycode keys[NBUTTONS]={SDLK_UP,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,SDLK_z,SDLK_x,SDLK_a,SDLK_s,SDLK_q,SDLK_w,SDLK_RETURN,SDLK_BACKSPACE,SDLK_ESCAPE};
            return Value(std::string(SDL_GetKeyName(keys[index])));
        });
        vm.addNative("pad_connected",[&](Instance&,std::vector<Value>&a){unsigned player=0;if(!a.empty()){const auto*p=std::get_if<double>(&a[0]);if(!p||*p<1||*p>2)return Value(false);player=static_cast<unsigned>(*p-1);}return Value(input.connected(player));});
        doodle::platform::registerRenderBindings(vm,[&](const std::string& p){return display.assetExists(p);},[&](const doodle::platform::RenderCommand& c){display.draw(c);},[&](const std::string& s,double z){return display.measure(s,z);});
        doodle::linux_gl::Render3D renderer3d;
        renderer3d.registerBindings(vm,resources,currentContext,[&](const std::string& p){return display.loadTexture(p);},[&](const std::string&p,int&w,int&h,std::vector<std::uint32_t>&rgb){return display.loadPixels(p,w,h,rgb);});
        auto audioTracker=std::make_shared<doodle::platform::AudioSourceTracker>(audio);
        doodle::platform::registerBasicAudioBindings(vm,audio);
        doodle::platform::registerAudioSourceBindings(vm,audioTracker);
        int launchRequests=0; doodle::registerSystemBindings(vm,currentContext,{[&](const std::string&id){++launchRequests;lifecycle.requestLaunch(id);return std::find(ids.begin(),ids.end(),id)!=ids.end();},[&]{lifecycle.requestHome();}});
        std::map<std::string,std::vector<std::shared_ptr<ObjectDef>>> compiled;
        std::map<std::string,std::string> rootNames;
        auto loadGame=[&](const std::string& id){
            const auto folder=root/"games"/id;
            if(fs::exists(folder/"main.doo")) return compileAll(gameSource[id],vm,false,prefabs);
            if(fs::exists(folder/"jogo.doobc")) return loadBytecode(doodle::simulator::readText(folder/"jogo.doobc"),vm,false,(folder/"jogo.doobc").string());
            throw std::runtime_error("game has neither main.doo nor jogo.doobc: "+id);
        };
        auto rootFor=[&](const std::string& id,const std::vector<std::shared_ptr<ObjectDef>>& defs){
            if(defs.empty())throw std::runtime_error("game without root object: "+id);
            auto source=gameSource.find(id);
            if(source!=gameSource.end()) {
                const std::regex rootDecl(R"rx(\bobject\s+([A-Za-z_][A-Za-z0-9_]*))rx");
                for(const auto& file:source->second)if(file.file=="main.doo"){std::smatch match;if(std::regex_search(file.source,match,rootDecl))return match[1].str();}
            }
            return defs.front()->name;
        };
        auto synchronizeInstalled=[&]{
            if(store.busy())return;
            const auto discovered=installedGames(root);
            for(const auto& id:discovered)if(!compiled.count(id)){
                gameSource[id]=doodle::simulator::sources(root/"games"/id);
                doodle::simulator::registerHeadlessNatives(vm,gameSource[id],&objects);
                auto defs=loadGame(id);rootNames[id]=rootFor(id,defs);
                for(auto&o:defs){objects[o->name]=o;compiled[id].push_back(o);}
            }
            ids=discovered;
        };
        auto packageFor=[&](const std::string& id)->std::optional<doodle::catalog::Package>{
            const auto packages=store.packages();
            auto it=std::find_if(packages.begin(),packages.end(),[&](const auto& p){return p.id==id;});
            return it==packages.end()?std::nullopt:std::optional<doodle::catalog::Package>(*it);
        };
        vm.addNative("game_title",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(std::string());const auto id=toString(a[0]);if(auto p=packageFor(id);p&&!p->title.empty())return Value(p->title);
            if(id=="quadrado")return Value(std::string("Quadrado"));if(id=="doo-craft")return Value(std::string("Doo-Craft"));if(id=="test-3d")return Value(std::string("Vale das Moedas"));return Value(id);
        });
        vm.addNative("store_default_url",[&](Instance&,std::vector<Value>&){return Value(defaultStoreUrl);});
        vm.addNative("store_set_url",[&](Instance&,std::vector<Value>&a){return Value(!a.empty()&&store.setUrl(toString(a[0])));});
        vm.addNative("store_refresh",[&](Instance&,std::vector<Value>&){return Value(store.refresh());});
        vm.addNative("store_busy",[&](Instance&,std::vector<Value>&){return Value(store.busy());});
        vm.addNative("store_ready",[&](Instance&,std::vector<Value>&){return Value(store.ready());});
        vm.addNative("store_error",[&](Instance&,std::vector<Value>&){return Value(store.error());});
        vm.addNative("store_progress",[&](Instance&,std::vector<Value>&){return Value(store.progress());});
        vm.addNative("store_available",[&](Instance&,std::vector<Value>&){auto a=std::make_shared<Array>();for(const auto&p:store.packages())if(!store.installed(p.id))a->push_back(Value(p.id));if(smoke)std::cerr<<"smoke store_available="<<a->size()<<" catalog="<<store.packages().size()<<"\n";return Value(a);});
        vm.addNative("game_installed",[&](Instance&,std::vector<Value>&a){return Value(!a.empty()&&store.installed(toString(a[0])));});
        vm.addNative("store_can_uninstall",[&](Instance&,std::vector<Value>&a){return Value(!a.empty()&&store.canUninstall(toString(a[0])));});
        vm.addNative("store_title",[&](Instance&,std::vector<Value>&a){if(a.empty())return Value(std::string());auto p=packageFor(toString(a[0]));return Value(p&&!p->title.empty()?p->title:toString(a[0]));});
        vm.addNative("store_info",[&](Instance&,std::vector<Value>&a){if(a.empty())return Value(std::string());auto p=packageFor(toString(a[0]));return Value(p?p->info:std::string("Instalado localmente"));});
        vm.addNative("game_info",[&](Instance&,std::vector<Value>&a){auto p=!a.empty()?packageFor(toString(a[0])):std::nullopt;return Value(p?p->info:std::string("Jogo instalado"));});
        vm.addNative("store_icon",[&](Instance&,std::vector<Value>&a){return Value(a.empty()?std::string():store.iconPath(toString(a[0])));});
        vm.addNative("store_size",[&](Instance&,std::vector<Value>&a){auto p=!a.empty()?packageFor(toString(a[0])):std::nullopt;return Value(double(p?p->size:0));});
        vm.addNative("game_size",[&](Instance&,std::vector<Value>&a){return Value(double(a.empty()?0:store.installedBytes(toString(a[0]))));});
        vm.addNative("store_install",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(false);const std::string id=toString(a[0]);if(smoke)std::cerr<<"smoke store_install="<<id<<"\n";return Value(store.install(id));
        });
        vm.addNative("store_uninstall",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(false);const auto id=toString(a[0]);if(!store.uninstall(id))return Value(false);ids=installedGames(root);return Value(true);
        });
        bool fullscreen=false;
        vm.addNative("system_fullscreen",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(fullscreen);
            const bool requested=truthy(a[0]);
            if(SDL_SetWindowFullscreen(window,requested?SDL_WINDOW_FULLSCREEN_DESKTOP:0)!=0)return Value(false);
            fullscreen=requested;return Value(fullscreen);
        });
        vm.addNative("system_delete_save",[&](Instance&,std::vector<Value>&a){
            if(a.empty()||!std::holds_alternative<std::string>(a[0]))return Value(false);
            const auto id=toString(a[0]);if(!doodle::ProgramContext::validProgramId(id))return Value(false);
            return Value(saves.erase(doodle::ProgramContext::game(id).saveNamespace()));
        });
        auto fw=firmwareFiles; fw.insert(fw.end(),prefabs.begin(),prefabs.end()); auto firmware=compileAll(firmwareFiles,vm,true,prefabs);
        for(auto&o:firmware)objects[o->name]=o; for(auto&o:compileAll(prefabs,vm,false))objects[o->name]=o;
        for(const auto&id:ids){ auto compiledGame=loadGame(id);rootNames[id]=rootFor(id,compiledGame);for(auto&o:compiledGame){objects[o->name]=o;compiled[id].push_back(o);} }
        auto findRoot=[](const auto& defs,const std::string& name){for(auto&o:defs)if(o->name==name)return o;throw std::runtime_error("root object missing: "+name);};
        std::vector<std::shared_ptr<Instance>> scene; vm.scene=&scene;
        auto boot=[&]{simulationScale=1;scene.clear();auto o=vm.instantiate(findRoot(firmware,"Firmware"));scene.push_back(o);vm.call(*o,"create");}; boot();
        auto transitionLaunch=[&](const std::string&id){ simulationScale=1;auto& defs=compiled.at(id); scene.clear();auto o=vm.instantiate(findRoot(defs,rootNames.at(id)));scene.push_back(o);vm.call(*o,"create");};
        auto transitionHome=[&]{boot();};
        std::deque<SDL_Keycode> injected; bool releasing=false; SDL_Keycode activeKey=SDLK_UNKNOWN;
        auto tap=[&](SDL_Keycode key){injected.push_back(key);};
        int stage=0, stageFrames=0; bool sawQuadrado=false,sawDooCraft=false,saw3d=false,sawStore=false,sawInstalledLaunch=false,quadradoActionSent=false; std::size_t threeDCalls=0,terrainCalls=0;
        while(!input.quit) {
            input.poll(); time.nextFrame(); display.resize(); display.begin(); renderer3d.beginFrame(time.monotonicSeconds());
            synchronizeInstalled();
            if(smoke && !injected.empty()) {
                SDL_Event e{};
                if(!releasing){activeKey=injected.front();e.type=SDL_KEYDOWN;e.key.repeat=0;e.key.keysym.sym=activeKey;SDL_PushEvent(&e);releasing=true;}
                else {e.type=SDL_KEYUP;e.key.keysym.sym=activeKey;SDL_PushEvent(&e);injected.pop_front();releasing=false;}
            }
            doodle::RuntimeLifecycle::FrameHooks h;
            h.empty=[&]{return scene.empty();}; h.alarms=[&]{tickAlarms(vm,scene);}; h.update=[&]{const auto frameSceneSize=scene.size();for(std::size_t n=0;n<frameSceneSize;++n)if(scene[n]->alive)vm.call(*scene[n],"step");}; h.physics=[&]{physicsStep(vm,scene,time.frameDeltaSeconds()*simulationScale);}; h.draw=[&]{for(auto&i:scene)if(i->alive)vm.call(*i,"draw");};
            h.destroyDead=[&]{for(auto&i:scene)if(!i->alive)vm.call(*i,"destroy");}; h.rootAlive=[&]{return !scene.empty()&&scene.front()->alive;};
            h.removeDead=[&]{scene.erase(std::remove_if(scene.begin(),scene.end(),[](auto&i){return !i->alive;}),scene.end());};
            h.enforceBudget=[&]{doodle::vm_memory::enforceGameBudget(scene);};
            lifecycle.runFrame(h,simulationScale>0);
            audioTracker->update();
            if(!lifecycle.session().current().isFirmware() && input.justPressed(BTN_HOME)) lifecycle.requestHome();
            renderer3d.endFrame(); threeDCalls=std::max(threeDCalls,renderer3d.drawCalls());terrainCalls=std::max(terrainCalls,renderer3d.terrainDrawCalls());
            lifecycle.drainTransitions({transitionLaunch,transitionHome});
            if(smoke) {
                const auto activeId=lifecycle.session().current().id();
                const bool lojaOnScreen=std::any_of(scene.begin(),scene.end(),[](const auto& i){return i->alive&&i->def->name=="Loja";});
                if(activeId=="quadrado") sawQuadrado=true;
                if(activeId=="doo-craft") sawDooCraft=true;
                if(activeId=="test-3d") saw3d=true;
                if(activeId=="quadrado-demo") sawInstalledLaunch=true;
                if(lojaOnScreen) sawStore=true;
                ++stageFrames;
                if(stage==0 && stageFrames>240){tap(SDLK_z);stage=1;stageFrames=0;}
                else if(stage==1 && activeId=="quadrado" && !quadradoActionSent && stageFrames>5){tap(SDLK_z);quadradoActionSent=true;}
                else if(stage==1 && activeId=="quadrado" && stageFrames>55){tap(SDLK_ESCAPE);stage=2;stageFrames=0;}
                else if(stage==2 && lifecycle.session().current().isFirmware() && stageFrames>240){tap(SDLK_DOWN);tap(SDLK_z);stage=3;stageFrames=0;}
                else if(stage==3 && activeId=="doo-craft" && stageFrames>55){tap(SDLK_ESCAPE);stage=4;stageFrames=0;}
                else if(stage==4 && lifecycle.session().current().isFirmware() && stageFrames>240){tap(SDLK_DOWN);tap(SDLK_z);stage=5;stageFrames=0;}
                else if(stage==5 && activeId=="test-3d" && stageFrames>90){tap(SDLK_ESCAPE);stage=6;stageFrames=0;}
                else if(stage==6 && lifecycle.session().current().isFirmware() && stageFrames>240){tap(SDLK_RIGHT);tap(SDLK_z);stage=7;stageFrames=0;}
                else if(stage==7 && lojaOnScreen && stageFrames>60){tap(SDLK_z);stage=8;stageFrames=0;}
                else if(stage==8 && fs::is_regular_file(root/"games"/"quadrado-demo"/".loja") && stageFrames>20){tap(SDLK_z);stage=9;stageFrames=0;}
                else if(stage==9 && activeId=="quadrado-demo" && stageFrames>55){tap(SDLK_ESCAPE);stage=10;stageFrames=0;}
                else if(stage==10 && lifecycle.session().current().isFirmware() && stageFrames>10){sawStore=true;break;}
                if(stage>=1 && stage<10 && stageFrames>900)throw std::runtime_error("timed out in SDL smoke stage "+std::to_string(stage));
            }
            display.present({});
            if(smoke) SDL_Delay(16);
        }
        if(smoke) {
            std::string quadradoSave, craftSave, firmwareSave;
            doodle::platform::FileSaves reloaded(savePath);
            const bool savedQuadrado=reloaded.read("game:quadrado",quadradoSave),savedCraft=reloaded.read("game:doo-craft",craftSave),savedFirmware=reloaded.read("firmware:sistema",firmwareSave);
            if(!sawQuadrado||!sawDooCraft||!saw3d||!sawStore||!sawInstalledLaunch||threeDCalls==0||terrainCalls==0||!savedQuadrado||!savedCraft||!savedFirmware) {
                std::ostringstream error;error<<"SDL smoke missing flow: quadrado="<<sawQuadrado<<" doo-craft="<<sawDooCraft<<" test-3d="<<saw3d<<" store="<<sawStore<<" installed-launch="<<sawInstalledLaunch<<" mesh-calls="<<threeDCalls<<" terrain-calls="<<terrainCalls<<" saves="<<savedQuadrado<<","<<savedCraft<<","<<savedFirmware;
                throw std::runtime_error(error.str());
            }
            std::cout<<"ok SDL/OpenGL lifecycle=firmware>quadrado>doo-craft>test-3d>firmware store=local-install-and-launch saves=firmware,quadrado,doo-craft draw_mesh_calls="<<threeDCalls<<" terrain_calls="<<terrainCalls<<"\n";
        }
        return 0;
    } catch(const std::exception&e){std::fprintf(stderr,"ERROR %s\n",e.what());return 1;}
}
