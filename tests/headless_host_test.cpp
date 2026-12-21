// A windowless end-to-end host for the portable VM/session/save boundary.
// It boots a small privileged firmware program, launches an unprivileged game,
// persists a save, returns home, and starts the game again to read that save.
#include "bytecode.h"
#include "compiler.h"
#include "program_session.h"
#include "save_store.h"
#include "save.h"

#include <map>
#include <stdexcept>
#include <string>

using namespace doodle;

class MemoryRepository final : public SaveRepository {
public:
    bool read(const std::string& ns, std::string& text) override {
        auto it = saves.find(ns);
        if (it == saves.end()) return false;
        text = it->second;
        return true;
    }
    bool write(const std::string& ns, const std::string& text) override {
        saves[ns] = text;
        return true;
    }
    bool erase(const std::string& ns) override { return saves.erase(ns) != 0; }
private:
    std::map<std::string, std::string> saves;
};

static std::shared_ptr<ObjectDef> compileProgram(const std::string& source, const std::string& name,
                                                const VM& vm, bool privileged) {
    auto defs = compileAll({{name + ".doo", source}}, vm, privileged);
    if (defs.size() != 1) throw std::runtime_error("esperava exatamente um objeto por programa");
    return defs.front();
}

int main() {
    try {
        constexpr const char* firmwareSource = R"(
object Firmware
function step() { system_launch("sample") }
)";
        constexpr const char* gameSource = R"(
object Sample
var visits = 0
var finished = false
function create() {
    visits = save_get("visits", 0) + 1
    save_set("visits", visits)
}
function step() { finished = true }
)";

        VM vm;
        ProgramSession session;
        MemoryRepository repository;
        std::string pendingLaunch;
        vm.addNative("system_launch", [&](Instance&, std::vector<Value>& args) {
            if (!session.current().mayCallNative("system_launch"))
                throw std::runtime_error("jogo não pode iniciar outro programa");
            if (args.empty()) throw std::runtime_error("system_launch espera id");
            pendingLaunch = toString(args[0]);
            return Value();
        });
        vm.addNative("save_set", [&](Instance&, std::vector<Value>& args) {
            if (args.size() < 2) throw std::runtime_error("save_set espera chave e valor");
            ScopedSaveStore store(session.current(), repository);
            std::string serialized;
            auto values = store.read(serialized) ? decodeSave(serialized) : std::map<std::string, Value>{};
            values[toString(args[0])] = args[1];
            if (!store.write(encodeSave(values))) throw std::runtime_error("falha ao gravar save");
            return Value();
        });
        vm.addNative("save_get", [&](Instance&, std::vector<Value>& args) {
            if (args.empty()) throw std::runtime_error("save_get espera chave");
            ScopedSaveStore store(session.current(), repository);
            std::string serialized;
            auto values = store.read(serialized) ? decodeSave(serialized) : std::map<std::string, Value>{};
            auto it = values.find(toString(args[0]));
            return it != values.end() ? it->second : (args.size() > 1 ? args[1] : Value());
        });

        // Register both program interfaces before compiling, just like a host does.
        auto firmwareDef = compileProgram(firmwareSource, "Firmware", vm, true);
        auto gameDef = compileProgram(gameSource, "Sample", vm, false);
        std::vector<std::shared_ptr<Instance>> scene;
        vm.scene = &scene;

        auto boot = [&] {
            session.bootFirmware();
            scene.clear();
            auto root = vm.instantiate(firmwareDef);
            scene.push_back(root);
            vm.call(*root, "create");
        };
        auto firmwareRoot = [&]() -> Instance& {
            if (!session.current().isFirmware() || scene.empty()) throw std::runtime_error("firmware não está ativo");
            return *scene.front();
        };

        boot();
        vm.call(firmwareRoot(), "step");
        if (pendingLaunch != "sample") throw std::runtime_error("firmware não solicitou o jogo");
        if (!session.current().mayCallNative("system_launch")) throw std::runtime_error("política do firmware incorreta");
        session.launchGame(pendingLaunch);
        pendingLaunch.clear();
        scene.clear();
        auto gameRoot = vm.instantiate(gameDef);
        scene.push_back(gameRoot);
        vm.call(*gameRoot, "create");
        if (std::get<double>(*gameRoot->field("visits")) != 1.0) throw std::runtime_error("save inicial incorreto");
        vm.call(*gameRoot, "step");
        if (!truthy(*gameRoot->field("finished"))) throw std::runtime_error("step do jogo não executou");
        vm.call(*gameRoot, "destroy");
        session.returnHome();
        scene.clear();

        // A second boot/launch checks that the game namespace survived the system transition.
        boot();
        vm.call(firmwareRoot(), "step");
        session.launchGame(pendingLaunch);
        pendingLaunch.clear();
        scene.clear();
        gameRoot = vm.instantiate(gameDef);
        scene.push_back(gameRoot);
        vm.call(*gameRoot, "create");
        if (std::get<double>(*gameRoot->field("visits")) != 2.0) throw std::runtime_error("save não persistiu entre ciclos");

        // Another game's scoped view must not be able to see Sample's save.
        session.returnHome();
        session.launchGame("other");
        ScopedSaveStore other(session.current(), repository);
        std::string isolated;
        if (other.read(isolated)) throw std::runtime_error("save vazou para outro jogo");

        puts("ok    firmware -> jogo -> save -> retorno -> jogo (VM headless)");
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "ERRO  %s\n", e.what());
        return 1;
    }
}
