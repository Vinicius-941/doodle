#pragma once

// Shared source-loading helpers for the portable SDL host and the no-window
// integration test. Unsupported host APIs receive explicit fallback natives;
// product hosts should replace the relevant fallbacks with real services.
#include "compiler.h"
#include "vm.h"
#include "../engine/directory_resources.h"
#include "../engine/program_context.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace doodle::simulator {
namespace fs = std::filesystem;

class ContextResources final : public platform::Resources {
public:
    ContextResources(const fs::path& root, std::function<ProgramContext()> provider)
        : firmware(root), gamesRoot(root / "games"), context(std::move(provider)) {}

    bool read(const std::string& path, platform::Bytes& bytes) override {
        const bool ok = context().isFirmware() ? firmware.read(path, bytes)
            : platform::DirectoryResources(gamesRoot / context().id()).read(path, bytes);
        if (ok) ++reads;
        return ok;
    }

    std::vector<platform::ResourceEntry> list(const std::string& path) override {
        return context().isFirmware() ? firmware.list(path)
            : platform::DirectoryResources(gamesRoot / context().id()).list(path);
    }

    platform::DirectoryResources firmware;
    fs::path gamesRoot;
    std::function<ProgramContext()> context;
    int reads = 0;
};

inline std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

inline std::vector<SourceFile> sources(const fs::path& directory) {
    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(directory))
        if (entry.is_regular_file() && entry.path().extension() == ".doo") paths.push_back(entry.path());
    std::sort(paths.begin(), paths.end());
    std::vector<SourceFile> result;
    result.reserve(paths.size());
    for (const auto& path : paths) result.push_back({path.filename().generic_string(), readText(path)});
    return result;
}

inline void registerHeadlessNatives(VM& vm, const std::vector<SourceFile>& files,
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
                const auto length = args.empty() ? 0u : toString(args[0]).size();
                const double size = args.size() > 1 && std::holds_alternative<double>(args[1]) ? std::get<double>(args[1]) : 9.0;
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

}  // namespace doodle::simulator
