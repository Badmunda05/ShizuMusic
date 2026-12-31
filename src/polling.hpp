#pragma once
#include <algorithm>
#include <string>

#include "cppgram/botapi105/client.h"
#include "cppgram/botapi105/errors.h"

// Keep the single polling loop responsive. Longer waits stay with the
// operation-specific handlers (notably deferred message cleanup).
inline cppgram::botapi105::ClientConfig telegram_config(std::string token) {
  cppgram::botapi105::ClientConfig config;
  config.token = std::move(token);
  config.flood_wait = cppgram::botapi105::FloodWaitPolicy{2, std::chrono::seconds{1}};
  return config;
}

struct PollRetry {
  int seconds;
  std::string reason;
  bool fatal = false;
};
inline PollRetry poll_retry(int failures,
                            const cppgram::botapi105::ApiError* e = nullptr) {
  int delay = 1 << std::clamp(failures - 1, 0, 5);
  if (!e) return {delay, "network or TLS error"};
  switch (e->code()) {
    case 401:
      return {0, "authentication rejected, check BOT_TOKEN", true};
    case 409:
      if (e->description().find("webhook") != std::string::npos)
        return {0,
                "active webhook, choose webhook delivery or remove it before "
                "polling",
                true};
      return {0,
              "another getUpdates client is using this bot, stop the duplicate "
              "process",
              true};
    case 429:
      return {std::max(1, e->retry_after().value_or(delay)),
              "Telegram rate limit"};
    default:
      return {delay, e->code() >= 500 ? "Telegram server unavailable"
                                      : "Telegram API rejected getUpdates"};
  }
}
