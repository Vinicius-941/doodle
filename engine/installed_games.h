// Shared installed-game discovery for simulator adapters.
#pragma once

#include "program_context.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace doodle {

inline std::vector<std::string> scanInstalledGames(const std::filesystem::path& gamesRoot,
                                                    bool menuOrder = false) {
    namespace fs = std::filesystem;
    std::vector<std::string> ids;
    std::error_code ec;
    fs::directory_iterator it(gamesRoot, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const auto& entry = *it;
        const auto name = entry.path().filename().string();
        if (entry.path().extension() == ".parcial" || !ProgramContext::validProgramId(name)) continue;
        ec.clear();
        if (!entry.is_directory(ec) || ec) { ec.clear(); continue; }
        const bool hasSource = fs::is_regular_file(entry.path() / "main.doo", ec) && !ec;
        ec.clear();
        const bool hasBytecode = fs::is_regular_file(entry.path() / "jogo.doobc", ec) && !ec;
        ec.clear();
        if (hasSource || hasBytecode) ids.push_back(name);
    }
    if (menuOrder) {
        std::sort(ids.begin(), ids.end());
        auto quadrado = std::find(ids.begin(), ids.end(), "quadrado");
        if (quadrado != ids.end()) std::rotate(ids.begin(), quadrado, quadrado + 1);
    }
    return ids;
}

} // namespace doodle
