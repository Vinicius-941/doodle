#include "file_saves.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() /
        ("doodle-file-saves-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto file = root / "nested" / "portable.sav";
    try {
        const std::string firmware = "clockManual\ttrue\nclockManualValue\t\"2026-12-14 12:34\"\n";
        const std::string game = "recorde\t12\nrecorde_nome\t\"Ada\"\n";
        {
            doodle::platform::FileSaves saves(file);
            require(saves.write("firmware:sistema", firmware), "failed writing firmware namespace");
            require(saves.write("game:quadrado", game), "failed writing game namespace");
        }
        {
            doodle::platform::FileSaves saves(file);
            std::string read;
            require(saves.read("firmware:sistema", read) && read == firmware, "multiline firmware save did not round-trip");
            require(saves.read("game:quadrado", read) && read == game, "multiline game save did not round-trip");
            require(!saves.read("game:doo-craft", read), "unwritten namespace appeared after reload");
            require(saves.erase("game:quadrado"), "existing namespace was not erased");
        }
        {
            doodle::platform::FileSaves saves(file);
            std::string read;
            require(!saves.read("game:quadrado", read), "erased namespace returned after reload");
            require(saves.read("firmware:sistema", read) && read == firmware, "erase damaged another namespace");
        }
        const auto legacy = root / "legacy.sav";
        {
            std::ofstream out(legacy, std::ios::binary);
            out << "firmware:sistema\nvolume\t80\ngame:quadrado\ncor\t1\n";
        }
        {
            doodle::platform::FileSaves saves(legacy);
            std::string read;
            require(saves.read("firmware:sistema", read) && read == "volume\t80", "legacy firmware save did not load");
            require(saves.read("game:quadrado", read) && read == "cor\t1", "legacy game save did not load");
        }
        fs::remove_all(root);
        std::cout << "ok file saves: multiline round-trip, namespace isolation, erase, legacy load\n";
        return 0;
    } catch (const std::exception& e) {
        std::error_code ec;
        fs::remove_all(root, ec);
        std::cerr << e.what() << '\n';
        return 1;
    }
}
