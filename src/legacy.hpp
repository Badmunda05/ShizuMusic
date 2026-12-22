#pragma once
#include "media_io.hpp"

// Convert records from the Python branch without importing paths, credentials,
// ephemeral playback state or arbitrary provider URLs.
inline void import_record(J& state, const string& name, const J& row) {
  if (name == "bot_settings") {
    if (row.at("_id") == "cppgram_counts")
      state["broadcasts"] = row.at("broadcasts");
    if (row.at("_id") == "logger")
      state["logger"] = row.at("enabled").get<bool>();
    return;
  }
  if (name == "playlists") {
    auto user = row.at("user_id").get<Id>();
    auto title = row.at("name").get<string>();
    if (user <= 0 || title.empty()) throw std::runtime_error("legacy playlist");
    auto& tracks = state["lists"][std::to_string(user)][title];
    tracks = J::array();
    static const std::regex url(
        R"((?:youtube\.com/(?:watch\?[^ ]*v=|shorts/|live/)|youtu\.be/)([\w-]{11}))");
    for (const auto& item : row.at("songs")) {
      string link = item.value("url", "");
      std::smatch m;
      int duration = item.value("duration_seconds", 0);
      if (duration <= 0 || duration > 1800 || !std::regex_search(link, m, url))
        throw std::runtime_error("unsupported legacy track");
      tracks.push_back({{"id", m[1].str()},
                        {"title", item.at("title").get<string>()},
                        {"duration", duration},
                        {"video", false},
                        {"url", link},
                        {"thumbnail", item.value("thumbnail", "")}});
    }
    return;
  }
  auto id = row.at("_id").get<Id>();
  auto key = std::to_string(id);
  if (name == "banned_chats") {
    state["banned"][key] = true;
    return;
  }
  if (name == "blocked_groups" || name == "blocked_users") {
    state["blocked"][key] = true;
    return;
  }
  if (name == "play_stats") {
    state["chats"][key]["plays"] = row.at("count");
    state["plays"] = state.value("plays", Id{}) + row.at("count").get<Id>();
    return;
  }
  auto& s = state["chats"][key];
  if (s.is_null()) s = J::object();
  if (name == "served_chats" || name == "served_users" || name == "broadcast")
    s["seen"] = true;
  if (name == "channel_links") {
    auto channel = row.at("channel_id").get<Id>();
    if (id >= 0 || channel >= 0) throw std::runtime_error("legacy channel");
    s["channel"] = channel;
  }
  if (name == "chat_lang") {
    string lang = row.at("lang");
    if (lang == "hi" || lang == "en" || lang == "pa") s["lang"] = lang;
  }
  if (name == "thumbnail_mode") s["thumb"] = row.at("enabled").get<bool>();
  if (name == "autoplay") {
    s["auto"] = row.value("enabled", false);
    s["autolang"] = row.value("lang", "auto");
    s["mood"] = row.value("mood", "any");
  }
  if (name == "chat_effects") {
    double speed = row.value("speed", 1.0);
    int bass = row.value("bass", 0);
    if (!(speed >= 0.25 && speed <= 4) || bass < 0 || bass > 20)
      throw std::runtime_error("legacy effects");
    s["speed"] = speed;
    s["bass"] = bass;
    s["effects"] = row.value("enabled", true);
  }
}

inline string playlist_key(string title) {
  for (char& c : title)
    if (c >= 'A' && c <= 'Z') c += ('a' - 'A');
  return title;
}
inline bool add_unique(J& list, const J& song) {
  if (list.size() >= 50 || !song.contains("id") || !valid(song.at("id")))
    return false;
  for (auto& item : list)
    if (item.at("id") == song.at("id")) return false;
  auto copy = song;
  copy.erase("path");
  copy.erase("requester");
  copy.erase("recommended");
  list.push_back(copy);
  return true;
}
using Records = std::map<std::pair<string, string>, J>;
inline Records python_records(const J& state) {
  Records rows;
  auto put = [&](const string& col, J id, J fields = J::object()) {
    fields["_id"] = id;
    rows[{col, id.dump()}] = std::move(fields);
  };
  if (state.contains("logger"))
    put("bot_settings", "logger", {{"enabled", state.at("logger")}});
  if (state.contains("broadcasts"))
    put("bot_settings", "cppgram_counts",
        {{"broadcasts", state.at("broadcasts")}});
  if (state.contains("blocked"))
    for (auto& [key, value] : state.at("blocked").items()) {
      auto id = std::stoll(key);
      if (value == true) put(id < 0 ? "blocked_groups" : "blocked_users", id);
    }
  if (state.contains("chats"))
    for (auto& [key, s] : state.at("chats").items()) {
      auto id = std::stoll(key);
      if (s.value("seen", false)) {
        put(id < 0 ? "served_chats" : "served_users", id);
        put("broadcast", id,
            {{"chat_id", id}, {"type", id < 0 ? "group" : "private"}});
      }
      if (s.contains("plays"))
        put("play_stats", id, {{"count", s.at("plays")}});
      if (s.contains("lang")) put("chat_lang", id, {{"lang", s.at("lang")}});
      if (s.contains("thumb"))
        put("thumbnail_mode", id, {{"enabled", s.at("thumb")}});
      if (s.contains("channel"))
        put("channel_links", id, {{"channel_id", s.at("channel")}});
      if (s.contains("effects") || s.contains("speed") || s.contains("bass"))
        put("chat_effects", id,
            {{"speed", s.value("speed", 1.0)},
             {"bass", s.value("bass", 0)},
             {"enabled", s.value("effects", true)}});
      if (s.contains("auto") || s.contains("mood") || s.contains("autolang"))
        put("autoplay", id,
            {{"enabled", s.value("auto", false)},
             {"lang", s.value("autolang", "auto")},
             {"mood", s.value("mood", "any")}});
    }
  if (state.contains("lists"))
    for (auto& [uid, lists] : state.at("lists").items()) {
      for (auto& [title, tracks] : lists.items()) {
        J songs = J::array();
        for (const auto& t : tracks) {
          string k = t.at("id");
          int sec = t.at("duration");
          string dur = std::to_string(sec / 60) + ":" +
                       (sec % 60 < 10 ? "0" : "") + std::to_string(sec % 60);
          songs.push_back(
              {{"url", t.value("url", "https://www.youtube.com/watch?v=" + k)},
               {"title", t.at("title")},
               {"duration_seconds", sec},
               {"duration", dur},
               {"thumbnail", t.value("thumbnail", "https://i.ytimg.com/vi/" +
                                                      k + "/hqdefault.jpg")}});
        }
        put("playlists", uid + ":" + playlist_key(title),
            {{"user_id", std::stoll(uid)}, {"name", title}, {"songs", songs}});
      }
    }
  return rows;
}
