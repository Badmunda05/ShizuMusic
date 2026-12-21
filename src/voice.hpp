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
struct Voice {
  virtual ~Voice() = default;
  virtual void play(Id, const Source&, const string& username,
                    const string& invite) = 0;
  virtual void stop(Id) = 0;
  virtual void pause(Id, bool) = 0;
  std::function<void(Id, bool)> ended;
};
std::unique_ptr<Voice> connect_voice();
