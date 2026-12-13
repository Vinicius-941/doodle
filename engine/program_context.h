// Portable identity and privilege context for one active Doodle program.
#pragma once

#include "vm.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace doodle {

enum class ProgramKind { Firmware, Game };

class ProgramContext {
public:
    static ProgramContext firmware() { return ProgramContext(ProgramKind::Firmware, "sistema"); }

    static ProgramContext game(const std::string& id) {
        if (!validProgramId(id)) throw std::invalid_argument("id de jogo inválido");
        return ProgramContext(ProgramKind::Game, id);
    }

    ProgramKind kind() const { return programKind; }
    const std::string& id() const { return programId; }
    bool isFirmware() const { return programKind == ProgramKind::Firmware; }

    // Keep the existing VM policy as the source of truth for privileged native names.
    bool mayCallNative(const std::string& name) const {
        return isFirmware() || !nativaDoFirmware(name);
    }

    // A typed logical key keeps firmware and game IDs disjoint. The adapter maps it to storage.
    std::string saveNamespace() const {
        return isFirmware() ? "firmware:" + programId : "game:" + programId;
    }

    static bool validProgramId(const std::string& id) {
        if (id.empty() || id == "." || id == "..") return false;
        for (unsigned char c : id) {
            const bool asciiLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            const bool digit = c >= '0' && c <= '9';
            if (!asciiLetter && !digit && c != '_' && c != '-') return false;
        }
        return true;
    }

private:
    ProgramContext(ProgramKind kind, std::string id) : programKind(kind), programId(std::move(id)) {}

    ProgramKind programKind;
    std::string programId;
};

}  // namespace doodle
