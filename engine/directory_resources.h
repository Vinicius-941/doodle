#pragma once

#include "platform_services.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <utility>

namespace doodle::platform {

// File-backed resources for a single mounted firmware/game directory.
// The root must exist at construction. Relative paths use forward slashes on
// every host; traversal and symlink components are refused.
class DirectoryResources final : public Resources {
public:
    explicit DirectoryResources(const std::filesystem::path& root) {
        std::error_code ec;
        root_ = std::filesystem::canonical(root, ec);
        if (ec || !std::filesystem::is_directory(root_))
            throw std::runtime_error("raiz de recursos não é uma pasta existente");
    }

    std::ifstream openAsset(const std::string& path){
        auto file=resolve(path,false);
        if(!file||!std::filesystem::is_regular_file(*file))throw std::runtime_error("recurso inválido");
        std::ifstream in(*file,std::ios::binary);
        if(!in)throw std::runtime_error("recurso indisponível");
        return in;
    }
    bool read(const std::string& relativePath, Bytes& bytes) override {
        const auto path = resolve(relativePath, false);
        if (!path) return false;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(*path, ec) || ec) return false;
        std::ifstream input(*path, std::ios::binary);
        if (!input) return false;
        bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        return !input.bad();
    }

    std::vector<ResourceEntry> list(const std::string& relativeDirectory) override {
        const auto path = resolve(relativeDirectory, true);
        if (!path) return {};
        std::error_code ec;
        if (!std::filesystem::is_directory(*path, ec) || ec) return {};
        std::vector<ResourceEntry> result;
        for (std::filesystem::directory_iterator it(*path, ec), end; !ec && it != end; it.increment(ec)) {
            const auto status = it->symlink_status(ec);
            if (ec || std::filesystem::is_symlink(status)) continue;
            ResourceEntry entry;
            entry.name = it->path().filename().u8string();
            entry.directory = std::filesystem::is_directory(status);
            if (!entry.directory && std::filesystem::is_regular_file(status)) {
                entry.size = it->file_size(ec);
                if (ec) { ec.clear(); continue; }
            } else if (!entry.directory) {
                continue;
            }
            result.push_back(std::move(entry));
        }
        return result;
    }

private:
    std::optional<std::filesystem::path> resolve(const std::string& relative, bool allowEmpty) const {
        namespace fs = std::filesystem;
        if (relative.empty()) return allowEmpty ? std::optional<fs::path>(root_) : std::nullopt;
        if (relative.find('\\') != std::string::npos || relative.find('\0') != std::string::npos) return std::nullopt;
        const fs::path rel = fs::u8path(relative);
        if (rel.is_absolute() || rel.has_root_name() || rel.has_root_directory()) return std::nullopt;
        for (const auto& part : rel) if (part == "." || part == ".." || part.empty()) return std::nullopt;

        fs::path current = root_;
        std::error_code ec;
        for (const auto& part : rel) {
            current /= part;
            const auto status = fs::symlink_status(current, ec);
            if (ec) return std::nullopt;
            if (fs::is_symlink(status)) return std::nullopt;
        }
        const auto canonical = fs::weakly_canonical(current, ec);
        if (ec) return std::nullopt;
        const auto within = canonical.lexically_relative(root_);
        if (within.empty() && canonical != root_) return std::nullopt;
        if (!within.empty() && *within.begin() == "..") return std::nullopt;
        return current;
    }

    std::filesystem::path root_;
};

}  // namespace doodle::platform
