// Portable no-window host: run repository firmware and a real game through shared lifecycle policy.
#include "compiler.h"
#include "vm.h"
#include "../engine/platform_bindings.h"
#include "../engine/render_bindings.h"
#include "../engine/audio_bindings.h"
#include "../engine/system_bindings.h"
#include "../engine/runtime_lifecycle.h"
#include "../engine/directory_resources.h"

#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <regex>
#include <map>
#include <set>
#include <cstdio>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>
#include <iostream>

namespace fs = std::filesystem;
using namespace std::string_literals;

struct FakeInput : doodle::platform::Input {
    void poll() override {}
    bool held(Button button, unsigned) const override { ++queries; return button == BTN_RIGHT; }
    bool justPressed(Button button, unsigned) const override { return frame == pressFrame && button == pressButton; }
    doodle::platform::GamepadAxes axes(unsigned) const override { return {}; }
    void vibrate(unsigned, double, double) override {}
    mutable int queries = 0;
    int frame = -1, pressFrame = -2;
    Button pressButton = BTN_A;
    void setFrame(int value) { frame = value; }
    void pressAt(int at, Button button) { pressFrame = at; pressButton = button; }
};
struct MountedResources final : doodle::platform::Resources {
    MountedResources(const fs::path& root, std::function<doodle::ProgramContext()> provider,
                     const std::string& gameId = "quadrado")
        : firmware(root), gameRoot(root / "games"), gameId(gameId), context(std::move(provider)) {}
    bool read(const std::string& path, doodle::platform::Bytes& bytes) override {
        const bool ok = context().isFirmware() ? firmware.read(path, bytes)
            : doodle::platform::DirectoryResources(gameRoot / context().id()).read(path, bytes);
        if (ok) ++reads;
        return ok;
    }
    std::vector<doodle::platform::ResourceEntry> list(const std::string& path) override {
        return context().isFirmware() ? firmware.list(path)
            : doodle::platform::DirectoryResources(gameRoot / context().id()).list(path);
    }
    doodle::platform::DirectoryResources firmware;
    fs::path gameRoot;
    std::string gameId;
    std::function<doodle::ProgramContext()> context;
    int reads = 0;
};
struct FakeSaves final : doodle::platform::Saves {
    bool read(const std::string& ns, std::string&) override { seen.insert(ns); return false; }
    bool write(const std::string& ns, const std::string&) override { seen.insert(ns); return true; }
    bool erase(const std::string& ns) override { seen.insert(ns); return false; }
    std::set<std::string> seen;
};
struct FakeDisplay final : doodle::platform::Display {
    void present(const std::vector<doodle::platform::RenderCommand>& commands) override {
        ++presentCalls; presentedCommands += commands.size();
    }
    std::size_t presentCalls = 0, presentedCommands = 0;
};
struct FakeAudio final : doodle::platform::Audio {
    int submit(const doodle::platform::AudioEvent&) override { return events++; }
    int events = 0;
};
struct FakeTime final : doodle::platform::Time {
    double monotonicSeconds() const override { return ticks / 60.0; }
    double frameDeltaSeconds() const override { ++ticks; return 1.0 / 60.0; }
    std::int64_t unixSeconds() const override { return 0; }
    int utcOffsetMinutes() const override { return 0; }
    std::string localDateTime() const override { return "2026-12-14 12:00"; }
    bool configureCivilTime(int offset, bool, const std::string&) override { return offset >= -840 && offset <= 840; }
    mutable int ticks = 0;
};
struct FakeNetwork final : doodle::platform::Network {
    bool get(const std::string&, doodle::platform::Bytes&, std::string& error) override { error = "offline"; return false; }
};
struct FakeSignatures final : doodle::platform::SignatureVerifier {
    bool verify(const doodle::platform::Bytes&, const doodle::platform::Bytes&, const doodle::platform::Bytes&) const override { return false; }
};
static doodle::platform::Services makeServices(doodle::platform::Resources& r, FakeSaves& s, FakeInput& i, FakeDisplay& d,
                                               FakeAudio& a, FakeTime& t, FakeNetwork& n, FakeSignatures& g) {
    return {r, s, i, d, a, t, n, g};
}

#ifndef DOODLE_ROOT
#define DOODLE_ROOT "."
#endif

