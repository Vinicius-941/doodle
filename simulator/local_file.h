// Local file:// reader used by the Windows host for offline static catalogs.
#pragma once

#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace doodle::local_file {

inline bool isFileUri(const std::string& uri) { return uri.rfind("file://", 0) == 0; }

inline std::string decodePath(const std::string& uri) {
    std::string path = uri.substr(7);
    if (path.rfind("localhost/", 0) == 0) path.erase(0, 9);
    // file:///C:/... is the common Windows spelling; retain /tmp/... on POSIX hosts/tests.
    if (path.size() >= 3 && path[0] == '/' &&
        ((path[1] >= 'A' && path[1] <= 'Z') || (path[1] >= 'a' && path[1] <= 'z')) && path[2] == ':') {
        path.erase(0, 1);
    }
    std::string decoded;
    decoded.reserve(path.size());
    for (size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '%') {
            if (i + 2 >= path.size()) throw std::runtime_error("endereço file:// inválido");
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            const int hi = hex(path[i + 1]), lo = hex(path[i + 2]);
            if (hi < 0 || lo < 0) throw std::runtime_error("endereço file:// inválido");
            decoded += static_cast<char>((hi << 4) | lo);
            i += 2;
        } else {
            decoded += path[i];
        }
    }
    return decoded;
}

inline std::optional<std::string> get(const std::string& uri, size_t maxBytes) {
    if (!isFileUri(uri)) return std::nullopt;
    const auto path = std::filesystem::u8path(decodePath(uri));
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) throw std::runtime_error("arquivo local não encontrado (" + uri + ")");
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > maxBytes) throw std::runtime_error("arquivo local grande demais ou inacessível (" + uri + ")");
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("não foi possível ler arquivo local (" + uri + ")");
    std::string body(static_cast<size_t>(size), '\0');
    input.read(body.data(), static_cast<std::streamsize>(body.size()));
    if (input.gcount() != static_cast<std::streamsize>(body.size())) throw std::runtime_error("leitura local incompleta (" + uri + ")");
    return body;
}

}  // namespace doodle::local_file
