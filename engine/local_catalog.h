#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace doodle::catalog {
constexpr std::uint64_t kInstalledGamesQuotaBytes = 2048ull * 1024ull * 1024ull;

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

// Counts actual regular-file bytes inside installed game folders; unreadable
// trees fail closed. Save data, firmware, shared cache, and staged installs are
// outside this quota.
std::uint64_t installedBytesAll(const std::filesystem::path& gamesRoot);
std::uint64_t remainingGameStorageBytes(const std::filesystem::path& gamesRoot);
bool canInstallWithinQuota(const std::filesystem::path& gamesRoot, const Package& package);
bool fitsInstalledGamesQuota(std::uint64_t usedBytes, std::uint64_t incomingBytes);

// Synchronous offline catalog and installed-game policy shared by hosts.
class LocalCatalog {
public:
    LocalCatalog(std::filesystem::path catalogRoot, std::filesystem::path gamesRoot);

    bool refresh();
    const std::vector<Package>& packages() const { return packages_; }
    const Package* find(const std::string& id) const;
    bool installed(const std::string& id) const;
    bool canUninstall(const std::string& id) const;
    bool install(const std::string& id) const;
    bool uninstall(const std::string& id) const;
    std::uint64_t installedBytes(const std::string& id) const;
    std::uint64_t installedStorageBytes() const { return installedBytesAll(gamesRoot_); }
    std::uint64_t remainingStorageBytes() const { return remainingGameStorageBytes(gamesRoot_); }

private:
    std::filesystem::path catalogRoot_, gamesRoot_;
    std::vector<Package> packages_;
};
}
