#include <unistd.h>

#include "../src/music.hpp"
struct Fake : cppgram::botapi105::HttpTransport {
  J last;
  int sent = 0, reject = 0;
  string method;
  cppgram::botapi105::HttpResponse send(
      const cppgram::botapi105::HttpRequest& req,
      const std::atomic<bool>&) override {
    last = J::parse(req.json_body);
    sent++;
    method = req.url.substr(req.url.rfind('/') + 1);
    if (method == "sendRichMessage" && reject > 0) {
      --reject;
      return {
          400,
          R"({"ok":false,"error_code":400,"description":"Bad Request: unsupported format"})"};
    }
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
  unsetenv("RICH_MESSAGES");
  unsetenv("CUSTOM_EMOJI");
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
  check(fake->last.contains("rich_message"));
  check(fake->method == "sendRichMessage");
  check(fake->last.dump().find("custom_emoji_id") != string::npos);
  check(fake->last.dump().find("startgroup=true") != string::npos);
  fake->reject = 1;
  cmd("start");
  check(fake->method == "sendRichMessage" &&
        fake->last.dump().find("custom_emoji_id") == string::npos);
  fake->reject = 2;
  cmd("help");
  check(fake->method == "sendMessage" && fake->last.contains("reply_markup"));
  cmd("help");
  check(
      fake->last.at("rich_message").at("blocks").back().at("buttons").size() ==
      2);
  bot.handle({{"chat", {{"id", -5}}},
              {"from", {{"id", 1}}},
              {"text", "/help help_play"},
              {"rich_message", J::object()},
              {"panel_action", true},
              {"message_id", 45}});
  check(fake->method == "editMessageText" && fake->last.at("message_id") == 45);
  check(fake->last.dump().find("table") != string::npos);
  check(fake->last.contains("rich_message"));
  for (auto& [key, val] : bot.languages["en"]["help_categories"].items()) {
    cmd("help " + key);
    check(fake->last.contains("rich_message"));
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
  check(fake->last.contains("rich_message"));
  check(fake->method == "editMessageText");
  check(fake->last.dump().find("♡") != string::npos);
  check(fake->last.dump().find("5407085262675138025") != string::npos);
  check(fake->last.dump().find("autoplay toggle") != string::npos);
  check(fake->last.dump().find("danger") != string::npos);
  bot.handle({{"chat", {{"id", -5}}},
              {"from", {{"id", 1}}},
              {"text", "/stop"},
              {"message_id", 9999},
              {"panel_action", true}});
  check(bot.rooms.contains(-5));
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
  cmd("padd DEMO");
  check(db.data["lists"]["1"]["demo"].size() == 1);
  cmd("premove DEMO 1");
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
  cmd("stats");
  check(fake->last.dump().find("Local storage") != string::npos);
  cmd("autoplay start");
  check(bot.settings(-5)["auto"] == true);
  cmd("autoplay off", 2);
  check(bot.settings(-5)["auto"] == true);
  cmd("autoplay", 2);
  check(fake->last.dump().find("autoplay on") != string::npos);
  cmd("autoplay language Punjabi");
  check(bot.settings(-5)["autolang"] == "punjabi");
  cmd("autoplay mood party");
  cmd("autoplay mood unexpected");
  check(bot.settings(-5)["mood"] == "party");
  cmd("autoplay stop");
  check(bot.settings(-5)["auto"] == false);
  cmd("autoplay on");
  Store persisted(path);
  check(persisted.data["chats"]["-5"]["auto"] == true);
  check(persisted.data["chats"]["-5"]["thumb"] == false);
  cmd("pdelete demo");
  check(db.data["lists"]["1"].empty());
  check(tempo(0.25) == "atempo=0.5,atempo=0.500000");
  check(tempo(4) == "atempo=2,atempo=2.000000");
  check(tempo(1) == "atempo=1.000000");
  check(Music::cache_key(a) == "01234567890.mp3");
  check(Music::cache_key(b) == "01234567890.mp4");
  bot.pending_key = Music::cache_key(a);
  bot.pending =
      std::async(std::launch::async, [] { return string("ready.mp3"); });
  check(bot.local_media(J{{"id", "01234567890"}}) == "ready.mp3");
  check(!bot.pending.valid());
  check(!valid("../bad"));
  check(valid("01234567890"));
  J old = J::object();
  import_record(old, "chat_effects",
                {{"_id", -5}, {"speed", 1.5}, {"bass", 10}});
  import_record(old, "chat_lang", {{"_id", -5}, {"lang", "pa"}});
  import_record(old, "blocked_users", {{"_id", 87}});
  import_record(old, "play_stats", {{"_id", -5}, {"count", 34}});
  check(old["chats"]["-5"]["lang"] == "pa");
  check(old["chats"]["-5"]["bass"] == 10);
  check(old["blocked"]["87"] == true);
  check(old["plays"] == 34);
  J song = {{"url", "https://youtu.be/01234567890"},
            {"title", "Sample"},
            {"duration_seconds", 123},
            {"path", "../ignored"}};
  import_record(old, "playlists",
                {{"user_id", 2}, {"name", "go"}, {"songs", J::array({song})}});
  auto entry = old["lists"]["2"]["go"][0];
  check(entry["id"] == "01234567890");
  check(!entry.contains("path"));
  auto records = python_records(old);
  check(records.at({"play_stats", "-5"}).at("count") == 34);
  check(records.at({"chat_effects", "-5"}).at("bass") == 10);
  J restored = J::object();
  for (auto& [k, row] : records) import_record(restored, k.first, row);
  check(restored["lists"]["2"]["go"][0]["id"] == "01234567890");
  check(restored["blocked"]["87"] == true);
  check(restored["chats"]["-5"]["lang"] == "pa");
  autoplay::Queue mix;
  for (int i = 0; i < 85; i++) mix.remember(to_string(10000000000LL + i));
  check(mix.history.size() == 80);
  check(mix.history.front() == "10000000005");
  autoplay::Tracks picks;
  for (int i = 80; i < 100; i++)
    picks.push_back({{"id", to_string(10000000000LL + i)},
                     {"title", "Track"},
                     {"duration", 111}});
  mix.add({picks[5]}, picks);
  check(mix.ready.size() == 5);
  check(mix.ready.front()["id"] == "10000000086");
  mix.remember("10000000086");
  mix.add({picks[5]}, picks);
  check(mix.ready.size() == 5 && mix.ready.back()["id"] == "10000000091");
  check(autoplay::seconds_of("30:00") == 1800);
  check(autoplay::seconds_of("30:01") == 0);
  check(autoplay::seconds_of("00:65") == 0);
  check(autoplay::seconds_of(240) == 240);
  check(autoplay::escaped_key("a+b&c") == "a%2Bb%26c");
  check(rich::progress_style(55, 100) == "danger");
  check(rich::progress_style(75, 100) == "success");
  bot.enqueue(-5, -5, a, false);
  auto& room = bot.rooms.at(-5);
  room.mix.add(room.songs, picks);
  bot.pending_key = Music::cache_key(room.mix.ready.front());
  bot.pending =
      std::async(std::launch::async, [] { return string("next.mp3"); });
  bot.next(-5);
  check(voice->now.path == "next.mp3");
  check(room.mix.ready.size() == 4);
  check(room.mix.seed == "01234567890");
  J change = a;
  change["id"] = "Zyxwvutsrqp";
  bot.enqueue(-5, -5, change, true);
  check(room.mix.seed == "Zyxwvutsrqp" && room.mix.ready.empty());
  cmd("autoplay off");
  check(room.mix.ready.empty());
  bot.mixers.emplace(
      -5, autoplay::Job{
              999, std::async(std::launch::async, [picks] { return picks; })});
  cmd("autoplay on");
  bot.harvest(-5);
  check(room.mix.ready.empty());
  cmd("stop");
  fs::remove_all(dir);
  std::cout << count << " offline checks passed\n";
}
