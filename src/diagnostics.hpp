#pragma once
#include "log.hpp"
#include "media_io.hpp"
#include "cppgram/botapi105/client.h"

namespace logs {
inline string reason(const std::exception& error) {
  if (auto e = dynamic_cast<const cppgram::botapi105::ApiError*>(&error)) {
    string result = "Telegram API " + std::to_string(e->code());
    if (e->retry_after()) result += " retry after " + std::to_string(*e->retry_after()) + " s";
    if (e->code() == 401) result += " check BOT_TOKEN";
    if (e->code() == 403) result += " access denied";
    if (e->code() == 400) result += " invalid request or inaccessible chat";
    return result;
  }
  if (auto e = dynamic_cast<const ToolFailure*>(&error)) return e->detail;
  if (auto e = dynamic_cast<const bot::voice::MediaError*>(&error))
    return "NTgCalls error " + std::to_string(e->code) + ". Check the stream and voice connection.";
  if (dynamic_cast<const cppgram::botapi105::TransportError*>(&error))
    return "Telegram transport failed. Check DNS, TLS and connectivity.";
  if (dynamic_cast<const J::exception*>(&error)) return "Missing or invalid JSON data";
  if (auto e = dynamic_cast<const fs::filesystem_error*>(&error))
    return "Filesystem error " + std::to_string(e->code().value());
  std::string_view msg = error.what();
  for (auto key : {"GROUPCALL_FORBIDDEN", "GROUPCALL_INVALID", "CHAT_ADMIN_REQUIRED",
                   "USER_BANNED_IN_CHANNEL", "SESSION_REVOKED", "AUTH_KEY_UNREGISTERED",
                   "CHANNEL_PRIVATE", "FLOOD_WAIT", "GROUPCALL_JOIN_MISSING"})
    if (msg.find(key) != msg.npos) return key;
  for (auto key : {"assistant needs group access", "channel mismatch", "no active call",
                   "bad query", "playlist unavailable", "bad id", "bad media source",
                   "Mongo config", "Mongo format", "Mongo read", "Mongo cursor",
                   "unknown MONGO_LAYOUT", "Mongo support missing", "bad database",
                   "Expected a CppGram session", "private assistant file required",
                   "assistant must be a signed-in user", "API_ID", "API_HASH", "CPPGRAM_SESSION",
                   "media limit", "invalid response", "HTTP failed", "media tool"})
    if (msg == key) return key;
  if (msg == "duration") return "Missing duration or outside 1–1800 seconds";
  if (msg == "download") return "Downloaded media failed validation";
  if (msg == "process") return "Could not start media tool";
  if (msg == "file") return "Cannot open output file";
  return "Unexpected failure (private details omitted)";
}
}
