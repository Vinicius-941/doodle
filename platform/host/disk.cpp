#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "disk.h"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using std::string;
const fs::path installed = "games", store = "catalog", pending = ".doodle03-txn";
constexpr uint64_t maxProgram = 12u * 1024 * 1024;
constexpr char manifest[] = "manifesto.sha256";
using Files = std::map<string, uint64_t>;

void require(bool ok, const char *msg) {
    if (!ok) throw std::runtime_error(msg);
}

bool legalName(const string& name) {
    if (name.empty() || name.back() == ' ' || name.back() == '.' ||
        name.find_first_of("/\\:*?\"<>|") != string::npos) return false;
    for (unsigned char c : name) if (c < 32 || c == 127) return false;
    string stem = name.substr(0, name.find('.'));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    for (char& c : stem) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (stem == "CON" || stem == "AUX" || stem == "PRN" || stem == "NUL" ||
        stem == "CONIN$" || stem == "CONOUT$") return false;
    if (stem.rfind("COM",0) == 0 || stem.rfind("LPT",0) == 0) {
        auto tail = stem.substr(3);
        if ((tail.size() == 1 && tail[0] >= '0' && tail[0] <= '9') ||
            tail == "¹" || tail == "²" || tail == "³") return false;
    }
    return true;
}

bool legalId(const string& id) {
    return legalName(id) && id.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == string::npos;
}

void checkPath(const fs::path& path) {
    DWORD flags = GetFileAttributesW(path.c_str());
    require(flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT),
            "Pasta inacessível ou link recusado");
}

void makeFolder(const fs::path& path) {
    fs::create_directory(path);
    checkPath(path);
    require(fs::is_directory(path), "Pasta de jogos inválida");
}

// The manifest never controls any filesystem operation. Every key must match
// an actual, non-link entry discovered by walking the given directory.
Files files(const fs::path& base, bool validate = true) {
    checkPath(base);
    Files result;
    for (const auto& e : fs::recursive_directory_iterator(base)) {
        checkPath(e.path());
        if (validate) require(legalName(e.path().filename().u8string()), "Nome de arquivo inválido");
        if (e.is_directory()) continue;
        require(e.is_regular_file(), "Arquivo de pacote inválido");
        if (validate) require(fs::hard_link_count(e.path()) == 1, "Link físico recusado");
        auto rel = e.path().lexically_relative(base).generic_u8string();
        require(result.emplace(rel, e.file_size()).second, "Arquivo repetido");
    }
    return result;
}

uint64_t total(const Files& entries) {
    uint64_t sum = 0;
    for (auto& e : entries) {
        if (e.second > UINT64_MAX - sum) return UINT64_MAX;
        sum += e.second;
    }
    return sum;
}

// Count even unrecognized files and directories. Imported files cannot evade
// the quota by omitting metadata. Overflow and unreadable entries fail closed.
uint64_t usage() { return total(files(installed, false)); }

string readSmall(const fs::path& path, uint64_t limit) {
    auto size = fs::file_size(path);
    require(size <= limit, "Arquivo maior que o permitido");
    string bytes(static_cast<size_t>(size), '\0');
    std::ifstream in(path, std::ios::binary);
    require(in.read(bytes.data(), bytes.size()) && in.peek() == EOF, "Leitura incompleta");
    return bytes;
}

struct SHA256 {
    BCRYPT_ALG_HANDLE provider = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    ~SHA256() {
        if (hash) BCryptDestroyHash(hash);
        if (provider) BCryptCloseAlgorithmProvider(provider, 0);
    }
    string digest(const fs::path& path, uint64_t size, string *capture) {
        require(BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
                BCryptCreateHash(provider, &hash, nullptr, 0, nullptr, 0, 0) == 0,
                "SHA-256 indisponível");
        std::ifstream in(path, std::ios::binary);
        std::array<unsigned char, 65536> chunk;
        require(bool(in), "Arquivo ilegível");
        while (size) {
            ULONG n = static_cast<ULONG>(std::min<uint64_t>(size, chunk.size()));
            require(in.read(reinterpret_cast<char*>(chunk.data()), n) &&
                    BCryptHashData(hash, chunk.data(), n, 0) == 0, "Falha ao ler pacote");
            if (capture) capture->append(reinterpret_cast<char*>(chunk.data()), n);
            size -= n;
        }
        unsigned char value[32];
        require(in.peek() == EOF && BCryptFinishHash(hash, value, sizeof value, 0) == 0,
                "Arquivo alterado durante leitura");
        const char hex[] = "0123456789abcdef";
        string result;
        for (auto b : value) { result += hex[b >> 4]; result += hex[b & 15]; }
        return result;
    }
};

