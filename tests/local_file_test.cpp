#include "local_file.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

int main() {
    bool relativeRejected = false;
    try { (void)doodle::local_file::uriFromPath(fs::path("relative/catalogo")); }
    catch (const std::runtime_error&) { relativeRejected = true; }
    if (!relativeRejected) return 10;
    if (doodle::local_file::decodePath("file:///tmp/catalogo%20local.txt") != "/tmp/catalogo local.txt") return 5;
    if (doodle::local_file::decodePath("file://localhost/tmp/catalogo.txt") != "/tmp/catalogo.txt") return 6;
#ifdef _WIN32
    if (doodle::local_file::decodePath("file://D:/catalogo/catalogo.txt") != "D:/catalogo/catalogo.txt") return 7;
#else
    if (doodle::local_file::decodePath("file://D:/catalogo/catalogo.txt") != "/D:/catalogo/catalogo.txt") return 7;
#endif
    bool remoteAuthorityRejected = false;
    try { (void)doodle::local_file::decodePath("file://servidor/compartilhado/catalogo.txt"); }
    catch (const std::runtime_error&) { remoteAuthorityRejected = true; }
    if (!remoteAuthorityRejected) return 8;
    bool malformedEscapeRejected = false;
    try { (void)doodle::local_file::decodePath("file:///tmp/%QZ"); }
    catch (const std::runtime_error&) { malformedEscapeRejected = true; }
    if (!malformedEscapeRejected) return 9;

    const fs::path folder = fs::temp_directory_path() / "doodle-local catalog test";
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder);
    const auto file = folder / "catalogo.txt";
    { std::ofstream out(file, std::ios::binary); out << "jogo\tquadrado\n"; }

    const std::string uri = doodle::local_file::uriFromPath(file);
    if (doodle::local_file::pathFromUri(uri).lexically_normal() != file.lexically_normal()) return 11;
    const auto data = doodle::local_file::get(uri, 128);
    if (!data || *data != "jogo\tquadrado\n") return 1;
    if (doodle::local_file::get("https://example.invalid/catalogo.txt", 128)) return 2;

    bool limited = false;
    try { (void)doodle::local_file::get(uri, 2); }
    catch (const std::runtime_error&) { limited = true; }
    if (!limited) return 3;

    bool rejected = false;
    try { (void)doodle::local_file::get(doodle::local_file::uriFromPath(folder / "missing.txt"), 128); }
    catch (const std::runtime_error&) { rejected = true; }
    fs::remove_all(folder, ec);
    if (!rejected) return 4;
    std::cout << "local_file_test: ok\n";
    return 0;
}
