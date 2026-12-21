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
#include <SDL_opengl.h>
#include "linux_render3d.h"
#include "linux_audio.h"
#include "linux_time.h"
#include "curl_network.h"
#include "openssl_signatures.h"
#include "sdl_surface_pixels.h"
#include "doodle_sans.h"
#include "sdl_store.h"
#include "local_file.h"
#include "../engine/local_catalog.h"
#include "../engine/file_saves.h"
#include "bytecode.h"
#include "vm_memory.h"
#include "debugger_cli.h"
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
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;
static std::size_t gameStateBytes = 0, gameStatePeakBytes = 0;
static std::uint64_t installedGameBytes = 0;
static bool installedGameBytesValid = true;
static double installedGameBytesSample = -1;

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
        pressed.clear();
        debugOverlayPressed = false;
        controllerPrevious = controllerCurrent;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) quit = true;
            if (event.type == SDL_KEYDOWN && event.key.repeat == 0 && current.insert(event.key.keysym.sym).second)
                pressed.insert(event.key.keysym.sym);
            if (event.type == SDL_KEYDOWN && event.key.repeat == 0 && event.key.keysym.sym == SDLK_F3)
                debugOverlayPressed = true;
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
        return gamepadPressed || (player == 0 && pressed.count(key(b)) != 0);
    }
    doodle::platform::GamepadAxes axes(unsigned player = 0) const override {
        if (player >= controllers.size()) return {};
        const bool connectedController = controllers[player] && SDL_GameControllerGetAttached(controllers[player]);
        auto axis = [&](SDL_GameControllerAxis id) {
            if (!connectedController) return 0.0;
            const double value = SDL_GameControllerGetAxis(controllers[player], id) / 32767.0;
            const double deadzone = 8000.0 / 32767.0;
            if (std::abs(value) <= deadzone) return 0.0;
            return std::copysign((std::abs(value) - deadzone) / (1.0 - deadzone), value);
        };
        doodle::platform::GamepadAxes result{axis(SDL_CONTROLLER_AXIS_LEFTX), -axis(SDL_CONTROLLER_AXIS_LEFTY),
                                                axis(SDL_CONTROLLER_AXIS_RIGHTX), -axis(SDL_CONTROLLER_AXIS_RIGHTY)};
        if (player == 0) {
            if (isDown(SDLK_j)) result.rightX = -1;
            else if (isDown(SDLK_l)) result.rightX = 1;
            if (isDown(SDLK_k)) result.rightY = -1;
            else if (isDown(SDLK_i)) result.rightY = 1;
        }
        return result;
    }
    void vibrate(unsigned, double, double) override {}
    bool connected(unsigned player = 0) const { return player < controllers.size() && controllers[player] && SDL_GameControllerGetAttached(controllers[player]); }
    bool quit = false;
    bool debugOverlayPressed = false;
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
    std::array<SDL_GameController*, 2> controllers{};
    std::array<std::array<bool, NBUTTONS>, 2> controllerCurrent{}, controllerPrevious{};
    std::set<SDL_Keycode> current, pressed;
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
        (void)root;
        glViewport(0, 0, 960, 540);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 320, 180, 0, -1000, 1000);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST); glClearColor(0, 0, 0, 1);
    }
    ~LinuxDisplay() override {
        for (auto& item : textures) glDeleteTextures(1, &item.second);
        IMG_Quit();
    }
    void setLargeText(bool enabled) { largeText=enabled; }
    bool isLargeText() const { return largeText; }
    void begin() { glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); }
    void resize() { int w=0,h=0; SDL_GL_GetDrawableSize(window,&w,&h); glViewport(0,0,w,h); glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,320,180,0,-1000,1000);glMatrixMode(GL_MODELVIEW);glLoadIdentity(); }
    void present(const std::vector<doodle::platform::RenderCommand>&) override { SDL_GL_SwapWindow(window); }
    bool capturePng(const fs::path& path) {
        int w=0,h=0; SDL_GL_GetDrawableSize(window,&w,&h); if(w<320||h<180)return false;
        std::vector<std::uint8_t> raw(std::size_t(w)*h*4); glPixelStorei(GL_PACK_ALIGNMENT,1); glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,raw.data());
        SDL_Surface* image=SDL_CreateRGBSurfaceWithFormat(0,320,180,32,SDL_PIXELFORMAT_RGBA32); if(!image)return false;
        if(SDL_MUSTLOCK(image))SDL_LockSurface(image);
        auto* dst=static_cast<std::uint8_t*>(image->pixels);
        for(int y=0;y<180;++y)for(int x=0;x<320;++x){int sx=x*w/320,sy=(179-y)*h/180;const auto* src=&raw[(std::size_t(sy)*w+sx)*4];auto* out=dst+std::size_t(y)*image->pitch+x*4;out[0]=src[0];out[1]=src[1];out[2]=src[2];out[3]=255;}
        if(SDL_MUSTLOCK(image))SDL_UnlockSurface(image);
        fs::create_directories(path.parent_path()); const bool ok=IMG_SavePNG(image,path.u8string().c_str())==0; SDL_FreeSurface(image);return ok;
    }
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
        return doodle::font::measure(text,size);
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
    std::unordered_map<std::string, GLuint> textures;
    bool largeText=false;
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
        GLuint id = 0; glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        if (!uploadSurface(image)) { SDL_FreeSurface(image); glDeleteTextures(1,&id); return 0; }
        SDL_FreeSurface(image);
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
        const int scale=doodle::font::scaleFor(c.textSize), gap=doodle::font::gapFor(c.textSize);
        const int glyphHeight=doodle::font::heightFor(c.textSize)+(largeText?2:0);
        int pen=int(std::round(c.x)), top=int(std::round(c.y));
        color(c.color,c.alpha); glBegin(GL_QUADS);
        for(const auto cp:doodle::font::decode(c.textOrAsset)) {
            const auto g=doodle::font::glyph(cp);
            const int glyphWidth=doodle::font::widthFor(g,c.textSize);
            for(int y=0;y<7;++y) for(int x=0;x<g.width;++x) if(g.rows[y]&(1u<<(4-(g.offsetX+x)))) {
                const int y0=(y*glyphHeight)/7;
                const int y1=((y+1)*glyphHeight)/7;
                const int x0=scale==1?(x*glyphWidth)/g.width:x*scale;
                const int x1=scale==1?((x+1)*glyphWidth)/g.width:(x+1)*scale;
                const int px=pen+x0, py=top+y0;
                glVertex2i(px,py); glVertex2i(pen+x1,py); glVertex2i(pen+x1,top+y1); glVertex2i(px,top+y1);
            }
            if(g.mark) {
                const int ax=pen+std::max(0,(glyphWidth-3*scale)/2), ay=top-scale;
                auto pixel=[&](int x,int y){const int px=ax+x*scale,py=ay+y*scale;glVertex2i(px,py);glVertex2i(px+scale,py);glVertex2i(px+scale,py+scale);glVertex2i(px,py+scale);};
                if(g.mark==1) pixel(3,0);                         // grave
                else if(g.mark==2) pixel(1,0);                    // acute
                else if(g.mark==3) { pixel(1,0); pixel(3,0); }   // circumflex, pixel shape
                else if(g.mark==4) { pixel(0,0); pixel(2,1); pixel(4,0); }
                else if(g.mark==5) { pixel(1,0); pixel(4,0); }   // diaeresis
                else if(g.mark==6) {                              // cedilla below c
                    const int py=top+7*scale; glVertex2i(pen+2*scale,py); glVertex2i(pen+3*scale,py); glVertex2i(pen+3*scale,py+scale); glVertex2i(pen+2*scale,py+scale);
                }
            }
            pen+=glyphWidth+gap;
        }
        glEnd();
    }
    static bool uploadSurface(SDL_Surface* surface) {
        try {
            const auto pixels = doodle::sdl::packedRgba(surface);
            GLint previousAlignment = 4, previousRowLength = 0;
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
            glGetIntegerv(GL_UNPACK_ROW_LENGTH, &previousRowLength);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, surface->w, surface->h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glPixelStorei(GL_UNPACK_ROW_LENGTH, previousRowLength);
            glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
            return glGetError() == GL_NO_ERROR;
        } catch (const std::exception& error) {
            std::cerr << "SDL surface upload failed: " << error.what() << '\n';
            return false;
        }
    }
};