string trim(string value) {
    auto first = value.find_first_not_of(" \t\r");
    if (first == string::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
}

ui::Game verify(const fs::path& base, string id, const Files& snapshot, string* program = nullptr) {
    auto bytes = total(snapshot);
    require(bytes <= Disk::capacity, "Pacote maior que 2048 MB");
    require(snapshot.count("jogo.doobc") && snapshot.count("info.txt") &&
            snapshot.count("icon.png") && snapshot.count(manifest), "Pacote incompleto");
    require(snapshot.at("jogo.doobc") <= maxProgram && snapshot.at("info.txt") <= 16384,
            "Bytecode ou descrição excede o limite");
    std::istringstream lines(readSmall(base / manifest, 2u * 1024 * 1024));
    std::map<string, string> expected;
    string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        require(line.size() > 66 && line.substr(64,2) == "  " &&
                expected.emplace(line.substr(66), line.substr(0,64)).second, "Manifesto inválido");
    }
    require(expected.size() + 1 == snapshot.size(), "Manifesto incompleto");
    string info, header;
    for (auto& [key, size] : snapshot) {
        if (key == manifest) continue;
        auto it = expected.find(key);
        string* keep = key == "info.txt" ? &info : key == "jogo.doobc" ? (program ? program : &header) : nullptr;
        require(it != expected.end() &&
                SHA256().digest(base / fs::u8path(key), size, keep) == it->second, "Pacote corrompido");
    }
    const auto& code = program ? *program : header;
    require(code.size() >= 16 && code.compare(0,8,"DOOBC\0\1\0",8) == 0, "Bytecode incompatível");
    if (info.compare(0,3,"\xef\xbb\xbf") == 0) info.erase(0,3);
    require(!info.empty() && info.find('\0') == string::npos &&
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,info.data(),int(info.size()),nullptr,0)>0,
            "Metadados UTF-8 inválidos");
    ui::Game game{id, "", "", "1.0", false, uint32_t(bytes)};
    std::istringstream meta(info);
    while (std::getline(meta, line)) {
        auto pos = line.find(':');
        if (pos == string::npos) continue;
        auto key = trim(line.substr(0, pos)), value = trim(line.substr(pos + 1));
        if (key == "titulo") game.title = value;
        if (key == "descricao") game.description = value;
        if (key == "versao") game.version = value;
    }
    require(!game.title.empty() && !game.version.empty(), "Metadados incompletos");
    return game;
}

void eraseTree(const fs::path& path) {
    files(path, false);  // Refuse junctions and links even during crash recovery.
    fs::remove_all(path);
}

// The lock handle disappears on process exit. Only transaction directories
// owned by this device may be removed automatically.
struct Transaction {
    HANDLE handle = INVALID_HANDLE_VALUE;
    Transaction() {
        makeFolder(installed);
        makeFolder(store);
        makeFolder(pending);
        handle = CreateFileW((pending / "lock").c_str(), GENERIC_WRITE | DELETE, 0,
                            nullptr, OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        require(handle != INVALID_HANDLE_VALUE, "Armazenamento ocupado");
        try { recover(); }
        catch (...) { CloseHandle(handle); throw; }
    }
    ~Transaction() { CloseHandle(handle); }
    void recover() {
        std::vector<fs::path> leftovers;
        for (auto& e : fs::directory_iterator(pending)) {
            checkPath(e.path());
            if (e.is_directory()) leftovers.push_back(e.path());
        }
        for (auto& path : leftovers) {
            auto id = path.stem().u8string();
            if (!legalId(id)) continue;
            auto dst = installed / id;
            if (path.extension() == ".old") {
                if (!fs::exists(dst)) fs::rename(path, dst);
                else eraseTree(path);
            } else if (path.extension() == ".new" || path.extension() == ".removed") {
                eraseTree(path);
            }
        }
    }
};
}

