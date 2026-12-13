// Small platform-neutral model of firmware <-> game ownership transitions.
#pragma once

#include "program_context.h"

#include <stdexcept>

namespace doodle {

class ProgramSession {
public:
    ProgramSession() : active(ProgramContext::firmware()) {}

    const ProgramContext& current() const { return active; }

    // Boot/reboot may replace an earlier session after the host recovered from an error.
    void bootFirmware() { active = ProgramContext::firmware(); }

    // The host performs lifecycle callbacks and scene swaps around this state transition.
    void launchGame(const std::string& id) {
        if (!active.isFirmware()) throw std::logic_error("somente o firmware pode iniciar um jogo");
        active = ProgramContext::game(id);
    }

    // HOME is a system action; a game cannot use it to request another game directly.
    void returnHome() {
        if (active.isFirmware()) throw std::logic_error("não há jogo ativo para encerrar");
        active = ProgramContext::firmware();
    }

private:
    ProgramContext active;
};

}  // namespace doodle
