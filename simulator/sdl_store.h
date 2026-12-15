#pragma once

#include "curl_network.h"
#include "../engine/local_catalog.h"
#include "../engine/platform_services.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace doodle::simulator {

// Small asynchronous store service for the SDL host. Catalog and package data
// may come from a local file URI or HTTP(S); all parsing/install policy remains shared.
class SdlStore {
public:
    SdlStore(std::string catalogUrl, std::filesystem::path gamesRoot,
             std::filesystem::path cacheRoot, std::filesystem::path publicKeyPath,
             platform::Network& network, const platform::SignatureVerifier& signatures);
    ~SdlStore();
    SdlStore(const SdlStore&) = delete;
    SdlStore& operator=(const SdlStore&) = delete;

    bool setUrl(std::string url);
    bool refresh();
    bool install(const std::string& id);
    bool uninstall(const std::string& id);
    bool busy() const { return busy_.load(); }
    bool ready() const;
    double progress() const { return progress_.load(); }
    std::string error() const;
    std::vector<catalog::Package> packages() const;
    std::string iconPath(const std::string& id) const;
    bool installed(const std::string& id) const;
    bool canUninstall(const std::string& id) const;
    std::uint64_t installedBytes(const std::string& id) const;
    void wait(); // deterministic offline integration tests and orderly host shutdown

private:
    std::string url_;
    std::filesystem::path gamesRoot_, cacheRoot_, publicKeyPath_;
    platform::Network& network_;
    const platform::SignatureVerifier& signatures_;
    mutable std::mutex mutex_;
    std::vector<catalog::Package> packages_;
    std::string error_;
    bool ready_ = false;
    std::atomic<bool> busy_{false};
    std::atomic<double> progress_{0};
    std::thread worker_;

    bool start(std::function<void()> job);
    std::string get(const std::string& relative, std::size_t maximum) const;
    std::string packageUrl(const std::string& id, const std::string& relative) const;
};

} // namespace doodle::simulator
