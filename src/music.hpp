#pragma once
#include <atomic>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <set>

#include "autoplay.hpp"
#include "cppgram/botapi105/client.h"
#include "rich.hpp"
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
  return rich::button(title, val, "5222108309795908493",
                      val == "help" ? "success" : "primary");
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
  bool photo = false, rich = false, icons = false;
  string art, pic, label;
  J buttons;
  steady_clock::time_point refresh{};
  std::deque<J> songs;
  autoplay::Queue mix;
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
  // Retry only explicit API rejections. A transport timeout may follow a
  // successful delivery, so repeating it could duplicate the message.
  J send(Id id, string text, J rows = nullptr, string pic = "") {
    if (env("RICH_MESSAGES", "true") != "false") {
      for (int variant = 0; variant < 3; variant++) {
        if (variant == 2 && pic.empty()) break;
        bool icons = variant == 0 && env("CUSTOM_EMOJI", "true") != "false";
        if (variant == 0 && !icons) continue;
        try {
          auto sent = call(
              "sendRichMessage",
              {{"chat_id", id},
               {"rich_message",
                rich::document(text, rows, variant == 2 ? "" : pic, icons)}});
          sent["_rich"] = true;
          sent["_icons"] = icons;
          sent["_pic"] = variant == 2 ? "" : pic;
          return sent;
        } catch (const cppgram::botapi105::ApiError& e) {
          if (e.code() == 404) break;
          if (e.code() != 400) throw;
        }
      }
    }
    J p = {{"chat_id", id}, {"text", text}};
    if (rows.is_array())
      p["reply_markup"] = {{"inline_keyboard", rich::simple(rows)}};
    if (!pic.empty() && text.size() < 950) {
      auto image = p;
      image.erase("text");
      image["caption"] = text;
      image["photo"] = pic;
      try {
        return call("sendPhoto", image);
      } catch (const cppgram::botapi105::ApiError& e) {
        if (e.code() != 400) throw;
      }
    }
    return call("sendMessage", p);
  }
  string progress(RoomState& r) {
    int total = r.songs.front().value("duration", 0), pos = r.position();
    if (total <= 0) return "N/A";
    pos = std::clamp(pos, 0, total);
    int percent = 100 * pos / total;
    int mark = percent > 95 ? 9 : std::clamp((percent - 1) / 10, 0, 8);
    auto clock = [](int n) {
      return to_string(n / 60) + ":" + (n % 60 < 10 ? "0" : "") +
             to_string(n % 60);
    };
    string bar = clock(pos) + " ";
    for (int i = 0; i < 10; i++) bar += i == mark ? "♡" : "—";
    return bar + " " + clock(total);
  }
  string card(RoomState& r) {
    auto& t = r.songs.front();
    string title = tr(r.origin, "now_playing_title");
    string out = title + "\n" + t.value("title", "Track") + "\n" +
                 (r.paused ? "⏸ " : "▶ ") +
                 (t.value("video", false) ? "Video" : "Audio") + " · " +
                 to_string(r.songs.size()) + " " + tr(r.origin, "kv_songs");
    if (t.contains("requester"))
      out += "\n" + tr(r.origin, "kv_by") + " · " + t.value("requester", "");
    return out;
  }
  J controls(Id id, RoomState& r) {
    auto& s = settings(id);
    const string prefix = id == r.origin ? "" : "c";
    auto b = [&](string text, string cmd, string icon, string style) {
      return rich::button(text, prefix + cmd, icon, style);
    };
    auto toggle = [&](bool on, string name, string cmd) {
      return b(tr(r.origin, "btn_" + name + (on ? "_on" : "_off")),
               cmd + " toggle",
               on ? "5219834485389927168" : "5407085262675138025",
               on ? "success" : "danger");
    };
    return J::array(
        {J::array({b(progress(r), "noop", "5933749305155260825",
                     rich::progress_style(
                         r.position(), r.songs.front().value("duration", 0)))}),
         J::array({b("ʀᴇsᴜᴍᴇ", "resume", "5926907555396718571", "success"),
                   b("ᴘᴀᴜsᴇ", "pause", "5407085262675138025", "primary"),
                   b("sᴋɪᴘ", "skip", "5926907555396718571", "success"),
                   b("ᴇɴᴅ", "stop", "5927022501606460935", "danger")}),
         J::array({toggle(s.value("auto", false), "autoplay", "autoplay"),
                   toggle(s.value("thumb", true), "thumb", "thumbnail")}),
         J::array({b("−10s", "seekback 10", "", "primary"),
                   b("Queue", "queue", "", "primary"),
                   b("+10s", "seek 10", "", "primary"),
                   b("Clear", "clear", "", "danger")}),
         J::array({b(tr(r.origin, "btn_close"), "hidepanel",
                     "5122933683820430249", "danger")})});
  }
  void update_panels() {
    for (auto& [id, r] : rooms) {
      if (!r.panel || r.refresh > steady_clock::now()) continue;
      r.refresh = steady_clock::now() + 15s;
      try {
        r.buttons = controls(id, r);
        J p = {{"chat_id", r.origin}, {"message_id", r.panel}};
        if (r.rich) {
          r.pic = settings(id).value("thumb", true) ? r.art : string{};
          p["rich_message"] =
              rich::document(card(r), r.buttons, r.pic, r.icons);
          call("editMessageText", p);
        } else {
          p[r.photo ? "caption" : "text"] = card(r);
          p["reply_markup"] = {{"inline_keyboard", rich::simple(r.buttons)}};
          call(r.photo ? "editMessageCaption" : "editMessageText", p);
        }
      } catch (const std::exception&) {
      }
    }
  }
  void retire(RoomState& r) {
    if (!r.panel) return;
    try {
      if (r.rich)
        call("editMessageText",
             {{"chat_id", r.origin},
              {"message_id", r.panel},
              {"rich_message", rich::document(r.label, nullptr, "", false)}});
      else
        call("editMessageReplyMarkup",
             {{"chat_id", r.origin},
              {"message_id", r.panel},
              {"reply_markup", {{"inline_keyboard", J::array()}}}});
    } catch (const std::exception&) {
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
  std::map<Id, autoplay::Job> mixers;
  size_t serial = 0;
  void fill(Id id) {
    auto& r = rooms.at(id);
    if (r.songs.empty() || !settings(id).value("auto", false) ||
        r.mix.ready.size() >= autoplay::capacity || mixers.contains(id) ||
        mixers.size() >= 4 || steady_clock::now() < r.mix.retry ||
        !valid(r.songs.front().value("id", "")))
      return;
    r.mix.version = ++serial;
    auto task =
        std::async(std::launch::async, autoplay::collect, r.songs.front(),
                   r.mix.seed, settings(id), r.mix.exclude(r.songs),
                   autoplay::capacity - r.mix.ready.size());
    mixers.emplace(id, autoplay::Job{r.mix.version, std::move(task)});
  }
  void harvest(Id id) {
    auto node = mixers.extract(id);
    if (node.empty()) return;
    auto& job = node.mapped();
    if (!rooms.contains(id)) return;
    auto& r = rooms.at(id);
    if (job.version != r.mix.version || !settings(id).value("auto", false))
      return;
    auto count = r.mix.ready.size();
    try {
      r.mix.add(r.songs, job.work.get());
    } catch (const std::exception&) {
    }
    if (count == r.mix.ready.size()) r.mix.retry = steady_clock::now() + 30s;
  }
  void prefetch() {
    for (auto i = mixers.begin(); i != mixers.end();) {
      auto curr = i++;
      if (curr->second.work.wait_for(0s) == std::future_status::ready)
        harvest(curr->first);
    }
    for (auto& [id, r] : rooms) fill(id);
    if (pending.valid()) {
      if (pending.wait_for(0s) != std::future_status::ready) return;
      try {
        pending.get();
      } catch (...) {
        retry_after = steady_clock::now() + 60s;
      }
    }
    if (steady_clock::now() < retry_after) return;
    auto schedule = [&](const J& t) {
      if (t.contains("path") || !valid(t.value("id", ""))) return false;
      auto path = fs::path("downloads") / cache_key(t);
      if (fs::is_regular_file(path) && fs::file_size(path) > 4096) return false;
      pending_key = cache_key(t);
      pending = std::async(std::launch::async, [t] { return download(t); });
      return true;
    };
    for (auto& [id, r] : rooms)
      if (r.songs.size() > 1 && schedule(r.songs[1])) return;
    for (auto& [id, r] : rooms)
      for (auto& t : r.mix.ready)
        if (schedule(t)) return;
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
  void play(Id id, int pos = 0, bool new_track = true) {
    auto& r = rooms.at(id);
    auto& t = r.songs.front();
    auto& s = settings(id);
    Source src{local_media(t), t.value("video", false), pos};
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
    if (new_track) {
      s["plays"] = s.value("plays", Id{}) + 1;
      db["plays"] = db.value("plays", Id{}) + 1;
      try {
        store.save();
      } catch (...) {
        std::cerr << "Could not persist playback count\n";
      }
    }
    const string video_id = t.value("id", "");
    if (new_track && !t.value("recommended", false) && video_id != r.mix.seed)
      r.mix.reset();
    r.mix.remember(video_id);
    r.src = src;
    r.since = steady_clock::now();
    r.paused = false;
    J kb = controls(id, r);
    retire(r);
    r.art = valid(t.value("id", "")) ? "https://i.ytimg.com/vi/" +
                                           t.value("id", "") + "/hqdefault.jpg"
                                     : "";
    string pic = s.value("thumb", true) ? r.art : "";
    r.label = t.value("title", "Track");
    try {
      auto panel = send(r.origin, card(r), kb, pic);
      r.rich = panel.value("_rich", false);
      r.icons = panel.value("_icons", false);
      r.pic = panel.value("_pic", "");
      if (r.rich && !pic.empty() && r.pic.empty()) r.art.clear();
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
    if (r.songs.size() == 1 && settings(id).value("auto", false) &&
        valid(last.value("id", ""))) {
      if (r.mix.ready.empty()) {
        fill(id);
        harvest(id);
      }
      while (!r.mix.ready.empty()) {
        auto pick = std::find_if(
            r.mix.ready.begin(), r.mix.ready.end(), [](const J& item) {
              std::error_code ec;
              auto path = fs::path("downloads") / cache_key(item);
              return fs::is_regular_file(path, ec) &&
                     fs::file_size(path, ec) > 4096 && !ec;
            });
        if (pick == r.mix.ready.end()) pick = r.mix.ready.begin();
        auto t = std::move(*pick);
        r.mix.ready.erase(pick);
        t["recommended"] = true;
        auto vid = t.at("id").get<string>();
        if (std::find(r.mix.history.begin(), r.mix.history.end(), vid) ==
            r.mix.history.end()) {
          r.songs.push_back(std::move(t));
          break;
        }
      }
    }
    r.songs.pop_front();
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
      for (auto& item : r.mix.ready)
        keep.insert("downloads/" + cache_key(item));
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
