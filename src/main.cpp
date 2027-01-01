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
  if (fd < 0) { logs::write(logs::ERROR,"HTTP","Cannot create socket"); return; }
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) ||
      listen(fd, 8)) {
    logs::write(logs::ERROR,"HTTP","Cannot listen on PORT " + to_string(port));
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
  string stage = "Startup";
  try {
    std::signal(SIGTERM, quit);
    std::signal(SIGINT, quit);
    fs::create_directories("data");
    logs::write(logs::INFO,stage,"Starting ShizuMusic · CppGram 2.0.0");
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) {
      logs::write(logs::ERROR,stage,"curl initialization failed");
      return 1;
    }
    stage = "Telegram authentication (check BOT_TOKEN)";
    auto base_url = render_host::base_url();
    auto opt = telegram_config(env("BOT_TOKEN"));
    Api api(opt, std::make_shared<shizu::TelegramHttp>());
    auto me = api.call("getMe", J::object(), {});
    logs::write(logs::INFO,"Telegram","Bot authenticated @" + me.at("username").get<string>());
    bool mongo = !env("MONGO_DB_URL").empty();
    stage = mongo ? "MongoDB (check URI, network and permissions)" : "Local storage";
    logs::write(logs::INFO,"Storage",mongo ? "Connecting to MongoDB" : "Loading data/state.json");
    Store db("data/state.json");
    logs::write(logs::INFO,"Storage",mongo ? "MongoDB connected and data loaded" : "Local JSON ready");
    stage = "Owner configuration (check OWNER_ID)";
    Id owner = number(env("OWNER_ID"));
    stage = "Assistant (check API_ID, API_HASH and user session)";
    logs::write(logs::INFO,"Assistant","Connecting signed-in user");
    auto voice = connect_voice();
    logs::write(logs::INFO,"Voice","Assistant connected and NTgCalls initialized");
    stage = "Language loading";
    Music app(api, db, owner, me.at("username"), std::move(voice));
    stage = "HTTP configuration (check PORT)";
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
      logs::write(logs::INFO,"Telegram","Bot commands registered");
    } catch (const std::exception& e) {
      logs::write(logs::WARNING,"Command menu",logs::reason(e));
    }
    stage = "Polling";
    logs::write(logs::INFO,"Telegram","ShizuMusic running as @" + app.username);
    bool announced = false;
    Id offset = 0;
    int failures = 0;
    bool fatal = false;
    auto retry = [&](PollRetry action, int code = 0) {
      string detail = (code ? "API " + to_string(code) + " " : "") + action.reason;
      if (action.fatal) {
        logs::write(logs::ERROR,"Polling",detail);
        fatal = true;
        done = 1;
        return;
      }
      logs::write(logs::WARNING,"Polling",detail + ". Retry in " + to_string(action.seconds) + "s");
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
        if (failures) logs::write(logs::INFO,"Polling","Connection restored");
        if (!announced) {
          announced = true;
          app.announce();
        }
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
          if (!m.contains("chat") || !m["chat"].contains("id")) {
            app.log_failure("Update", e);
            continue;
          }
          try {
            app.report_failure(m.at("chat").at("id"), e);
          } catch (const std::exception& failure) {
            logs::write(logs::WARNING,"Error reply",logs::reason(failure));
          }
        }
      }
    }
    for (auto& [id, r] : app.rooms) app.voice->stop(id);
    logs::write(logs::INFO,"Shutdown","ShizuMusic stopped");
    return fatal ? 1 : 0;
  } catch (const std::exception& e) {
    logs::write(logs::ERROR,stage,logs::reason(e));
    return 1;
  } catch (...) {
    logs::write(logs::ERROR,stage,"Unexpected fatal error");
    return 1;
  }
}
