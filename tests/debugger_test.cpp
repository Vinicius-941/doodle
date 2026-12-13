#include "compiler.h"
#include "debugger_cli.h"
#include <sstream>

#define CHECK(c) do { if (!(c)) return __LINE__; } while (0)

int main() {
    const std::string source =
        "object DebugTarget\n"
        "var total = 5\n"
        "function run() {\n"
        "    var local = 2\n"
        "    local += total\n"
        "    total = local\n"
        "    return total\n"
        "}\n";
    VM vm;
    auto object = vm.instantiate(compile(source, "debug.doo", vm, false));

    // Console debugger: start paused; inspect; step one opcode; continue to completion.
    std::istringstream commands("inspect\nstep\ncontinue\n");
    std::ostringstream transcript;
    attachInteractiveDebugger(vm, commands, transcript);
    CHECK(std::get<double>(vm.call(*object, "run")) == 7.0);
    const std::string text = transcript.str();
    CHECK(text.find("debug.doo:4") != std::string::npos);
    CHECK(text.find("local[0] = nil") != std::string::npos);
    CHECK(text.find("total = 5") != std::string::npos);
    CHECK(text.find("debug (c/s/i/b FILE:LINE/d FILE:LINE/q)>") != std::string::npos);

    // A source breakpoint fires on entry to the requested line (not on every opcode on it).
    vm.debugger.pauseOnStart = false;
    vm.debugger.addBreakpoint("debug.doo", 5);
    int hits = 0;
    size_t firstPc = 0, secondPc = 0;
    bool stoppedOnExpectedLine = false;
    vm.debugger.prompt = [&](const DebugSnapshot& snapshot, Debugger&) {
        ++hits;
        if (hits == 1) {
            firstPc = snapshot.pc;
            stoppedOnExpectedLine = snapshot.line == 5;
            return DebugCommand::Step;
        }
        secondPc = snapshot.pc;
        return DebugCommand::Continue;
    };
    CHECK(std::get<double>(vm.call(*object, "run")) == 9.0);
    CHECK(hits == 2);
    CHECK(stoppedOnExpectedLine);
    CHECK(secondPc > firstPc);  // operands occupy bytecode words too

    // Abort is a controlled, source-located stop, and does not corrupt later calls.
    vm.debugger.clearBreakpoints();
    vm.debugger.pauseOnStart = false;
    vm.debugger.addBreakpoint("debug.doo", 4);
    vm.debugger.prompt = [](const DebugSnapshot&, Debugger&) { return DebugCommand::Abort; };
    bool aborted = false;
    try { vm.call(*object, "run"); }
    catch (const DooError& e) { aborted = std::string(e.what()).find("interrompida pelo depurador") != std::string::npos; }
    CHECK(aborted);
    return 0;
}
