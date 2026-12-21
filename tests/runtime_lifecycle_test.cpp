#include "runtime_lifecycle.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

static void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

int main() {
    try {
        doodle::RuntimeLifecycle runtime;
        std::vector<std::string> phases;
        bool empty = false, rootAlive = true;
        doodle::RuntimeLifecycle::FrameHooks hooks;
        hooks.empty = [&] { return empty; };
        hooks.alarms = [&] { phases.push_back("alarms"); };
        hooks.update = [&] { phases.push_back("update"); };
        hooks.physics = [&] { phases.push_back("physics"); };
        hooks.draw = [&] { phases.push_back("draw"); };
        hooks.destroyDead = [&] { phases.push_back("destroy"); };
        hooks.rootAlive = [&] { return rootAlive; };
        hooks.removeDead = [&] { phases.push_back("remove"); };
        hooks.enforceBudget = [&] { phases.push_back("budget"); };

        require(runtime.runFrame(hooks, false) == doodle::FrameResult::Running, "frame firmware falhou");
        require(phases == std::vector<std::string>({"update", "physics", "draw", "destroy", "remove"}),
                "ordem do frame firmware incorreta");

        runtime.requestLaunch("sample");
        std::string launched;
        require(runtime.drainTransitions({[&](const std::string& id) { launched = id; }, {}}), "launch pendente ausente");
        require(launched == "sample" && !runtime.session().current().isFirmware(), "transição launch incorreta");
        phases.clear();
        require(runtime.runFrame(hooks, true) == doodle::FrameResult::Running, "frame jogo falhou");
        require(phases == std::vector<std::string>({"alarms", "update", "physics", "draw", "destroy", "remove", "budget"}),
                "ordem ou orçamento do frame de jogo incorreto");

        phases.clear();
        require(runtime.runFrame(hooks, false) == doodle::FrameResult::Running, "frame pausado do jogo falhou");
        require(phases == std::vector<std::string>({"update", "physics", "draw", "destroy", "remove", "budget"}),
                "frame pausado deve pausar alarmes e manter o orçamento ativo");

        phases.clear();
        rootAlive = false;
        require(runtime.runFrame(hooks, true) == doodle::FrameResult::RootDestroyed, "raiz destruída não detectada");
        require(phases == std::vector<std::string>({"alarms", "update", "physics", "draw", "destroy"}),
                "frame de raiz destruída limpou estado antes do host");
        runtime.requestHome();
        bool returned = false;
        require(runtime.drainTransitions({{}, [&] { returned = true; }}), "home pendente ausente");
        require(returned && runtime.session().current().isFirmware(), "transição home incorreta");

        runtime.requestLaunch("sample");
        runtime.drainTransitions({[](const std::string&) {}, {}});
        bool denied = false;
        try { runtime.requestLaunch("other"); } catch (const std::logic_error&) { denied = true; }
        require(denied, "jogo iniciou outro jogo");
        runtime.requestHome();
        require(runtime.drainTransitions({{}, [] {}}), "home do jogo não foi drenado");
        require(!runtime.drainTransitions({{}, [] {}}), "home duplicado foi drenado");

        bool launchFailed = false;
        runtime.requestLaunch("broken");
        try {
            runtime.drainTransitions({[](const std::string&) { throw std::runtime_error("falha no carregamento"); }, {}});
        } catch (const std::runtime_error&) { launchFailed = true; }
        require(launchFailed && runtime.session().current().isFirmware(), "falha de carga deixou contexto de jogo ativo");

        runtime.requestLaunch("sample");
        runtime.drainTransitions({[](const std::string&) {}, {}});
        bool homeFailed = false;
        runtime.requestHome();
        try {
            runtime.drainTransitions({{}, [] { throw std::runtime_error("falha no retorno"); }});
        } catch (const std::runtime_error&) { homeFailed = true; }
        require(homeFailed && runtime.session().current().id() == "sample", "falha no retorno perdeu contexto do jogo");
        std::cout << "ok    ciclo de quadros e transições portáveis\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "ERRO  " << error.what() << '\n';
        return 1;
    }
}
