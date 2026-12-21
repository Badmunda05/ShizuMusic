#pragma once
#include "media_io.hpp"

// Convert records from the Python branch without importing paths, credentials,
// ephemeral playback state or arbitrary provider URLs.
inline void import_record(J& state, const string& name, const J& row) {
  if (name == "bot_settings") {
    if (row.at("_id") == "logger") state["logger"] = row.at("enabled").get<bool>();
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
      tracks.push_back({{"id", m[1].str()}, {"title", item.at("title").get<string>()},
                        {"duration", duration}, {"video", false}});
    }
    return;
  }
  auto id = row.at("_id").get<Id>();
  auto key = std::to_string(id);
  if (name == "blocked_groups" || name == "blocked_users" || name == "banned_chats") {
    state["blocked"][key] = true;
    return;
  }
  if (name == "play_stats") {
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
