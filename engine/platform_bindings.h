// Portable VM natives backed only by injected platform services.
#pragma once
#include <cmath>

#include "platform_services.h"
#include "program_context.h"
#include "save.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <utility>

namespace doodle::platform {

struct RuntimeBindingServices {
    Saves& saves;
    Input& input;
    Time& time;
    std::function<double()> simulationDelta;
    std::function<double()> simulationScale;
    std::function<void(double)> setSimulationScale;
};

using ProgramContextProvider = std::function<ProgramContext()>;

inline void registerRuntimeBindings(VM& vm, ProgramContextProvider currentContext, RuntimeBindingServices& services) {
    Saves* const saves = &services.saves;
    Input* const input = &services.input;
    Time* const time = &services.time;
    const char* logicalButtons[] = {"btn_up", "btn_down", "btn_left", "btn_right", "btn_a", "btn_b", "btn_x", "btn_y",
                                    "btn_l", "btn_r", "btn_start", "btn_select", "btn_home"};
    for (int i = 0; i < NBUTTONS; ++i) vm.constants[logicalButtons[i]] = Value(double(i));
    vm.constants["btn_action_1"] = Value(double(BTN_ACTION_1));
    vm.constants["btn_action_2"] = Value(double(BTN_ACTION_2));
    vm.constants["btn_action_3"] = Value(double(BTN_ACTION_3));
    vm.constants["btn_action_4"] = Value(double(BTN_ACTION_4));
    vm.addNative("button_name", [](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<double>(args[0])) throw std::runtime_error("button_name espera um botão");
        const auto index = static_cast<int>(std::get<double>(args[0]));
        if (index < 0 || index >= NBUTTONS) throw std::runtime_error("botão inválido");
        return Value(std::string(buttonNames[static_cast<std::size_t>(index)]));
    });
    auto saveRead = [saves, currentContext]() {
        const std::string saveNamespace = currentContext().saveNamespace();
        std::string serialized;
        if (!saves->read(saveNamespace, serialized)) return std::map<std::string, Value>{};
        return decodeSave(serialized);
    };
    vm.addNative("save_get", [saveRead](Instance&, std::vector<Value>& args) {
        if (args.empty()) throw std::runtime_error("save_get espera uma chave");
        const auto values = saveRead();
        const auto key = toString(args[0]);
        auto found = values.find(key);
        return found == values.end() ? (args.size() > 1 ? args[1] : Value()) : found->second;
    });
    vm.addNative("save_set", [saveRead, saves, currentContext](Instance&, std::vector<Value>& args) {
        if (args.size() < 2) throw std::runtime_error("save_set espera chave e valor");
        auto values = saveRead();
        values[toString(args[0])] = args[1];
        if (!saves->write(currentContext().saveNamespace(), encodeSave(values)))
            throw std::runtime_error("não foi possível gravar o save");
        return Value();
    });
    vm.addNative("save_batch",[saveRead,saves,currentContext](Instance&,std::vector<Value>& args){
        if(args.empty()||args.size()%2)throw std::runtime_error("save_batch: pares chave, valor");
        auto values=saveRead();
        for(size_t i=0;i<args.size();i+=2)values[toString(args[i])]=args[i+1];
        if(!saves->write(currentContext().saveNamespace(),encodeSave(values)))throw std::runtime_error("save_batch");
        return Value();
    });
    vm.addNative("save_indexed",[saveRead,saves,currentContext](Instance&,std::vector<Value>& args){
        // Preserve the last write per index while retaining legacy prefix0..N and prefixs.
        auto values=saveRead();auto prefix=toString(args.at(0)),key=prefix+"s";
        double radix=std::get<double>(args.at(1));
        if(!(radix>=1&&radix<=65536&&std::floor(radix)==radix))throw std::runtime_error("save_indexed: base");
        std::map<unsigned,double> latest;
        auto collect=[&](const Value& v){
            if(auto x=std::get_if<double>(&v);x&&*x>=0&&*x<=4294967295.&&*x==std::floor(*x))latest[unsigned(*x/radix)]=*x;
        };
        auto count=values.find(key);
        double n=count==values.end()?0:std::get<double>(count->second);
        if(!(n>=0&&n<=262144&&n==std::floor(n)))throw std::runtime_error("save_indexed: registros");
        for(unsigned i=0;i<n;i++){
            auto at=values.find(prefix+std::to_string(i));if(at==values.end())continue;
            collect(at->second);if(args.size()>2)values.erase(at);
        }
        if(args.size()>2){
            collect(args[2]);unsigned i=0;
            for(auto& item:latest)values[prefix+std::to_string(i++)]=Value(item.second);
            if(i>262144)throw std::runtime_error("save_indexed: limite");
            values[key]=Value(double(i));
            if(!saves->write(currentContext().saveNamespace(),encodeSave(values)))throw std::runtime_error("save_indexed");
            return Value(double(i));
        }
        auto list=std::make_shared<Array>();list->reserve(latest.size());
        for(auto& item:latest)list->emplace_back(item.second);
        return Value(list);
    });
    vm.addNative("game_save_data", [saves, currentContext](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<std::string>(args[0]))
            throw std::runtime_error("game_save_data espera o id do jogo");
        const auto& id = std::get<std::string>(args[0]);
        if (!ProgramContext::validProgramId(id)) throw std::runtime_error("id de jogo inválido");
        const auto context = currentContext();
        if (!context.isFirmware() && id != context.id())
            throw std::runtime_error("um jogo só pode ler o próprio save");
        std::string serialized;
        if (!saves->read(ProgramContext::game(id).saveNamespace(), serialized)) return Value(std::string());
        return Value(std::move(serialized));
    });
    vm.addNative("button_check", [input](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<double>(args[0])) throw std::runtime_error("button_check espera um botão");
        const int raw = static_cast<int>(std::get<double>(args[0]));
        if (raw < 0 || raw >= NBUTTONS) throw std::runtime_error("botão inválido");
        const double requestedPlayer = args.size() > 1 ? std::get<double>(args[1]) : 1.0;
        if (requestedPlayer < 1 || requestedPlayer > 2 || std::floor(requestedPlayer) != requestedPlayer)
            throw std::runtime_error("jogador inválido (use 1 ou 2)");
        const unsigned player = static_cast<unsigned>(requestedPlayer - 1);
        return Value(input->held(static_cast<Button>(raw), player));
    });
    vm.addNative("button_check_pressed", [input](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<double>(args[0])) throw std::runtime_error("button_check_pressed espera um botão");
        const int raw = static_cast<int>(std::get<double>(args[0]));
        if (raw < 0 || raw >= NBUTTONS) throw std::runtime_error("botão inválido");
        const double requestedPlayer = args.size() > 1 ? std::get<double>(args[1]) : 1.0;
        if (requestedPlayer < 1 || requestedPlayer > 2 || std::floor(requestedPlayer) != requestedPlayer)
            throw std::runtime_error("jogador inválido (use 1 ou 2)");
        const unsigned player = static_cast<unsigned>(requestedPlayer - 1);
        return Value(input->justPressed(static_cast<Button>(raw), player));
    });
    auto lookAxis = [input](std::vector<Value>& args, bool horizontal) {
        const double requestedPlayer = args.empty() ? 1.0 : std::get<double>(args[0]);
        if (requestedPlayer < 1 || requestedPlayer > 2 || std::floor(requestedPlayer) != requestedPlayer)
            throw std::runtime_error("look_x/look_y: jogador inválido (use 1 ou 2)");
        const auto axes = input->axes(static_cast<unsigned>(requestedPlayer - 1));
        return Value(horizontal ? axes.rightX : axes.rightY);
    };
    vm.addNative("look_x", [lookAxis](Instance&, std::vector<Value>& args) { return lookAxis(args, true); });
    vm.addNative("look_y", [lookAxis](Instance&, std::vector<Value>& args) { return lookAxis(args, false); });
    const auto simulationDelta = services.simulationDelta ? services.simulationDelta : [time] { return time->frameDeltaSeconds(); };
    const auto simulationScale = services.simulationScale ? services.simulationScale : [] { return 1.0; };
    const auto setSimulationScale = services.setSimulationScale ? services.setSimulationScale : [](double) {};
    vm.addNative("delta_time", [simulationDelta](Instance&, std::vector<Value>&) { return Value(simulationDelta()); });
    vm.addNative("delta_time_real", [time](Instance&, std::vector<Value>&) { return Value(time->frameDeltaSeconds()); });
    vm.addNative("time_scale", [simulationScale](Instance&, std::vector<Value>&) { return Value(simulationScale()); });
    vm.addNative("time_set_scale", [setSimulationScale](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<double>(args[0])) throw std::runtime_error("time_set_scale espera um número");
        setSimulationScale(std::max(0.0, std::get<double>(args[0])));
        return Value();
    });
    vm.addNative("clock_time", [time](Instance&, std::vector<Value>&) {
        const std::string local = time->localDateTime();
        return Value(local.size() >= 16 ? local.substr(11, 5) : std::string("00:00"));
    });
    vm.addNative("clock_date", [time](Instance&, std::vector<Value>&) {
        const std::string local = time->localDateTime();
        return Value(local.size() >= 10 ? local.substr(8, 2) + "/" + local.substr(5, 2) : std::string("01/01"));
    });
    vm.addNative("system_clock_offset", [time](Instance&, std::vector<Value>&) { return Value(double(time->utcOffsetMinutes())); });
    vm.addNative("system_clock_config", [time](Instance&, std::vector<Value>& args) {
        if (args.size() < 2 || !std::holds_alternative<double>(args[0])) return Value(false);
        const double offset = std::get<double>(args[0]);
        if (std::floor(offset) != offset || offset < -840 || offset > 840 || !std::holds_alternative<bool>(args[1])) return Value(false);
        const std::string local = args.size() > 2 && std::holds_alternative<std::string>(args[2]) ? std::get<std::string>(args[2]) : std::string();
        return Value(time->configureCivilTime(static_cast<int>(offset), std::get<bool>(args[1]), local));
    });
}

inline void registerRuntimeBindings(VM& vm, const ProgramContext& context, Services& services) {
    RuntimeBindingServices runtime{services.saves, services.input, services.time};
    registerRuntimeBindings(vm, [context] { return context; }, runtime);
}

}  // namespace doodle::platform
