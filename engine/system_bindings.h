// Privileged program-transition requests, independent of the host OS.
#pragma once

#include "program_context.h"

#include <functional>
#include <stdexcept>
#include <string>

namespace doodle {

struct SystemRequests {
    // Callbacks enqueue a transition; the host performs it at a safe frame boundary.
    std::function<bool(const std::string&)> launchGame;
    std::function<void()> returnHome;
};

using ProgramContextProvider = std::function<ProgramContext()>;

inline void registerSystemBindings(VM& vm, ProgramContextProvider currentContext, SystemRequests requests) {
    vm.addNative("system_launch", [currentContext, requests](Instance&, std::vector<Value>& args) {
        if (!currentContext || !currentContext().isFirmware())
            throw std::runtime_error("system_launch é exclusiva do firmware");
        if (args.empty() || !std::holds_alternative<std::string>(args[0]))
            throw std::runtime_error("system_launch espera o id do jogo");
        const auto id = std::get<std::string>(args[0]);
        if (!ProgramContext::validProgramId(id)) throw std::runtime_error("id de jogo inválido");
        if (!requests.launchGame) return Value(false);
        return Value(requests.launchGame(id));
    });
    vm.addNative("system_home", [currentContext, requests](Instance&, std::vector<Value>&) {
        if (!currentContext || !currentContext().isFirmware())
            throw std::runtime_error("system_home é exclusiva do firmware");
        if (requests.returnHome) requests.returnHome();
        return Value();
    });
}

inline void registerSystemBindings(VM& vm, ProgramContext context, SystemRequests requests) {
    registerSystemBindings(vm, [context] { return context; }, std::move(requests));
}

}  // namespace doodle
