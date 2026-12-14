// Portable no-window smoke host: compile firmware and a real game from the repository,
// then execute real callbacks against explicit headless platform stubs.
#include "compiler.h"
#include "vm.h"
#include "../engine/platform_bindings.h"
#include "../engine/render_bindings.h"
#include "../engine/audio_bindings.h"
#include "../engine/system_bindings.h"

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

struct FakeInput final : doodle::platform::Input {
    void poll() override {}
    bool held(Button button, unsigned) const override { ++queries; return button == BTN_RIGHT; }
    bool justPressed(Button, unsigned) const override { return false; }
    doodle::platform::GamepadAxes axes(unsigned) const override { return {}; }
    void vibrate(unsigned, double, double) override {}
    mutable int queries = 0;
};
struct FakeResources final : doodle::platform::Resources {
    bool read(const std::string&, doodle::platform::Bytes&) override { return false; }
    std::vector<doodle::platform::ResourceEntry> list(const std::string&) override { return {}; }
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
static doodle::platform::Services makeServices(FakeResources& r, FakeSaves& s, FakeInput& i, FakeDisplay& d,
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

int main(int argc, char** argv) {
    try {
        fs::path root = fs::u8path(DOODLE_ROOT);
        int frames = 190;
        bool trace = false;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h") {
                std::cout << "doodle-headless [--root PATH] [--frames N] [--trace]\n"
                             "Runs real firmware/XMB and Quadrado VM callbacks against deterministic fake platform services.\n";
                return 0;
            } else if (arg == "--trace") trace = true;
            else if ((arg == "--root" || arg == "--frames") && i + 1 < argc) {
                const std::string value = argv[++i];
                if (arg == "--root") root = fs::u8path(value);
                else {
                    frames = std::stoi(value);
                    if (frames < 0 || frames > 100000) throw std::invalid_argument("--frames must be in 0..100000");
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

        VM vm;
        auto firmwareObjects = std::map<std::string, std::shared_ptr<ObjectDef>>{};
        FakeResources firmwareResources; FakeSaves firmwareSaves; FakeInput firmwareInput; FakeDisplay firmwareDisplay;
        FakeAudio firmwareAudio; FakeTime firmwareTime; FakeNetwork firmwareNetwork; FakeSignatures firmwareSignatures;
        auto firmwareServices = makeServices(firmwareResources, firmwareSaves, firmwareInput, firmwareDisplay,
                                             firmwareAudio, firmwareTime, firmwareNetwork, firmwareSignatures);
        std::vector<doodle::platform::RenderCommand> firmwareCommands;
        registerHeadlessNatives(vm, firmwareBindings, &firmwareObjects);
        doodle::platform::registerRuntimeBindings(vm, doodle::ProgramContext::firmware(), firmwareServices);
        doodle::platform::registerRenderBindings(vm, firmwareServices, firmwareCommands,
            [](const std::string& text, double size) { return text.size() * size * 0.55; });
        doodle::platform::registerAudioBindings(vm, firmwareServices);
        int launchRequests = 0, homeRequests = 0;
        doodle::registerSystemBindings(vm, doodle::ProgramContext::firmware(), {
            [&](const std::string&) { ++launchRequests; return true; }, [&] { ++homeRequests; }
        });
        auto firmware = compileAll(firmwareFiles, vm, true, prefabs);
        if (firmware.empty()) throw std::runtime_error("firmware compilou sem objetos");
        for (const auto& object : firmware) firmwareObjects[object->name] = object;
        for (const auto& object : compileAll(prefabs, vm, false)) firmwareObjects[object->name] = object;

        // Each game gets its own native table, just as separate programs do in the host.
        VM gameVm;
        FakeResources gameResources; FakeSaves gameSaves; FakeInput gameInput; FakeDisplay gameDisplay;
        FakeAudio gameAudio; FakeTime gameTime; FakeNetwork gameNetwork; FakeSignatures gameSignatures;
        auto gameServices = makeServices(gameResources, gameSaves, gameInput, gameDisplay,
                                         gameAudio, gameTime, gameNetwork, gameSignatures);
        std::vector<doodle::platform::RenderCommand> gameCommands;
        registerHeadlessNatives(gameVm, gameFiles);
        doodle::platform::registerRuntimeBindings(gameVm, doodle::ProgramContext::game("quadrado"), gameServices);
        doodle::platform::registerRenderBindings(gameVm, gameServices, gameCommands,
            [](const std::string& text, double size) { return text.size() * size * 0.55; });
        doodle::platform::registerAudioBindings(gameVm, gameServices);
        doodle::registerSystemBindings(gameVm, doodle::ProgramContext::game("quadrado"), {});
        auto game = compileAll(gameFiles, gameVm, false);
        if (game.empty()) throw std::runtime_error("quadrado compilou sem objetos");

        auto findRoot = [](const auto& objects, const std::string& id) {
            for (const auto& object : objects) if (object->name == id) return object;
            throw std::runtime_error("root object missing: " + id);
        };

        std::vector<std::shared_ptr<Instance>> firmwareScene;
        vm.scene = &firmwareScene;
        auto firmwareRoot = vm.instantiate(findRoot(firmware, "Firmware"));
        firmwareScene.push_back(firmwareRoot);
        vm.call(*firmwareRoot, "create");
        bool menuStarted = false;
        for (int i = 0; i < frames; ++i) {
            vm.call(*firmwareRoot, "step");
            vm.call(*firmwareRoot, "draw");
            for (const auto& instance : firmwareScene)
                if (instance->def->name == "Xmb") menuStarted = true;
        }
        if (frames >= 175 && !menuStarted) throw std::runtime_error("boot nao criou o menu XMB real");
        if (menuStarted) {
            auto menu = *std::find_if(firmwareScene.begin(), firmwareScene.end(), [](const auto& instance) {
                return instance->def->name == "Xmb";
            });
            vm.call(*menu, "step");
            vm.call(*menu, "draw");
        }
        doodle::platform::presentRenderCommands(firmwareServices, firmwareCommands);

        std::vector<std::shared_ptr<Instance>> gameScene;
        gameVm.scene = &gameScene;
        auto gameRoot = gameVm.instantiate(findRoot(game, "Quadrado"));
        gameScene.push_back(gameRoot);
        gameVm.call(*gameRoot, "create");
        for (int i = 0; i < frames; ++i) {
            gameVm.call(*gameRoot, "step");
            gameVm.call(*gameRoot, "draw");
        }
        doodle::platform::presentRenderCommands(gameServices, gameCommands);
        if (!firmwareSaves.seen.count("firmware:sistema") || !gameSaves.seen.count("game:quadrado"))
            throw std::runtime_error("saves nao passaram pelos namespaces do binder de plataforma");
        if (firmwareTime.ticks == 0 || gameTime.ticks == 0 || gameInput.queries == 0)
            throw std::runtime_error("delta de tempo nao veio do adaptador de plataforma");

        if (trace) {
            std::cout << "trace firmware=Firmware frames=" << frames << " objects=" << firmwareScene.size()
                      << " xmb=" << (menuStarted ? "started" : "not-started") << '\n'
                      << "trace firmware_save_namespace=" << (firmwareSaves.seen.count("firmware:sistema") ? "used" : "unused")
                      << " game_save_namespace=" << (gameSaves.seen.count("game:quadrado") ? "used" : "unused") << '\n'
                      << "trace firmware_time_reads=" << firmwareTime.ticks << " game_frames=" << frames
                      << " game_time_reads=" << gameTime.ticks
                      << " input_queries=" << gameInput.queries << '\n'
                      << "trace render_commands=" << firmwareDisplay.presentedCommands + gameDisplay.presentedCommands
                      << " display_flushes=" << firmwareDisplay.presentCalls + gameDisplay.presentCalls
                      << " audio_events=" << firmwareAudio.events + gameAudio.events
                      << " launch_requests=" << launchRequests << " home_requests=" << homeRequests << '\n';
        }
        std::cout << "ok real sources: firmware boot + XMB " << (menuStarted ? "create/step/draw" : "pending")
                  << " + quadrado create/step/draw (headless adapters)\n";
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR %s\n", e.what());
        return 1;
    }
}
