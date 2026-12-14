#include "compiler.h"
#include "system_bindings.h"

#include <string>
#include <vector>

using namespace doodle;

int main() {
    VM firmwareVm;
    std::vector<std::string> launches;
    int homeRequests = 0;
    registerSystemBindings(firmwareVm, ProgramContext::firmware(), {
        [&](const std::string& id) { launches.push_back(id); return true; },
        [&] { ++homeRequests; },
    });

    const std::string firmwareSource = R"(
object FirmwareRequest
var accepted = false
function run() { accepted = system_launch("quadrado"); system_home() }
)";
    auto firmware = firmwareVm.instantiate(compile(firmwareSource, "firmware-request.doo", firmwareVm, true));
    firmwareVm.call(*firmware, "run");
    if (!truthy(*firmware->field("accepted")) || launches != std::vector<std::string>{"quadrado"} || homeRequests != 1)
        return 1;

    VM gameVm;
    registerSystemBindings(gameVm, ProgramContext::game("quadrado"), {});
    const std::string gameSource = R"(
object GameRequest
function run() { system_launch("other") }
)";
    // Compile as privileged only to exercise the runtime guard independently of compiler checks.
    auto game = gameVm.instantiate(compile(gameSource, "game-request.doo", gameVm, true));
    bool denied = false;
    try { gameVm.call(*game, "run"); }
    catch (const DooError& error) { denied = std::string(error.what()).find("exclusiva do firmware") != std::string::npos; }
    if (!denied) return 2;

    bool invalidIdRejected = false;
    VM invalidVm;
    registerSystemBindings(invalidVm, ProgramContext::firmware(), {
        [](const std::string&) { return true; }, [] {}
    });
    try {
        auto invalid = invalidVm.instantiate(compile(
            "object InvalidRequest\nfunction run() { system_launch(\"../escape\") }\n",
            "invalid-request.doo", invalidVm, true));
        invalidVm.call(*invalid, "run");
    } catch (const DooError& error) {
        invalidIdRejected = std::string(error.what()).find("id de jogo inválido") != std::string::npos;
    }
    if (!invalidIdRejected) return 3;

    bool isFirmware = true;
    int dynamicLaunches = 0;
    VM sharedVm;
    registerSystemBindings(sharedVm, [&] {
        return isFirmware ? ProgramContext::firmware() : ProgramContext::game("quadrado");
    }, { [&](const std::string&) { ++dynamicLaunches; return true; }, [] {} });
    auto dynamicObject = sharedVm.instantiate(compile(firmwareSource, "dynamic-request.doo", sharedVm, true));
    sharedVm.call(*dynamicObject, "run");
    if (dynamicLaunches != 1) return 4;
    isFirmware = false;
    bool dynamicDenied = false;
    try { sharedVm.call(*dynamicObject, "run"); }
    catch (const DooError& error) { dynamicDenied = std::string(error.what()).find("exclusiva do firmware") != std::string::npos; }
    if (!dynamicDenied || dynamicLaunches != 1) return 5;
    return 0;
}
