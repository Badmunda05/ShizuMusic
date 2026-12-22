#include <sys/sysinfo.h>
#include <sys/utsname.h>

#include "music.hpp"

static string system_summary() {
  struct utsname os{};
  struct sysinfo host{};
  string result;
  if (uname(&os) == 0) result = string(os.sysname) + " " + os.release;
  result += " · CPU threads " + to_string(std::thread::hardware_concurrency());
  if (sysinfo(&host) == 0) {
    result += "\nRAM free / total " +
              to_string(host.freeram * host.mem_unit >> 20) + " / " +
              to_string(host.totalram * host.mem_unit >> 20) + " MiB";
    result += "\nUptime " + to_string(host.uptime / 60) + " min";
  }
  std::error_code ec;
  auto space = fs::space(".", ec);
  if (!ec)
    result += "\nDisk available / total " + to_string(space.available >> 20) +
              " / " + to_string(space.capacity >> 20) + " MiB";
  return result;
}

void Music::handle(J m) {
  if (!m.contains("from") || !m.contains("chat") ||
      m.at("from").value("is_bot", false))
    return;
  Id chat = m.at("chat").at("id"), uid = m.at("from").at("id");
  string text = m.value("text", "");
  if (!text.starts_with("/")) return;
  auto [cmd, arg] = split(text.substr(1));
  auto at = cmd.find('@');
  if (at != string::npos) {
    if (cmd.substr(at + 1) != username) return;
    cmd.resize(at);
  }
  auto who = to_string(uid), where = to_string(chat);
  if (uid != owner &&
      (db["blocked"].contains(who) || db["blocked"].contains(where) ||
       db["banned"].contains(where)))
    return;
  auto reply = [&](string t) { send(chat, t); };
  auto L = [&](string k) { return tr(chat, k); };
  auto& s = settings(chat);
  if (!s.contains("seen")) {
    s["seen"] = true;
    store.save();
  }
  const bool clicked = m.value("panel_action", false);
  auto menu = [&](string text, J rows, string pic = "") {
    if (clicked && m.contains("rich_message") &&
        env("RICH_MESSAGES", "true") != "false") {
      try {
        call("editMessageText",
             {{"chat_id", chat},
              {"message_id", m.at("message_id")},
              {"rich_message",
               rich::document(text, rows, pic,
                              env("CUSTOM_EMOJI", "true") != "false")}});
        return;
      } catch (const cppgram::botapi105::ApiError& e) {
        if (e.code() != 400) throw;
        if (e.description().find("not modified") != string::npos) return;
      }
    }
    send(chat, text, rows, pic);
  };
  if (clicked && cmd == "closehelp") {
    call("deleteMessage",
         {{"chat_id", chat}, {"message_id", m.at("message_id")}});
    return;
  }
  if (cmd == "start") {
    string message =
        subst(subst(L("onboarding_greeting"), "{0}", who), "{1}",
              m.at("from").value("first_name", "")) +
        "\n" +
        subst(L("onboarding_intro"), "{0}", env("BOT_NAME", "Shizu Music"));
    const auto& dict = languages.at(s.value("lang", "en"));
    if (dict.contains("onboarding_features_rows")) {
      message += "\n\n" + L("onboarding_features_heading");
      for (auto& row : dict.at("onboarding_features_rows"))
        if (row.is_array() && row.size() > 1)
          message += "\n" + plain(row.at(0).get<string>() + " · " +
                                  row.at(1).get<string>());
      message += "\n\n" + L("onboarding_powered_by");
    }
    auto add = rich::button(L("btn_add_me"),
                            "https://t.me/" + username + "?startgroup=true",
                            "5222148368955877900", "success");
    auto support =
        rich::button(L("btn_support"), tg(env("SUPPORT_GROUP", "PBXCHATS")),
                     "5886666250158870040");
    auto updates =
        rich::button(L("btn_updates"), tg(env("UPDATES_CHANNEL", "PBX_UPDATE")),
                     "5985833664884250583", "success");
    auto help =
        rich::button(L("btn_help"), "help", "5222108309795908493", "success");
    J rows = J::array();
    if (chat > 0) {
      rows.push_back(J::array({add}));
      rows.push_back(J::array({support, updates}));
      rows.push_back(J::array({help}));
      J links = J::array();
      if (!env("OWNER_USER").empty())
        links.push_back(rich::button(L("btn_owner"), tg(env("OWNER_USER")),
                                     "5391034312759980875"));
      links.push_back(
          rich::button(L("btn_source_short"),
                       "https://github.com/Badmunda05/ShizuMusic/tree/master",
                       "5289862389552919154", "success"));
      rows.push_back(links);
      rows.push_back(J::array({rich::button(L("btn_language"), "language",
                                            "5409109841538994759")}));
    } else {
      rows.push_back(J::array({add, support}));
      rows.push_back(J::array({help}));
    }
    menu(message, rows,
         env("START_IMG_URL", "https://files.catbox.moe/jgt2vm.png"));
    return;
  }
  if (cmd == "help") {
    auto& cats = languages["en"]["help_categories"];
    if (cats.contains(arg)) {
      auto category = languages.at(s.value("lang", "en"))
                          .value("help_categories", J::object())
                          .value(arg, cats.at(arg));
      string msg = plain(category.value("title", "") + "\n" +
                         category.value("desc", ""));
      for (auto& row : category["rows"])
        if (row.is_array() && row.size() >= 2)
          msg += "\n" + plain(row.at(0).get<string>() + " · " +
                              row.at(1).get<string>());
      menu(msg, J::array({J::array({btn(L("btn_back"), "help")}),
                          J::array({rich::button(L("btn_close"), "closehelp",
                                                 "5778527486270770928",
                                                 "danger")})}));
      return;
    }
    J kb = J::array();
    static const std::pair<string, string> layout[] = {
        {"admin", "5391034312759980875"},   {"autoplay", "5931621672846103580"},
        {"gcast", "5771695636411847302"},   {"blchat", "5872829476143894491"},
        {"blusers", "5872829476143894491"}, {"ping", "5897607722295103204"},
        {"play", "5891249688933305846"},    {"speed", "5877260593903177342"},
        {"info", "5877495434124988415"},    {"playlist", "5843862283964390528"},
        {"channel", "5771868281212245617"}};
    for (const auto& [key, icon] : layout) {
      if (kb.empty() || kb.back().size() == 3) kb.push_back(J::array());
      kb.back().push_back(
          rich::button(L("help_btn_" + key), "help help_" + key, icon,
                       kb.back().size() == 1 ? "success" : "primary"));
    }
    kb.push_back(J::array(
        {rich::button(L("btn_home"), "start", "5967822972931542886", "success"),
         rich::button(L("btn_close"), "closehelp", "5778527486270770928",
                      "danger")}));
    menu(L("help_pick_category_title"), kb);
    return;
  }
  if (cmd == "repo")
    return reply("https://github.com/Badmunda05/ShizuMusic/tree/master");
  if (cmd == "id") {
    string result = "User " + who + "\nChat " + where;
    if (m.contains("reply_to_message") &&
        m["reply_to_message"].contains("from"))
      result +=
          "\nReply " + to_string(m["reply_to_message"]["from"]["id"].get<Id>());
    return reply(result);
  }
  if (cmd == "ping") {
    auto b = steady_clock::now();
    call("getMe", J::object());
    return reply(
        L("ping_title") + "\n" +
        to_string(
            duration_cast<milliseconds>(steady_clock::now() - b).count()) +
        " ms · CppGram 2.0.0");
  }
  if (cmd == "language" || cmd == "setlang" || cmd == "lang") {
    if (!languages.contains(arg)) {
      menu(L("lang_1"), J::array({J::array({btn("English", "lang en"),
                                            btn("हिन्दी", "lang hi"),
                                            btn("ਪੰਜਾਬੀ", "lang pa")})}));
      return;
    }
    if (chat < 0 && !admin(chat, uid)) return reply(L("admin_only_title"));
    s["lang"] = arg;
    store.save();
    if (clicked) {
      menu("🌐 " + arg, J::array({J::array({btn(L("btn_home"), "start"),
                                            btn(L("btn_help"), "help")})}));
      return;
    }
    return reply("🌐 " + arg);
  }
  auto ref = m.value("reply_to_message", J::object());
  if (uid == owner) {
    if (cmd == "stats") {
      size_t users = 0, groups = 0;
      for (const auto& [key, value] : db["chats"].items()) {
        if (value.value("seen", false))
          key.starts_with("-") ? ++groups : ++users;
      }
      return reply(system_summary() + "\n" + store.statistics() + "\nChats " +
                   to_string(groups) + " · Users " + to_string(users) +
                   "\nStreaming " + to_string(rooms.size()) + " · Blocked " +
                   to_string(db["blocked"].size()) + "\nPlays " +
                   to_string(db.value("plays", Id{})) + " · Broadcasts " +
                   to_string(db.value("broadcasts", Id{})));
    }
    if (cmd == "blocklist")
      return reply("Blocked IDs\n" + db["blocked"].dump());
    if (cmd == "logger") {
      db["logger"] = arg == "on";
      store.save();
      return reply(db["logger"] == true ? "Logging on" : "Logging off");
    }
    if (cmd == "gblock" || cmd == "gunblock" || cmd == "ublock" ||
        cmd == "uunblock") {
      Id target = arg.empty() ? ref.at("from").at("id").get<Id>()
                              : number(split(arg).first);
      if ((cmd[0] == 'g') != (target < 0) || target == owner)
        return reply("Check the target ID.");
      if (cmd.find("unblock") != string::npos) {
        if (db["blocked"].is_object()) db["blocked"].erase(to_string(target));
      } else {
        db["blocked"][to_string(target)] = true;
        close(target);
      }
      store.save();
      return reply("Block list updated.");
    }
    if (cmd == "speedtest" || cmd == "spt")
      return reply(capture("speedtest-cli --simple --secure"));
    if (cmd == "broadcast" || cmd == "gcast") {
      std::set<string> flags;
      while (arg.starts_with("-")) {
        auto [key, tail] = split(arg);
        if (key != "-pin" && key != "-pinloud" && key != "-user" &&
            key != "-nogroup")
          break;
        flags.insert(key);
        arg = tail;
      }
      if (ref.empty() && arg.empty())
        return reply("Reply to a message or supply announcement text.");
      int ok = 0, failed = 0;
      for (auto& [key, info] : db["chats"].items())
        if (info.contains("seen") && !db["blocked"].contains(key)) {
          auto target = number(key);
          if (target > 0 && !flags.contains("-user")) continue;
          if (target < 0 && flags.contains("-nogroup")) continue;
          try {
            auto copy =
                ref.empty()
                    ? call("sendMessage", {{"chat_id", target}, {"text", arg}})
                    : call("copyMessage",
                           {{"chat_id", target},
                            {"from_chat_id", chat},
                            {"message_id", ref.at("message_id")}});
            ++ok;
            if (target < 0 &&
                (flags.contains("-pin") || flags.contains("-pinloud"))) {
              try {
                call("pinChatMessage",
                     {{"chat_id", target},
                      {"message_id", copy.at("message_id")},
                      {"disable_notification", !flags.contains("-pinloud")}});
              } catch (...) {
              }
            }
          } catch (...) {
            ++failed;
          }
          std::this_thread::sleep_for(100ms);
        }
      db["broadcasts"] = db.value("broadcasts", Id{}) + 1;
      store.save();
      return reply(to_string(ok) + " delivered, " + to_string(failed) +
                   " failed.");
    }
  }
  auto file = [&](bool all) {
    for (string key : {"audio", "video", "voice", "document", "photo",
                       "animation", "sticker", "video_note"}) {
      if (!ref.contains(key) ||
          (!all && key != "audio" && key != "video" && key != "voice"))
        continue;
      J media = key == "photo" ? ref.at(key).back() : ref.at(key);
      if (media.value("file_size", Id{}) > 50 * 1024 * 1024 ||
          media.value("duration", 0) > 1800)
        throw std::runtime_error("media limit");
      auto data = call("getFile", {{"file_id", media.at("file_id")}});
      string path = "downloads/tg_" + where + "_" +
                    to_string(m.at("message_id").get<Id>());
      fs::create_directories("downloads");
      api.download(data.at("file_path"), path);
      return J{{"path", path},
               {"title", media.value("title", media.value("file_name", key))},
               {"duration", media.value("duration", 0)},
               {"video", key == "video"}};
    }
    return J::object();
  };
  if (cmd == "tm" || cmd == "tgm") {
    auto t = file(true);
    if (t.empty())
      return reply("Reply to media to publish a public ShizuBox link.");
    string path = t.at("path");
    string url;
    try {
      url = J::parse(http("https://api.shizu.live/files", "", "", path))
                .at("url");
    } catch (...) {
      fs::remove(path);
      throw;
    }
    fs::remove(path);
    if (!url.starts_with("https://api.shizu.live/f/"))
      throw std::runtime_error("invalid response");
    return reply(url);
  }
  if (cmd == "addchannel" || cmd == "setchannel" || cmd == "delchannel" ||
      cmd == "removechannel") {
    if (chat >= 0 || !admin(chat, uid)) return reply(L("admin_only_title"));
    if (cmd == "delchannel" || cmd == "removechannel") {
      if (s.contains("channel")) close(s.at("channel"));
      s.erase("channel");
      store.save();
      return reply("Channel unlinked.");
    }
    J target = arg.starts_with("@") ? J(arg) : J(number(arg));
    auto channel = call("getChat", {{"chat_id", target}});
    Id dest = channel.at("id");
    if (channel.at("type") != "channel" || !admin(dest, uid) ||
        !admin(dest, call("getMe", J::object()).at("id")))
      return reply("Admin access required in both chats.");
    s["channel"] = dest;
    store.save();
    return reply("Channel linked.");
  }
  Id id = chat;
  static const std::set<string> channelCommands = {
      "cplay",     "cvplay",     "cplayforce", "cvplayforce", "cpplay",
      "cpause",    "cresume",    "cskip",      "cstop",       "cend",
      "cclear",    "cseek",      "cseekback",  "cspeed",      "cspeedreset",
      "cbass",     "cbassoff",   "ceffecton",  "ceffectoff",  "ceffects",
      "cautoplay", "cthumbnail", "cqueue",     "chidepanel"};
  if (channelCommands.contains(cmd)) {
    if (!s.contains("channel")) return reply("Use /addchannel first.");
    id = s.at("channel");
    cmd.erase(0, 1);
  }
  if (db["blocked"].contains(to_string(id))) return;
  auto& opt = settings(id);
  if (cmd == "pcreate" || cmd == "padd" || cmd == "premove" || cmd == "pview" ||
      cmd == "pdelete" || cmd == "pplay") {
    auto [name, q] = split(arg);
    auto& lists = db["lists"][who];
    if (lists.is_null()) lists = J::object();
    for (auto& [key, _] : lists.items())
      if (playlist_key(key) == playlist_key(name)) {
        name = key;
        break;
      }
    if (cmd == "pview" && name.empty()) {
      string out = "Playlists";
      for (auto& [key, v] : lists.items())
        out += "\n" + key + " · " + to_string(v.size());
      return reply(out);
    }
    if (name.empty() || name.size() > 48)
      return reply("/" + cmd + " <playlist name>");
    if (cmd == "pcreate") {
      if (lists.contains(name) || lists.size() >= 10)
        return reply("Already exists or playlist limit reached.");
      lists[name] = J::array();
    } else if (!lists.contains(name))
      return reply("Playlist not found.");
    else if (cmd == "pdelete")
      lists.erase(name);
    else {
      auto& list = lists[name];
      if (cmd == "pview") {
        string out = name;
        int i = 0;
        for (auto& t : list)
          out += "\n" + to_string(++i) + ". " + t.value("title", "");
        return reply(out);
      }
      if (cmd == "padd") {
        if (list.size() >= 50) return reply("Playlist limit is 50.");
        if (q.empty() && !rooms.contains(id))
          return reply("Use /padd <name> <song>.");
        auto batch = playlist(q, false, 50 - list.size());
        if (!batch.empty()) {
          size_t added = 0;
          for (auto& t : batch)
            if (add_unique(list, t)) ++added;
          store.save();
          return reply(to_string(added) + " added to " + name);
        }
        auto t = q.empty() ? rooms.at(id).songs.front() : search(q, false);
        if (!t.contains("id"))
          return reply("Only YouTube tracks are persistent.");
        if (!add_unique(list, t)) return reply("Track already in playlist.");
      }
      if (cmd == "premove") {
        Id n = number(q);
        if (n < 1 || size_t(n) > list.size())
          return reply("Invalid track number.");
        list.erase(list.begin() + n - 1);
      }
      if (cmd == "pplay") {
        if (id >= 0 || list.empty())
          return reply("Use a nonempty playlist in a group.");
        for (auto& t : list) {
          if (rooms.contains(id) && rooms.at(id).songs.size() >= 20) break;
          enqueue(id, chat, t, false);
        }
        return;
      }
    }
    store.save();
    return reply("✓ " + name);
  }
  if (id >= 0) return;
  if (m.value("panel_action", false)) {
    if (!rooms.contains(id) || rooms.at(id).origin != chat ||
        rooms.at(id).panel != m.value("message_id", Id{0}))
      return;
    if (cmd == "hidepanel") {
      if (!admin(chat, uid)) return;
      retire(rooms.at(id));
      return;
    }
  }
  bool force = cmd == "playforce" || cmd == "vplayforce";
  if (cmd == "play" || cmd == "vplay" || force) {
    if (force && !admin(chat, uid)) return reply(L("admin_only_title"));
    if (rooms.contains(id) && rooms.at(id).songs.size() >= 20)
      return reply("Queue limit is 20.");
    reply(L("play_processing_title"));
    auto batch =
        playlist(arg, cmd.starts_with("v"),
                 rooms.contains(id) ? 20 - rooms.at(id).songs.size() : 20);
    if (!batch.empty()) {
      bool first = true;
      for (auto& item : batch) {
        if (first) {
          enqueue(id, chat, item, force);
          first = false;
        } else
          rooms.at(id).songs.push_back(item);
      }
      return reply(to_string(batch.size()) + " tracks added.");
    }
    auto t = file(false);
    if (t.empty() && !arg.empty()) t = search(arg, cmd.starts_with("v"));
    if (t.empty()) return reply("/play <song name or YouTube URL>");
    t["requester"] = m.at("from").value("first_name", who);
    enqueue(id, chat, t, force);
    if (db.value("logger", false) && !env("LOGGER_ID").empty()) try {
        string log = env("LOGGER_ID");
        if (log.starts_with("https://t.me/")) log = "@" + log.substr(13);
        J dest = log.starts_with("@") ? J(log) : J(number(log));
        call("sendMessage",
             {{"chat_id", dest}, {"text", "Playback in " + where}});
      } catch (...) {
      }
    return;
  }
  if (cmd == "queue") {
    if (!rooms.contains(id)) return reply(L("skip_empty_note"));
    string out = "Queue";
    int i = 0;
    for (auto& t : rooms.at(id).songs)
      out += "\n" + to_string(++i) + ". " + t.value("title", "");
    return reply(out);
  }
  static const std::set<string> controls = {
      "pause",      "resume",   "skip",    "stop",     "end",       "clear",
      "seek",       "seekback", "reboot",  "autoplay", "thumbnail", "speed",
      "speedreset", "bass",     "bassoff", "effecton", "effectoff", "effects"};
  if (!controls.contains(cmd)) return;
  bool preference = cmd == "autoplay" || cmd == "thumbnail";
  if ((!preference || !arg.empty()) && !admin(chat, uid))
    return reply(L("admin_only_title"));
  if (preference) {
    std::transform(arg.begin(), arg.end(), arg.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    string k = cmd == "autoplay" ? "auto" : "thumb";
    auto [a, b] = split(arg);
    if (a == "toggle") a = opt.value(k, k == "thumb") ? "off" : "on";
    if (a == "enable" || a == "start") a = "on";
    if (a == "disable" || a == "stop") a = "off";
    if (a == "language") a = "lang";
    if (a == "on" || a == "off") {
      opt[k] = a == "on";
    } else if (cmd == "autoplay" && (a == "lang" || a == "mood")) {
      string choices =
          a == "lang" ? "auto hindi english punjabi brazilian russian korean "
                        "japanese spanish arabic turkish tamil telugu bengali "
                        "marathi gujarati bhojpuri haryanvi urdu french chinese"
                      : "any romantic sad happy party chill workout bhajan "
                        "retro rap acoustic funk phonk";
      if (b.empty() || b.find(' ') != string::npos ||
          (" " + choices + " ").find(" " + b + " ") == string::npos)
        return reply("Choose one of " + choices);
      opt[a == "lang" ? "autolang" : "mood"] = b;
    } else if (!a.empty()) {
      return reply("/" + cmd + " on | off");
    }
    if (!a.empty()) {
      store.save();
      if (rooms.contains(id)) {
        if (k == "auto") rooms.at(id).mix.reset();
        rooms.at(id).refresh = steady_clock::now();
      }
      if (m.value("panel_action", false)) return;
    }
    return reply(cmd + " " + (opt.value(k, k == "thumb") ? "on" : "off") + " " +
                 opt.value("autolang", "") + " " + opt.value("mood", ""));
  }
  if (cmd == "stop" || cmd == "end" || cmd == "reboot") {
    close(id);
    return reply(L("stop_stopped_title"));
  }
  if (!rooms.contains(id)) return reply(L("skip_empty_note"));
  auto& r = rooms.at(id);
  if (cmd == "skip") {
    next(id);
    return reply(L("skip_skipped_title"));
  }
  if (cmd == "clear") {
    r.songs.resize(1);
    return reply("Cleared upcoming tracks.");
  }
  if (cmd == "pause" || cmd == "resume") {
    bool paused = cmd == "pause";
    if (paused != r.paused) {
      voice->pause(id, paused);
      r.src.offset = r.position();
      r.since = steady_clock::now();
      r.paused = paused;
      r.refresh = steady_clock::now();
    }
    return reply(L(cmd + "_title"));
  }
  int pos = r.position();
  if (cmd == "seek" || cmd == "seekback") {
    auto n = number(arg);
    if (n < 0 || n > 1800)
      return reply("Please enter seconds between 0 and 1800.");
    pos = std::max(0, pos + int(n) * (cmd == "seek" ? 1 : -1));
    if (pos >= r.songs.front().value("duration", 0))
      return reply("Position beyond track.");
  }
  if (cmd == "speed" || cmd == "speedreset") {
    double v = cmd == "speed" ? stod(arg) : 1;
    if (!(v >= 0.25 && v <= 4)) return reply("Speed range 0.25–4.");
    opt["speed"] = v;
  }
  if (cmd == "bass" || cmd == "bassoff") {
    Id v = cmd == "bass" ? number(arg) : 0;
    if ((cmd == "bass" && v < 1) || v > 20) return reply("Bass range 1–20.");
    opt["bass"] = v;
  }
  if (cmd == "effecton" || cmd == "effectoff")
    opt["effects"] = cmd == "effecton";
  if (cmd == "effects")
    return reply("Speed " + to_string(opt.value("speed", 1.0)) + " · Bass " +
                 to_string(opt.value("bass", 0)));
  store.save();
  play(id, pos, false);
}
