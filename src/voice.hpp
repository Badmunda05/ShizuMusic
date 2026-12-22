#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
using Id = std::int64_t;
using std::string;
struct Source {
  string path;
  bool video = false;
  int offset = 0;
  double speed = 1;
  int bass = 0;
};
// FFmpeg accepts atempo factors from 0.5. Chain filters for the wider UI range.
inline string tempo(double speed) {
  if (speed < 0.5) return "atempo=0.5,atempo=" + std::to_string(speed * 2);
  if (speed > 2) return "atempo=2,atempo=" + std::to_string(speed / 2);
  return "atempo=" + std::to_string(speed);
}
enum class VoiceHealth { ok, missing, muted, unknown };
struct Voice {
  virtual ~Voice() = default;
  virtual void play(Id, const Source&, const string& username,
                    const string& invite) = 0;
  virtual Id clock(Id) { return -1; }
  virtual VoiceHealth health(Id) { return VoiceHealth::unknown; }
  virtual void recover(Id, const Source&) {
    throw std::runtime_error("no active call");
  }
  virtual void stop(Id) = 0;
  virtual void pause(Id, bool) = 0;
  std::function<void(Id, bool)> ended;
};
std::unique_ptr<Voice> connect_voice();
