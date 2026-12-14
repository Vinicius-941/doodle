#include "local_catalog.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    auto packages = doodle::catalog::parse("jogo\tquadrado\ntitulo\tQuadrado\narquivo\tmain.doo\t3\narquivo\tinfo.txt\t2\n");
    require(packages.size() == 1 && packages[0].size == 5 && packages[0].title == "Quadrado", "catálogo válido não foi lido");

    for (const auto* bad : {"jogo\t../escape\narquivo\tmain.doo\t0\n", "jogo\ta\narquivo\t../out\t0\n",
                            "jogo\ta\narquivo\tmain.doo\t0\narquivo\tmain.doo\t0\n"}) {
        bool rejected = false;
        try { (void)doodle::catalog::parse(bad); } catch (...) { rejected = true; }
        require(rejected, "catálogo inseguro ou repetido foi aceito");
    }

    const auto base = fs::temp_directory_path() / "doodle-catalog-test";
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base / "catalog" / "quadrado");
    { std::ofstream file(base / "catalog" / "quadrado" / "main.doo", std::ios::binary); file << "abc"; }
    { std::ofstream file(base / "catalog" / "catalogo.txt"); file << "jogo\tquadrado\narquivo\tmain.doo\t3\n"; }

    auto fromDisk = doodle::catalog::read(base / "catalog");
    doodle::catalog::install(base / "catalog", base / "games", fromDisk[0]);
    require(fs::exists(base / "games" / "quadrado" / "main.doo") && fs::exists(base / "games" / "quadrado" / ".loja"),
            "instalação local não criou os arquivos e marcador esperados");
    bool duplicateRejected = false;
    try { doodle::catalog::install(base / "catalog", base / "games", fromDisk[0]); } catch (...) { duplicateRejected = true; }
    require(duplicateRejected, "instalação existente foi sobrescrita");
    fs::remove_all(base, ec);
    std::cout << "portable local catalog ok\n";
}
