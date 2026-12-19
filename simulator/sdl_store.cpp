#include "sdl_store.h"

#include "local_file.h"
#include "../engine/installed_games.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace doodle::simulator {
namespace fs = std::filesystem;
namespace {
std::string encodePath(const std::string& path) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : path) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~' || c == '/') out += static_cast<char>(c);
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}
bool hasFile(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && !ec;
}
std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("não foi possível ler " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}

SdlStore::SdlStore(std::string url, fs::path gamesRoot, fs::path cacheRoot, fs::path publicKeyPath,
                   platform::Network& network, const platform::SignatureVerifier& signatures)
    : url_(std::move(url)), gamesRoot_(std::move(gamesRoot)), cacheRoot_(std::move(cacheRoot)),
      publicKeyPath_(std::move(publicKeyPath)), network_(network), signatures_(signatures) {}

SdlStore::~SdlStore() { wait(); }

bool SdlStore::setUrl(std::string url) {
    if (busy()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    url_ = std::move(url);
    ready_ = false;
    packages_.clear();
    error_.clear();
    return true;
}

bool SdlStore::start(std::function<void()> job) {
    bool expected = false;
    if (!busy_.compare_exchange_strong(expected, true)) return false;
    if (worker_.joinable()) worker_.join();
    progress_ = 0;
    { std::lock_guard<std::mutex> lock(mutex_); error_.clear(); }
    worker_ = std::thread([this, job = std::move(job)] {
        try { job(); }
        catch (const std::exception& e) { std::lock_guard<std::mutex> lock(mutex_); error_ = e.what(); }
        catch (...) { std::lock_guard<std::mutex> lock(mutex_); error_ = "erro desconhecido na loja"; }
        busy_ = false;
    });
    return true;
}

std::string SdlStore::packageUrl(const std::string& id, const std::string& relative) const {
    std::string base;
    { std::lock_guard<std::mutex> lock(mutex_); base = url_; }
    while (!base.empty() && base.back() == '/') base.pop_back();
    return base + "/" + encodePath(id) + "/" + encodePath(relative);
}

std::string SdlStore::get(const std::string& relative, std::size_t maximum) const {
    std::string base;
    { std::lock_guard<std::mutex> lock(mutex_); base = url_; }
    std::string url = base;
    while (!url.empty() && url.back() == '/') url.pop_back();
    url += "/" + encodePath(relative);
    if (doodle::local_file::isFileUri(url)) {
        auto contents = doodle::local_file::get(url, maximum);
        if (!contents) throw std::runtime_error("falha ao ler arquivo local da loja");
        return *contents;
    }
    platform::Bytes bytes;
    std::string error;
    if (!network_.get(url, bytes, error)) throw std::runtime_error(error.empty() ? "falha HTTP na loja" : error);
    if (bytes.size() > maximum) throw std::runtime_error("arquivo da loja excede o limite permitido");
    return {bytes.begin(), bytes.end()};
}

bool SdlStore::refresh() {
    if (busy()) return false;
    { std::lock_guard<std::mutex> lock(mutex_); ready_ = false; }
    return start([this] {
        auto parsed = catalog::parse(get("catalogo.txt", 1024 * 1024));
        { std::lock_guard<std::mutex> lock(mutex_); packages_ = parsed; ready_ = true; }
        std::error_code ec;
        fs::create_directories(cacheRoot_ / "icons", ec);
        if (!ec) for (const auto& package : parsed) {
            auto icon = std::find_if(package.files.begin(), package.files.end(), [](const auto& file) { return file.path == "icon.png"; });
            if (icon == package.files.end() || icon->size > 256 * 1024) continue;
            const auto destination = cacheRoot_ / "icons" / (package.id + ".png");
            if (hasFile(destination)) continue;
            try {
                const auto bytes = get(package.id + "/icon.png", 256 * 1024);
                std::ofstream out(destination, std::ios::binary | std::ios::trunc);
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                if (!out) fs::remove(destination, ec);
            } catch (const std::exception&) { /* capa decorativa; catálogo permanece utilizável */ }
        }
        progress_ = 1;
    });
}

bool SdlStore::install(const std::string& id) {
    catalog::Package package;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = std::find_if(packages_.begin(), packages_.end(), [&](const auto& item) { return item.id == id; });
        if (it == packages_.end()) { error_ = "jogo fora do catálogo"; return false; }
        package = *it;
    }
    return start([this, package = std::move(package)] {
        if (!catalog::canInstallWithinQuota(gamesRoot_, package))
            throw std::runtime_error("sem espaço na cota de 2048 MiB para jogos; remova um jogo instalado antes de instalar outro");
        const fs::path packageRoot = cacheRoot_ / package.id;
        std::error_code ec;
        fs::remove_all(packageRoot, ec); ec.clear();
        fs::create_directories(packageRoot, ec);
        if (ec) throw std::runtime_error("não foi possível criar cache da loja: " + ec.message());
        std::uint64_t done = 0;
        for (const auto& file : package.files) {
            const auto data = get(package.id + "/" + file.path, 64ull * 1024 * 1024);
            if (data.size() != file.size) throw std::runtime_error("tamanho divergente: " + file.path);
            const auto destination = packageRoot / fs::u8path(file.path);
            fs::create_directories(destination.parent_path());
            std::ofstream output(destination, std::ios::binary | std::ios::trunc);
            output.write(data.data(), static_cast<std::streamsize>(data.size()));
            if (!output) throw std::runtime_error("falha ao salvar arquivo baixado: " + file.path);
            done += data.size();
            progress_ = package.size ? std::min(1.0, double(done) / double(package.size)) : .5;
        }
        if (hasFile(publicKeyPath_)) {
            if (package.id.empty() || !hasFile(packageRoot / "jogo.doobc")) {
                throw std::runtime_error("este console só instala jogo compilado e assinado pela loja");
            }
            const auto payloadText = readFile(packageRoot / "jogo.doobc");
            const auto signature = get(package.id + "/jogo.sig", 1024);
            const auto key = readFile(publicKeyPath_);
            platform::Bytes payloadBytes(payloadText.begin(), payloadText.end());
            platform::Bytes signatureBytes(signature.begin(), signature.end());
            platform::Bytes keyBytes(key.begin(), key.end());
            if (!signatures_.verify(payloadBytes, signatureBytes, keyBytes))
                throw std::runtime_error("a assinatura do jogo não confere");
        }
        catalog::install(cacheRoot_, gamesRoot_, package);
        progress_ = 1;
    });
}

