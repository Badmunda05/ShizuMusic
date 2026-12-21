#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <csignal>

#include "music.hpp"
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
          "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 2\r\n\r\nOK";
      send(sock, response.data(), response.size(), MSG_NOSIGNAL);
    }
    close(sock);
  }
  close(fd);
}
int main() {
  umask(0077);
  try {
    std::signal(SIGTERM, quit);
    std::signal(SIGINT, quit);
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) return 1;
    cppgram::botapi105::ClientConfig opt;
    opt.token = env("BOT_TOKEN");
    Api api(opt);
    auto me = api.call("getMe", J::object(), {});
    Store db("data/state.json");
    Music app(api, db, number(env("OWNER_ID")), me.at("username"),
              connect_voice());
    for (const char* key : {"STRING_SESSION", "BOT_TOKEN", "API_HASH", "MONGO_DB_URL"})
      unsetenv(key);
    std::jthread server(health, stoi(env("PORT", "10000")));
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
    std::cout << "ShizuMusic running as @" << app.username << std::endl;
    Id offset = 0;
    while (!done) {
      app.drain();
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
             {"timeout", 2},
             {"allowed_updates", J::array({"message", "callback_query"})}});
      } catch (...) {
        std::cerr << "Polling failed. Check token, webhook and network.\n";
        std::this_thread::sleep_for(3s);
        continue;
      }
      for (auto& u : batch) {
        offset = u.at("update_id").get<Id>() + 1;
        J m;
        try {
          if (u.contains("callback_query")) {
            auto& cb = u.at("callback_query");
            app.call("answerCallbackQuery",
                     {{"callback_query_id", cb.at("id")}});
            m = cb.at("message");
            m["from"] = cb.at("from");
            m["text"] = "/" + cb.value("data", "");
            m["panel_action"] = true;
          } else if (u.contains("message"))
            m = u.at("message");
          else
            continue;
          app.handle(m);
        } catch (...) {
          try {
            app.send(m.at("chat").at("id"),
                     "Request failed. Check /help, assistant membership, voice "
                     "chat permissions and media availability.");
          } catch (...) {
          }
        }
      }
    }
    for (auto& [id, r] : app.rooms) app.voice->stop(id);
    return 0;
  } catch (...) {
    std::cerr << "Startup failed. Check API_ID, API_HASH, BOT_TOKEN, OWNER_ID, "
                 "language files, storage and private CPPGRAM_SESSION.\n";
    return 1;
  }
}
