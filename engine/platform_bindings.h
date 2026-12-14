// Portable VM natives backed only by injected platform services.
#pragma once

#include "platform_services.h"
#include "program_context.h"
#include "save.h"

#include <cmath>
#include <stdexcept>

namespace doodle::platform {

inline void registerRuntimeBindings(VM& vm, const ProgramContext& context, Services& services) {
    const char* logicalButtons[] = {"btn_up", "btn_down", "btn_left", "btn_right", "btn_a", "btn_b", "btn_x", "btn_y",
                                    "btn_l", "btn_r", "btn_start", "btn_select", "btn_home"};
    for (int i = 0; i < NBUTTONS; ++i) vm.constants[logicalButtons[i]] = Value(double(i));
    vm.constants["btn_action_1"] = Value(double(BTN_ACTION_1));
    vm.constants["btn_action_2"] = Value(double(BTN_ACTION_2));
    vm.constants["btn_action_3"] = Value(double(BTN_ACTION_3));
    vm.constants["btn_action_4"] = Value(double(BTN_ACTION_4));
    const std::string saveNamespace = context.saveNamespace();
    auto saveRead = [&services, saveNamespace]() {
        std::string serialized;
        if (!services.saves.read(saveNamespace, serialized)) return std::map<std::string, Value>{};
        return decodeSave(serialized);
    };
    vm.addNative("save_get", [&, saveRead](Instance&, std::vector<Value>& args) {
        if (args.empty()) throw std::runtime_error("save_get espera uma chave");
        const auto values = saveRead();
        const auto key = toString(args[0]);
        auto found = values.find(key);
        return found == values.end() ? (args.size() > 1 ? args[1] : Value()) : found->second;
    });
    vm.addNative("save_set", [&, saveRead, saveNamespace](Instance&, std::vector<Value>& args) {
        if (args.size() < 2) throw std::runtime_error("save_set espera chave e valor");
        auto values = saveRead();
        values[toString(args[0])] = args[1];
        if (!services.saves.write(saveNamespace, encodeSave(values)))
            throw std::runtime_error("não foi possível gravar o save");
        return Value();
    });
    vm.addNative("button_check", [&](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<double>(args[0])) throw std::runtime_error("button_check espera um botão");
        const int raw = static_cast<int>(std::get<double>(args[0]));
        const unsigned player = args.size() > 1 ? static_cast<unsigned>(std::max(0.0, std::get<double>(args[1]))) : 0;
        if (raw < 0 || raw >= NBUTTONS) return Value(false);
        return Value(services.input.held(static_cast<Button>(raw), player));
    });
    vm.addNative("button_check_pressed", [&](Instance&, std::vector<Value>& args) {
        if (args.empty() || !std::holds_alternative<double>(args[0])) throw std::runtime_error("button_check_pressed espera um botão");
        const int raw = static_cast<int>(std::get<double>(args[0]));
        const unsigned player = args.size() > 1 ? static_cast<unsigned>(std::max(0.0, std::get<double>(args[1]))) : 0;
        if (raw < 0 || raw >= NBUTTONS) return Value(false);
        return Value(services.input.justPressed(static_cast<Button>(raw), player));
    });
    vm.addNative("delta_time", [&](Instance&, std::vector<Value>&) { return Value(services.time.frameDeltaSeconds()); });
    vm.addNative("delta_time_real", [&](Instance&, std::vector<Value>&) { return Value(services.time.frameDeltaSeconds()); });
    vm.addNative("clock_time", [&](Instance&, std::vector<Value>&) {
        const std::string local = services.time.localDateTime();
        return Value(local.size() >= 16 ? local.substr(11, 5) : std::string("00:00"));
    });
    vm.addNative("clock_date", [&](Instance&, std::vector<Value>&) {
        const std::string local = services.time.localDateTime();
        return Value(local.size() >= 10 ? local.substr(8, 2) + "/" + local.substr(5, 2) : std::string("01/01"));
    });
    vm.addNative("system_clock_offset", [&](Instance&, std::vector<Value>&) { return Value(double(services.time.utcOffsetMinutes())); });
    vm.addNative("system_clock_config", [&](Instance&, std::vector<Value>& args) {
        if (args.size() < 2 || !std::holds_alternative<double>(args[0])) return Value(false);
        const double offset = std::get<double>(args[0]);
        if (std::floor(offset) != offset || offset < -840 || offset > 840 || !std::holds_alternative<bool>(args[1])) return Value(false);
        const std::string local = args.size() > 2 && std::holds_alternative<std::string>(args[2]) ? std::get<std::string>(args[2]) : std::string();
        return Value(services.time.configureCivilTime(static_cast<int>(offset), std::get<bool>(args[1]), local));
    });
}

}  // namespace doodle::platform
