#include "curl_network.h"

#include <curl/curl.h>

#include <algorithm>
#include <mutex>
#include <string>

namespace doodle::platform {
namespace {
constexpr std::size_t kMaximumResponse = 16 * 1024 * 1024;
constexpr long kConnectTimeoutMs = 5000;
constexpr long kTotalTimeoutMs = 20000;

struct CurlHandle {
    CURL* value = curl_easy_init();
    ~CurlHandle() { if (value) curl_easy_cleanup(value); }
};

struct Transfer {
    Bytes bytes;
    std::size_t limit;
    bool oversized = false;
};

std::size_t receive(char* data, std::size_t size, std::size_t count, void* opaque) {
    auto& transfer = *static_cast<Transfer*>(opaque);
    if (size && count > static_cast<std::size_t>(-1) / size) return 0;
    const std::size_t bytes = size * count;
    if (bytes == 0) return 0;
    if (bytes > transfer.limit - std::min(transfer.limit, transfer.bytes.size())) {
        transfer.oversized = true;
        return 0;
    }
    transfer.bytes.insert(transfer.bytes.end(), reinterpret_cast<std::uint8_t*>(data),
                          reinterpret_cast<std::uint8_t*>(data) + bytes);
    return bytes;
}

bool validHttpUrl(const std::string& url) {
    return url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0;
}
}  // namespace

bool CurlNetwork::get(const std::string& url, Bytes& body, std::string& error) {
    body.clear();
    error.clear();
    if (!validHttpUrl(url)) { error = "somente URLs HTTP(S) são aceitas"; return false; }
    static std::once_flag initFlag;
    static CURLcode initResult = CURLE_FAILED_INIT;
    std::call_once(initFlag, [] { initResult = curl_global_init(CURL_GLOBAL_DEFAULT); });
    if (initResult != CURLE_OK) { error = "falha ao inicializar libcurl"; return false; }
    CurlHandle handle;
    if (!handle.value) { error = "falha ao criar cliente HTTP"; return false; }
    Transfer transfer{{}, kMaximumResponse};
    char errorBuffer[CURL_ERROR_SIZE]{};
    curl_easy_setopt(handle.value, CURLOPT_URL, url.c_str());
    curl_easy_setopt(handle.value, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(handle.value, CURLOPT_CONNECTTIMEOUT_MS, kConnectTimeoutMs);
    curl_easy_setopt(handle.value, CURLOPT_TIMEOUT_MS, kTotalTimeoutMs);
    curl_easy_setopt(handle.value, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(handle.value, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(handle.value, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(handle.value, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(handle.value, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle.value, CURLOPT_USERAGENT, "Doodle/1.0");
    curl_easy_setopt(handle.value, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(handle.value, CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(handle.value, CURLOPT_ERRORBUFFER, errorBuffer);
    const CURLcode result = curl_easy_perform(handle.value);
    if (result != CURLE_OK) {
        error = transfer.oversized ? "resposta HTTP maior que 16 MiB"
            : (errorBuffer[0] ? errorBuffer : curl_easy_strerror(result));
        return false;
    }
    long status = 0;
    curl_easy_getinfo(handle.value, CURLINFO_RESPONSE_CODE, &status);
    if (status != 200) { error = "servidor respondeu HTTP " + std::to_string(status); return false; }
    body = std::move(transfer.bytes);
    return true;
}

}  // namespace doodle::platform
