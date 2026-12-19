#pragma once
#include "vm.h"
#include <iostream>

// Attach this console prompt to a VM from a CLI host. Example: attachInteractiveDebugger(vm);
// Commands: continue (c), step (s), inspect (i), break FILE:LINE (b), delete FILE:LINE (d), quit (q).
inline void attachInteractiveDebugger(VM& vm, std::istream& input = std::cin, std::ostream& output = std::cout) {
    vm.debugger.enabled = true;
    vm.debugger.pauseOnStart = true;
    vm.debugger.prompt = [&vm,&input, &output](const DebugSnapshot& frame, Debugger& debugger) {
        auto inspect = [&] {
            output << frame.file << ':' << frame.line << "  " << frame.function << "() pc=" << frame.pc
                   << " depth=" << frame.callDepth << '\n';
            for (size_t i = 0; i < frame.locals.size(); ++i)
                output << "  local[" << i << "] = " << toString(frame.locals[i]) << '\n';
            for (const auto& [name, value] : frame.fields)
                output << "  " << name << " = " << toString(value) << '\n';
            for (size_t i = 0; i < frame.stack.size(); ++i)
                output << "  stack[" << i << "] = " << toString(frame.stack[i]) << '\n';
        };
        inspect();
        std::string command;
        for (;;) {
            output << "debug (c/s/i/b FILE:LINE/d FILE:LINE/q)> " << std::flush;
            if (!std::getline(input, command)) return DebugCommand::Abort;
            if (command == "c" || command == "continue") return DebugCommand::Continue;
            if (command == "s" || command == "step") return DebugCommand::Step;
            if (command == "i" || command == "inspect") { inspect(); continue; }
            if (command == "q" || command == "quit") return DebugCommand::Abort;
            if(command=="next"||command=="out"){
                debugger.stopDepth=command=="next"?frame.callDepth:std::max(1,frame.callDepth-1);
                return DebugCommand::Continue;
            }
            if(command=="bt"){for(auto& s:debugger.frames)output<<s<<'\n';continue;}
            if(command=="objects"){
                if(vm.scene)for(auto& s:*vm.scene)if(s->alive)output<<s->def->name<<" ("<<s->fields.size()<<")\n";
                continue;
            }
            if(command.rfind("p ",0)==0){output<<Debugger::evaluate(frame,command.substr(2))<<'\n';continue;}
            if (command == "help") {
                output<<"next | out | bt | objects | p campo | b arquivo:linha if campo > 2\n";
                output << "c continue | s step | i inspect | b arquivo:linha | d arquivo:linha | q quit\n";
                continue;
            }
            if (command.rfind("b ", 0) == 0 || command.rfind("d ", 0) == 0) {
                const auto colon = command.rfind(':');
                if (colon == std::string::npos || colon < 3) { output << "Use arquivo:linha\n"; continue; }
                try {
                    const std::string file = command.substr(2, colon - 2);
                    const int line = std::stoi(command.substr(colon + 1));
                    if (line < 1) throw std::invalid_argument("line");
                    debugger.conditions.erase({file,line});
                    auto pos=command.find(" if ",colon);
                    if(pos!=std::string::npos)debugger.conditions[{file,line}]=command.substr(pos+4);
                    if (command[0] == 'b') debugger.addBreakpoint(file, line);
                    else debugger.removeBreakpoint(file, line);
                    output << (command[0] == 'b' ? "Breakpoint definido.\n" : "Breakpoint removido.\n");
                } catch (...) { output << "Linha inválida.\n"; }
                continue;
            }
            output << "Comando desconhecido; digite help.\n";
        }
    };
}
