#include "sdl_store.h"
#include "local_file.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

struct OfflineNetwork final : doodle::platform::Network {
    bool get(const std::string&, doodle::platform::Bytes&, std::string& error) override {
        error = "network should not be used by the local fixture";
        return false;
    }
};
struct RejectingVerifier final : doodle::platform::SignatureVerifier {
    bool verify(const doodle::platform::Bytes&, const doodle::platform::Bytes&,
                const doodle::platform::Bytes&) const override { return false; }
};
static void write(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) throw std::runtime_error("fixture write failed");
}

int main() {
    const fs::path base = fs::temp_directory_path() / "doodle-sdl-store-test";
    std::error_code ec;
    fs::remove_all(base, ec);
    write(base / "catalog" / "demo" / "jogo.doobc", "DOO!");
    write(base / "catalog" / "demo" / "icon.png", "PNG");
    write(base / "catalog" / "catalogo.txt", "jogo\tdemo\ntitulo\tDemo\ninfo\tfixture\narquivo\tjogo.doobc\t4\narquivo\ticon.png\t3\n");
    OfflineNetwork network;
    RejectingVerifier signatures;
    doodle::simulator::SdlStore store(doodle::local_file::uriFromPath(base / "catalog"),
                                     base / "games", base / "cache" / "loja-download", base / "loja.pub", network, signatures);
    if (!store.refresh()) throw std::runtime_error("refresh did not start");
    store.wait();
    if (!store.ready() || store.busy() || !store.error().empty() || store.packages().size() != 1 ||
        store.iconPath("demo") != "cache/loja-download/icons/demo.png")
        throw std::runtime_error("local catalog refresh failed");
    if (!store.install("demo")) throw std::runtime_error("install did not start");
    store.wait();
    if (!store.installed("demo") || !store.canUninstall("demo") || store.installedBytes("demo") != 22)
        throw std::runtime_error("offline package install failed");
    if (!store.uninstall("demo") || store.installed("demo")) throw std::runtime_error("offline uninstall failed");
    fs::remove_all(base, ec);
}
