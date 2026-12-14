#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace doodle::catalog {
struct File { std::string path; std::uint64_t size = 0; };
struct Package {
    std::string id, title, info;
    std::vector<File> files;
    std::uint64_t size = 0;
};

// Reads the existing tab-separated catalogo.txt format. Throws std::runtime_error
// on malformed data; it never follows an untrusted path during parsing.
std::vector<Package> parse(const std::string& text);
std::vector<Package> read(const std::filesystem::path& catalogRoot);

// Copies one package to games/<id> via a sibling staging directory. Existing
// installs are preserved. Symlinks and files escaping the package root are refused.
void install(const std::filesystem::path& catalogRoot,
             const std::filesystem::path& gamesRoot,
             const Package& package);
}
