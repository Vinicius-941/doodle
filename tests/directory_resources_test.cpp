#include "directory_resources.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using doodle::platform::Bytes;

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    const auto base = fs::temp_directory_path() / "doodle-directory-resources-test";
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base / "root" / "nested");
    { std::ofstream file(base / "root" / "nested" / "asset.bin", std::ios::binary); file << "abc"; }
    { std::ofstream file(base / "outside.bin", std::ios::binary); file << "secret"; }

    doodle::platform::DirectoryResources resources(base / "root");
    Bytes bytes;
    require(resources.read("nested/asset.bin", bytes) && bytes.size() == 3 && bytes[0] == 'a', "read de recurso falhou");
    require(!resources.read("../outside.bin", bytes), "travessia de pasta foi aceita");
    require(!resources.read("nested\\asset.bin", bytes), "separador de caminho não canônico foi aceito");
    auto entries = resources.list("nested");
    require(entries.size() == 1 && entries[0].name == "asset.bin" && entries[0].size == 3 && !entries[0].directory,
            "list não reportou arquivo corretamente");
    require(resources.list("").size() == 1, "list da raiz falhou");

    const auto link = base / "root" / "outside-link.bin";
    fs::create_symlink(base / "outside.bin", link, ec);
    if (!ec) require(!resources.read("outside-link.bin", bytes), "link simbólico para fora da raiz foi aceito");
    fs::remove_all(base, ec);
    std::cout << "directory resources ok\n";
}
