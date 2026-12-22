#pragma once
#include <deque>
#include <future>
#include <set>

#include "media_io.hpp"

namespace autoplay {
using Tracks = std::deque<J>;
inline constexpr size_t capacity = 5, memory = 80;
inline int seconds_of(const J& value) {
  if (value.is_number()) {
    double n = value.get<double>();
    return n > 0 && n <= 1800 ? int(n) : 0;
  }
  if (!value.is_string()) return 0;
  int n = 0, parts = 0;
  std::istringstream in(value.get<string>());
  string part;
  while (std::getline(in, part, ':')) {
    if (part.empty() || part.size() > 4 ||
        part.find_first_not_of("0123456789") != string::npos || ++parts > 3)
      return 0;
    int v = std::stoi(part);
    if (parts > 1 && v > 59) return 0;
    n = 60 * n + v;
  }
  return n > 1800 ? 0 : n;
}
struct Queue {
  Tracks ready;
  std::deque<string> history;
  string seed;
  steady_clock::time_point retry{};
  size_t version = 0;
  void remember(const string& id) {
    if (!valid(id)) return;
    if (seed.empty()) seed = id;
    if (history.empty() || history.back() != id) history.push_back(id);
    if (history.size() > memory) history.pop_front();
    std::erase_if(ready, [&](const J& t) { return t.at("id") == id; });
  }
  void reset() {
    ++version;
    seed.clear();
    ready.clear();
    retry = {};
  }
  std::set<string> exclude(const Tracks& songs) const {
    std::set<string> ids(history.begin(), history.end());
    for (auto& t : songs) ids.insert(t.value("id", ""));
    for (auto& t : ready) ids.insert(t.at("id").get<string>());
    return ids;
  }
  void add(const Tracks& songs, const Tracks& items) {
    auto skip = exclude(songs);
    for (const auto& t : items) {
      if (ready.size() >= capacity) break;
      string id = t.value("id", "");
      if (valid(id) && skip.insert(id).second && !t.contains("path") &&
          seconds_of(t.at("duration")) && !t.value("title", "").empty())
        ready.push_back(t);
    }
  }
};
inline string escaped_key(const string& key) {
  string out;
  const char* hex = "0123456789ABCDEF";
  for (unsigned char c : key) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.')
      out += c;
    else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}
inline Tracks collect(J seed, string original, J prefs, std::set<string> seen,
                      size_t wanted) {
  Tracks out;
  string base = env("AUTOPLAY_API_URL", "https://api.shrutibots.in"),
         key = env("AUTOPLAY_API_KEY");
  while (base.ends_with('/')) base.pop_back();
  if (base.ends_with("/api")) base.resize(base.size() - 4);
  string id = seed.at("id");
  auto accept = [&](const J& t) {
    if (!t.is_object() || out.size() >= wanted) return;
    try {
      string k = t.value("video_id", t.value("id", "")),
             title = t.value("title", "");
      int length = seconds_of(t.at("duration"));
      if (valid(k) && length && !title.empty() && seen.insert(k).second)
        out.push_back({{"id", k},
                       {"title", title},
                       {"duration", length},
                       {"video", false},
                       {"requester", "AutoPlay"}});
    } catch (const J::exception&) {
    }
  };
  for (size_t n = 0; !key.empty() && n < capacity * 2 && out.size() < wanted;
       n++) {
    auto before = out.size();
    string url =
        base + "/autoplay?video_id=" + id + "&api_key=" + escaped_key(key);
    if (valid(original) && original != id) url += "&seed_id=" + original;
    try {
      auto data = J::parse(http(url));
      for (const auto& t : data.at("tracks")) accept(t);
    } catch (const std::exception&) {
      if (n < 2) {
        std::this_thread::sleep_for(1s);
        continue;
      }
      break;
    }
    if (out.size() == before) break;
    id = out.back().at("id");
  }
  if (out.empty()) try {
      string q = seed.value("title", "") + " related music";
      for (string k : {"mood", "autolang"}) {
        string v = prefs.value(k, "");
        if (!v.empty() && v != "any" && v != "auto") q += " " + v;
      }
      auto raw =
          capture("yt-dlp --ignore-config --flat-playlist --dump-single-json " +
                  cookies() + " -- " + shell_quote("ytsearch12:" + q));
      auto data = J::parse(raw);
      for (const auto& t : data.at("entries")) accept(t);
    } catch (const std::exception&) {
    }
  return out;
}
struct Job {
  size_t version;
  std::future<Tracks> work;
};
}  // namespace autoplay
