#pragma once
#include <atomic>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <set>

#include "animated_menu.hpp"
#include "autoplay.hpp"
#include "cppgram/botapi105/client.h"
#include "rich.hpp"
#include "store.hpp"
#include "diagnostics.hpp"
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
  string art, pic;
  J archived;
  Id panel_chat = 0;
  J buttons;
  steady_clock::time_point refresh{};
  std::deque<J> songs;
  // Positions stay stable across push_front (force play) and pop_front.
  // Message references never enter saved playlists or database records.
  Id front_slot = 0;
  std::map<Id, std::vector<std::pair<Id, Id>>> receipts;
  void remember_notice(size_t index, Id chat, const J& response) {
    auto message = response.value("message_id", Id{0});
    if (message > 0 && index < songs.size())
      receipts[front_slot + static_cast<Id>(index)].emplace_back(chat, message);
  }
  autoplay::Queue mix;
  Source src;
  bool paused = false;
  steady_clock::time_point since = steady_clock::now();
  Id last_tick = -1;
  int missed = 0;
  bool recovered = false, muted = false;
  steady_clock::time_point check_at{}, remote_at{}, progress_at{};
  void reset_clock() {
    check_at = steady_clock::now() + 4s;
    remote_at = steady_clock::now() + 10s;
    last_tick = -1;
    progress_at = steady_clock::now();
    missed = 0;
    muted = false;
  }
  int position() const {
    return src.offset +
           (paused ? 0
                   : int(duration<double>(steady_clock::now() - since).count() *
                         src.speed));
  }
};
struct Music {
  AnimatedMenu animation;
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
    for (string lang : {"en", "hi", "pa"}) {
      auto path = "lang/" + lang + ".json";
      std::ifstream file(path);
      if (file) languages[lang] = J::parse(file, nullptr, false);
      if (!languages[lang].is_object()) {
        logs::write(logs::ERROR, "Languages", "Missing or invalid " + path);
        throw std::runtime_error("language");
      }
      logs::write(logs::INFO, "Languages", "Loaded " + path);
    }
    voice->ended = [this](Id id, bool lost) {
      std::lock_guard guard(lock);
      events.emplace_back(id, lost);
    };
  }
  J call(const char* method, J params) { return api.call(method, params, {}); }
  bool mongo_storage = !env("MONGO_DB_URL").empty();
  steady_clock::time_point next_alert{};
  bool notify_logger(const string& text) {
    string dest = env("LOGGER_ID");
    if (dest.empty()) return false;
    try {
      if (dest.starts_with("https://t.me/")) dest = "@" + dest.substr(13);
      J target = dest.starts_with("@") ? J(dest) : J(number(dest));
      call("sendMessage", {{"chat_id", target}, {"text", text}});
      return true;
    } catch (const std::exception& e) {
      logs::write(logs::WARNING, "Logger", "Check LOGGER_ID, membership and send permissions. " + logs::reason(e));
      return false;
    }
  }
  void announce() {
    if (env("LOGGER_ID").empty()) {
      logs::write(logs::INFO, "Logger", "LOGGER_ID unset. Group notifications disabled.");
      return;
    }
    string storage = !mongo_storage ? "Local JSON" : "MongoDB connected";
    if (notify_logger("✅ ShizuMusic started\nBot @" + username +
        "\nStorage · " + storage + "\nLanguages · English, Hindi, Punjabi\nAssistant and NTgCalls ready"))
      logs::write(logs::INFO, "Logger", "Startup message delivered.");
  }
  void log_failure(const string& phase, const std::exception& e) {
    string detail = phase + " | " + logs::reason(e);
    logs::write(logs::ERROR, "ShizuMusic", detail);
    auto now = steady_clock::now();
    auto api_error = dynamic_cast<const cppgram::botapi105::ApiError*>(&e);
    if (now < next_alert || env("LOGGER_ID").empty() || !db.value("logger",true) ||
        (api_error && api_error->code()==429) ||
        dynamic_cast<const cppgram::botapi105::TransportError*>(&e)) return;
    next_alert = now + 30s;
    notify_logger("⚠️ @" + username + " · " + detail);
  }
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
  J send(J id, string text, J rows = nullptr, string pic = "",
         J body = nullptr) {
    if (env("RICH_MESSAGES", "true") != "false") {
      for (int variant = 0; variant < 3; variant++) {
        if (variant == 2 && pic.empty()) break;
        bool icons = variant == 0 && env("CUSTOM_EMOJI", "true") != "false";
        if (variant == 0 && !icons) continue;
        try {
          auto sent = call("sendRichMessage",
                           {{"chat_id", id},
                            {"rich_message",
                             rich::document(text, rows, variant == 2 ? "" : pic,
                                            icons, body)}});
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
  static string track_name(const J& t) {
    string title = t.value("title", "Track");
    if (valid(t.value("id", ""))) {
      auto cut = title.find(" || ");
      if (cut != string::npos && cut > 0) {
        auto next = title.find(" || ", cut + 4);
        if (next != string::npos) title.resize(next);
        title.replace(cut, 4, " — ");
      }
    }
    return title;
  }
  J track_rows(Id chat, const J& t) {
    auto label = [&](string k) { return tr(chat, k); };
    auto title = track_name(t);
    int seconds = t.value("duration", 0);
    string length = seconds > 0 ? to_string(seconds / 60) +
                                      (seconds % 60 < 10 ? ":0" : ":") +
                                      to_string(seconds % 60)
                                : "—";
    J cells = J::array({rich::pair_row(label("kv_title"), title),
                        rich::pair_row(label("kv_duration"), length)});
    if (t.contains("requester"))
      cells.push_back(rich::pair_row(label("kv_by"), t.at("requester")));
    return cells;
  }
  J player_body(RoomState& r) {
    auto& t = r.songs.front();
    auto label = [&](string k) { return tr(r.origin, k); };
    auto cells = track_rows(r.origin, t);
    string mode = r.paused ? "⏸ " : "▶ ";
    mode += t.value("video", false) ? label("kv_video") : "Audio";
    if (r.songs.size() > 1)
      mode += "  •  " + to_string(r.songs.size()) + " " + label("kv_songs");
    cells.push_back(rich::pair_row(label("kv_mode"), mode));
    return J::array({rich::heading(label("now_playing_title")), nullptr,
                     rich::table(cells)});
  }
  static string summary(const J& body) {
    string out = body.at(0).at("text");
    for (auto& block : body)
      if (block.contains("cells"))
        for (auto& row : block.at("cells"))
          out += "\n" + row.at(0).at("text").get<string>() + " · " +
                 row.at(1).at("text").get<string>();
    return out;
  }
  string card(RoomState& r) { return summary(player_body(r)); }
  // Reuse the loading bubble, including on clients that retain deleted
  // messages.
  J finish_status(Id chat, Id* loading, J body, J rows = nullptr,
                  string pic = "") {
    if (loading && *loading) {
      bool icons = env("CUSTOM_EMOJI", "true") != "false";
      try {
        call("editMessageText",
             {{"chat_id", chat},
              {"message_id", *loading},
              {"rich_message", rich::document("", rows, pic, icons, body)}});
        Id message = *loading;
        *loading = 0;
        return {{"message_id", message},
                {"_rich", true},
                {"_icons", icons},
                {"_pic", pic}};
      } catch (const cppgram::botapi105::ApiError& e) {
        if (e.code() != 400 && e.code() != 404) throw;
      }
    }
    return send(chat, summary(body), rows, pic, body);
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
          p["rich_message"] = rich::document(card(r), r.buttons, r.pic, r.icons,
                                             player_body(r));
          call("editMessageText", p);
        } else {
          p[r.photo ? "caption" : "text"] = card(r);
          p["reply_markup"] = {{"inline_keyboard", rich::simple(r.buttons)}};
          call(r.photo ? "editMessageCaption" : "editMessageText", p);
        }
      } catch (const std::exception& e) {
        logs::write(logs::WARNING,"Player update",logs::reason(e));
      }
    }
  }
  struct DeleteJob {
    Id chat;
    std::vector<Id> ids;
    string kind;
    unsigned attempt = 0;
  };
  std::multimap<steady_clock::time_point, DeleteJob> pending_deletes;
  bool remove_ids(DeleteJob job) {
    auto log = [&]() -> std::ostream& {
      return std::cerr << "[cleanup] " << job.kind << " id=" << job.ids.front()
                       << " count=" << job.ids.size() << " ";
    };
    int wait = 1 << job.attempt;
    try {
      J result = job.ids.size() == 1
        ? call("deleteMessage", {{"chat_id", job.chat}, {"message_id", job.ids.front()}})
        : call("deleteMessages", {{"chat_id", job.chat}, {"message_ids", job.ids}});
      if (result == true) {
        log() << "Telegram OK\n";
        return true;
      }
      log() << "unexpected result";
    } catch (const cppgram::botapi105::ApiError& e) {
      if (e.description().find("message to delete not found") != string::npos) {
        log() << "already absent\n";
        return true;
      }
      log() << "API " << e.code();
      if (e.code() == 429)
        wait = std::max(wait, e.retry_after().value_or(5));
      else if (e.code() < 500 && e.code() != 408) {
        if (job.ids.size() > 1 && e.code() == 400 && pending_deletes.size()+job.ids.size() <= 512) {
          std::cerr << " retry individually\n";
          for (Id id : job.ids)
            pending_deletes.emplace(steady_clock::now(), DeleteJob{job.chat,{id},job.kind});
        } else {
          std::cerr << (job.chat < 0 ? " check Delete Messages permission and message age\n"
                                     : " check chat access and message age\n");
        }
        return false;
      }
    } catch (...) {
      log() << "transport failure";
    }
    if (job.attempt >= 3 || pending_deletes.size() >= 512) {
      std::cerr << " retry limit reached\n";
      return false;
    }
    ++job.attempt;
    pending_deletes.emplace(steady_clock::now() + std::chrono::seconds(wait), std::move(job));
    std::cerr << " retry in " << wait << "s\n";
    return false;
  }
  void retry_deletes(steady_clock::time_point now = steady_clock::now()) {
    for (int i=0; i<3 && !pending_deletes.empty() && pending_deletes.begin()->first <= now; ++i) {
      auto node = pending_deletes.extract(pending_deletes.begin());
      remove_ids(std::move(node.mapped()));
    }
  }
  bool erase_message(Id chat, Id message, const char* kind="processing") noexcept {
    if (!chat || message <= 0) return false;
    try { return remove_ids({chat,{message},kind}); }
    catch (...) { std::cerr << "[cleanup] cannot schedule delete\n"; return false; }
  }
  void clear_notices(RoomState& r, bool all) {
    std::map<Id, std::vector<Id>> groups;
    for (auto it = r.receipts.begin(); it != r.receipts.end();) {
      if (!all && it->first > r.front_slot) break;
      for (auto [chat, message] : it->second) groups[chat].push_back(message);
      it = r.receipts.erase(it);
    }
    for (auto& [chat, ids] : groups) {
      for (size_t i=0; i<ids.size(); i+=100) {
        auto end = ids.begin() + std::min(ids.size(), i+100);
        remove_ids({chat, std::vector<Id>(ids.begin()+i,end), "queue"});
      }
    }
  }
  void retire(RoomState& r) {
    if (!r.panel) return;
    if (erase_message(r.panel_chat, r.panel, "player")) {
      r.panel = 0;
      return;
    }
    // If deletion is denied, still disable stale playback controls.
    try {
      if (r.rich)
        call("editMessageText",
             {{"chat_id", r.panel_chat},
              {"message_id", r.panel},
              {"rich_message",
               rich::document("", nullptr, r.pic, false, r.archived)}});
      else
        call("editMessageReplyMarkup",
             {{"chat_id", r.panel_chat},
              {"message_id", r.panel},
              {"reply_markup", {{"inline_keyboard", J::array()}}}});
    } catch (const std::exception& e) {
        logs::write(logs::WARNING,"Panel cleanup",logs::reason(e));
    }
    r.panel = 0;
  }
  void close(Id id) {
    if (rooms.contains(id)) {
      auto& room = rooms.at(id);
      retire(room);
      clear_notices(room, true);
    }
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
    } catch (const std::exception& e) {
        logs::write(logs::WARNING,"Autoplay",logs::reason(e));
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
      } catch (const std::exception& e) {
        logs::write(logs::WARNING,"Prefetch",logs::reason(e));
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
      if (r.songs.size() > 2 && schedule(r.songs[2])) return;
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
  void skipped(Id chat, const string& previous, const J* current) {
    auto label = [&](string k) { return tr(chat, k); };
    J rows = J::array({rich::pair_row(label("kv_skipped"), previous)});
    if (current)
      rows.push_back(
          rich::pair_row(label("kv_now_playing"), track_name(*current)));
    J body = J::array(
        {rich::heading(label("skip_skipped_title")), rich::table(rows)});
    string text = summary(body);
    if (!current) {
      body.push_back(rich::quote(label("skip_queue_empty_note")));
      text += "\n" + label("skip_queue_empty_note");
    }
    try {
      send(chat, text, nullptr, "", body);
    } catch (...) {
      std::cerr << "Skip notice unavailable\n";
    }
  }
  void play(Id id, int pos = 0, bool new_track = true, Id* loading = nullptr,
            string previous = "") {
    auto& r = rooms.at(id);
    auto& t = r.songs.front();
    auto& s = settings(id);
    auto start = steady_clock::now();
    std::future<string> first;
    if (r.src.path.empty() && !t.contains("path") &&
        (!pending.valid() || pending_key != cache_key(t)))
      first = std::async(std::launch::async, download, t);
    Source src{"", t.value("video", false), pos};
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
        } catch (const std::exception& e) {
          logs::write(logs::WARNING,"Assistant invite",logs::reason(e));
        }
      }
    }
    src.path = first.valid() ? first.get() : local_media(t);
    auto ready = steady_clock::now();
    voice->play(id, src, name, invite);
    r.since = steady_clock::now();
    r.reset_clock();
    r.recovered = false;
    std::ostringstream timing;
    timing << "Media + chat "
              << duration_cast<milliseconds>(ready - start).count()
              << " ms, voice "
              << duration_cast<milliseconds>(r.since - ready).count()
              << " ms";
    logs::write(logs::INFO,"Playback",timing.str());
    if (new_track) {
      s["plays"] = s.value("plays", Id{}) + 1;
      db["plays"] = db.value("plays", Id{}) + 1;
      try {
        store.save();
      } catch (const std::exception& e) {
        logs::write(logs::ERROR,"Playback storage",logs::reason(e));
      }
    }
    const string video_id = t.value("id", "");
    if (new_track && !t.value("recommended", false) && video_id != r.mix.seed)
      r.mix.reset();
    r.mix.remember(video_id);
    r.src = src;
    r.paused = false;
    J kb = controls(id, r);
    retire(r);
    clear_notices(r, false);
    if (!previous.empty()) skipped(r.origin, previous, &t);
    r.art = valid(t.value("id", "")) ? "https://i.ytimg.com/vi/" +
                                           t.value("id", "") + "/hqdefault.jpg"
                                     : "";
    string pic = s.value("thumb", true) ? r.art : "";

    try {
      auto panel = finish_status(r.origin, loading, player_body(r), kb, pic);
      r.panel_chat = r.origin;
      r.archived = J::array({rich::heading(tr(r.origin, "kv_song")), nullptr,
                             rich::table(track_rows(r.origin, t))});
      r.rich = panel.value("_rich", false);
      r.icons = panel.value("_icons", false);
      r.pic = panel.value("_pic", "");
      if (r.rich && !pic.empty() && r.pic.empty()) r.art.clear();
      r.photo = panel.contains("photo");
      r.panel = panel.value("message_id", Id{0});
      r.buttons = kb;
      r.refresh = steady_clock::now() + 15s;
    } catch (const std::exception& e) {
      log_failure("Player message", e);
    }
  }
  void next(Id id, bool manual = false) {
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
    ++r.front_slot;
    if (r.songs.empty()) {
      auto chat = r.origin;
      close(id);
      if (manual) skipped(chat, track_name(last), nullptr);
      return;
    }
    try {
      play(id, 0, true, nullptr, manual ? track_name(last) : "");
    } catch (...) {
      close(id);
      throw;
    }
  }
  // Check capture progress independently of the UI clock. A participant
  // lookup also catches a lost Telegram source while local FFmpeg still runs.
  void monitor(steady_clock::time_point now = steady_clock::now()) {
    for (auto it = rooms.begin(); it != rooms.end();) {
      auto& [id, r] = *it++;
      if (r.paused || r.songs.empty() || now < r.check_at) continue;
      r.check_at = now + 4s;
      Id tick = -1;
      try {
        tick = voice->clock(id);
      } catch (...) {
        std::cerr << "[voice] capture clock unavailable\n";
      }
      if (tick >= 0 && tick != r.last_tick) {
        r.last_tick = tick;
        r.progress_at = now;
      }
      if (now >= r.remote_at) {
        r.remote_at = now + 25s;
        VoiceHealth state = VoiceHealth::unknown;
        try {
          state = voice->health(id);
        } catch (...) {
          std::cerr << "[voice] participant check unavailable\n";
        }
        if (state == VoiceHealth::missing) {
          ++r.missed;
          r.remote_at = now + 5s;
        } else if (state != VoiceHealth::unknown) {
          r.missed = 0;
          if (state == VoiceHealth::muted && !r.muted) {
            std::cerr << "[voice] assistant muted by Telegram\n";
            try {
              send(r.origin, tr(r.origin, "ui_voice"));
            } catch (...) {
            }
          }
          r.muted = state == VoiceHealth::muted;
        }
      }
      bool stalled =
          r.last_tick >= 0 && tick >= 0 && now - r.progress_at >= 12s;
      if (r.muted || (!stalled && r.missed < 2)) continue;
      Id chat = r.origin, room = id;
      try {
        if (r.recovered) throw std::runtime_error("no active call");
        auto src = r.src;
        auto pos = r.position();
        int duration = r.songs.front().value("duration", 0);
        if (stalled)
          pos = std::max(
              src.offset,
              pos - int(std::chrono::duration<double>(now - r.progress_at)
                            .count() *
                        src.speed));
        if (duration > 0) pos = std::min(duration - 1, pos);
        src.offset = pos;
        std::cerr << "[voice] "
                  << (stalled ? "capture stalled" : "source missing")
                  << ", rejoining at " << pos << "s\n";
        voice->recover(id, src);
        r.src = src;
        r.since = steady_clock::now();
        r.reset_clock();
        r.recovered = true;
        r.refresh = r.since;
      } catch (const std::exception& e) {
        close(room);
        try {
          report_failure(chat, e, "playback");
        } catch (...) {
        }
      }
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
            logs::write(logs::ERROR,"Voice","NTgCalls connection lost");
            close(id);
            send(chat,
                 tr(chat, "vc_ended_title") + "\n" + tr(chat, "vc_ended_note"));
          } else
            next(id);
        } catch (const std::exception& e) {
          close(id);
          try {
            report_failure(chat, e, "playback");
          } catch (...) {
          }
        }
      }
  }
  void enqueue(Id id, Id chat, J track, bool force, Id* loading = nullptr) {
    auto& r = rooms[id];
    if (r.songs.size() >= 20) {
      send(chat, "Queue limit is 20.");
      return;
    }
    bool start = r.songs.empty() || force;

    if (start) {
      Id prior_origin = r.origin;
      r.origin = chat;
      r.songs.push_front(track);
      --r.front_slot;
      try {
        play(id, 0, true, loading);
      } catch (...) {
        r.songs.pop_front();
        ++r.front_slot;
        r.origin = prior_origin;
        if (r.songs.empty()) close(id);
        throw;
      }
    } else {
      r.songs.push_back(track);
      auto rows = track_rows(chat, track);
      rows.push_back(rich::pair_row(tr(chat, "kv_pos"),
                                    "#" + to_string(r.songs.size() - 1)));
      auto body = J::array({rich::heading(tr(chat, "play_added_queue_title")),
                            rich::table(rows)});
      auto receipt = send(chat, summary(body), nullptr, "", body);
      r.remember_notice(r.songs.size() - 1, chat, receipt);
      if (loading && *loading) {
        erase_message(chat, *loading);
        *loading = 0;
      }
    }
  }
  void report_failure(Id chat, const std::exception& e,
                      string phase = "request", Id* loading = nullptr) {
    const string original_phase = phase;
    string reason = e.what(), title = "generic_error_title", hint = "retry";
    if (reason == "assistant needs group access" ||
        reason == "channel mismatch") {
      phase = "assistant";
      hint = "access";
    } else if (reason == "no active call" ||
               reason.find("GROUPCALL_") != string::npos ||
               reason.find("CHAT_ADMIN_REQUIRED") != string::npos) {
      phase = "voice";
      title = "vc_start_failed_title";
      hint = "voice";
    } else if (reason == "duration") {
      hint = "length";
    } else if (dynamic_cast<const cppgram::botapi105::TransportError*>(&e)) {
      phase = "connection";
    } else if (dynamic_cast<const cppgram::botapi105::ApiError*>(&e)) {
      phase = "connection";
    } else if (phase == "search" || reason == "bad query" ||
               reason == "playlist unavailable") {
      title = "play_search_failed_title";
      hint = "search";
    } else if (phase == "download" || reason == "download" ||
               reason == "media tool" || reason == "HTTP failed" ||
               reason == "media limit") {
      phase = "download";
      hint = "download";
    }
    log_failure(original_phase == phase ? phase : original_phase + "/" + phase, e);
    auto label = phase == "assistant"    ? "help_btn_assistant"
                 : phase == "voice"      ? "ui_playback"
                 : phase == "connection" ? "ui_connection"
                 : phase == "playback"   ? "ui_playback"
                                         : "ui_request";
    auto help =
        hint == "access" || hint == "voice" ? "help help_assistant" : "help";
    auto rows =
        J::array({J::array({btn(tr(chat, "btn_help"), help)}),
                  J::array({rich::button(tr(chat, "btn_close"), "closehelp",
                                         "5778527486270770928", "danger")})});
    auto note = tr(chat, "ui_" + hint);
    J body = J::array(
        {rich::heading(tr(chat, title)),
         rich::table(J::array({rich::pair_row(tr(chat, label), note)}))});
    finish_status(chat, loading, body, rows);
  }
  void handle(J m);
};
