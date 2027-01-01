#pragma once
#include "legacy.hpp"
#ifdef SHIZU_MONGO
#include <mongoc/mongoc.h>
#endif
struct Store {
  J data = J::object();
  string path;
#ifdef SHIZU_MONGO
  mongoc_client_t* db = nullptr;
  mongoc_collection_t* coll = nullptr;
#endif
  explicit Store(string p) : path(p) {
    auto uri = env("MONGO_DB_URL");
    if (!uri.empty()) {
#ifdef SHIZU_MONGO
      mongoc_init();
      // Driver messages can contain connection strings. Keep error codes only.
      mongoc_log_set_handler(nullptr, nullptr);
      db = mongoc_client_new(uri.c_str());
      if (!db) throw std::runtime_error("Mongo config");
      if (env("MONGO_LAYOUT", "python") == "python") {
        load_python();
        persisted = python_records(data);
      } else if (env("MONGO_LAYOUT") == "snapshot") {
        coll = mongoc_client_get_collection(db, "ShizuMusic", "cppgram_v1");
        bson_t q = BSON_INITIALIZER;
        BSON_APPEND_UTF8(&q, "_id", "settings");
        auto cur = mongoc_collection_find_with_opts(coll, &q, nullptr, nullptr);
        const bson_t* doc;
        bool found = mongoc_cursor_next(cur, &doc);
        if (found) {
          bson_iter_t it;
          if (!bson_iter_init_find(&it, doc, "json") ||
              !BSON_ITER_HOLDS_UTF8(&it))
            throw std::runtime_error("Mongo format");
          data = J::parse(bson_iter_utf8(&it, nullptr));
        }
        bson_error_t e{};
        bool err = mongoc_cursor_error(cur, &e);
        mongoc_cursor_destroy(cur);
        bson_destroy(&q);
        if (err) {
          logs::write(logs::ERROR,"MongoDB","Read failed, code " + std::to_string(e.code));
          throw std::runtime_error("Mongo read");
        }
      } else
        throw std::runtime_error("unknown MONGO_LAYOUT");
#else
      throw std::runtime_error("Mongo support missing");
#endif
    } else if (fs::exists(path)) {
      std::ifstream(path) >> data;
    }
    if (!data.is_object()) throw std::runtime_error("bad database");
  }
  ~Store() {
#ifdef SHIZU_MONGO
    if (coll) mongoc_collection_destroy(coll);
    if (db) {
      mongoc_client_destroy(db);
      mongoc_cleanup();
    }
#endif
  }
#ifdef SHIZU_MONGO
  void load_python() {
    J snapshot = J::object();
    for (const char* name :
         {"served_chats", "served_users", "broadcast", "blocked_users",
          "blocked_groups", "banned_chats", "chat_lang", "thumbnail_mode",
          "channel_links", "autoplay", "chat_effects", "bot_settings",
          "play_stats", "playlists"}) {
      auto source = std::unique_ptr<mongoc_collection_t,
                                    decltype(&mongoc_collection_destroy)>(
          mongoc_client_get_collection(db, "ShizuMusic", name),
          mongoc_collection_destroy);
      bson_t filter = BSON_INITIALIZER;
      auto cursor =
          std::unique_ptr<mongoc_cursor_t, decltype(&mongoc_cursor_destroy)>(
              mongoc_collection_find_with_opts(source.get(), &filter, nullptr,
                                               nullptr),
              mongoc_cursor_destroy);
      bson_destroy(&filter);
      const bson_t* row;
      try {
        while (mongoc_cursor_next(cursor.get(), &row)) {
          auto json = std::unique_ptr<char, decltype(&bson_free)>(
              bson_as_relaxed_extended_json(row, nullptr), bson_free);
          if (!json) throw std::runtime_error("BSON conversion");
          import_record(snapshot, name, J::parse(json.get()));
        }
        bson_error_t err{};
        if (mongoc_cursor_error(cursor.get(), &err)) {
          logs::write(logs::ERROR,"MongoDB",string("Cannot read ") + name +
                      ", driver code " + std::to_string(err.code));
          throw std::runtime_error("Mongo cursor");
        }
      } catch (...) {
        std::cerr << "Could not import " << name
                  << ". Read failed before any writes.\n";
        throw;
      }
    }
    data = std::move(snapshot);
  }
  Records persisted;
  void write_changes() {
    auto next = python_records(data);
    auto update = [&](const string& name, J row, bool remove) {
      auto collection = std::unique_ptr<mongoc_collection_t,
                                        decltype(&mongoc_collection_destroy)>(
          mongoc_client_get_collection(db, "ShizuMusic", name.c_str()),
          mongoc_collection_destroy);
      auto encode = [](const J& j) {
        auto raw = j.dump();
        auto* value = bson_new_from_json(
            reinterpret_cast<const uint8_t*>(raw.data()), raw.size(), nullptr);
        if (!value) throw std::runtime_error("invalid MongoDB record");
        struct OwnedBson {
          bson_t* ptr;
          bson_t* get() const { return ptr; }
          ~OwnedBson() { bson_destroy(ptr); }
        };
        return OwnedBson{value};
      };
      auto record_id = row.at("_id");
      auto filter = encode({{"_id", row.at("_id")}});
      row.erase("_id");
      bool ok;
      if (remove) {
        ok = mongoc_collection_delete_one(collection.get(), filter.get(),
                                          nullptr, nullptr, nullptr);
      } else {
        J patch;
        if (row.empty())
          patch["$setOnInsert"] = {{"_id", record_id}};
        else
          patch["$set"] = row;
        auto fields = encode(patch), options = encode({{"upsert", true}});
        ok = mongoc_collection_update_one(collection.get(), filter.get(),
                                          fields.get(), options.get(), nullptr,
                                          nullptr);
      }
      if (!ok) throw std::runtime_error("MongoDB write failed for " + name);
    };
    for (auto& [key, row] : next) {
      if (persisted.contains(key) && persisted.at(key) == row) continue;
      update(key.first, row, false);
      persisted[key] = row;
    }
    for (auto it = persisted.begin(); it != persisted.end();) {
      auto name = it->first.first;
      if (!next.contains(it->first) &&
          (name == "blocked_groups" || name == "blocked_users" ||
           name == "channel_links" || name == "playlists")) {
        update(name, it->second, true);
        it = persisted.erase(it);
      } else
        ++it;
    }
  }
#endif
  string statistics() const {
    using std::to_string;
#ifdef SHIZU_MONGO
    if (db) {
      bson_t query = BSON_INITIALIZER;
      BSON_APPEND_INT32(&query, "dbStats", 1);
      bson_t result;
      bool ok = mongoc_client_command_simple(db, "ShizuMusic", &query, nullptr,
                                             &result, nullptr);
      bson_destroy(&query);
      string out = "MongoDB";
      if (ok) {
        for (auto name :
             {"collections", "objects", "dataSize", "storageSize"}) {
          bson_iter_t it;
          if (bson_iter_init_find(&it, &result, name) &&
              BSON_ITER_HOLDS_NUMBER(&it))
            out +=
                "\n" + string(name) + " " + to_string(bson_iter_as_int64(&it));
        }
      } else {
        out += " statistics unavailable";
      }
      bson_destroy(&result);
      return out;
    }
#endif
    return "Local storage " + to_string(data.dump().size()) + " bytes";
  }
  void save() {
#ifdef SHIZU_MONGO
    if (db && !coll) return write_changes();
#endif
    auto value = data.dump();
#ifdef SHIZU_MONGO
    if (coll) {
      bson_t q = BSON_INITIALIZER, d = BSON_INITIALIZER, opt = BSON_INITIALIZER;
      BSON_APPEND_UTF8(&q, "_id", "settings");
      if (value.size() >= 16 * 1024 * 1024 - 1024 ||
          !BSON_APPEND_UTF8(&d, "json", value.c_str())) {
        bson_destroy(&q);
        bson_destroy(&d);
        bson_destroy(&opt);
        throw std::runtime_error("Mongo settings too large");
      }
      BSON_APPEND_BOOL(&opt, "upsert", true);
      bool ok =
          mongoc_collection_replace_one(coll, &q, &d, &opt, nullptr, nullptr);
      bson_destroy(&q);
      bson_destroy(&d);
      bson_destroy(&opt);
      if (!ok) throw std::runtime_error("Mongo write");
      return;
    }
#endif
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream f(path + ".tmp");
    f << value;
    f.close();
    if (!f) throw std::runtime_error("storage");
    fs::rename(path + ".tmp", path);
  }
};
