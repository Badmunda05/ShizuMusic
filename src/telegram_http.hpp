#pragma once
#include <curl/curl.h>

#include <mutex>
#include <string_view>
#include <thread>

#include "cppgram/botapi105/errors.h"
#include "cppgram/botapi105/transport.h"

namespace shizu {
namespace botapi = cppgram::botapi105;
// Keep one verified HTTPS connection for repeated Telegram JSON calls.
// Multipart data and downloads use the SDK's file transport.
class TelegramHttp final : public botapi::HttpTransport {
  std::shared_ptr<botapi::HttpTransport> files =
      botapi::make_curl_transport({});
  std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> easy{curl_easy_init(),
                                                           curl_easy_cleanup};
  std::mutex mutex;
  struct Buffer {
    std::string body;
    size_t limit;
  };
  static size_t write(char* data, size_t size, size_t count,
                      void* arg) noexcept {
    auto& out = *static_cast<Buffer*>(arg);
    if (size && count > (out.limit - out.body.size()) / size) return 0;
    try {
      out.body.append(data, size * count);
      return size * count;
    } catch (...) {
      return 0;
    }
  }
  static int cancel(void* arg, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<const std::atomic<bool>*>(arg)->load();
  }

 public:
  static bool retry_handshake(std::string_view url, CURLcode result) {
    return result == CURLE_SSL_CONNECT_ERROR && url.ends_with("/getUpdates");
  }
  botapi::HttpResponse send(const botapi::HttpRequest& r,
                            const std::atomic<bool>& stop) override {
    if (r.multipart || !r.url.starts_with("https://api.telegram.org/bot"))
      return files->send(r, stop);
    std::lock_guard guard(mutex);
    auto h = easy.get();
    if (!h) throw botapi::TransportError("curl init failed");
    Buffer buffer{"", r.max_response_bytes};
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr, "Content-Type: application/json"),
        curl_slist_free_all);
    if (!headers) throw botapi::TransportError("header allocation failed");
    for (int attempt = 0; attempt < 2; ++attempt) {
      if (stop.load()) throw botapi::CancelledError("request cancelled");
      curl_easy_reset(h);
      buffer.body.clear();
      auto set = [&](CURLoption key, auto value) {
        if (curl_easy_setopt(h, key, value) != CURLE_OK)
          throw botapi::TransportError("curl configuration failed");
      };
      set(CURLOPT_URL, r.url.c_str());
      set(CURLOPT_SSL_VERIFYPEER, 1L);
      set(CURLOPT_SSL_VERIFYHOST, 2L);
      set(CURLOPT_SSLVERSION, static_cast<long>(CURL_SSLVERSION_TLSv1_2));
      set(CURLOPT_FOLLOWLOCATION, 0L);
      set(CURLOPT_NOSIGNAL, 1L);
      set(CURLOPT_TCP_KEEPALIVE, 1L);
      set(CURLOPT_CONNECTTIMEOUT, static_cast<long>(r.connect_timeout.count()));
      set(CURLOPT_TIMEOUT, static_cast<long>(r.total_timeout.count()));
      const bool draft = r.url.ends_with("/sendRichMessageDraft");
      if (draft) set(CURLOPT_TIMEOUT_MS, 1400L);
      set(CURLOPT_HTTPHEADER, headers.get());
      set(CURLOPT_POSTFIELDS, r.json_body.c_str());
      set(CURLOPT_POSTFIELDSIZE_LARGE,
          static_cast<curl_off_t>(r.json_body.size()));
      set(CURLOPT_WRITEFUNCTION, &write);
      set(CURLOPT_WRITEDATA, &buffer);
      set(CURLOPT_NOPROGRESS, 0L);
      set(CURLOPT_XFERINFOFUNCTION, &cancel);
      set(CURLOPT_XFERINFODATA, &stop);
      if (attempt) {
        set(CURLOPT_FRESH_CONNECT, 1L);
        set(CURLOPT_SSL_SESSIONID_CACHE, 0L);
      }
      auto started = std::chrono::steady_clock::now();
      auto rc = curl_easy_perform(h);
      if (!attempt && retry_handshake(r.url, rc)) continue;
      if (rc == CURLE_ABORTED_BY_CALLBACK)
        throw botapi::CancelledError("request cancelled");
      if (rc != CURLE_OK)
        throw botapi::TransportError(std::string("request failed: ") +
                                     curl_easy_strerror(rc));
      long status = 0;
      curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
      if (draft && status == 200)
        std::this_thread::sleep_until(started + std::chrono::milliseconds(140));
      return {status, std::move(buffer.body)};
    }
    throw botapi::TransportError("TLS handshake failed");
  }
  void download(const std::string& url, const std::string& dest, size_t max,
                std::chrono::seconds timeout,
                const std::atomic<bool>& stop) override {
    files->download(url, dest, max, timeout, stop);
  }
};
}  // namespace shizu
