#include "installed_games.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static void touch(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << "ok";
}

int main() {
    const auto root = fs::temp_directory_path() / "doodle-installed-games-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    touch(root / "quadrado" / "main.doo");
    touch(root / "binary-game" / "jogo.doobc");
    touch(root / "not-a-game" / "readme.txt");
    touch(root / "partial.parcial" / "main.doo");
    touch(root / "bad id" / "main.doo");

    const auto found = doodle::scanInstalledGames(root);
    if (found.size() != 2 || std::find(found.begin(), found.end(), "quadrado") == found.end() ||
        std::find(found.begin(), found.end(), "binary-game") == found.end())
        throw std::runtime_error("detecção compartilhada deve listar somente jogos executáveis");
    const auto ordered = doodle::scanInstalledGames(root, true);
    if (ordered.size() != 2 || ordered.front() != "quadrado")
        throw std::runtime_error("ordem de menu não priorizou Quadrado");
    fs::remove_all(root, ec);
}
