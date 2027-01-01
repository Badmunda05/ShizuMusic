#pragma once
#include <mutex>
#include <string_view>
#include <stdexcept>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace logs {
enum Level { DEBUG, INFO, WARNING, ERROR };
inline Level threshold() {
    std::string s = std::getenv("LOG_LEVEL") ? std::getenv("LOG_LEVEL") : "INFO";
    for (char& c : s) c = std::toupper(static_cast<unsigned char>(c));
    if (s == "DEBUG") return DEBUG;
    if (s == "WARNING" || s == "WARN") return WARNING;
    if (s == "ERROR") return ERROR;
    return INFO;
}

inline void write(Level level, const std::string& component, const std::string& message) {
    static const Level minimum = threshold();
    if (level < minimum) return;
    constexpr const char* names[] = {"DEBUG","INFO","WARNING","ERROR"};
    auto now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now,&utc);
    std::ostringstream line;
    line << '[' << std::put_time(&utc,"%Y-%m-%d %H:%M:%S UTC") << " - "
         << names[level] << "] " << component << " | " << message << '\n';
    static std::mutex lock;
    std::lock_guard guard(lock);
    std::cerr << line.str();
    static bool enabled = !std::getenv("LOG_FILE") || std::string(std::getenv("LOG_FILE")) != "off";
    if (!enabled) return;
    namespace fs = std::filesystem;
    try {
        if (fs::exists("data/log.txt") && fs::file_size("data/log.txt")+line.str().size()>10*1024*1024) {
            for (int i=5; i>=1; --i) {
                std::string src = i==1 ? "data/log.txt" : "data/log.txt."+std::to_string(i-1);
                if (fs::exists(src)) fs::rename(src,"data/log.txt."+std::to_string(i));
            }
        }
        std::ofstream file("data/log.txt",std::ios::app);
        if (file << line.str() << std::flush) return;
    } catch (const fs::filesystem_error&) {}
    enabled = false;
    std::cerr << "[WARNING] Logger | Cannot write data/log.txt. Console only.\n";
}
}

namespace logs {
// All public diagnostics are generated locally. Never forward tool stderr or URLs.
struct ToolFailure : std::runtime_error {
  std::string detail;
  explicit ToolFailure(std::string s) : std::runtime_error("media tool"), detail(std::move(s)) {}
};
inline std::string tool_reason(std::string_view text, int code) {
  if (code == 124) return "timeout after 150 s";
  if (code == 127) return "executable missing";
  if (text.find("429") != text.npos) return "HTTP 429 rate limit";
  if (text.find("403") != text.npos) return "HTTP 403 forbidden";
  if (text.find("Sign in") != text.npos) return "sign-in required";
  if (text.find("Video unavailable") != text.npos) return "video unavailable";
  if (text.find("Requested format") != text.npos) return "requested format unavailable";
  if (text.find("No space left") != text.npos) return "disk full";
  if (text.find("Temporary failure in name resolution") != text.npos) return "DNS lookup failed";
  return "exit " + std::to_string(code);
}
}
