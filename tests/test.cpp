#include <unistd.h>

#include "../src/music.hpp"
struct Fake : cppgram::botapi105::HttpTransport {
  J last;
  int sent = 0;
  cppgram::botapi105::HttpResponse send(
      const cppgram::botapi105::HttpRequest& req,
      const std::atomic<bool>&) override {
    last = J::parse(req.json_body);
    sent++;
    if (req.url.ends_with("/getChatMember"))
      return {200, R"({"ok":true,"result":{"status":"member"}})"};
    if (req.url.ends_with("/getChat"))
      return {200,
              R"({"ok":true,"result":{"type":"channel","id":-1000000000032}})"};
    if (req.url.ends_with("/getMe"))
      return {200, R"({"ok":true,"result":{"id":1}})"};
    return {200, R"({"ok":true,"result":{"message_id":8}})"};
  }
  void download(const string&, const string&, size_t, seconds,
                const std::atomic<bool>&) override {
    throw std::runtime_error("unexpected");
  }
};
struct TestVoice : Voice {
  Source now;
  bool paused = false;
  int stops = 0;
  void play(Id, const Source& s, const string&, const string&) override {
    now = s;
    paused = false;
  }
  void pause(Id, bool p) override { paused = p; }
  void stop(Id) override { stops++; }
};
int main() {
  unsetenv("MONGO_DB_URL");
  unsetenv("LOGGER_ID");
  auto dir = fs::temp_directory_path() / ("shizu-test-" + to_string(getpid()));
  if (!fs::create_directory(dir)) return 1;
  string path = (dir / "db.json").string();
  Store db(path);
  auto fake = std::make_shared<Fake>();
  cppgram::botapi105::ClientConfig cfg;
  cfg.token = "123:offline";
  Api api(cfg, fake);
  auto v = std::make_unique<TestVoice>();
  auto* voice = v.get();
  Music bot(api, db, 1, "demo", std::move(v));
  int count = 0;
  auto check = [&](bool ok) {
    if (!ok) throw std::runtime_error("failed test " + to_string(count + 1));
    ++count;
  };
  auto cmd = [&](string t, int uid = 1) {
    bot.handle(
        {{"chat", {{"id", -5}}}, {"from", {{"id", uid}}}, {"text", "/" + t}});
  };
  cmd("start");
  check(fake->last.contains("reply_markup"));
  cmd("help");
  check(fake->last.contains("reply_markup"));
  for (auto& [key, val] : bot.languages["en"]["help_categories"].items()) {
    cmd("help " + key);
    check(fake->last.contains("text"));
  }
  cmd("lang pa");
  check(bot.settings(-5)["lang"] == "pa");
  cmd("lang hi");
  check(bot.settings(-5)["lang"] == "hi");
  cmd("lang en");
  cmd("pcreate demo");
  check(db.data["lists"]["1"]["demo"].empty());
  cmd("gblock -123");
  check(db.data["blocked"].contains("-123"));
  cmd("gunblock -123");
  check(!db.data["blocked"].contains("-123"));
  cmd("ublock 3");
  int n = fake->sent;
  cmd("help", 3);
  check(n == fake->sent);
  cmd("uunblock 3");
  J a = {{"title", "A"},
         {"id", "01234567890"},
         {"path", "a.mp3"},
         {"duration", 120}};
  J b = a;
  b["title"] = "B";
  b["path"] = "b.mp4";
  b["video"] = true;
  bot.enqueue(-5, -5, a, false);
  check(voice->now.path == "a.mp3");
  bot.enqueue(-5, -5, b, false);
  check(bot.rooms.at(-5).songs.size() == 2);
  bot.rooms.at(-5).refresh = steady_clock::now();
  bot.update_panels();
  check(fake->last.contains("reply_markup"));
  cmd("thumbnail toggle");
  check(!bot.settings(-5).at("thumb").get<bool>());
  cmd("thumbnail enable");
  check(bot.settings(-5).at("thumb").get<bool>());
  cmd("pause", 2);
  check(!voice->paused);
  cmd("pause");
  check(voice->paused);
  cmd("resume");
  check(!voice->paused);
  cmd("seek 12");
  check(voice->now.offset >= 12);
  cmd("seekback 10");
  check(voice->now.offset >= 2);
  cmd("speed 1.5");
  check(voice->now.speed == 1.5);
  cmd("bass 8");
  check(voice->now.bass == 8);
  cmd("effectoff");
  check(voice->now.bass == 0);
  cmd("effecton");
  check(voice->now.bass == 8);
  cmd("padd demo");
  check(db.data["lists"]["1"]["demo"].size() == 1);
  cmd("premove demo 1");
  check(db.data["lists"]["1"]["demo"].empty());
  voice->ended(-5, false);
  bot.drain();
  check(voice->now.video);
  voice->ended(-5, true);
  bot.drain();
  check(bot.rooms.empty());
  bot.enqueue(-5, -5, b, false);
  bot.enqueue(-5, -5, a, true);
  check(voice->now.path == "a.mp3");
  check(bot.rooms.at(-5).songs.size() == 2);
  cmd("skip");
  check(voice->now.path == "b.mp4");
  cmd("stop");
  check(bot.rooms.empty());
  cmd("thumbnail off");
  cmd("autoplay on");
  Store persisted(path);
  check(persisted.data["chats"]["-5"]["auto"] == true);
  check(persisted.data["chats"]["-5"]["thumb"] == false);
  cmd("pdelete demo");
  check(db.data["lists"]["1"].empty());
  check(!valid("../bad"));
  check(valid("01234567890"));
  fs::remove_all(dir);
  std::cout << count << " offline checks passed\n";
}