static std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static std::vector<SourceFile> sources(const fs::path& directory) {
    std::vector<SourceFile> result;
    for (const auto& entry : fs::directory_iterator(directory))
        if (entry.is_regular_file() && entry.path().extension() == ".doo")
            result.push_back({entry.path().filename().generic_string(), readText(entry.path())});
    return result;
}

static void registerHeadlessNatives(VM& vm, const std::vector<SourceFile>& files,
                                    std::map<std::string, std::shared_ptr<ObjectDef>>* objects = nullptr) {
    std::regex call(R"rx(\b([A-Za-z_][A-Za-z0-9_]*)\s*\()rx");
    std::set<std::string> names;
    for (const auto& file : files)
        for (std::sregex_iterator it(file.source.begin(), file.source.end(), call), end; it != end; ++it)
            names.insert((*it)[1].str());
    names.insert("delta_time");
    names.insert("delta_time_real");

    for (const char* button : {"btn_up", "btn_down", "btn_left", "btn_right", "btn_a", "btn_b", "btn_x", "btn_y",
                               "btn_l", "btn_r", "btn_start", "btn_select", "btn_home"})
        vm.constants[button] = Value(0.0);

    for (const auto& name : names) {
        // Preserve real VM standard-library functions such as array_push, min and string helpers.
        if (vm.nativeIndex.count(name) && !(name == "instance_create" && objects)) continue;
        if (name == "instance_create" && objects) {
            vm.addNative(name, [&vm, objects](Instance&, std::vector<Value>& args) {
                if (args.empty()) throw std::runtime_error("instance_create precisa do nome do objeto");
                auto found = objects->find(toString(args[0]));
                if (found == objects->end()) throw std::runtime_error("objeto inexistente: " + toString(args[0]));
                auto instance = vm.instantiate(found->second);
                if (!vm.scene) throw std::runtime_error("cena headless ausente");
                vm.scene->push_back(instance);
                vm.call(*instance, "create");
                return Value(Ref{instance});
            });
        } else if (name == "array_length") {
            vm.addNative(name, [](Instance&, std::vector<Value>& args) {
                if (!args.empty()) if (auto p = std::get_if<std::shared_ptr<Array>>(&args[0]))
                    return Value(double(*p ? (*p)->size() : 0));
                return Value(0.0);
            });
        } else if (name == "game_list") {
            vm.addNative(name, [](Instance&, std::vector<Value>&) {
                auto games = std::make_shared<Array>(); games->push_back(Value(std::string("quadrado")));
                return Value(games);
            });
        } else if (name == "game_title") {
            vm.addNative(name, [](Instance&, std::vector<Value>&) { return Value(std::string("Quadrado")); });
        } else if (name == "store_busy") {
            vm.addNative(name, [](Instance&, std::vector<Value>&) { return Value(false); });
        } else if (name == "string_width") {
            vm.addNative(name, [](Instance&, std::vector<Value>& args) {
                auto length = args.empty() ? 0u : toString(args[0]).size();
                double size = args.size() > 1 && std::holds_alternative<double>(args[1]) ? std::get<double>(args[1]) : 9.0;
                return Value(double(length) * size * 0.55);
            });
        } else if (name == "min" || name == "max" || name == "make_color_rgb" || name == "sin" || name == "cos") {
            vm.addNative(name, [name](Instance&, std::vector<Value>& args) {
                if (name == "make_color_rgb") return Value(0.0);
                double value = args.empty() || !std::holds_alternative<double>(args[0]) ? 0.0 : std::get<double>(args[0]);
                if (name == "sin") return Value(std::sin(value));
                if (name == "cos") return Value(std::cos(value));
                for (std::size_t i = 1; i < args.size(); ++i) if (std::holds_alternative<double>(args[i]))
                    value = name == "min" ? std::min(value, std::get<double>(args[i]))
                                           : std::max(value, std::get<double>(args[i]));
                return Value(value);
            });
        } else {
            vm.addNative(name, [](Instance&, std::vector<Value>&) { return Value(); });
        }
    }

    const std::regex usePattern(R"rx(\buse\s+([A-Za-z_][A-Za-z0-9_]*))rx");
    for (const auto& file : files)
        for (std::sregex_iterator it(file.source.begin(), file.source.end(), usePattern), end; it != end; ++it)
            vm.components.try_emplace((*it)[1].str());
}

