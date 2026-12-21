#include <iostream>

#include "media.hpp"
int main() {
  using namespace bot::voice;
  auto cmd = build_ffmpeg_cmd("user's song.mp3", 15);
  if (cmd.find("-ss 15 ") == std::string::npos ||
      shell_quote("a'b") != "'a'\\''b'")
    return 1;
  try {
    build_ffmpeg_cmd("-bad", 0);
    return 2;
  } catch (const std::invalid_argument&) {
  }
  auto eng = make_ntg_engine();
  auto payload = eng->create(-100001);
  if (payload.find("ssrc") == std::string::npos) return 3;
  eng->stop(-100001);
  std::cout << "NTgCalls create, SSRC, stop and FFmpeg arguments passed\n";
}
