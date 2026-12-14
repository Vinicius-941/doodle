// Portable coordinator for firmware/game transitions and frame phase ordering.
#pragma once

#include "program_session.h"

#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

namespace doodle {

enum class FrameResult { Empty, Running, RootDestroyed };

// The host keeps ownership of VM, scene, devices, and loading. This object owns
// the portable policy: who may request a transition, when it is drained, and
// the observable order of frame phases.
class RuntimeLifecycle {
public:
    struct FrameHooks {
        std::function<bool()> empty;
        std::function<void()> alarms;
        std::function<void()> update;
        std::function<void()> physics;
        std::function<void()> draw;
        std::function<void()> destroyDead;
        std::function<bool()> rootAlive;
        std::function<void()> removeDead;
        std::function<void()> enforceBudget;
    };

    struct TransitionHooks {
        std::function<void(const std::string&)> launch;
        std::function<void()> home;
    };

    ProgramSession& session() { return programSession; }
    const ProgramSession& session() const { return programSession; }

    void requestLaunch(const std::string& id) {
        if (!programSession.current().mayCallNative("system_launch"))
            throw std::logic_error("somente o firmware pode iniciar um jogo");
        if (!ProgramContext::validProgramId(id)) throw std::invalid_argument("id de jogo inválido");
        pendingLaunch = id;
        pendingHome = false;
    }

    void requestHome() {
        if (programSession.current().isFirmware()) throw std::logic_error("não há jogo ativo para encerrar");
        pendingHome = true;
        pendingLaunch.reset();
    }

    // Drain only at the host's frame boundary. Home takes precedence and stale
    // transitions are cleared before callbacks can fail.
    bool drainTransitions(const TransitionHooks& hooks) {
        if (pendingHome) {
            pendingHome = false;
            if (!hooks.home) throw std::logic_error("callback home ausente");
            const auto gameContext = programSession.current();
            programSession.returnHome();
            try {
                hooks.home();
            } catch (...) {
                programSession.launchGame(gameContext.id());
                throw;
            }
            return true;
        }
        if (pendingLaunch) {
            auto id = std::move(*pendingLaunch);
            pendingLaunch.reset();
            if (!hooks.launch) throw std::logic_error("callback launch ausente");
            programSession.launchGame(id);
            try {
                hooks.launch(id);
            } catch (...) {
                programSession.bootFirmware();
                throw;
            }
            return true;
        }
        return false;
    }

    FrameResult runFrame(const FrameHooks& h, bool advanceAlarms) const {
        if (!h.empty || !h.rootAlive || !h.removeDead)
            throw std::invalid_argument("hooks essenciais do ciclo ausentes");
        if (h.empty()) return FrameResult::Empty;
        if (advanceAlarms && h.alarms) h.alarms();
        if (h.update) h.update();
        if (h.physics) h.physics();
        if (h.draw) h.draw();
        if (h.destroyDead) h.destroyDead();
        if (!h.rootAlive()) return FrameResult::RootDestroyed;
        h.removeDead();
        if (h.enforceBudget && !programSession.current().isFirmware()) h.enforceBudget();
        return FrameResult::Running;
    }

private:
    ProgramSession programSession;
    std::optional<std::string> pendingLaunch;
    bool pendingHome = false;
};

} // namespace doodle
