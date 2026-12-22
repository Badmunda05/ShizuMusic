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
  static const std::set<string> channelCommands = {
      "cplay",     "cvplay",     "cplayforce", "cvplayforce", "cpplay",
      "cpause",    "cresume",    "cskip",      "cstop",       "cend",
      "cclear",    "cseek",      "cseekback",  "cspeed",      "cspeedreset",
      "cbass",     "cbassoff",   "ceffecton",  "ceffectoff",  "ceffects",
      "cautoplay", "cthumbnail", "cqueue"};
  static const std::set<string> controls = {
      "pause",      "resume",   "skip",    "stop",     "end",       "clear",
      "seek",       "seekback", "reboot",  "autoplay", "thumbnail", "speed",
      "speedreset", "bass",     "bassoff", "effecton", "effectoff", "effects"};
  const bool clicked = m.value("panel_action", false);
  static const std::set<string> general = {
      "start",      "help",          "repo",       "id",
      "ping",       "language",      "setlang",    "lang",
      "tm",         "tgm",           "addchannel", "setchannel",
      "delchannel", "removechannel", "pcreate",    "padd",
      "premove",    "pview",         "pdelete",    "pplay"};
  static const std::set<string> owner_only = {
      "stats",    "blocklist", "logger", "gblock",    "gunblock", "ublock",
      "uunblock", "speedtest", "spt",    "broadcast", "gcast"};
  static const std::set<string> playback = {"play", "vplay", "playforce",
                                            "vplayforce", "queue"};
  if (!clicked &&
      (general.contains(cmd) || (uid == owner && owner_only.contains(cmd)) ||
       playback.contains(cmd) || controls.contains(cmd) || channelCommands.contains(cmd)))
    erase_message(chat, m.value("message_id", Id{0}), "command");
  auto reply = [&](string t) { send(chat, t); };
  auto L = [&](string k) { return tr(chat, k); };
  auto& s = settings(chat);
  if (!s.contains("seen")) {
    s["seen"] = true;
    store.save();
  }
  auto menu = [&](string text, J rows, string pic = "", J body = nullptr) {
    if (animation.show(
            api, chat,
            clicked && m.contains("rich_message") ? m.value("message_id", Id{0})
                                                  : 0,
            m.value("message_thread_id", Id{0}), text, rows, pic, body))
      return;
    if (clicked && m.contains("rich_message") &&
        env("RICH_MESSAGES", "true") != "false") {
      try {
        call("editMessageText",
             {{"chat_id", chat},
              {"message_id", m.at("message_id")},
              {"rich_message",
               rich::document(text, rows, pic,
                              env("CUSTOM_EMOJI", "true") != "false", body)}});
        return;
      } catch (const cppgram::botapi105::ApiError& e) {
        if (e.code() != 400) throw;
        if (e.description().find("not modified") != string::npos) return;
      }
    }
    send(chat, text, rows, pic, body);
  };
  if (clicked && cmd == "closehelp") {
    call("deleteMessage",
         {{"chat_id", chat}, {"message_id", m.at("message_id")}});
    return;
  }
  if (cmd == "start") {
    const auto& dict = languages.at(s.value("lang", "en"));
    string name = m.at("from").value("first_name", who);
    string bot = env("BOT_NAME", "Shizu Music");
    auto greeting = subst(L("onboarding_greeting"), "{0}", who);
    auto intro = L("onboarding_intro");
    auto insert = [](string pattern, string marker, J value) -> J {
      auto at = pattern.find(marker);
      if (at == string::npos) return pattern;
      return J::array(
          {pattern.substr(0, at), value, pattern.substr(at + marker.size())});
    };
    auto paragraph = [](J text) {
      return J{{"type", "paragraph"}, {"text", text}};
    };
    auto details = [](string title, J blocks) {
      return J{{"type", "details"},
               {"summary", title},
               {"is_open", true},
               {"blocks", blocks}};
    };
    J welcome = J::array(
        {paragraph(insert(greeting, "{1}",
                          J{{"type", "url"},
                            {"text", name},
                            {"url", "tg://user?id=" + who}})),
         paragraph(insert(intro, "{0}", J{{"type", "bold"}, {"text", bot}}))});
    string message = subst(greeting, "{1}", name) + "\n" +
                     subst(intro, "{0}", bot) + "\n\n" +
                     L("onboarding_features_heading");
    const auto& headers = dict.at("onboarding_features_headers");
    J cells = J::array({rich::pair_row(headers.at(0), headers.at(1), true)});
    for (const auto& row : dict.at("onboarding_features_rows")) {
      string left = plain(row.at(0)), right = plain(row.at(1));
      cells.push_back(rich::pair_row(left, right));
      message += "\n" + left + " · " + right;
    }
    J reasons = J::array();
    message += "\n\n" + L("onboarding_why_heading");
    string raw = dict.at("onboarding_why_body");
    for (size_t start = 0; start < raw.size();) {
      auto end = raw.find("</p>", start);
      auto line = plain(raw.substr(start, end - start));
      if (!line.empty()) {
        reasons.push_back(paragraph(line));
        message += "\n" + line;
      }
      if (end == string::npos) break;
      start = end + 4;
    }
    auto footer = L("onboarding_powered_by");
    message += "\n\n" + footer;
    J credit = footer;
    auto pos = footer.find("»");
    if (pos != string::npos)
      credit = J::array({footer.substr(0, pos + 2) + " ",
                         J{{"type", "url"},
                           {"text", footer.substr(pos + 2)},
                           {"url", tg(env("SUPPORT_GROUP", "PBXCHATS"))}}});
    J body = J::array({nullptr, J{{"type", "blockquote"}, {"blocks", welcome}},
                       details(L("onboarding_features_heading"),
                               J::array({rich::table(cells)})),
                       details(L("onboarding_why_heading"), reasons),
                       rich::quote(credit)});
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
         env("START_IMG_URL", "https://files.catbox.moe/jgt2vm.png"), body);
    return;
  }
  if (cmd == "help") {
    auto image = env("START_IMG_URL", "https://files.catbox.moe/jgt2vm.png");
    const auto& dict = languages.at(s.value("lang", "en"));
    auto& cats = languages["en"]["help_categories"];
    // Wide rows first. Navigation follows the same order as the menu.
    static const std::pair<string, string> layout[] = {
        {"playlist", "5843862283964390528"},
        {"channel", "5771868281212245617"},
        {"assistant", "6007938409857815902"},
        {"blchat", "5872829476143894491"},
        {"blusers", "5872829476143894491"},
        {"ping", "5897607722295103204"},
        {"admin", "5391034312759980875"},
        {"autoplay", "5931621672846103580"},
        {"gcast", "5771695636411847302"},
        {"play", "5891249688933305846"},
        {"speed", "5877260593903177342"},
        {"info", "5877495434124988415"}};
    auto home =
        rich::button(L("btn_home"), "start", "5967822972931542886", "success");
    auto closeButton = rich::button(L("btn_close"), "closehelp",
                                    "5778527486270770928", "danger");
    if (cats.contains(arg)) {
      auto category = languages.at(s.value("lang", "en"))
                          .value("help_categories", J::object())
                          .value(arg, cats.at(arg));
      auto title = plain(category.value("title", ""));
      auto desc = plain(category.value("desc", ""));
      string msg = title + "\n" + desc;
      J cells = J::array(
          {rich::pair_row(L("kv_command"), L("kv_description"), true)});
      for (auto& row : category["rows"]) {
        if (!row.is_array() || row.size() < 2) continue;
        auto left = plain(row.at(0)), right = plain(row.at(1));
        msg += "\n" + left + " · " + right;
        cells.push_back(
            rich::pair_row(rich::commands(left), rich::commands(right)));
      }
      J body = J::array({nullptr, rich::heading(title),
                         J{{"type", "paragraph"}, {"text", desc}},
                         rich::table(cells)});
      size_t index = 0;
      constexpr auto count = std::size(layout);
      while (index < count && "help_" + layout[index].first != arg) ++index;
      auto target = [&](size_t i) {
        return "help help_" + layout[i % count].first;
      };
      auto back =
          rich::button(L("btn_back"), index == 0 ? "help" : target(index - 1),
                       "5222108309795908493", "success");
      auto nextPage = rich::button(L("kv_next"), target(index + 1),
                                   "5931621672846103580", "primary");
      menu(msg,
           J::array({J::array({back, nextPage}),
                     J::array({rich::button(L("btn_home"), "help",
                                            "5967822972931542886", "success")}),
                     J::array({closeButton})}),
           image, body);
      return;
    }
    J kb = J::array();
    for (const auto& [key, icon] : layout) {
      if (kb.empty() || kb.back().size() == 3) kb.push_back(J::array());
      kb.back().push_back(
          rich::button(L("help_btn_" + key), "help help_" + key, icon,
                       kb.back().size() == 1 ? "success" : "primary"));
    }
    kb.push_back(
        J::array({home, rich::button(L("btn_language"), "language",
                                     "5409109841538994759", "primary")}));
    kb.push_back(J::array({closeButton}));
    auto title = L("help_pick_category_title");
    auto name = m.at("from").value("first_name", who);
    auto note =
        subst(subst(L("help_pick_category_note"), "{0}", who), "{1}", name);
    auto headers =
        dict.value("onboarding_features_headers",
                   languages.at("en").at("onboarding_features_headers"));
    auto features = dict.value("help_features_rows",
                               languages.at("en").at("help_features_rows"));
    auto summary = L("help_features_heading");
    auto footer = L("onboarding_powered_by");
    J cells = J::array({rich::pair_row(headers.at(0), headers.at(1), true)});
    string msg = title + "\n" + note + "\n" + summary;
    for (auto& row : features) {
      auto left = plain(row.at(0)), right = plain(row.at(1));
      cells.push_back(rich::pair_row(left, right));
      msg += "\n" + left + " · " + right;
    }
    J details = {{"type", "details"},
                 {"summary", summary},
                 {"is_open", true},
                 {"blocks", J::array({rich::table(cells)})}};
    menu(msg + "\n" + footer, kb, image,
         J::array({rich::heading(title), nullptr, rich::quote(note), details,
                   J{{"type", "divider"}}, rich::quote(footer)}));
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
    auto ms =
        to_string(duration_cast<milliseconds>(steady_clock::now() - b).count());
    auto title = subst(L("ping_title"), "{0}", ms);
    auto rows = J::array({rich::pair_row("CppGram", "2.0.0"),
                          rich::pair_row("Telegram API", ms + " ms")});
    auto body = J::array({rich::heading(title), rich::table(rows),
                          rich::quote(L("ping_footer_by"))});
    send(chat, summary(body), nullptr, env("PING_IMG_URL"), body);
    return;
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
            auto copy = ref.empty()
                            ? send(target, arg, nullptr, "",
                                   J::array({rich::quote(arg)}))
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
  if (channelCommands.contains(cmd) || (clicked && cmd == "chidepanel")) {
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
    if (arg.empty() && !m.contains("reply_to_message"))
      return reply("/play <song name or YouTube URL>");
    auto requested = steady_clock::now();
    std::future<J> lookup;
    if (!arg.empty() && !m.contains("reply_to_message") &&
        arg.find("list=") == string::npos)
      lookup =
          std::async(std::launch::async, search, arg, cmd.starts_with("v"));
    auto stage = L(m.contains("reply_to_message") ? "play_processing_media"
                                                  : "play_processing_title");
    J pending = J::array(
        {rich::heading(stage),
         rich::table(J::array(
             {rich::pair_row(L("ui_request"),
                             arg.empty() ? L("play_processing_media") : arg),
              rich::pair_row(L("kv_by"),
                             m.at("from").value("first_name", who))}))});
    auto status = send(chat, stage + (arg.empty() ? "" : "\n" + arg), nullptr,
                       "", pending);
    struct Processing {
      Music& bot;
      Id chat, message;
      ~Processing() {
        if (message) bot.erase_message(chat, message);
      }
    } processing{*this, chat, status.value("message_id", Id{0})};
    Id* loading = status.value("_rich", false) ? &processing.message : nullptr;
    string phase = "search";
    try {
      auto batch =
          playlist(arg, cmd.starts_with("v"),
                   rooms.contains(id) ? 20 - rooms.at(id).songs.size() : 20);
      if (!batch.empty()) {
        const size_t old_size =
            rooms.contains(id) ? rooms.at(id).songs.size() : 0;
        bool first = true;
        for (auto& item : batch) {
          item["requester"] = m.at("from").value("first_name", who);
          if (first) {
            phase = "playback";
            enqueue(id, chat, item, force, loading);
            first = false;
          } else
            rooms.at(id).songs.push_back(item);
        }
        if (batch.size() > 1) {
          auto notice = send(chat, to_string(batch.size()) + " tracks added.");
          rooms.at(id).remember_notice(
              force ? old_size + 1 : std::max<size_t>(1, old_size), chat,
              notice);
        }
        return;
      }
      phase = "download";
      auto t = file(false);
      if (t.empty() && !arg.empty()) {
        phase = "search";
        t = lookup.valid() ? lookup.get() : search(arg, cmd.starts_with("v"));
        std::cerr << "[music] search + status "
                  << duration_cast<milliseconds>(steady_clock::now() -
                                                 requested)
                         .count()
                  << " ms\n";
      }
      if (t.empty()) return reply("/play <song name or YouTube URL>");
      t["requester"] = m.at("from").value("first_name", who);
      phase = "playback";
      enqueue(id, chat, t, force, loading);
      if (db.value("logger", false) && !env("LOGGER_ID").empty()) try {
          string log = env("LOGGER_ID");
          if (log.starts_with("https://t.me/")) log = "@" + log.substr(13);
          J dest = log.starts_with("@") ? J(log) : J(number(log));
          send(dest, "Playback in " + where);
        } catch (...) {
        }
    } catch (const std::exception& ex) {
      report_failure(chat, ex, phase, loading);
    }
    return;
  }
  if (cmd == "queue") {
    if (!rooms.contains(id)) return reply(L("skip_empty_note"));
    J cells = J::array();
    int index = 0;
    for (auto& t : rooms.at(id).songs) {
      string key = index == 0 ? L("kv_now_playing") : "#" + to_string(index);
      cells.push_back(rich::pair_row(key, track_name(t)));
      ++index;
    }
    auto body = J::array({rich::heading("🎶 Queue"), rich::table(cells)});
    send(chat, summary(body), nullptr, "", body);
    return;
  }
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
    next(id, true);
    return;
  }
  if (cmd == "clear") {
    clear_notices(r, true);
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
      r.reset_clock();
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
