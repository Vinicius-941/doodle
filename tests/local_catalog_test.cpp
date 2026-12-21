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
    const auto quota = doodle::catalog::kInstalledGamesQuotaBytes;
    require(doodle::catalog::fitsInstalledGamesQuota(0, quota), "cota deve aceitar exatamente 2048 MiB");
    require(doodle::catalog::fitsInstalledGamesQuota(quota - 1, 1), "último byte da cota deveria caber");
    require(!doodle::catalog::fitsInstalledGamesQuota(quota, 1), "cota cumulativa deixou passar 1 byte excedente");
    require(!doodle::catalog::fitsInstalledGamesQuota(quota + 1, 0), "uso já acima da cota foi aceito");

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

    doodle::catalog::LocalCatalog catalog(base / "catalog", base / "games");
    require(catalog.refresh() && catalog.packages().size() == 1, "serviço de catálogo não atualizou a lista local");
    require(catalog.find("quadrado") != nullptr && catalog.find("../escape") == nullptr, "busca de pacote não validou o id");
    require(catalog.installed("quadrado") == false && catalog.installed("../escape") == false, "detecção de instalação aceitou id inválido");
    auto oversized = packages[0]; oversized.size = quota;
    require(!doodle::catalog::canInstallWithinQuota(base / "games", oversized), "pacote que excede a cota com marcador foi aceito");
    require(catalog.remainingStorageBytes() == quota, "espaço inicial da biblioteca incorreto");
    require(catalog.install("quadrado"), "serviço de catálogo não instalou o pacote");
    require(fs::exists(base / "games" / "quadrado" / "main.doo") && fs::exists(base / "games" / "quadrado" / ".loja"),
            "instalação local não criou os arquivos e marcador esperados");
    require(catalog.installed("quadrado") && catalog.canUninstall("quadrado"), "estado da instalação local não foi reconhecido");
    require(catalog.installedBytes("quadrado") == 18, "tamanho instalado não inclui main.doo e marcador");
    require(catalog.installedStorageBytes() == 18, "uso cumulativo não corresponde aos arquivos no disco");
    require(catalog.remainingStorageBytes() == quota - 18, "espaço livre não reduziu após instalação");
    bool duplicateRejected = false;
    try { catalog.install("quadrado"); } catch (...) { duplicateRejected = true; }
    require(duplicateRejected, "instalação existente foi sobrescrita");
    require(catalog.uninstall("quadrado") && !catalog.installed("quadrado"), "desinstalação gerenciada falhou");
    require(catalog.installedStorageBytes() == 0 && catalog.remainingStorageBytes() == quota,
            "desinstalação não liberou o espaço cumulativo");
    require(!catalog.uninstall("quadrado"), "desinstalação de jogo ausente deveria falhar");
    fs::remove_all(base, ec);
    std::cout << "portable local catalog ok\n";
}