#ifndef DOODLE_REAL_SOURCE_LIBRARY
int main(int argc, char** argv) {
    try {
        fs::path root = fs::u8path(DOODLE_ROOT);
        int frames = 240;
        bool trace = false;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h") {
                std::cout << "doodle-headless [--root PATH] [--frames N] [--trace]\n"
                             "Runs firmware/XMB -> Quadrado -> firmware through deterministic headless adapters.\n"
                             "--frames sets the number of Quadrado frames before HOME (1..100000).\n";
                return 0;
            } else if (arg == "--trace") trace = true;
            else if ((arg == "--root" || arg == "--frames") && i + 1 < argc) {
                const std::string value = argv[++i];
                if (arg == "--root") root = fs::u8path(value);
                else {
                    frames = std::stoi(value);
                    if (frames < 1 || frames > 100000) throw std::invalid_argument("--frames must be in 1..100000");
                }
            } else throw std::invalid_argument("unknown or incomplete option: " + arg);
        }
        auto firmwareFiles = sources(root / "firmware");
        auto gameFiles = sources(root / "games" / "quadrado");
        std::vector<SourceFile> prefabs;
        for (const char* id : {"Canvas", "Text", "Image", "Button", "Slider", "TextField", "List", "UIElement"}) {
            auto path = root / "sdk" / "prefabs" / (std::string(id) + ".doo");
            prefabs.push_back({path.filename().generic_string(), readText(path)});
        }
        auto firmwareBindings = firmwareFiles;
        firmwareBindings.insert(firmwareBindings.end(), prefabs.begin(), prefabs.end());
        auto allBindings = firmwareBindings;
        allBindings.insert(allBindings.end(), gameFiles.begin(), gameFiles.end());
        doodle::RuntimeLifecycle lifecycle;
        auto currentContext = [&]() { return lifecycle.session().current(); };
        VM vm;
        auto objects = std::map<std::string, std::shared_ptr<ObjectDef>>{};
        MountedResources resources(root, currentContext); FakeSaves saves; FakeInput input; FakeDisplay display;
        FakeAudio audio; FakeTime time; FakeNetwork network; FakeSignatures signatures;
        auto services = makeServices(resources, saves, input, display, audio, time, network, signatures);
        std::vector<doodle::platform::RenderCommand> commands;
        registerHeadlessNatives(vm, allBindings, &objects);
        vm.addNative("game_list", [](Instance&, std::vector<Value>&) {
            auto ids = std::make_shared<Array>(); ids->push_back(Value(std::string("quadrado")));
            return Value(ids);
        });
        vm.addNative("game_title", [](Instance&, std::vector<Value>&) { return Value(std::string("Quadrado")); });
        doodle::platform::RuntimeBindingServices runtimeServices{saves, input, time, [&] { ++time.ticks; return 1.0 / 60.0; }};
        doodle::platform::registerRuntimeBindings(vm, currentContext, runtimeServices);
        doodle::platform::registerRenderBindings(vm, services, commands,
            [](const std::string& text, double size) { return text.size() * size * 0.55; });
        doodle::platform::registerAudioBindings(vm, services);
        int launchRequests = 0, homeRequests = 0;
        doodle::registerSystemBindings(vm, currentContext, {
            [&](const std::string& id) { ++launchRequests; lifecycle.requestLaunch(id); return true; },
            [&] { ++homeRequests; lifecycle.requestHome(); }
        });

        auto firmware = compileAll(firmwareFiles, vm, true, prefabs);
        auto game = compileAll(gameFiles, vm, false);
        for (const auto& object : firmware) objects[object->name] = object;
        for (const auto& object : compileAll(prefabs, vm, false)) objects[object->name] = object;
        for (const auto& object : game) objects[object->name] = object;
        if (firmware.empty() || game.empty()) throw std::runtime_error("firmware ou quadrado sem objetos compilados");

        auto findRoot = [](const auto& objects, const std::string& id) {
            for (const auto& object : objects) if (object->name == id) return object;
            throw std::runtime_error("root object missing: " + id);
        };

        std::vector<std::shared_ptr<Instance>> scene;
        vm.scene = &scene;
        auto bootFirmware = [&] {
            scene.clear();
            auto rootObject = vm.instantiate(findRoot(firmware, "Firmware"));
            scene.push_back(rootObject);
            vm.call(*rootObject, "create");
        };
        bootFirmware();
        int firmwareFrames = 0, gameFrames = 0, rebootFrames = 0;
        auto runFrame = [&](int inputFrame) {
            input.setFrame(inputFrame);
            doodle::RuntimeLifecycle::FrameHooks hooks;
            hooks.empty = [&] { return scene.empty(); };
            hooks.update = [&] { for (std::size_t i = 0; i < scene.size(); ++i) if (scene[i]->alive) vm.call(*scene[i], "step"); };
            hooks.physics = [] {};
            hooks.draw = [&] {
                for (std::size_t i = 0; i < scene.size(); ++i) if (scene[i]->alive) vm.call(*scene[i], "draw");
                doodle::platform::presentRenderCommands(services, commands);
            };
            hooks.destroyDead = [&] { for (auto& instance : scene) if (!instance->alive) vm.call(*instance, "destroy"); };
            hooks.rootAlive = [&] { return !scene.empty() && scene.front()->alive; };
            hooks.removeDead = [&] { scene.erase(std::remove_if(scene.begin(), scene.end(), [](const auto& i) { return !i->alive; }), scene.end()); };
            lifecycle.runFrame(hooks, true);
        };
        auto launch = [&](const std::string& id) {
            for (auto& instance : scene) vm.call(*instance, "destroy");
            scene.clear();
            auto gameRoot = vm.instantiate(findRoot(game, id == "quadrado" ? "Quadrado" : id));
            scene.push_back(gameRoot);
            vm.call(*gameRoot, "create");
        };
        auto home = [&] { bootFirmware(); };
        bool xmbSeen = false;
        for (int i = 0; i <= 220; ++i) {
            input.setFrame(i);
            if (i == 220) input.pressAt(i, BTN_A); // XMB starts at Jogos; A launches Quadrado.
            runFrame(i);
            ++firmwareFrames;
            for (const auto& instance : scene) if (instance->def->name == "Xmb") xmbSeen = true;
            if (lifecycle.drainTransitions({launch, home})) break;
        }
        if (!xmbSeen || lifecycle.session().current().isFirmware() || launchRequests != 1)
            throw std::runtime_error("XMB nao iniciou Quadrado pelo system_launch real");

        input.pressAt(frames - 1, BTN_HOME);
        for (int i = 0; i < frames; ++i) {
            runFrame(i);
            ++gameFrames;
            if (input.justPressed(BTN_HOME, 0)) {
                ++homeRequests;
                lifecycle.requestHome();
            }
            if (lifecycle.drainTransitions({launch, home})) break;
        }
        if (!lifecycle.session().current().isFirmware() || homeRequests != 1)
            throw std::runtime_error("HOME nao retornou ao firmware");

        input.pressAt(-2, BTN_A);
        for (int i = 0; i < std::min(frames, 30); ++i) { runFrame(i); ++rebootFrames; }
        if (!lifecycle.session().current().isFirmware()) throw std::runtime_error("firmware nao retomou apos HOME");
        if (!saves.seen.count("firmware:sistema") || !saves.seen.count("game:quadrado"))
            throw std::runtime_error("saves nao passaram pelos namespaces do binder de plataforma");
        if (time.ticks == 0 || input.queries == 0 || resources.reads == 0)
            throw std::runtime_error("tempo/input/recursos sem adaptador");

        if (trace) {
            std::cout << "trace vm=single context=firmware>game:quadrado>firmware xmb=" << (xmbSeen ? "started" : "missing")
                      << " firmware_frames=" << firmwareFrames << " game_frames=" << gameFrames
                      << " reboot_frames=" << rebootFrames << " scene_objects=" << scene.size() << '\n'
                      << "trace saves_firmware=" << (saves.seen.count("firmware:sistema") ? "used" : "unused")
                      << " saves_game=" << (saves.seen.count("game:quadrado") ? "used" : "unused")
                      << " time_reads=" << time.ticks << " input_queries=" << input.queries
                      << " resource_reads=" << resources.reads << '\n'
                      << "trace render_commands=" << display.presentedCommands << " display_flushes=" << display.presentCalls
                      << " audio_events=" << audio.events << " launch_requests=" << launchRequests
                      << " home_requests=" << homeRequests << '\n';
        }
        std::cout << "ok real lifecycle: firmware/XMB -> system_launch(quadrado) -> HOME -> firmware (headless adapters)\n";
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR %s\n", e.what());
        return 1;
    }
}
#endif
