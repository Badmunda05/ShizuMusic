#include <unistd.h>

#include "../src/music.hpp"
#include "../src/polling.hpp"
#include "../src/telegram_http.hpp"
struct Fake : cppgram::botapi105::HttpTransport {
  J last;
  std::vector<std::pair<Id, Id>> deleted;
  Id response_id = 8;
  bool deny = false;
  int throttle = 0;
  int short_waits = 0;
  std::vector<J> drafts;
  int uploads = 0;
  std::vector<J> rich_sends;
  int sent = 0, reject = 0;
  string method;
  cppgram::botapi105::HttpResponse send(
      const cppgram::botapi105::HttpRequest& req,
      const std::atomic<bool>&) override {
    if (req.multipart) {
      last = J::object();
      for (auto& part : req.parts) {
        if (part.is_file) {
          if (part.name != "banner" || part.content_type != "video/mp4" ||
              part.data.substr(4, 4) != "ftyp")
            throw std::runtime_error("invalid animation");
          ++uploads;
        } else
          last[part.name] = J::parse(part.data);
      }
    } else
      last = J::parse(req.json_body);
    sent++;
    method = req.url.substr(req.url.rfind('/') + 1);
    if (short_waits > 0) {
      --short_waits;
      return {429, R"({"ok":false,"error_code":429,"description":"Too Many Requests","parameters":{"retry_after":1}})"};
    }
    if (method == "deleteMessage" || method == "deleteMessages") {
      if (throttle > 0) {
        --throttle;
        return {429, R"({"ok":false,"error_code":429,"description":"Too Many Requests","parameters":{"retry_after":8}})"};
      }
      if (deny)
        return {403,
                R"({"ok":false,"error_code":403,"description":"forbidden"})"};
      if (method == "deleteMessage")
        deleted.emplace_back(last.at("chat_id").get<Id>(),
                             last.at("message_id").get<Id>());
      else
        for (auto& id : last.at("message_ids"))
          deleted.emplace_back(last.at("chat_id").get<Id>(), id.get<Id>());
      return {200, R"({"ok":true,"result":true})"};
    }
    if (method == "sendRichMessageDraft") drafts.push_back(last);
    if (method == "sendRichMessage" && reject > 0) {
      --reject;
      return {
          400,
          R"({"ok":false,"error_code":400,"description":"Bad Request: unsupported format"})"};
    }
    if (method == "sendRichMessage")
      rich_sends.push_back(last.at("rich_message").at("blocks"));
    if (req.multipart)
      return {
          200,
          R"({"ok":true,"result":{"message_id":8,"rich_message":{"blocks":[{"type":"animation","animation":{"file_id":"cached_animation"}}]}}})"};
    if (req.url.ends_with("/getChatMember"))
      return {200, R"({"ok":true,"result":{"status":"member"}})"};
    if (req.url.ends_with("/getChat"))
      return {200,
              R"({"ok":true,"result":{"type":"channel","id":-1000000000032}})"};
    if (req.url.ends_with("/getMe"))
      return {200, R"({"ok":true,"result":{"id":1}})"};
    return {200,
            J{{"ok", true}, {"result", {{"message_id", response_id}}}}.dump()};
  }
  void download(const string&, const string&, size_t, seconds,
                const std::atomic<bool>&) override {
    throw std::runtime_error("unexpected");
  }
};
struct TestVoice : Voice {
  Source now;
  bool paused = false;
  int stops = 0, recoveries = 0;
  Id tick = 0;
  VoiceHealth state = VoiceHealth::ok;
  Id clock(Id) override { return tick; }
  VoiceHealth health(Id) override { return state; }
  void recover(Id, const Source& s) override {
    now = s;
    ++recoveries;
  }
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
  setenv("LOG_FILE", "off", 1);
  unsetenv("RICH_MESSAGES");
  unsetenv("CUSTOM_EMOJI");
  auto temp = (fs::temp_directory_path() / "shizu-test-XXXXXX").string();
  if (!mkdtemp(temp.data())) return 1;
  fs::path dir(temp);
  string path = (dir / "db.json").string();
  Store db(path);
  auto fake = std::make_shared<Fake>();
  auto cfg = telegram_config("123:offline");
  Api api(cfg, fake);
  auto v = std::make_unique<TestVoice>();
  auto* voice = v.get();
  Music bot(api, db, 1, "demo", std::move(v));
  int count = 0;
  auto check = [&](bool ok) {
    if (!ok) throw std::runtime_error("failed test " + to_string(count + 1));
    ++count;
  };
  {
    int before = fake->sent;
    bot.announce();
    check(fake->sent == before);
    setenv("LOGGER_ID", "-100123456789", 1);
    bot.announce();
    check(fake->last.at("chat_id") == -100123456789LL &&
          fake->last.at("text").get<string>().find("Local JSON") != string::npos);
    setenv("LOGGER_ID", "https://t.me/example", 1);
    bot.log_failure("search", std::runtime_error("private marker"));
    check(fake->last.at("chat_id") == "@example" &&
          fake->last.dump().find("private marker") == string::npos);
    bot.log_failure("search", std::runtime_error("bad query"));
    check(fake->sent == before + 2);
    unsetenv("LOGGER_ID");
    check(logs::tool_reason("HTTP Error 403: private marker",1) == "HTTP 403 forbidden");
    check(logs::tool_reason("private marker",124) == "timeout after 150 s");
    try {
      capture("sh -c 'echo HTTP 403 private-marker >&2; exit 1'");
      check(false);
    } catch (const logs::ToolFailure& e) {
      check(e.detail == "external tool HTTP 403 forbidden");
    }
  }
  {
    auto mock = std::make_shared<Fake>();
    Api client(cfg, mock);
    mock->short_waits = 1;
    check(client.call("getMe", J::object(), {}).at("id") == 1 && mock->sent == 2);
    mock->short_waits = 1;
    try {
      client.call("getUpdates", J::object(), {});
      check(false);
    } catch (const cppgram::botapi105::ApiError& e) {
      check(e.code() == 429 && mock->sent == 3);
    }
  }
  auto cmd = [&](string t, int uid = 1) {
    bot.handle(
        {{"chat", {{"id", -5}}}, {"from", {{"id", uid}}}, {"text", "/" + t}});
  };
  for (auto key : {"SHIZU_TYPING", "SHIZU_ANIMATION", "SHIZU_ANIMATION_FILE",
                   "SHIZU_ANIMATION_ID", "START_IMG_URL"})
    unsetenv(key);
  using Transport = shizu::TelegramHttp;
  check(Transport::retry_handshake("https://api.telegram.org/bot123/getUpdates",
                                   CURLE_SSL_CONNECT_ERROR));
  check(!Transport::retry_handshake("/sendMessage", CURLE_SSL_CONNECT_ERROR));
  check(!Transport::retry_handshake("/getUpdates",
                                    CURLE_PEER_FAILED_VERIFICATION));
  auto frames = AnimatedMenu::frames("🎶 ਸਤ ਸ੍ਰੀ ਅਕਾਲ ਜੀ");
  check(frames.size() == 4 && frames.back() == "🎶 ਸਤ ਸ੍ਰੀ ਅਕਾਲ ਜੀ");
  bot.handle({{"chat", {{"id", 123}}},
              {"from", {{"id", 123}, {"first_name", "Shizu"}}},
              {"text", "/start"}});
  check(fake->drafts.size() == 4 && fake->uploads == 1 &&
        fake->method == "sendRichMessage");
  for (auto& draft : fake->drafts)
    check(draft.at("draft_id") == fake->drafts.front().at("draft_id") &&
          draft.dump().find("attach://") == string::npos);
  check(fake->last.dump().find("attach://banner") != string::npos &&
        fake->last.dump().find("buttons") != string::npos);
  cmd("help");
  check(fake->drafts.size() == 4 && fake->uploads == 1 &&
        fake->last.dump().find("cached_animation") != string::npos);
  bot.handle({{"chat", {{"id", 123}}},
              {"from", {{"id", 123}}},
              {"text", "/help help_admin"},
              {"message_id", 8},
              {"rich_message", J::object()},
              {"panel_action", true}});
  check(fake->method == "editMessageText" &&
        fake->last.dump().find("cached_animation") != string::npos);
  fake->reject = 1;
  cmd("help");
  check(fake->last.at("rich_message").at("blocks").at(1).at("type") == "photo");
  setenv("SHIZU_ANIMATION", "false", 1);
  setenv("SHIZU_TYPING", "false", 1);
  cmd("start");
  check(fake->last.contains("rich_message"));
  check(fake->method == "sendRichMessage");
  check(fake->last.dump().find("custom_emoji_id") != string::npos);
  check(fake->last.dump().find("startgroup=true") != string::npos);
  fake->reject = 1;
  cmd("start");
  check(fake->method == "sendRichMessage" &&
        fake->last.dump().find("custom_emoji_id") == string::npos);
  fake->reject = 3;
  cmd("help");
  check(fake->method == "sendPhoto" && fake->last.contains("reply_markup"));
  cmd("help");
  auto menu = fake->last.at("rich_message").at("blocks");
  check(menu.back().at("buttons").size() == 1 &&
        menu.back().dump().find("closehelp") != string::npos);
  check(menu.dump().find("help help_assistant") != string::npos);
  std::vector<string> order;
  for (int i = 6; i < 10; ++i) {
    check(menu.at(i).at("buttons").size() == 3);
    for (auto& b : menu.at(i).at("buttons"))
      order.push_back(b.at("callback_data").get<string>());
  }
  check(order == std::vector<string>{"help help_playlist", "help help_channel",
                                     "help help_assistant", "help help_blchat",
                                     "help help_blusers", "help help_ping",
                                     "help help_admin", "help help_autoplay",
                                     "help help_gcast", "help help_play",
                                     "help help_speed", "help help_info"});
  for (size_t i = 0; i < order.size(); ++i) {
    cmd(order[i]);
    const auto& nav =
        fake->last.at("rich_message").at("blocks").at(4).at("buttons");
    check(nav.at(0).at("callback_data") == (i == 0 ? "help" : order[i - 1]));
    check(nav.at(1).at("callback_data") == order[(i + 1) % order.size()]);
  }
  bot.handle({{"chat", {{"id", -5}}},
              {"from", {{"id", 1}, {"first_name", "Tester"}}},
              {"text", "/help"},
              {"rich_message", J::object()},
              {"panel_action", true},
              {"message_id", 45}});
  check(fake->method == "editMessageText" &&
        fake->last.dump().find("Tester") != string::npos &&
        fake->last.at("rich_message").at("blocks").at(1).at("type") == "photo");
  using Error = cppgram::botapi105::ApiError;
  Error conflict(409, "terminated by other getUpdates request", {}, {}),
      hook(409, "webhook is active", {}, {}), limit(429, "wait", 40, {}),
      server(502, "down", {}, {}), bad(401, "bad", {}, {});
  check(poll_retry(1, &conflict).fatal &&
        poll_retry(1, &hook).reason != poll_retry(1, &conflict).reason);
  check(poll_retry(1, &limit).seconds == 40 && poll_retry(1, &bad).fatal);
  check(poll_retry(3, &server).seconds == 4 && poll_retry(50).seconds == 32);
  Id status = 123;
  bot.report_failure(-5, std::runtime_error("assistant needs group access"),
                     "playback", &status);
  check(status == 0 && fake->method == "editMessageText" &&
        fake->last.dump().find("help help_assistant") != string::npos);
  bot.report_failure(-5, std::runtime_error("private marker"), "search");
  check(fake->last.dump().find("private marker") == string::npos &&
        fake->last.dump().find("table") != string::npos);
  cmd("play bad\nquery");
  check(fake->method == "editMessageText" &&
        fake->last.dump().find("table") != string::npos);
  cmd("help help_assistant");
  check(fake->last.dump().find("help help_blchat") != string::npos);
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
    auto pages = fake->last.at("rich_message").at("blocks");
    check(pages.at(4).at("buttons").size() == 2 &&
          pages.at(5).at("buttons").size() == 1 &&
          pages.at(6).at("buttons").size() == 1);
    check(pages.at(6).dump().find("closehelp") != string::npos);
    check(fake->last.contains("rich_message"));
  }
  for (string language : {"en", "hi", "pa"}) {
    cmd("lang " + language);
    bot.handle({{"chat", {{"id", -5}}},
                {"from", {{"id", 1}, {"first_name", "A <B> & C"}}},
                {"text", "/start"}});
    auto start = fake->last.at("rich_message").at("blocks");
    check(start.at(1).at("blocks").size() == 2 &&
          start.at(1).dump().find("A <B> & C") != string::npos);
    check(start.at(2).at("blocks").at(0).at("cells").size() == 5);
    check(start.at(3).at("blocks").size() == 3 &&
          start.at(3).at("is_open") == true);
    check(start.at(4).at("type") == "blockquote");
    cmd("ping");
    check(fake->last.dump().find("{0}") == string::npos);

    cmd("help");
    auto blocks = fake->last.at("rich_message").at("blocks");
    check(blocks.at(0).at("type") == "heading" && blocks.size() == 12);
    check(blocks.at(1).at("type") == "photo" &&
          blocks.at(2).at("type") == "blockquote");
    check(blocks.at(3).at("is_open") == true &&
          blocks.at(3).at("blocks").at(0).at("is_bordered") == true);
    check(blocks.at(4).at("type") == "divider" &&
          blocks.at(5).at("type") == "blockquote");
    check(blocks.at(10).at("buttons").size() == 2 &&
          blocks.at(10).dump().find("language") != string::npos);
    check(blocks.at(11).at("buttons").size() == 1 &&
          blocks.at(11).dump().find("closehelp") != string::npos);
    cmd("help help_playlist");
    auto table = fake->last.at("rich_message").at("blocks").at(3);
    check(table.at("cells").at(0).at(1).at("is_header") == true);
    check(table.dump().find("/pcreate") != string::npos);
  }
  cmd("play");
  check(fake->last.dump().find("/play") != string::npos);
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
  Id loading = 67;
  bot.enqueue(-5, -5, a, false, &loading);
  check(!loading && fake->method == "editMessageText" &&
        fake->last.at("message_id") == 67);
  auto archivedRoom = bot.rooms.at(-5);
  fake->deny = true;
  bot.retire(archivedRoom);
  check(bot.pending_deletes.empty());
  fake->deny = false;
  check(fake->last.dump().find("buttons") == string::npos &&
        fake->last.dump().find("table") != string::npos);
  check(fake->last.dump().find("hqdefault.jpg") != string::npos);

  check(voice->now.path == "a.mp3");
  {
    auto room = bot.rooms.at(-5);
    room.songs.front()["title"] = "SANDD || Gaggu Sajjan || official video";
    room.songs.front()["requester"] = "A · B";
    auto card = rich::document("", nullptr, "", true, bot.player_body(room));
    auto blocks = card.at("blocks");
    check(blocks.size() == 2 && blocks.at(0).at("text").is_string());
    auto cells = blocks.at(1).at("cells");
    check(cells.at(0).at(1).at("text") == "SANDD — Gaggu Sajjan");
    check(cells.at(1).at(1).at("text") == "2:00");
    check(cells.at(2).at(1).at("text") == "A · B");
  }
  loading = 68;
  bot.enqueue(-5, -5, b, false, &loading);
  check(!loading && fake->rich_sends.back().dump().find("#1") != string::npos);
  check(fake->deleted.back() == std::pair<Id, Id>{-5, 68});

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
  fake->rich_sends.clear();
  cmd("skip");
  check(fake->rich_sends.size() == 2);
  check(fake->rich_sends.front().at(1).at("cells").size() == 2);
  check(fake->rich_sends.back().dump().find("hidepanel") != string::npos);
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
  for (int i = 0; i < 9; ++i) {
    auto item = a;
    item["title"] = "Test " + to_string(i);
    bot.enqueue(-5, -5, item, false);
  }
  for (int i = 0; i < 6; ++i) {
    voice->ended(-5, false);
    bot.drain();
    check(bot.rooms.at(-5).songs.front()["title"] ==
          "Test " + to_string(i + 1));
  }
  auto base = steady_clock::now();
  bot.monitor(base + 5s);
  voice->tick++;
  bot.monitor(base + 12s);
  check(voice->recoveries == 0);
  bot.monitor(base + 25s);
  check(voice->recoveries == 1 && bot.rooms.at(-5).songs.size() == 3);
  bot.next(-5);
  cmd("pause");
  bot.monitor(base + 60s);
  bot.monitor(base + 90s);
  check(voice->recoveries == 1);
  cmd("resume");
  voice->state = VoiceHealth::missing;
  bot.monitor(base + 100s);
  voice->tick++;
  bot.monitor(base + 106s);
  check(voice->recoveries == 2);
  voice->state = VoiceHealth::muted;
  bot.monitor(base + 140s);
  bot.monitor(base + 165s);
  check(voice->recoveries == 2 && bot.rooms.contains(-5));
  cmd("stop");
  fake->deleted.clear();
  auto incoming = [&](Id chat, Id message, string text, bool button = false) {
    bot.handle({{"from", {{"id", 1}}},
                {"chat", {{"id", chat}}},
                {"message_id", message},
                {"text", text},
                {"panel_action", button}});
  };
  incoming(1, 100, "/start");
  incoming(-5, 101, "/help@demo");
  incoming(-5, 102, "/ping@elsewhere");
  incoming(-5, 103, "/bogus");
  incoming(-5, 104, "/help", true);
  incoming(-5, 105, "ordinary");
  check(fake->deleted == std::vector<std::pair<Id, Id>>{{1, 100}, {-5, 101}});
  fake->deny = true;
  incoming(-5, 106, "/ping");
  check(fake->method == "sendRichMessage");
  check(bot.pending_deletes.empty());
  fake->deny = false;
  fake->throttle = 1;
  incoming(-5, 107, "/ping");
  check(bot.pending_deletes.size() == 1);
  bot.retry_deletes(steady_clock::now()+3s);
  check(bot.pending_deletes.size() == 1);
  bot.retry_deletes(steady_clock::now()+10s);
  check(bot.pending_deletes.empty() && fake->deleted.back().second == 107);
  incoming(1, 108, "/queue");
  check(fake->deleted.back() == std::pair<Id,Id>{1,108});
  RoomState bulk;
  for (Id i=1; i<=105; ++i) bulk.receipts[i].emplace_back(-5, 300+i);
  auto before_bulk = fake->deleted.size();
  fake->throttle = 1;
  bot.clear_notices(bulk,true);
  check(fake->deleted.size()==before_bulk+5 && bot.pending_deletes.size()==1);
  bot.retry_deletes(steady_clock::now()+10s);
  check(fake->deleted.size()==before_bulk+105 && bot.pending_deletes.empty());
  fake->deleted.clear();
  cmd("autoplay off");
  fake->response_id = 200;
  bot.enqueue(-5, -5, a, false);
  fake->response_id = 201;
  loading = 190;
  bot.enqueue(-5, -5, b, false, &loading);
  fake->response_id = 202;
  bot.enqueue(-5, -5, b, false);
  check(fake->deleted == std::vector<std::pair<Id, Id>>{{-5, 190}});
  fake->response_id = 203;
  voice->ended(-5, false);
  bot.drain();
  check(fake->deleted ==
        std::vector<std::pair<Id, Id>>{{-5, 190}, {-5, 200}, {-5, 201}});
  fake->response_id = 204;
  bot.enqueue(-5, -5, a, true);
  check(fake->deleted.back() == std::pair<Id, Id>{-5, 203});
  fake->response_id = 205;
  cmd("skip");
  check(fake->deleted.size() == 5 && fake->deleted.back().second == 204);
  fake->response_id = 206;
  cmd("skip");
  check(fake->deleted.size() == 7 && fake->deleted.back().second == 202);
  voice->ended(-5, false);
  bot.drain();
  check(fake->deleted.back().second == 206 && bot.rooms.empty());
  fake->response_id = 210;
  bot.enqueue(-5, -5, a, false);
  fake->response_id = 211;
  bot.enqueue(-5, -5, b, false);
  fake->response_id = 212;
  bot.enqueue(-5, -5, b, false);
  cmd("clear");
  check(fake->deleted.back().second == 212 &&
        bot.rooms.at(-5).receipts.empty());
  cmd("stop");
  check(fake->deleted.back().second == 210);
  fs::remove_all(dir);
  std::cout << count << " offline checks passed\n";
}