static std::vector<std::string> installedGames(const fs::path& root) {
    return doodle::scanInstalledGames(root / "games", true);
}

static std::string installedInfoField(const fs::path& root, const std::string& id, const std::string& field) {
    if (!doodle::ProgramContext::validProgramId(id)) return {};
    std::ifstream in(root / "games" / id / "info.txt", std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        const auto split = line.find(':');
        if (split == std::string::npos) continue;
        auto key = line.substr(0, split);
        auto value = line.substr(split + 1);
        const auto first = key.find_first_not_of(" \t");
        const auto last = key.find_last_not_of(" \t");
        key = first == std::string::npos ? std::string() : key.substr(first, last - first + 1);
        const auto valueFirst = value.find_first_not_of(" \t");
        if (valueFirst != std::string::npos) value.erase(0, valueFirst);
        if (key == field) return value;
    }
    return {};
}

static int runConsoleHost(int argc, char** argv) {
    try {
        char* executableBase = SDL_GetBasePath();
        fs::path root = executableBase ? fs::u8path(executableBase) : fs::u8path(DOODLE_ROOT);
        if (executableBase) SDL_free(executableBase);
        fs::path explicitCatalog,capturePath; bool smoke = false, previewSettings = false, previewHome=false, previewDooCraft = false, previewDetails = false, previewStoreHome = false, previewControls=false, previewClock=false, previewDialog=false, debug = false, testLaunch = false, testWallpaper = false; int previewWallpaper = -1, previewHomeIndex=1, previewBootPhase=-1, verifyWallpaper = -1,captureFrames=0; std::string startupGame;
        for (int i=1;i<argc;++i) { std::string a=argv[i]; if (a=="--root" && i+1<argc) root=fs::u8path(argv[++i]); else if(a=="--catalog"&&i+1<argc) explicitCatalog=fs::u8path(argv[++i]); else if(a=="--capture-framebuffer"&&i+1<argc)capturePath=fs::u8path(argv[++i]); else if(a=="--capture-frames"&&i+1<argc)captureFrames=std::max(1,std::stoi(argv[++i])); else if(a=="--smoke")smoke=true; else if(a=="--debug")debug=true; else if(a=="--launch"&&i+1<argc)startupGame=argv[++i]; else if(a=="--test-launch"&&i+1<argc){startupGame=argv[++i];testLaunch=true;} else if(a=="--test-wallpaper"&&i+1<argc){previewSettings=true;testWallpaper=true;previewWallpaper=std::clamp(std::stoi(argv[++i]),0,4);} else if(a=="--verify-wallpaper"&&i+1<argc)verifyWallpaper=std::clamp(std::stoi(argv[++i]),0,4); else if(a=="--preview-settings")previewSettings=true; else if(a=="--preview-wallpaper"&&i+1<argc){previewSettings=true;previewWallpaper=std::clamp(std::stoi(argv[++i]),0,4);} else if(a=="--preview-home-index"&&i+1<argc){previewHome=true;previewHomeIndex=std::max(0,std::stoi(argv[++i]));} else if(a=="--preview-boot-phase"&&i+1<argc)previewBootPhase=std::clamp(std::stoi(argv[++i]),0,2); else if(a=="--preview-doocraft")previewDooCraft=true; else if(a=="--preview-details")previewDetails=true; else if(a=="--preview-store-home")previewStoreHome=true; else if(a=="--preview-controls")previewControls=true; else if(a=="--preview-clock")previewClock=true; else if(a=="--preview-dialog")previewDialog=true; else if(a=="--help") { std::cout<<"doodle [--root PATH] [--catalog PATH] [--launch ID] [--debug] [--smoke] [--test-launch ID] [--test-wallpaper N] [--verify-wallpaper N] [--capture-framebuffer PNG --capture-frames N] [--preview-home-index N|--preview-boot-phase 0..2|--preview-details|--preview-store-home|--preview-settings|--preview-controls|--preview-clock|--preview-dialog]\nKeyboard: arrows, Z/X/A/S, Enter, Backspace, Esc=HOME, F3=memória.\nGamepads: up to two SDL-compatible controllers (D-pad, A/B/X/Y, Start/Back/Guide).\n"; return 0; } else throw std::invalid_argument("unknown argument: "+a); }
        root = fs::absolute(root).lexically_normal();
        if (!explicitCatalog.empty() && explicitCatalog.is_relative()) explicitCatalog = root / explicitCatalog;
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS|SDL_INIT_GAMECONTROLLER)!=0) throw std::runtime_error(SDL_GetError());
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)!=0) std::cerr<<"audio device unavailable: "<<SDL_GetError()<<"\n";
        SdlGuard sdlGuard;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1); SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
        SDL_Window* window=SDL_CreateWindow("Doodle",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,540,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|SDL_WINDOW_SHOWN);
        if(!window) throw std::runtime_error(SDL_GetError());
        {
            std::ifstream iconFile(root/"firmware"/"doodle.png",std::ios::binary);
            doodle::platform::Bytes iconBytes((std::istreambuf_iterator<char>(iconFile)),{});
            if(!iconBytes.empty()) {
                SDL_RWops* iconRw=SDL_RWFromConstMem(iconBytes.data(),static_cast<int>(iconBytes.size()));
                SDL_Surface* icon=iconRw?IMG_Load_RW(iconRw,1):nullptr;
                if(icon){SDL_SetWindowIcon(window,icon);SDL_FreeSurface(icon);}
            }
        }
        SDL_GLContext gl=SDL_GL_CreateContext(window); if(!gl) throw std::runtime_error(SDL_GetError()); SDL_GL_SetSwapInterval(0);
        GlWindowGuard windowGuard{window,gl};

        auto firmwareFiles=doodle::simulator::sources(root/"firmware"); auto prefabs=doodle::simulator::sources(root/"sdk"/"prefabs");
        auto ids=installedGames(root); std::map<std::string,std::vector<SourceFile>> gameSource;
        std::vector<SourceFile> allBindings=firmwareFiles; allBindings.insert(allBindings.end(),prefabs.begin(),prefabs.end());
        for(const auto& id:ids) { gameSource[id]=doodle::simulator::sources(root/"games"/id); allBindings.insert(allBindings.end(),gameSource[id].begin(),gameSource[id].end()); }
        doodle::RuntimeLifecycle lifecycle; auto currentContext=[&]{return lifecycle.session().current();};
        VM vm; if(debug) attachInteractiveDebugger(vm); std::map<std::string,std::shared_ptr<ObjectDef>> objects;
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
        vm.addNative("system_text_large",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(display.isLargeText());
            if(!std::holds_alternative<bool>(a[0]))throw std::runtime_error("system_text_large espera um booleano");
            display.setLargeText(std::get<bool>(a[0]));return Value(display.isLargeText());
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
            const auto title=installedInfoField(root,id,"titulo");return Value(title.empty()?id:title);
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
        vm.addNative("game_info",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(std::string());const auto id=toString(a[0]);
            const auto field=a.size()>1?toString(a[1]):std::string("descricao");
            const auto local=installedInfoField(root,id,field);if(!local.empty())return Value(local);
            auto p=packageFor(id);return Value(p?p->info:std::string());
        });
        vm.addNative("store_icon",[&](Instance&,std::vector<Value>&a){return Value(a.empty()?std::string():store.iconPath(toString(a[0])));});
        vm.addNative("store_size",[&](Instance&,std::vector<Value>&a){auto p=!a.empty()?packageFor(toString(a[0])):std::nullopt;return Value(double(p?p->size:0));});
        vm.addNative("store_storage_used",[&](Instance&,std::vector<Value>&){return Value(double(installedGameBytes));});
        vm.addNative("store_storage_free",[&](Instance&,std::vector<Value>&){const auto q=doodle::catalog::kInstalledGamesQuotaBytes;return Value(double(installedGameBytes>=q?0:q-installedGameBytes));});
        vm.addNative("game_size",[&](Instance&,std::vector<Value>&a){
            if(a.empty())return Value(0.0);const auto id=toString(a[0]);if(!doodle::ProgramContext::validProgramId(id))return Value(0.0);
            const auto folder=root/"games"/id;if(!fs::is_directory(folder))return Value(0.0);
            std::uintmax_t bytes=0;std::error_code ec;
            for(fs::recursive_directory_iterator it(folder,fs::directory_options::skip_permission_denied,ec),end;it!=end&&!ec;it.increment(ec)){
                if(it->is_regular_file(ec)){const auto size=it->file_size(ec);if(!ec)bytes+=size;ec.clear();}
            }
            return Value(double(bytes));
        });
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
        bool launchingGame=false;
        auto transitionLaunch=[&](const std::string&id){
            if(doodle::catalog::installedBytesAll(root/"games")>doodle::catalog::kInstalledGamesQuotaBytes)
                throw std::runtime_error("execução bloqueada: jogos instalados excedem a cota de 2048 MiB");
            launchingGame=true;simulationScale=1;auto& defs=compiled.at(id);scene.clear();auto o=vm.instantiate(findRoot(defs,rootNames.at(id)));scene.push_back(o);vm.call(*o,"create");launchingGame=false;
        };
        auto transitionHome=[&]{boot();};
        if (!startupGame.empty()) {
            if (!compiled.count(startupGame)) throw std::runtime_error("projeto não instalado para execução: " + startupGame);
            lifecycle.requestLaunch(startupGame);
            lifecycle.drainTransitions({transitionLaunch, transitionHome});
        }
        auto verifySavedWallpaper = [&](int expected) {
            std::string config;
            if (!saves.read("firmware:sistema", config)) throw std::runtime_error("firmware settings save missing");
            const auto token = "papel\t" + std::to_string(expected);
            if (config.find(token) == std::string::npos) throw std::runtime_error("saved wallpaper did not match expected index " + std::to_string(expected));
        };
        if (verifyWallpaper >= 0) {
            verifySavedWallpaper(verifyWallpaper);
            std::cout << "ok wallpaper-restart index=" << verifyWallpaper << " persisted=firmware:sistema\n";
            return 0;
        }
        std::string gameError;
        double gameErrorUntil=0;
        auto recoverGameError=[&](const std::exception& error){
            if(!launchingGame&&lifecycle.session().current().isFirmware())return false;
            gameError=error.what();gameErrorUntil=time.monotonicSeconds()+8;launchingGame=false;
            if(lifecycle.session().current().isFirmware())boot();
            else {lifecycle.requestHome();lifecycle.drainTransitions({transitionLaunch,transitionHome});}
            return true;
        };
        std::deque<SDL_Keycode> injected; bool releasing=false; SDL_Keycode activeKey=SDLK_UNKNOWN;
        auto tap=[&](SDL_Keycode key){injected.push_back(key);};
        int stage=0, stageFrames=0,dooCraftGameplayFrames=0,previewStage=0,previewFrames=0,previewChanges=0,previewGameplayFrames=0; bool sawQuadrado=false,sawDooCraft=false,sawDooCraftGameplay=false,saw3d=false,sawStore=false,sawInstalledLaunch=false,quadradoActionSent=false; std::size_t threeDCalls=0,terrainCalls=0;
        bool memoryOverlay = false;
        int launchTestFrames = 0, captureCount=0; bool launchTestReturned = false; bool wallpaperTestSaved = false, captured=false;
        while(!input.quit) {
            input.poll(); if(input.debugOverlayPressed) memoryOverlay = !memoryOverlay; time.nextFrame(); display.resize(); display.begin(); renderer3d.beginFrame(time.monotonicSeconds());
            synchronizeInstalled();
            if((smoke||previewSettings||previewDooCraft||previewDetails||previewStoreHome||testLaunch) && !injected.empty()) {
                SDL_Event e{};
                if(!releasing){activeKey=injected.front();e.type=SDL_KEYDOWN;e.key.repeat=0;e.key.keysym.sym=activeKey;SDL_PushEvent(&e);releasing=true;}
                else {e.type=SDL_KEYUP;e.key.keysym.sym=activeKey;SDL_PushEvent(&e);injected.pop_front();releasing=false;}
            }
            doodle::RuntimeLifecycle::FrameHooks h;
            h.empty=[&]{return scene.empty();}; h.alarms=[&]{tickAlarms(vm,scene);}; h.update=[&]{const auto frameSceneSize=scene.size();for(std::size_t n=0;n<frameSceneSize;++n)if(scene[n]->alive)vm.call(*scene[n],"step");}; h.physics=[&]{physicsStep(vm,scene,time.frameDeltaSeconds()*simulationScale);}; h.draw=[&]{if(previewBootPhase>=0&&!scene.empty()&&scene.front()->def->name=="Firmware"){static constexpr double phases[]={0.31,0.62,1.08};if(auto* t=scene.front()->field("t"))*t=Value(phases[previewBootPhase]);}for(auto&i:scene)if(i->alive)vm.call(*i,"draw");};
            h.destroyDead=[&]{for(auto&i:scene)if(!i->alive)vm.call(*i,"destroy");}; h.rootAlive=[&]{return !scene.empty()&&scene.front()->alive;};
            h.removeDead=[&]{scene.erase(std::remove_if(scene.begin(),scene.end(),[](auto&i){return !i->alive;}),scene.end());};
            h.enforceBudget=[&]{const auto measured=doodle::vm_memory::estimateGameRuntime(scene);gameStateBytes=lifecycle.session().current().isGame()?measured.total():0;gameStatePeakBytes=std::max(gameStatePeakBytes,gameStateBytes);if(measured.exceeds())throw doodle::vm_memory::BudgetExceeded(measured.total(),doodle::vm_memory::kDefaultGameBudgetBytes);};
            try { lifecycle.runFrame(h,simulationScale>0); }
            catch(const std::exception& error) { if(!recoverGameError(error))throw; }
            audioTracker->update();
            if(!lifecycle.session().current().isFirmware() && input.justPressed(BTN_HOME)) lifecycle.requestHome();
            renderer3d.endFrame(); threeDCalls=std::max(threeDCalls,renderer3d.drawCalls());terrainCalls=std::max(terrainCalls,renderer3d.terrainDrawCalls());
            try { lifecycle.drainTransitions({transitionLaunch,transitionHome}); }
            catch(const std::exception& error) { if(!recoverGameError(error))throw; }
            if(time.monotonicSeconds()-installedGameBytesSample>=1.0||installedGameBytesSample<0){installedGameBytesSample=time.monotonicSeconds();try{installedGameBytes=doodle::catalog::installedBytesAll(root/"games");installedGameBytesValid=true;}catch(...){installedGameBytesValid=false;}}
            if(lifecycle.session().current().isFirmware()&&!gameError.empty()) {
                if(time.monotonicSeconds()>gameErrorUntil)gameError.clear();
                else {
                    doodle::platform::RenderCommand panel;panel.kind=doodle::platform::RenderCommand::Kind::Rectangle;panel.x=6;panel.y=144;panel.width=308;panel.height=16;panel.color=0x111318;panel.alpha=0.92;display.draw(panel);
                    doodle::platform::RenderCommand message;message.kind=doodle::platform::RenderCommand::Kind::Text;message.x=10;message.y=147;message.textSize=8;message.color=0xFFC400;message.textOrAsset="Jogo encerrado: "+gameError.substr(0,30);display.draw(message);
                }
            }
            if (memoryOverlay && !lifecycle.session().current().isFirmware()) {
                const auto usedMiB=gameStateBytes/1048576.0, peakMiB=gameStatePeakBytes/1048576.0;
                const auto quota=doodle::catalog::kInstalledGamesQuotaBytes;
                const auto freeMiB=(installedGameBytes>=quota?0:quota-installedGameBytes)/1048576.0;
                doodle::platform::RenderCommand panel; panel.kind=doodle::platform::RenderCommand::Kind::Rectangle; panel.x=4; panel.y=4; panel.width=312; panel.height=25; panel.color=0xFFF4D7; panel.alpha=0.96; display.draw(panel);
                doodle::platform::RenderCommand text; text.kind=doodle::platform::RenderCommand::Kind::Text; text.x=7; text.y=6; text.textSize=7; text.color=usedMiB>=32.0?0x885000:0x67450E;
                text.textOrAsset="RAM Doo aprox. "+std::to_string(usedMiB)+" / 32 MiB; pico "+std::to_string(peakMiB); display.draw(text);
                text.y=16;text.color=installedGameBytesValid?0x67450E:0xAA0000;
                text.textOrAsset=installedGameBytesValid?"Jogos "+std::to_string(installedGameBytes/1048576.0)+" MiB usados; "+std::to_string(freeMiB)+" livres":"Armazenamento indisponível";display.draw(text);
            }
            if((previewSettings||previewHome||previewDetails||previewStoreHome||previewControls||previewClock||previewDialog) && previewStage==0) {
                ++previewFrames;
                if(lifecycle.session().current().isFirmware()&&previewFrames>150) {
                    auto menuIt=std::find_if(scene.begin(),scene.end(),[](const auto& instance){return instance->alive&&instance->def->name=="Xmb";});
                    if(menuIt!=scene.end()) {
                        auto menuInstance=*menuIt;
                        auto setRef=[&](const std::shared_ptr<Instance>& child,const char* field,const std::shared_ptr<Instance>& parent){if(auto* value=child->field(field))*value=Ref{parent};};
                        if(previewHome) {
                            const double index=double(std::clamp(previewHomeIndex,0,static_cast<int>(ids.size()+1)));
                            if(auto* selected=menuInstance->field("sel"))*selected=Value(index);
                            // Preview captures represent the settled selection, rather than an
                            // arbitrary point in the firmware's normal slide animation.
                            if(auto* visual=menuInstance->field("visual"))*visual=Value(index);
                            std::cout<<"preview selected home item "<<previewHomeIndex<<"\n";
                        } else if((previewDetails||previewDialog)&&!ids.empty()) {
                            auto details=vm.instantiate(findRoot(firmware,"Jogo"));scene.push_back(details);setRef(details,"xmb",menuInstance);vm.call(*details,"create");vm.call(*details,"abrir",{Value(ids.front())});
                            if(previewDialog)vm.call(*details,"pedir",{Value(std::string("jogo"))});
                            std::cout<<"preview opened game details: "<<ids.front()<<"\n";
                        } else if(previewStoreHome) {
                            auto shop=vm.instantiate(findRoot(firmware,"Loja"));scene.push_back(shop);setRef(shop,"xmb",menuInstance);vm.call(*shop,"create");vm.call(*shop,"abrir");
                            std::cout<<"preview opened store carousel\n";
                        } else if(previewSettings||previewControls||previewClock||testWallpaper) {
                            auto settings=vm.instantiate(findRoot(firmware,"Config"));scene.push_back(settings);setRef(settings,"xmb",menuInstance);vm.call(*settings,"create");vm.call(*settings,"abrir");
                            if(previewControls) {
                                auto controls=vm.instantiate(findRoot(firmware,"Controles"));scene.push_back(controls);setRef(controls,"xmb",menuInstance);setRef(controls,"config",settings);vm.call(*controls,"abrir");
                            } else if(previewClock) {
                                auto clock=vm.instantiate(findRoot(firmware,"Relogio"));scene.push_back(clock);setRef(clock,"xmb",menuInstance);setRef(clock,"config",settings);vm.call(*clock,"create");vm.call(*clock,"abrir");
                            } else if(testWallpaper) {
                                if(auto* field=settings->field("op"))*field=Value(2.0);
                                auto* current=menuInstance->field("papel");
                                int index=current&&std::holds_alternative<double>(*current)?static_cast<int>(std::get<double>(*current)):0;
                                int steps=(previewWallpaper-index+5)%5;if(steps==0)steps=5;
                                for(int n=0;n<steps;++n)vm.call(*settings,"aplicar");
                                verifySavedWallpaper(previewWallpaper);wallpaperTestSaved=true;
                                std::cout<<"ok wallpaper-carousel index="<<previewWallpaper<<" persisted=firmware:sistema\n";
                            } else if(previewWallpaper>=0) {
                                if(auto* field=settings->field("op"))*field=Value(2.0);
                                if(auto* field=menuInstance->field("papel"))*field=Value(double(previewWallpaper));
                                std::cout<<"preview wallpaper option index="<<previewWallpaper<<" (not saved)\n";
                            }
                        }
                    }
                    previewStage=1;previewFrames=0;
                }
            }
            if(testWallpaper&&wallpaperTestSaved)break;
            if(previewDooCraft) {
                ++previewFrames;
                const auto activeId=lifecycle.session().current().id();
                if(previewStage==0&&lifecycle.session().current().isFirmware()&&previewFrames>220){tap(SDLK_DOWN);previewStage=1;previewFrames=0;}
                else if(previewStage==1&&lifecycle.session().current().isFirmware()&&previewFrames>35){tap(SDLK_z);previewStage=2;previewFrames=0;}
                else if(previewStage==2&&activeId=="doo-craft"&&renderer3d.drawCalls()>0){++previewGameplayFrames;if(previewGameplayFrames==400)std::cout<<"preview DooCraft reached 400 gameplay frames after world generation\n";}
            }
            if(testLaunch) {
                ++launchTestFrames;
                if(!lifecycle.session().current().isFirmware() && launchTestFrames == 120) tap(SDLK_ESCAPE);
                if(lifecycle.session().current().isFirmware() && launchTestFrames > 125) { launchTestReturned = true; break; }
                if(launchTestFrames > 1200) throw std::runtime_error("timed out returning from test launch");
            }
            if(smoke) {
                const auto activeId=lifecycle.session().current().id();
                const bool lojaOnScreen=std::any_of(scene.begin(),scene.end(),[](const auto& i){return i->alive&&i->def->name=="Loja";});
                if(activeId=="quadrado") sawQuadrado=true;
                if(activeId=="doo-craft") {
                    sawDooCraft=true;
                    if(renderer3d.drawCalls()>0){sawDooCraftGameplay=true;++dooCraftGameplayFrames;}
                }
                if(activeId=="test-3d") saw3d=true;
                if(activeId=="quadrado-demo") sawInstalledLaunch=true;
                if(lojaOnScreen) sawStore=true;
                ++stageFrames;
                if(stage==0 && lifecycle.session().current().isFirmware() && stageFrames>160){tap(SDLK_RIGHT);stage=1;stageFrames=0;}
                else if(stage==1 && lifecycle.session().current().isFirmware() && stageFrames>24){tap(SDLK_z);stage=2;stageFrames=0;}
                else if(stage==2 && activeId=="quadrado" && !quadradoActionSent && stageFrames>5){tap(SDLK_z);quadradoActionSent=true;}
                else if(stage==2 && activeId=="quadrado" && stageFrames>55){tap(SDLK_ESCAPE);stage=3;stageFrames=0;}
                else if(stage==3 && lifecycle.session().current().isFirmware() && stageFrames>40){tap(SDLK_LEFT);stage=4;stageFrames=0;}
                else if(stage==4 && lifecycle.session().current().isFirmware() && stageFrames>24){tap(SDLK_z);stage=5;stageFrames=0;}
                else if(stage==5 && activeId=="doo-craft" && stageFrames>800){tap(SDLK_ESCAPE);stage=6;stageFrames=0;}
                else if(stage==6 && lifecycle.session().current().isFirmware() && stageFrames>60){tap(SDLK_RIGHT);tap(SDLK_RIGHT);stage=7;stageFrames=0;}
                else if(stage==7 && lifecycle.session().current().isFirmware() && stageFrames>24){tap(SDLK_z);stage=8;stageFrames=0;}
                else if(stage==8 && activeId=="test-3d" && stageFrames>90){tap(SDLK_ESCAPE);stage=9;stageFrames=0;}
                else if(stage==9 && lifecycle.session().current().isFirmware() && stageFrames>60){tap(SDLK_RIGHT);stage=10;stageFrames=0;}
                else if(stage==10 && lojaOnScreen && stageFrames>60 && stageFrames%120==0){tap(SDLK_z);}
                else if(stage==10 && fs::is_regular_file(root/"games"/"quadrado-demo"/".loja") && stageFrames>30){tap(SDLK_x);stage=12;stageFrames=0;}
                else if(stage==12 && lifecycle.session().current().isFirmware() && stageFrames>40){tap(SDLK_LEFT);stage=13;stageFrames=0;}
                else if(stage==13 && lifecycle.session().current().isFirmware() && stageFrames>24){tap(SDLK_z);stage=14;stageFrames=0;}
                else if(stage==14 && activeId=="quadrado-demo" && stageFrames>55){tap(SDLK_ESCAPE);stage=15;stageFrames=0;}
                else if(stage==15 && lifecycle.session().current().isFirmware() && stageFrames>10){sawStore=true;break;}
                if(stage>=1 && stage<15 && stageFrames>1800)throw std::runtime_error("timed out in SDL smoke stage "+std::to_string(stage));
            }
            const bool previewPending=(previewSettings||previewHome||previewDetails||previewStoreHome||previewControls||previewClock||previewDialog)&&previewStage==0;
            if(!capturePath.empty()&&!previewPending&&++captureCount>=std::max(1,captureFrames)){captured=display.capturePng(capturePath);if(!captured)throw std::runtime_error("framebuffer PNG capture failed");}
            display.present({});
            if(captured)break;
            if(smoke) SDL_Delay(16);
        }
        if(testLaunch) {
            if(!launchTestReturned) throw std::runtime_error("test launch did not return to firmware");
            std::cout << "ok test-launch game=" << startupGame << " frames=" << launchTestFrames << " returned=firmware\n";
        }
        if(testWallpaper) {
            if(!wallpaperTestSaved) throw std::runtime_error("wallpaper selection did not finish");
            std::cout << "ok wallpaper-set index=" << previewWallpaper << " saved=firmware:sistema\n";
        }
        if(!capturePath.empty())std::cout<<"ok framebuffer "<<capturePath.u8string()<<" 320x180 PNG\n";
        if(smoke) {
            std::string quadradoSave, craftSave, firmwareSave;
            doodle::platform::FileSaves reloaded(savePath);
            const bool savedQuadrado=reloaded.read("game:quadrado",quadradoSave),savedCraft=reloaded.read("game:doo-craft",craftSave),savedFirmware=reloaded.read("firmware:sistema",firmwareSave);
            if(!sawQuadrado||!sawDooCraft||!sawDooCraftGameplay||dooCraftGameplayFrames<300||!saw3d||!sawStore||!sawInstalledLaunch||threeDCalls==0||terrainCalls==0||!savedQuadrado||!savedCraft||!savedFirmware) {
                std::ostringstream error;error<<"SDL smoke missing flow: quadrado="<<sawQuadrado<<" doo-craft="<<sawDooCraft<<" craft-gameplay="<<sawDooCraftGameplay<<" craft-frames="<<dooCraftGameplayFrames<<" test-3d="<<saw3d<<" store="<<sawStore<<" installed-launch="<<sawInstalledLaunch<<" mesh-calls="<<threeDCalls<<" terrain-calls="<<terrainCalls<<" saves="<<savedQuadrado<<","<<savedCraft<<","<<savedFirmware;
                throw std::runtime_error(error.str());
            }
            std::cout<<"ok SDL/OpenGL lifecycle=firmware>quadrado>doo-craft(gameplay>=300-frames)>test-3d>firmware store=local-install-and-launch saves=firmware,quadrado,doo-craft doo-craft_gameplay_frames="<<dooCraftGameplayFrames<<" draw_mesh_calls="<<threeDCalls<<" terrain_calls="<<terrainCalls<<"\n";
        }
        return 0;
    } catch(const std::exception&e){std::fprintf(stderr,"ERROR %s\n",e.what());return 1;}
}

#ifdef _WIN32
int wmain(int argc, wchar_t** wideArgv) {
    std::vector<std::string> utf8(argc);
    std::vector<char*> argv(argc);
    for (int i = 0; i < argc; ++i) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wideArgv[i], -1, nullptr, 0, nullptr, nullptr);
        if (size > 0) {
            utf8[i].resize(size);
            WideCharToMultiByte(CP_UTF8, 0, wideArgv[i], -1, utf8[i].data(), size, nullptr, nullptr);
            utf8[i].resize(size - 1);
        }
        argv[i] = utf8[i].data();
    }
    return runConsoleHost(argc, argv.data());
}
#else
int main(int argc, char** argv) { return runConsoleHost(argc, argv); }
#endif
