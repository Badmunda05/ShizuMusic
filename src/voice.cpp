#include "voice.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <map>
#include <nlohmann/json.hpp>
#include <random>

#include "cppgram/group_call.h"
#include "cppgram/session_string.h"
#include "media.hpp"
namespace {
using namespace bot::voice;
string required(const char* name) {
  auto v = getenv(name);
  if (!v || !*v) throw std::runtime_error(name);
  return v;
}
struct Engine final : cppgram::GroupCallVoiceEngine {
  MediaEngine& media;
  Id id;
  Source source;
  int32_t ssrc = 0;
  bool active = false;
  Engine(MediaEngine& m, Id chat) : media(m), id(chat) {}
  ~Engine() { stop(); }
  void replace(const Source& next) {
    auto audio = build_ffmpeg_cmd(next.path, next.offset);
    auto filter =
        "bass=g=" + std::to_string(next.bass) + "," + tempo(next.speed);
    audio.insert(audio.find(" -f s16le"),
                 (next.bass || next.speed != 1)
                     ? " -vn -af " + shell_quote(filter)
                     : " -vn");
    string video;
    if (next.video)
      video =
          "ffmpeg -nostdin -protocol_whitelist file,pipe -format_whitelist "
          "mov,matroska,webm,ogg,wav,mp3,aac,flac,mpegts,avi -v error -ss " +
          std::to_string(next.offset) + " -i " + shell_quote(next.path) +
          " -an -vf "
          "'scale=1280:720:force_original_aspect_ratio=decrease,pad=1280:"
          "720:(ow-iw)/2:(oh-ih)/2,setpts=PTS/" +
          std::to_string(next.speed) +
          ",fps=30' -pix_fmt yuv420p -f rawvideo pipe:1";
    media.set_source(id, audio, video);
    source = next;
  }
  string join_payload() override {
    auto data = media.create(id);
    active = true;
    auto j = nlohmann::json::parse(data);
    ssrc = static_cast<int32_t>(j.at("ssrc").get<Id>());
    replace(source);
    return data;
  }
  int32_t audio_source() const override { return ssrc; }
  void apply_connection(std::string_view params) override {
    media.connect(id, string(params));
  }
  void stop() noexcept override {
    if (active) {
      active = false;
      try {
        media.stop(id);
      } catch (...) {
      }
    }
  }
};
// The convenience GroupCallSession always requests an audio-only join.
// Use the same CppGram lifecycle with an explicit camera flag for video.
struct Room {
  Engine engine;
  cppgram::Client& client;
  cppgram::GroupCallRef call;
  bool joined = false;
  Room(cppgram::Client& c, cppgram::GroupCallRef ref, MediaEngine& media, Id id)
      : engine(media, id), client(c), call(ref) {}
  void join(const Source& source) {
    engine.source = source;
    cppgram::GroupCallJoinRequest request;
    request.join_as = client.resolve("me");
    request.video_stopped = !source.video;
    request.params_json = engine.join_payload();
    request.source = engine.audio_source();
    auto remote = client.join_group_call(call, request);
    joined = true;
    engine.apply_connection(remote.params_json);
  }
  ~Room() {
    engine.stop();
    if (joined) {
      try {
        client.leave_group_call(call, engine.audio_source());
      } catch (...) {
      }
    }
  }
};
cppgram::ClientOptions opts() {
  cppgram::ClientOptions o;
  o.api_id = std::stoi(required("API_ID"));
  o.api_hash = required("API_HASH");
  if (auto v = getenv("STRING_SESSION"); v && *v) {
    cppgram::mtproto::SessionData check;
    if (!cppgram::decode_session_string(v, check))
      throw std::runtime_error("Expected a CppGram session");
    o.session_backend = std::make_shared<cppgram::MemorySessionBackend>();
    o.session_string = v;
    return o;
  }
  o.session_path = required("CPPGRAM_SESSION");
  struct stat st{};
  if (lstat(o.session_path.c_str(), &st) || !S_ISREG(st.st_mode) ||
      (st.st_mode & 077) || st.st_uid != geteuid())
    throw std::runtime_error("private assistant file required");
  return o;
}
class Calls final : public Voice {
  cppgram::Client client{opts()};
  std::unique_ptr<MediaEngine> media = make_ntg_engine();
  std::map<Id, std::unique_ptr<Room>> rooms;
  cppgram::PeerRef peer(Id id, const string& username, const string& invite) {
    if (!username.empty()) {
      auto p = client.resolve(username);
      if (p.kind != cppgram::PeerKind::Channel || -1000000000000LL - p.id != id)
        throw std::runtime_error("channel mismatch");
      try {
        client.join_channel(p);
      } catch (const std::exception&) {
      }
      return p;
    }
    if (!invite.empty()) try {
        client.join_chat_by_invite(invite);
      } catch (const std::exception&) {
      }
    for (auto& d : client.get_dialogs(100)) {
      auto p = d.peer;
      if ((p.kind == cppgram::PeerKind::Chat && -p.id == id) ||
          (p.kind == cppgram::PeerKind::Channel &&
           -1000000000000LL - p.id == id))
        return p;
    }
    throw std::runtime_error("assistant needs group access");
  }

