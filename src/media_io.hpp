#pragma once
#include <curl/curl.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>
#include <thread>

#include "media.hpp"
#include "voice.hpp"
using J = nlohmann::json;
using namespace std::chrono;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using bot::voice::shell_quote;
inline string env(const char* name, string fallback = "") {
  auto v = getenv(name);
  return v && *v ? v : fallback;
}
inline string capture(string args) {
  FILE* f = popen(("timeout 150 " + args + " 2>/dev/null").c_str(), "r");
  if (!f) throw std::runtime_error("process");
  char buf[8192];
  string out;
  while (auto n = fread(buf, 1, sizeof buf, f))
    if (out.size() < 8000000) out.append(buf, n);
  if (pclose(f) != 0) throw std::runtime_error("media tool");
  return out;
}
inline bool valid(const string& id) {
  static std::regex pat("[a-zA-Z0-9_-]{11}");
  return std::regex_match(id, pat);
}
inline string cookies() {
  if (env("USE_COOKIES") == "false" ||
      !fs::is_regular_file("cookies/youtube.txt"))
    return "";
  return " --cookies cookies/youtube.txt ";
}
inline string http(string url, string header = "", string dest = "",
                   string upload = "") {
  if (!url.starts_with("https://") ||
      header.find_first_of("\r\n") != string::npos)
    throw std::runtime_error("url");
  auto c = curl_easy_init();
  if (!c) throw std::runtime_error("curl");
  std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> h(c, curl_easy_cleanup);
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
  curl_easy_setopt(c, CURLOPT_TIMEOUT, dest.empty() ? 30L : 120L);
  curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
      header.empty() ? nullptr : curl_slist_append(nullptr, header.c_str()),
      curl_slist_free_all);
  if (headers) curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get());
  std::unique_ptr<curl_mime, decltype(&curl_mime_free)> form(nullptr,
                                                             curl_mime_free);
  if (!upload.empty()) {
    form.reset(curl_mime_init(c));
    auto part = curl_mime_addpart(form.get());
    curl_mime_name(part, "file");
    curl_mime_filedata(part, upload.c_str());
    curl_easy_setopt(c, CURLOPT_MIMEPOST, form.get());
  }
  string out;
  auto closer = [](FILE* f) { fclose(f); };
  std::unique_ptr<FILE, decltype(closer)> file(nullptr, closer);
  if (dest.empty()) {
    curl_easy_setopt(
        c, CURLOPT_WRITEFUNCTION,
        +[](char* p, size_t a, size_t b, void* u) -> size_t {
          auto& s = *static_cast<string*>(u);
          if (s.size() + a * b > 4000000) return 0;
          s.append(p, a * b);
          return a * b;
        });
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
  } else {
    file.reset(fopen(dest.c_str(), "wb"));
    if (!file) throw std::runtime_error("file");
    curl_easy_setopt(c, CURLOPT_WRITEDATA, file.get());
    curl_easy_setopt(c, CURLOPT_MAXFILESIZE_LARGE, curl_off_t{536870912});
  }
  auto rc = curl_easy_perform(c);
  long code = 0;
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
  if (rc || code != 200) throw std::runtime_error("HTTP failed");
  return out;
}
inline J search(const string& q, bool video) {
  if (q.empty() || q.size() > 500 || q.find_first_of("\r\n") != string::npos ||
      q.find('\0') != string::npos)
    throw std::runtime_error("bad query");
  std::smatch m;
  static std::regex pattern(
      R"((?:youtube\.com/(?:watch\?[^ ]*v=|shorts/|live/)|youtu\.be/)([\w-]{11}))");
  string target = "ytsearch1:" + q;
  if (std::regex_search(q, m, pattern))
    target = "https://www.youtube.com/watch?v=" + m[1].str();
  auto j =
      J::parse(capture("yt-dlp --ignore-config --no-playlist --skip-download "
                       "--no-warnings --dump-json " +
                       cookies() + " -- " + shell_quote(target)));
  auto id = j.at("id").get<string>();
  int d = j.at("duration").get<int>();
  if (!valid(id) || d <= 0 || d > 1800) throw std::runtime_error("duration");
  return J{
      {"id", id}, {"title", j.at("title")}, {"duration", d}, {"video", video}};
}
inline string download(const J& t) {
  string id = t.at("id");
  if (!valid(id)) throw std::runtime_error("bad id");
  bool video = t.value("video", false);
  fs::create_directories("downloads");
  string path = "downloads/" + id + (video ? ".mp4" : ".mp3");
  if (fs::is_regular_file(path) && fs::file_size(path) > 4096) return path;
  auto base = env("API_URL", env("YT_API_URL")),
       key = env("API_KEY", env("YT_API_KEY"));
  if (!base.empty() && !key.empty()) {
    while (base.ends_with("/")) base.pop_back();
    if (base.ends_with("/api")) base.resize(base.size() - 4);
    try {
      http(
          base + "/download?url=" + id + "&type=" + (video ? "video" : "audio"),
          "x-api-key: " + key, path + ".part");
      if (fs::file_size(path + ".part") > 4096) {
        fs::rename(path + ".part", path);
        return path;
      }
    } catch (...) {
    }
    fs::remove(path + ".part");
  }
  string format = video
                      ? "-f 'bv*[height<=720][ext=mp4]+ba[ext=m4a]/b[ext=mp4]' "
                        "--merge-output-format mp4"
                      : "-x --audio-format mp3";
  capture("yt-dlp --ignore-config --no-playlist --quiet --max-filesize 512M " +
          cookies() + " " + format + " -o 'downloads/" + id +
          ".%(ext)s' -- 'https://www.youtube.com/watch?v=" + id + "'");
  if (!fs::is_regular_file(path) || fs::file_size(path) < 4096)
    throw std::runtime_error("download");
  return path;
}

// Accept a YouTube list ID only. Do not pass arbitrary URLs to a media
// extractor.
inline J playlist(const string& query, bool video, size_t limit) {
  static const std::regex pattern(
      R"((?:youtube\.com/|youtu\.be/)[^ ]*[?&]list=([A-Za-z0-9_-]{8,80}))");
  std::smatch m;
  J tracks = J::array();
  if (!limit || !std::regex_search(query, m, pattern)) return tracks;
  auto body = capture(
      "yt-dlp --ignore-config --flat-playlist --playlist-end " +
      std::to_string(limit) + " --dump-single-json " + cookies() + " -- " +
      shell_quote("https://www.youtube.com/playlist?list=" + m[1].str()));
  auto data = J::parse(body);
  for (const auto& t : data.at("entries")) {
    if (!t.is_object() || !t.contains("duration") ||
        !t.at("duration").is_number() || !t.contains("title") ||
        !t.at("title").is_string())
      continue;
    auto id = t.value("id", "");
    int duration = t["duration"];
    if (valid(id) && duration > 0 && duration <= 1800)
      tracks.push_back({{"title", t.at("title")},
                        {"id", id},
                        {"duration", duration},
                        {"video", video}});
    if (tracks.size() >= limit) break;
  }
  if (tracks.empty()) throw std::runtime_error("playlist unavailable");
  return tracks;
}
