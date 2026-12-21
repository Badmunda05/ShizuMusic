#pragma once
#include "media_io.hpp"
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
      db = mongoc_client_new(uri.c_str());
      if (!db) throw std::runtime_error("Mongo config");
      coll = mongoc_client_get_collection(db, "ShizuMusic", "cppgram_v1");
      bson_t q = BSON_INITIALIZER;
      BSON_APPEND_UTF8(&q, "_id", "settings");
      auto cur = mongoc_collection_find_with_opts(coll, &q, nullptr, nullptr);
      const bson_t* doc;
      if (mongoc_cursor_next(cur, &doc)) {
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
      if (err) throw std::runtime_error("Mongo read");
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
  void save() {
    auto value = data.dump();
#ifdef SHIZU_MONGO
    if (coll) {
      bson_t q = BSON_INITIALIZER, d = BSON_INITIALIZER, opt = BSON_INITIALIZER;
      BSON_APPEND_UTF8(&q, "_id", "settings");
      BSON_APPEND_UTF8(&d, "json", value.c_str());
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