 public:
  Calls() {
    client.connect();
    if (!client.probe_session() || client.get_me().is_bot)
      throw std::runtime_error("assistant must be a signed-in user");
    media->on_stream_end = [this](Id id) {
      if (ended) ended(id, false);
    };
    media->on_connection_lost = [this](Id id) {
      if (ended) ended(id, true);
    };
  }
  ~Calls() {
    while (!rooms.empty()) stop(rooms.begin()->first);
    media.reset();
    try {
      client.disconnect();
    } catch (...) {
    }
  }
  void play(Id id, const Source& source, const string& username,
            const string& invite) override {
    if (auto it = rooms.find(id); it != rooms.end()) {
      if (it->second->engine.source.video == source.video) {
        try {
          it->second->engine.replace(source);
        } catch (const MediaError&) {
          recover(id, source);
        }
        return;
      }
      auto call = it->second->call;
      rooms.erase(it);
      auto replacement = std::make_unique<Room>(client, call, *media, id);
      replacement->join(source);
      rooms.emplace(id, std::move(replacement));
      return;
    }
    if (!client.is_connected()) client.connect();
    auto p = peer(id, username, invite);
    auto call = client.find_group_call(p);
    if (!call) {
      namespace tl = cppgram::mtproto::tl;
      tl::functions::phone_createGroupCall req;
      req.peer = std::make_shared<tl::InputPeer>(client.input_peer(p));
      req.random_id = std::random_device{}();
      client.invoke(req);
      call = client.find_group_call(p);
    }
    if (!call) throw std::runtime_error("no active call");
    auto room = std::make_unique<Room>(client, *call, *media, id);
    room->join(source);
    rooms.emplace(id, std::move(room));
  }
  Id clock(Id id) override { return media->time(id); }
  VoiceHealth health(Id id) override {
    auto& room = *rooms.at(id);
    if (!client.is_connected()) client.connect();
    auto source = room.engine.audio_source();
    auto list =
        client.get_group_call_participants(room.call, {}, {source}, "", 1);
    for (auto& p : list.participants)
      if (p.source == source && !p.left)
        return p.muted ? VoiceHealth::muted : VoiceHealth::ok;
    return VoiceHealth::missing;
  }
  void recover(Id id, const Source& src) override {
    auto call = rooms.at(id)->call;
    rooms.erase(id);
    if (!client.is_connected()) client.connect();
    auto fresh = std::make_unique<Room>(client, call, *media, id);
    fresh->join(src);
    rooms.emplace(id, std::move(fresh));
  }
  void stop(Id id) override { rooms.erase(id); }
  void pause(Id id, bool pause) override {
    if (pause)
      media->pause(id);
    else
      media->resume(id);
  }
};
}  // namespace
std::unique_ptr<Voice> connect_voice() { return std::make_unique<Calls>(); }
