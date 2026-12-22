#pragma once
#include "cppgram/botapi105/errors.h"
#include "media_io.hpp"

namespace rich {
inline J emoji(const string& id, const string& alt) {
  return {{"type", "custom_emoji"},
          {"custom_emoji_id", id},
          {"alternative_text", alt}};
}
inline J button(string label, string target, string icon,
                string style = "primary") {
  J b = {{"text", label},
         {target.starts_with("https://") ? "url" : "callback_data", target}};
  if (!icon.empty()) b["icon_custom_emoji_id"] = icon;
  if (!style.empty()) b["style"] = style;
  return b;
}
inline J row(const J& buttons, bool icons) {
  J out = J::array();
  for (auto b : buttons) {
    if (b.contains("icon_custom_emoji_id")) {
      string id = b.at("icon_custom_emoji_id");
      b.erase("icon_custom_emoji_id");
      if (icons) b["text"] = J::array({emoji(id, "🎵"), " ", b.at("text")});
    }
    out.push_back(std::move(b));
  }
  return {{"type", "buttons"}, {"align", "center"}, {"buttons", out}};
}
inline J heading(string text) {
  return {{"type", "heading"}, {"size", 3}, {"text", text}};
}
inline J quote(J text) {
  return {{"type", "blockquote"},
          {"blocks", J::array({J{{"type", "paragraph"}, {"text", text}}})}};
}
inline J pair_row(J left, J right, bool header = false) {
  auto cell = [header](J text) {
    return J{{"text", text},
             {"align", header ? "center" : "left"},
             {"valign", "middle"},
             {"is_header", header}};
  };
  return J::array({cell(left), cell(right)});
}
inline J table(J cells) {
  return {{"type", "table"}, {"is_bordered", true}, {"cells", cells}};
}
inline J commands(const string& text) {
  static const std::regex pattern("/[a-z][a-z0-9_]*");
  J parts = J::array();
  size_t pos = 0;
  for (std::sregex_iterator it(text.begin(), text.end(), pattern), end;
       it != end; ++it) {
    size_t start = it->position();
    if (start > pos) parts.push_back(text.substr(pos, start - pos));
    parts.push_back({{"type", "bot_command"},
                     {"text", it->str()},
                     {"bot_command", it->str()}});
    pos = start + it->length();
  }
  if (!pos) return text;
  if (pos < text.size()) parts.push_back(text.substr(pos));
  return parts;
}
inline J document(const string& text, const J& rows, const string& photo,
                  bool icons, J body = nullptr) {
  J blocks = J::array();
  if (body.is_array()) {
    for (auto& block : body) {
      if (!block.is_null())
        blocks.push_back(block);
      else if (!photo.empty())
        blocks.push_back({{"type", "photo"},
                          {"photo", {{"type", "photo"}, {"media", photo}}}});
    }
  } else {
    if (!photo.empty())
      blocks.push_back({{"type", "photo"},
                        {"photo", {{"type", "photo"}, {"media", photo}}}});
    std::istringstream lines(text);
    string line;
    J cells = J::array();
    auto flush = [&] {
      if (!cells.empty()) {
        blocks.push_back(table(cells));
        cells.clear();
      }
    };
    bool single = text.find('\n') == string::npos;
    while (std::getline(lines, line)) {
      if (line.empty()) continue;
      if (line.starts_with("https://")) {
        flush();
        blocks.push_back(
            quote(J{{"type", "url"}, {"url", line}, {"text", line}}));
        continue;
      }
      auto pos = line.find(" · ");
      if (pos != string::npos && pos > 0 && pos + 4 < line.size()) {
        cells.push_back(pair_row(line.substr(0, pos), line.substr(pos + 4)));
      } else {
        flush();
        if (!single && blocks.empty())
          blocks.push_back(heading(line));
        else
          blocks.push_back(quote(commands(line)));
      }
    }
    flush();
  }
  if (rows.is_array())
    for (const auto& buttons : rows)
      if (!buttons.empty()) blocks.push_back(row(buttons, icons));
  return {{"blocks", blocks}};
}
inline J simple(J rows) {
  for (auto& row : rows)
    for (auto& b : row) {
      b.erase("icon_custom_emoji_id");
      b.erase("style");
    }
  return rows;
}
inline string progress_style(int elapsed, int total) {
  int pct = total > 0 ? int(100.0 * elapsed / total) : 0;
  if (pct <= 10 || pct >= 95) return "";
  if (pct < 20 || (pct >= 40 && pct < 50) || (pct >= 70 && pct < 80))
    return "success";
  if (pct < 30 || (pct >= 50 && pct < 60) || pct >= 80) return "danger";
  return "";
}
}  // namespace rich
