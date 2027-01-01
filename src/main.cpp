#include "keep_alive.hpp"
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <string_view>

#include "music.hpp"
#include "polling.hpp"
#include "telegram_http.hpp"
static volatile sig_atomic_t done = 0;
void quit(int) { done = 1; }
void health(std::stop_token token, int port) {
  int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return;
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) ||
      listen(fd, 8)) {
    close(fd);
    return;
  }
  while (!token.stop_requested()) {
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 500) <= 0) continue;
    int sock = accept4(fd, nullptr, nullptr, SOCK_CLOEXEC);
    if (sock < 0) continue;
    char buf[2048];
    pollfd q{sock, POLLIN, 0};
    if (poll(&q, 1, 500) > 0 && recv(sock, buf, sizeof buf, 0) > 0) {
      string response =
          "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 14\r\n\r\nBot is running";
      send(sock, response.data(), response.size(), MSG_NOSIGNAL);
    }
    close(sock);
  }
  close(fd);
}
int main(int argc, char** argv) {
  if (argc == 2 && std::string_view(argv[1]) == "--version") {
    std::puts("ShizuMusic C++ / CppGram 2.0.0");
    return 0;
  }
  umask(0077);
  try {
    std::signal(SIGTERM, quit);
    std::signal(SIGINT, quit);
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) return 1;
    auto base_url = render_host::base_url();
    auto opt = telegram_config(env("BOT_TOKEN"));
    Api api(opt, std::make_shared<shizu::TelegramHttp>());
    auto me = api.call("getMe", J::object(), {});
    Store db("data/state.json");
    Music app(api, db, number(env("OWNER_ID")), me.at("username"),
              connect_voice());
    for (const char* key :
         {"STRING_SESSION", "BOT_TOKEN", "API_HASH", "MONGO_DB_URL"})
      unsetenv(key);
    std::jthread server(health, stoi(env("PORT", "10000")));
    auto heartbeat = render_host::start(base_url);
    try {
      J commands = J::array();
      for (string c :
           {"start",      "help",       "play",      "vplay",     "pause",
            "resume",     "skip",       "stop",      "playforce", "queue",
            "autoplay",   "language",   "thumbnail", "effects",   "pcreate",
            "padd",       "pview",      "pplay",     "premove",   "pdelete",
            "addchannel", "delchannel", "cplay",     "cvplay",    "ping"})
        commands.push_back(
            {{"command", c}, {"description", "Shizu Music • " + c}});
      app.call("setMyCommands", {{"commands", commands}});
    } catch (...) {
      std::cerr << "Command menu unavailable\n";
    }
    std::cout << "ShizuMusic [CppGram 2.0.0 · 20261231] running as @" << app.username << std::endl;
    Id offset = 0;
    int failures = 0;
    bool fatal = false;
    auto retry = [&](PollRetry action, int code = 0) {
      std::cerr << "getUpdates";
      if (code) std::cerr << " API " << code;
      std::cerr << " — " << action.reason;
      if (action.fatal) {
        std::cerr << "\n";
        fatal = true;
        done = 1;
        return;
      }
      std::cerr << ". Retry in " << action.seconds << "s\n";
      for (int left = action.seconds; left > 0 && !done; --left)
        std::this_thread::sleep_for(1s);
    };
    while (!done) {
      app.retry_deletes();
      app.drain();
      app.monitor();
      app.update_panels();
      try {
        app.cleanup();
        app.prefetch();
      } catch (const std::exception&) {
        std::cerr << "Cache cleanup failed\n";
      }
      J batch;
      try {
        batch = app.call(
            "getUpdates",
            {{"offset", offset},
             {"timeout", app.rooms.empty() ? 2 : 1},
             {"allowed_updates", J::array({"message", "callback_query"})}});
        if (failures)
          std::cerr << "getUpdates recovered after " << failures
                    << " failed attempt(s)\n";
        failures = 0;
      } catch (const cppgram::botapi105::ApiError& e) {
        retry(poll_retry(++failures, &e), e.code());
        continue;
      } catch (const cppgram::botapi105::TransportError& e) {
        auto action = poll_retry(++failures);
        // The bundled curl transport reports fixed error strings without
        // request URLs.
        std::string reason = e.what();
        if (reason.starts_with("request failed: ") ||
            reason.starts_with(
                "the Bot API returned a non-JSON response, HTTP ") ||
            reason == "response exceeds the configured size limit")
          action.reason = reason;
        retry(action);
        continue;
      } catch (const std::exception&) {
        auto action = poll_retry(++failures);
        action.reason = "unexpected API response";
        retry(action);
        continue;
      }
      for (auto& u : batch) {
        offset = u.at("update_id").get<Id>() + 1;
        J m;
        try {
          if (u.contains("callback_query")) {
            auto& cb = u.at("callback_query");
            try {
              app.call("answerCallbackQuery",
                       {{"callback_query_id", cb.at("id")}});
            } catch (const cppgram::botapi105::ApiError& e) {
              if (e.code() != 400) throw;
              std::cerr << "Callback acknowledgement expired\n";
            }
            m = cb.at("message");
            m["from"] = cb.at("from");
            m["text"] = "/" + cb.value("data", "");
            m["panel_action"] = true;
          } else if (u.contains("message"))
            m = u.at("message");
          else
            continue;
          app.handle(m);
        } catch (const std::exception& e) {
          try {
            app.report_failure(m.at("chat").at("id"), e);
          } catch (...) {
          }
        }
      }
    }
    for (auto& [id, r] : app.rooms) app.voice->stop(id);
    return fatal ? 1 : 0;
  } catch (...) {
    std::cerr << "Startup failed. Check API_ID, API_HASH, BOT_TOKEN, OWNER_ID, "
                 "language files, storage and private CPPGRAM_SESSION.\n";
    return 1;
  }
}
