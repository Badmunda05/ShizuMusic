#pragma once
#include <atomic>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <set>

#include "cppgram/botapi105/client.h"
#include "store.hpp"
using std::to_string;
using namespace std::string_literals;
using Api = cppgram::botapi105::Client;
inline string plain(string s) {
  static const std::regex html("<[^>]+>");
  s = std::regex_replace(s, html, "");
  for (auto [key, val] :
       {std::pair{"&lt;", "<"}, {"&gt;", ">"}, {"&amp;", "&"}})
    for (size_t pos = 0; (pos = s.find(key, pos)) != string::npos; pos++)
      s.replace(pos, strlen(key), val);
  return s;
}
inline string subst(string s, string key, string val) {
  auto i = s.find(key);
  if (i != string::npos) s.replace(i, key.size(), val);
  return s;
}
inline string tg(string s) {
  if (s.starts_with("https://")) return s;
  return "https://t.me/" + s.substr(s.starts_with("@"));
}
inline J btn(const string& title, const string& val) {
  return J{{"text", title},
           {val.starts_with("https://") ? "url" : "callback_data", val}};
}
inline std::pair<string, string> split(string s) {
  auto n = s.find_first_of(" \n\t");
  if (n == string::npos) return {s, ""};
  auto i = s.find_first_not_of(" \n\t", n);
  return {s.substr(0, n), i == string::npos ? "" : s.substr(i)};
}
inline Id number(string s) {
  size_t n = 0;
  Id v = stoll(s, &n);
  if (n != s.size()) throw std::invalid_argument("number");
  return v;
}
struct RoomState {
  Id origin = 0;
  Id panel = 0;
  bool photo = false;
  J buttons;
  steady_clock::time_point refresh{};
  std::deque<J> songs;
  Source src;
  bool paused = false;
  steady_clock::time_point since = steady_clock::now();
  int position() const {
    return src.offset +
           (paused ? 0
                   : int(duration<double>(steady_clock::now() - since).count() *
                         src.speed));
  }
};
struct Music {
  Api& api;
  Store& store;
  J& db;
  Id owner;
  string username;
  std::map<string, J> languages;
  std::map<Id, RoomState> rooms;
  std::mutex lock;
  std::deque<std::pair<Id, bool>> events;
  std::unique_ptr<Voice> voice;
  Music(Api& a, Store& st, Id o, string name, std::unique_ptr<Voice> v)
      : api(a),
        store(st),
        db(st.data),
        owner(o),
        username(name),
        voice(std::move(v)) {
    for (string lang : {"en", "hi", "pa"})
      std::ifstream("lang/" + lang + ".json") >> languages[lang];
    voice->ended = [this](Id id, bool lost) {
      std::lock_guard guard(lock);
      events.emplace_back(id, lost);
    };
  }
  J call(const char* method, J params) { return api.call(method, params, {}); }
  J& settings(Id id) {
    auto& s = db["chats"][to_string(id)];
    if (s.is_null()) s = J::object();
    return s;
  }
  string tr(Id id, string k) {
    auto& l = languages.at(settings(id).value("lang", "en"));
    return plain(l.value(k, languages.at("en").value(k, k)));
  }
  bool admin(Id id, Id user) {
    if (user == owner) return true;
    auto r = call("getChatMember", {{"chat_id", id}, {"user_id", user}});
    auto status = r.value("status", "");
    return status == "administrator" || status == "creator";
  }
  J send(Id id, string text, J rows = nullptr, string pic = "") {
    J p = {{"chat_id", id}, {"text", text}};
    if (rows.is_array()) p["reply_markup"] = {{"inline_keyboard", rows}};
    if (!pic.empty() &&
        std::count_if(text.begin(), text.end(), [](unsigned char c) {
          return (c & 0xc0) != 0x80;
        }) < 950) {
      auto image = p;
      image.erase("text");
      image["caption"] = text;
      image["photo"] = pic;
      try {
        return call("sendPhoto", image);
      } catch (...) {
      }
    }
    return call("sendMessage", p);
  }
  string card(RoomState& r) {
    auto& t = r.songs.front();
    int duration = t.value("duration", 0), pos = r.position();
    int mark = duration > 0 ? std::min(12, int(12.0 * pos / duration)) : 0;
    auto clock = [](int sec) {
      return to_string(sec / 60) + ":" + (sec % 60 < 10 ? "0" : "") +
             to_string(sec % 60);
    };
    string bar = r.paused ? "⏸ " : "▶ ";
    for (int i = 0; i <= 12; i++) bar += i == mark ? "●" : "─";
    return tr(r.origin, "now_playing_title") + "\n" +
           t.value("title", "Track") + "\n" + bar + "\n" + clock(pos) + " / " +
           clock(duration);
  }
  void update_panels() {
    for (auto& [id, r] : rooms) {
      if (!r.panel || r.refresh > steady_clock::now()) continue;
      r.refresh = steady_clock::now() + 15s;
      try {
        call(r.photo ? "editMessageCaption" : "editMessageText",
             {{"chat_id", r.origin},
              {"message_id", r.panel},
              {r.photo ? "caption" : "text", card(r)},
              {"reply_markup", {{"inline_keyboard", r.buttons}}}});
      } catch (...) {
      }
    }
  }
  void retire(RoomState& r) {
    if (!r.panel) return;
    try {
      call("editMessageReplyMarkup",
           {{"chat_id", r.origin},
            {"message_id", r.panel},
            {"reply_markup", {{"inline_keyboard", J::array()}}}});
    } catch (...) {
    }
    r.panel = 0;
  }
  void close(Id id) {
    if (rooms.contains(id)) retire(rooms.at(id));
    voice->stop(id);
    rooms.erase(id);
    std::lock_guard guard(lock);
    std::erase_if(events, [id](auto e) { return e.first == id; });
  }
  // Keep one lookahead download in flight across all rooms. Only the main
  // thread touches queues, and playback consumes the matching future once.
  std::future<string> pending;
  string pending_key;
  steady_clock::time_point retry_after{};
  static string cache_key(const J& t) {
    return t.value("id", "") + (t.value("video", false) ? ".mp4" : ".mp3");
  }
  void prefetch() {
    if (pending.valid()) {
      if (pending.wait_for(0s) != std::future_status::ready) return;
      try {
        pending.get();
      } catch (...) {
        retry_after = steady_clock::now() + 60s;
      }
    }
    if (steady_clock::now() < retry_after) return;
    for (const auto& [id, r] : rooms) {
      if (r.songs.size() < 2) continue;
      const auto& t = r.songs[1];
      if (t.contains("path") || !valid(t.value("id", ""))) continue;
      auto key = cache_key(t);
      auto path = fs::path("downloads") / key;
      if (fs::is_regular_file(path) && fs::file_size(path) > 4096) continue;
      pending_key = key;
      pending = std::async(std::launch::async, [t] { return download(t); });
      return;
    }
  }
  string local_media(const J& t) {
    if (t.contains("path")) return t.at("path");
    if (pending.valid() && pending_key == cache_key(t)) {
      try {
        return pending.get();
      } catch (...) {
        // Retry a failed speculative request once when playback needs it.
      }
    }
    return download(t);
  }
  void play(Id id, int pos = 0) {
    auto& r = rooms.at(id);
    auto& t = r.songs.front();
    auto& s = settings(id);
    Source src{local_media(t),
               t.value("video", false), pos};
    if (s.value("effects", true)) {
      src.bass = s.value("bass", 0);
      src.speed = s.value("speed", 1.0);
    }
    string name, invite;
    if (r.src.path.empty()) {
      auto chat = call("getChat", {{"chat_id", id}});
      name = chat.value("username", "");
      auto link = chat.value("invite_link", "");
      if (link.starts_with("https://t.me/+")) invite = link.substr(14);
      if (name.empty() && invite.empty() && chat.contains("type")) {
        try {
          auto tmp = call("createChatInviteLink",
                          {{"chat_id", id},
                           {"member_limit", 1},
                           {"expire_date", std::time(nullptr) + 120}});
          auto url = tmp.value("invite_link", "");
          if (url.starts_with("https://t.me/+")) invite = url.substr(14);
        } catch (...) {
        }
      }
    }
    voice->play(id, src, name, invite);
    if (pos == 0) {
      db["plays"] = db.value("plays", Id{}) + 1;
      try {
        store.save();
      } catch (...) {
        std::cerr << "Could not persist playback count\n";
      }
    }
    r.src = src;
    r.since = steady_clock::now();
    r.paused = false;
    string prefix = id == r.origin ? "" : "c";
    auto b = [&](string text, string cmd) { return btn(text, prefix + cmd); };
    J kb = J::array({J::array({b("⏸", "pause"), b("▶", "resume"),
                               b("⏭", "skip"), b("⏹", "stop")}),
                     J::array({b("−10s", "seekback 10"), b("Queue", "queue"),
                               b("+10s", "seek 10")})});
    string pic;
    if (s.value("thumb", true) && valid(t.value("id", "")))
      pic = "https://i.ytimg.com/vi/" + t.value("id", "") + "/hqdefault.jpg";
    kb.push_back(J::array({b("AutoPlay", "autoplay toggle"),
                           b("Thumbnail", "thumbnail toggle"),
                           b("Clear", "clear"), b("✕", "hidepanel")}));
    retire(r);
    try {
      auto panel = send(r.origin, card(r), kb, pic);
      r.photo = panel.contains("photo");
      r.panel = panel.value("message_id", Id{0});
      r.buttons = kb;
      r.refresh = steady_clock::now() + 15s;
    } catch (...) {
    }
  }
  void next(Id id) {
    auto& r = rooms.at(id);
    auto last = r.songs.front();
    r.songs.pop_front();
    auto& s = settings(id);
    if (r.songs.empty() && s.value("auto", false) &&
        valid(last.value("id", ""))) {
      try {
        auto vid = last.value("id", "");
        string query;
        if (!env("AUTOPLAY_API_KEY").empty()) {
          auto raw = http(env("AUTOPLAY_API_URL", "https://api.shrutibots.in") +
                          "/autoplay?video_id=" + vid +
                          "&api_key=" + env("AUTOPLAY_API_KEY"));
          auto reply = J::parse(raw);
          for (auto& t : reply.at("tracks")) {
            string k = t.value("video_id", "");
            if (valid(k) && k != vid) {
              query = "https://youtu.be/" + k;
              break;
            }
          }
        }
        if (query.empty())
          query = last.value("title", "") + " related music " +
                  s.value("mood", "") + " " + s.value("autolang", "");
        auto candidate = search(query, false);
        if (candidate.at("id") != vid) r.songs.push_back(candidate);
      } catch (...) {
      }
    }
    if (r.songs.empty()) {
      close(id);
      return;
    }
    try {
      play(id);
    } catch (...) {
      close(id);
      throw;
    }
  }
  void cleanup() {
    std::set<string> keep;
    for (auto& [id, r] : rooms) {
      keep.insert(r.src.path);
      for (auto& t : r.songs)
        keep.insert(t.value("path", "downloads/" + cache_key(t)));
    }
    if (!fs::is_directory("downloads")) return;
    for (auto& entry : fs::directory_iterator("downloads")) {
      auto path = entry.path();
      if (!entry.is_regular_file() || keep.contains(path.string())) continue;
      if (path.filename().string().starts_with("tg_") ||
          fs::file_time_type::clock::now() - entry.last_write_time() > 1h)
        fs::remove(path);
    }
  }
  void drain() {
    std::deque<std::pair<Id, bool>> todo;
    {
      std::lock_guard guard(lock);
      todo.swap(events);
    }
    std::set<Id> handled;
    for (auto [id, lost] : todo)
      if (rooms.contains(id) && handled.insert(id).second) {
        auto chat = rooms.at(id).origin;
        try {
          if (lost) {
            close(id);
            send(chat, tr(chat, "vc_ended_title"));
          } else
            next(id);
        } catch (...) {
          close(id);
        }
      }
  }
  void enqueue(Id id, Id chat, J track, bool force) {
    auto& r = rooms[id];
    if (r.songs.size() >= 20) {
      send(chat, "Queue limit is 20.");
      return;
    }
    bool start = r.songs.empty() || force;

    if (start) {
      r.origin = chat;
      r.songs.push_front(track);
      try {
        play(id);
      } catch (...) {
        r.songs.pop_front();
        if (r.songs.empty()) close(id);
        throw;
      }
    } else {
      r.songs.push_back(track);
      send(chat, tr(chat, "play_added_queue_title") + " #" +
                     to_string(r.songs.size()) + "\n" +
                     track.value("title", ""));
    }
  }
  void handle(J m);
};