bool SdlStore::uninstall(const std::string& id) {
    if (busy()) return false;
    if (!canUninstall(id)) return false;
    std::error_code ec;
    fs::remove_all(gamesRoot_ / id, ec);
    if (ec) { std::lock_guard<std::mutex> lock(mutex_); error_ = ec.message(); return false; }
    return true;
}

bool SdlStore::ready() const { std::lock_guard<std::mutex> lock(mutex_); return ready_; }
std::string SdlStore::error() const { std::lock_guard<std::mutex> lock(mutex_); return error_; }
std::vector<catalog::Package> SdlStore::packages() const { std::lock_guard<std::mutex> lock(mutex_); return packages_; }
std::string SdlStore::iconPath(const std::string& id) const {
    if (!ProgramContext::validProgramId(id)) return {};
    { std::lock_guard<std::mutex> lock(mutex_);
      if (std::none_of(packages_.begin(), packages_.end(), [&](const auto& package) { return package.id == id; })) return {}; }
    const auto path = cacheRoot_ / "icons" / (id + ".png");
    return hasFile(path) ? path.lexically_relative(cacheRoot_.parent_path().parent_path()).generic_string() : std::string();
}
bool SdlStore::installed(const std::string& id) const { return catalog::LocalCatalog({}, gamesRoot_).installed(id); }
bool SdlStore::canUninstall(const std::string& id) const { return catalog::LocalCatalog({}, gamesRoot_).canUninstall(id); }
std::uint64_t SdlStore::installedBytes(const std::string& id) const { return catalog::LocalCatalog({}, gamesRoot_).installedBytes(id); }
void SdlStore::wait() { if (worker_.joinable()) worker_.join(); }

} // namespace doodle::simulator
