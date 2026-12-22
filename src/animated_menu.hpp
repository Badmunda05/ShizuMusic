#pragma once
#include "cppgram/botapi105/client.h"
#include "rich.hpp"

struct AnimatedMenu {
  string file_id;
  steady_clock::time_point drafts_after{}, media_after{};
  Id sequence = 0;
  using Client = cppgram::botapi105::Client;
  static std::vector<string> frames(const string& text) {
    // Reveal whole words to avoid splitting Punjabi vowel marks and emoji
    // sequences.
    std::vector<size_t> ends;
    for (size_t i = 0; i < text.size(); ++i)
      if ((text[i] == ' ' || text[i] == '\n') && i > 0 && text[i - 1] != ' ' &&
          text[i - 1] != '\n')
        ends.push_back(i);
    ends.push_back(text.size());
    std::vector<string> out;
    auto n = std::min<size_t>(4, ends.size());
    for (size_t i = 1; i <= n; i++)
      out.push_back(text.substr(0, ends[(i * ends.size() + n - 1) / n - 1]));
    return out;
  }
  void preview(Client& api, Id chat, const string& text, Id thread) {
    if (chat <= 0 || env("SHIZU_TYPING", "true") == "false" ||
        steady_clock::now() < drafts_after)
      return;
    auto start = steady_clock::now();
    drafts_after = start + 3s;
    J p = {{"chat_id", chat}, {"draft_id", ++sequence}};
    if (thread) p["message_thread_id"] = thread;
    try {
      for (const auto& frame : frames(text)) {
        if (steady_clock::now() - start > 1100ms) break;
        p["rich_message"] = {
            {"blocks", J::array({J{{"type", "paragraph"}, {"text", frame}}})}};
        api.call("sendRichMessageDraft", p, {});
      }
    } catch (const cppgram::botapi105::ApiError& e) {
      drafts_after =
          steady_clock::now() + seconds(e.retry_after().value_or(120));
    } catch (const std::exception&) {
      drafts_after = steady_clock::now() + 60s;
    }
  }
  bool show(Client& api, Id chat, Id edit, Id thread, const string& text,
            const J& rows, const string& pic, const J& body) {
    if (pic.empty() || !body.is_array() ||
        env("RICH_MESSAGES", "true") == "false")
      return false;
    if (!edit) preview(api, chat, text.substr(0, text.find("\n\n")), thread);
    if (env("SHIZU_ANIMATION", "true") == "false" ||
        steady_clock::now() < media_after)
      return false;
    string media = env("SHIZU_ANIMATION_ID", file_id);
    std::vector<cppgram::botapi105::FileUpload> uploads;
    if (media.empty()) {
      if (pic != "https://files.catbox.moe/jgt2vm.png" &&
          env("SHIZU_ANIMATION_FILE").empty())
        return false;
      std::ifstream f(env("SHIZU_ANIMATION_FILE", "assets/shizu-loop.mp4"),
                      std::ios::binary | std::ios::ate);
      if (!f || f.tellg() < 16 || f.tellg() > 8 * 1024 * 1024) return false;
      string bytes(static_cast<size_t>(f.tellg()), '\0');
      f.seekg(0);
      if (!f.read(bytes.data(), bytes.size())) return false;
      uploads.push_back({"banner", "shizu.mp4", "video/mp4", std::move(bytes)});
      media = "attach://banner";
    }
    auto doc = rich::document(text, rows, pic,
                              env("CUSTOM_EMOJI", "true") != "false", body);
    bool found = false;
    for (auto& b : doc.at("blocks"))
      if (b.at("type") == "photo") {
        b = {{"type", "animation"},
             {"animation", {{"type", "animation"}, {"media", media}}}};
        found = true;
        break;
      }
    if (!found) return false;
    J p = {{"chat_id", chat}, {"rich_message", doc}};
    if (edit)
      p["message_id"] = edit;
    else if (thread)
      p["message_thread_id"] = thread;
    try {
      auto sent =
          api.call(edit ? "editMessageText" : "sendRichMessage", p, uploads);
      if (sent.contains("rich_message") &&
          sent.at("rich_message").contains("blocks"))
        for (const auto& b : sent.at("rich_message").at("blocks"))
          if (b.contains("animation") && b.at("animation").is_object())
            file_id = b.at("animation").value("file_id", file_id);
      return true;
    } catch (const cppgram::botapi105::ApiError& e) {
      if (e.code() == 400 &&
          e.description().find("not modified") != string::npos)
        return true;
      if (e.code() != 400 && e.code() != 404 && e.code() != 413) throw;
      file_id.clear();
      media_after = steady_clock::now() + 60s;
      std::cerr << "[menu] animation rejected (" << e.code()
                << "), using photo\n";
      return false;
    }
  }
};
