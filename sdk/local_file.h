// Platform-independent reader for local file URIs used by offline catalogs.
#pragma once

#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace doodle::local_file {

inline bool isFileUri(const std::string& uri) { return uri.rfind("file://", 0) == 0; }

inline std::string decodePath(const std::string& uri) {
    if (!isFileUri(uri)) throw std::runtime_error("URI file inválida");
    std::string path = uri.substr(7);
    // A file URI may name localhost explicitly. Remote authorities are not local files.
    if (path.rfind("localhost/", 0) == 0) {
        path.erase(0, 9);
    } else if (!path.empty() && path.front() != '/') {
        // file://C:/... is a common noncanonical spelling on Windows; normalize it to
        // the standard file:///C:/... form without assuming a particular drive letter.
        const bool drivePath = path.size() >= 3 &&
            ((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z')) &&
            path[1] == ':' && path[2] == '/';
        if (drivePath) path.insert(path.begin(), '/');
        else throw std::runtime_error("URI file remota não aceita autoridade");
    }

    std::string decoded;
    decoded.reserve(path.size());
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '%') {
            if (i + 2 >= path.size()) throw std::runtime_error("endereço file inválido");
            const int hi = hex(path[i + 1]), lo = hex(path[i + 2]);
            if (hi < 0 || lo < 0) throw std::runtime_error("endereço file inválido");
            const char value = static_cast<char>((hi << 4) | lo);
            if (value == '\0') throw std::runtime_error("endereço file contém byte nulo");
            decoded += value;
            i += 2;
        } else {
            if (path[i] == '\0' || path[i] == '?' || path[i] == '#')
                throw std::runtime_error("endereço file inválido");
            decoded += path[i];
        }
    }
#ifdef _WIN32
    if (decoded.size() >= 3 && decoded[0] == '/' &&
        ((decoded[1] >= 'A' && decoded[1] <= 'Z') || (decoded[1] >= 'a' && decoded[1] <= 'z')) &&
        decoded[2] == ':') decoded.erase(decoded.begin());
#endif
    return decoded;
}

inline std::filesystem::path pathFromUri(const std::string& uri) {
    const auto decoded = decodePath(uri);
    const auto path = std::filesystem::u8path(decoded);
    if (path.empty() || !path.is_absolute()) throw std::runtime_error("URI file precisa apontar para caminho absoluto");
    return path;
}

inline std::string uriFromPath(const std::filesystem::path& path) {
    if (path.empty() || !path.is_absolute()) throw std::runtime_error("caminho file precisa ser absoluto");
    const std::string value = path.lexically_normal().generic_u8string();
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string uri = "file://";
    if (value.empty() || value.front() != '/') uri += '/';
    for (unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~') {
            uri += static_cast<char>(c);
        } else {
            uri += '%';
            uri += hex[c >> 4];
            uri += hex[c & 15];
        }
    }
    return uri;
}

inline std::optional<std::string> get(const std::string& uri, size_t maxBytes) {
    if (!isFileUri(uri)) return std::nullopt;
    const auto path = pathFromUri(uri);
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
