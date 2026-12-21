#include "disk.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <windows.h>

namespace fs = std::filesystem;
using std::string;

static void expect(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

template<class F> static void rejected(const char* name, F fn) {
    try { fn(); }
    catch (const std::exception& e) { std::cout << "rejected " << name << ": " << e.what() << '\n'; return; }
    throw std::runtime_error(string("accepted ") + name);
}

int main() {
    try {
        // Run only under the isolated directory created by device_disk_test.ps1.
        expect(fs::exists("isolated-test.flag") && !fs::exists("games"), "use device_disk_test.ps1");
        Disk disk;
        const auto games = disk.list(true);
        expect(games.size() == 3 && games.at(0).title == "Ação & café", "invalid UTF-8 list");
        disk.install("alpha");
        disk.install("beta");
        const uint32_t before = disk.used();
        expect(before == games[0].bytes + games[1].bytes && disk.list(false).size() == 2, "bad usage");
        const auto program = disk.launch("alpha");
        expect(program.size() == 32, "wrong bytecode length");
        rejected("traversal", [&] { disk.install("../alpha"); });
        rejected("absolute", [&] { disk.remove("C:/"); });
        rejected("device", [&] { disk.launch("aux"); });
        rejected("ads", [&] { disk.launch("alpha:other"); });
        fs::rename("catalog/alpha", "old-alpha");
        fs::rename("update", "catalog/alpha");
        disk.install("alpha");
        expect(disk.list(false).at(0).version == "2.0", "update failed");
        expect(disk.used() == before + 10, "update delta");
        // Simulate interruption after renaming the previous installation.
        fs::rename("games/alpha", ".doodle03-txn/alpha.old");
        fs::create_directory(".doodle03-txn/alpha.new");
        std::ofstream(".doodle03-txn/alpha.new/incomplete") << "draft";
        Disk recovered;
        expect(recovered.launch("alpha") == program && !fs::exists(".doodle03-txn/alpha.new"), "recovery failed");
        fs::create_directories("saves/alpha");
        std::ofstream("saves/alpha/progress") << "safe";
        std::ofstream("catalog/alpha/icon.png",std::ios::app) << "changed";
        rejected("damaged update", [&] { disk.install("alpha"); });
        expect(disk.launch("alpha") == program, "old installation lost");
        std::ofstream("games/beta/unlisted") << "file";
        rejected("unlisted data", [&] { disk.launch("beta"); });
        fs::remove("games/beta/unlisted");
        std::ofstream("games/beta/info.txt") << "tampered";
        rejected("modified metadata", [&] { disk.launch("beta"); });
        disk.install("beta");
        const auto current = disk.used();
        std::ofstream("games/padding").close();
        HANDLE f = CreateFileW(L"games/padding", GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        DWORD count = 0;
        expect(f != INVALID_HANDLE_VALUE && DeviceIoControl(f, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0,
                &count, nullptr), "sparse files required for quota fixture");
        CloseHandle(f);
        auto boundary = Disk::capacity - current - games[2].bytes;
        fs::resize_file("games/padding", boundary + 1);
        rejected("one byte over quota", [&] { disk.install("gamma"); });
        fs::resize_file("games/padding", boundary);
        disk.install("gamma");
        expect(disk.used() == Disk::capacity, "wrong exact quota");
        expect(disk.launch("gamma") == program, "launch at quota failed");
        std::cout << "full " << disk.used() << " bytes\n";
        disk.install("gamma");
        expect(disk.used() == Disk::capacity, "same-size update failed");
        fs::resize_file("games/padding", boundary + 1);
        rejected("external overfill", [&] { disk.launch("alpha"); });
        disk.remove("gamma");
        expect(disk.used() == Disk::capacity - games[2].bytes + 1, "space not released");
        fs::remove("games/padding");
        disk.remove("alpha");
        disk.remove("beta");
        expect(disk.used() == 0 && fs::exists("saves/alpha/progress"), "saves or quota");
        fs::create_hard_link("catalog/gamma/icon.png", "catalog/gamma/second-link");
        rejected("hardlink", [&] { disk.install("gamma"); });
        std::cout << "disk device OK\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "failure: " << e.what() << '\n';
        return 1;
    }
}
