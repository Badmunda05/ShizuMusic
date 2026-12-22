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
inline J document(const string& text, const J& rows, const string& photo,
                  bool icons) {
  J blocks = J::array();
  if (!photo.empty())
    blocks.push_back(
        {{"type", "photo"}, {"photo", {{"type", "photo"}, {"media", photo}}}});
  std::istringstream lines(text);
  string line;
  J cells = J::array();
  auto flush = [&] {
    if (cells.empty()) return;
    blocks.push_back({{"type", "table"},
                      {"is_compact", true},
                      {"is_striped", true},
                      {"cells", cells}});
    cells.clear();
  };
  if (std::getline(lines, line)) {
    J title = line;
    if (icons)
      title = J::array({emoji("6007938409857815902", "🎧"), " ", line});
    blocks.push_back({{"type", "heading"}, {"size", 3}, {"text", title}});
  }
  while (std::getline(lines, line)) {
    auto pos = line.find(" · ");
    if (pos != string::npos && pos > 0 && pos + 4 < line.size()) {
      auto cell = [](string t, bool head) {
        return J{{"text", t},
                 {"align", "left"},
                 {"valign", "middle"},
                 {"is_header", head}};
      };
      cells.push_back(J::array({cell(line.substr(0, pos), true),
                                cell(line.substr(pos + 4), false)}));
    } else {
      flush();
      if (!line.empty())
        blocks.push_back({{"type", "paragraph"}, {"text", line}});
    }
  }
  flush();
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
