#pragma once
#include <curl/curl.h>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

namespace render_host {
inline std::string base_url() {
    const char* value = std::getenv("RENDER_BASE_URL");
    std::string url = value ? value : "";
    if (url.empty() || url == "pending") return {};
    if (url.back() == '/') url.pop_back();
    constexpr auto chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.";
    if (!url.starts_with("https://") || url.size() > 261 ||
        url.find_first_not_of(chars, 8) != std::string::npos ||
        url.find('.', 8) == std::string::npos || url[8] == '.' ||
        url.back() == '.' || url.find("..") != std::string::npos)
        throw std::invalid_argument("Expected an HTTPS origin in RENDER_BASE_URL");
    return url;
}

inline void ping(const std::string& url) {
    auto* curl = curl_easy_init();
    if (!curl) {
        std::cerr << "[keep-alive] Could not initialize curl\n";
        return;
    }
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,
        +[](char*, size_t size, size_t count, void*) -> size_t { return size * count; });
    auto result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    if (result != CURLE_OK || status < 200 || status >= 300)
        std::cerr << "[keep-alive] curl=" << result << " HTTP=" << status << '\n';
}

inline std::jthread start(const std::string& url) {
    if (url.empty()) return {};
    std::clog << "[keep-alive] GET / every 300 seconds\n";
    return std::jthread([url](std::stop_token stop) {
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        while (!stop.stop_requested()) {
            ping(url);
            wake.wait_for(lock, stop, std::chrono::seconds(300), [] { return false; });
        }
    });
}
} // namespace render_host