Disk::Disk() { Transaction guard; }

uint32_t Disk::used() {
    Transaction guard;
    return uint32_t(std::min<uint64_t>(usage(), UINT32_MAX));
}

std::vector<ui::Game> Disk::list(bool catalog) {
    Transaction guard;
    std::vector<ui::Game> games;
    for (auto& e : fs::directory_iterator(catalog ? store : installed)) {
        auto id = e.path().filename().u8string();
        if (!legalId(id)) continue;
        try {
            checkPath(e.path());
            if (!e.is_directory()) continue;
            auto game = verify(e.path(), id, files(e.path()));
            game.installed = !catalog || fs::is_directory(installed / id);
            games.push_back(std::move(game));
        } catch (const std::exception& why) {
            std::fprintf(stderr, "Doodle: %s: %s\n", id.c_str(), why.what());
        }
    }
    std::sort(games.begin(), games.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return games;
}

std::string Disk::preview(std::string id, std::string& hash) {
    require(legalId(id),"ID inválido"); Transaction guard;
    auto src=store/id;auto snapshot=files(src);string program;
    hash=SHA256().digest(src/manifest,snapshot.at(manifest),nullptr);
    verify(src,id,snapshot,&program);
    require(hash==SHA256().digest(src/manifest,snapshot.at(manifest),nullptr),"Catálogo alterado");
    return program;
}
void Disk::install(std::string id, std::string expected) {
    require(legalId(id), "ID inválido");
    Transaction guard;
    auto src = store / id, dst = installed / id;
    auto staged = pending / (id + ".new"), previous = pending / (id + ".old");
    auto snapshot = files(src);
    const auto incoming = total(snapshot), current = usage();
    const bool update = fs::exists(dst);
    const auto replaced = update ? total(files(dst, false)) : 0u;
    require(current >= replaced && current - replaced <= capacity &&
            incoming <= capacity - (current - replaced), "Espaço insuficiente nos 2048 MB");
    require(incoming <= fs::space(pending).available, "Sem espaço temporário no computador");
    verify(src, id, snapshot);
    makeFolder(staged);
    try {
        for (auto& [name,size] : snapshot) {
            auto rel = fs::u8path(name);
            fs::create_directories((staged / rel).parent_path());
            checkPath(src / rel);
            require(fs::file_size(src / rel) == size, "Pacote alterado");
            fs::copy_file(src / rel, staged / rel);
        }
        auto actual = files(staged);
        require(actual == snapshot, "Cópia incompleta");
        verify(staged, id, actual);
        if(!expected.empty())require(expected==SHA256().digest(staged/manifest,actual.at(manifest),nullptr),"Nova edição durante recarga");
        const auto all = usage(), prior = update ? total(files(dst, false)) : 0u;
        require(all >= prior && all - prior <= capacity - incoming, "Capacidade excedida");
        if (update) fs::rename(dst, previous);
        fs::rename(staged, dst);
    } catch (...) {
        guard.recover();
        throw;
    }
    if (update) eraseTree(previous);
}

void Disk::remove(std::string id) {
    require(legalId(id), "ID inválido");
    Transaction guard;
    auto src = installed / id, trash = pending / (id + ".removed");
    files(src, false);
    fs::rename(src, trash);
    eraseTree(trash);
}

std::string Disk::launch(std::string id) {
    require(legalId(id), "ID inválido");
    Transaction guard;
    require(usage() <= capacity, "Capacidade de 2048 MB excedida");
    auto path = installed / id;
    string bytecode;
    verify(path, id, files(path), &bytecode);
    return bytecode;
}
