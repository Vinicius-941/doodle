#include "local_file.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

static std::string fileUri(const fs::path& path) {
    std::string uri = "file://";
    std::string value = path.generic_u8string();
    if (!value.empty() && value.front() != '/') uri += "/";
    for (char c : value) uri += c == ' ' ? "%20" : std::string(1, c);
    return uri;
}

int main() {
    const fs::path folder = fs::temp_directory_path() / "doodle-local catalog test";
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder);
    const auto file = folder / "catalogo.txt";
    { std::ofstream out(file, std::ios::binary); out << "jogo\tquadrado\n"; }

    const std::string uri = fileUri(file);
    const auto data = doodle::local_file::get(uri, 128);
    if (!data || *data != "jogo\tquadrado\n") return 1;
    if (doodle::local_file::get("https://example.invalid/catalogo.txt", 128)) return 2;

    bool limited = false;
    try { (void)doodle::local_file::get(uri, 2); }
    catch (const std::runtime_error&) { limited = true; }
    if (!limited) return 3;

    bool rejected = false;
    try { (void)doodle::local_file::get(fileUri(folder / "missing.txt"), 128); }
    catch (const std::runtime_error&) { rejected = true; }
    fs::remove_all(folder, ec);
    if (!rejected) return 4;
    std::cout << "local_file_test: ok\n";
    return 0;
}
