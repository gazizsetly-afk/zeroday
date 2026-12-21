#include "db.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <stdexcept>

namespace {

constexpr int kOk = 0, kRow = 100, kDone = 101;

// Функции SQLite, которые загружаются из системной библиотеки.
struct Api {
    int (*open)(const char*, sqlite3**);
    int (*close)(sqlite3*);
    int (*exec)(sqlite3*, const char*, void*, void*, char**);
    const char* (*errmsg)(sqlite3*);
    int64_t (*lastId)(sqlite3*);
    int (*prepare)(sqlite3*, const char*, int, sqlite3_stmt**, const char**);
    int (*finalize)(sqlite3_stmt*);
    int (*bindText)(sqlite3_stmt*, int, const char*, int, void (*)(void*));
    int (*bindInt)(sqlite3_stmt*, int, int64_t);
    int (*step)(sqlite3_stmt*);
    const unsigned char* (*colText)(sqlite3_stmt*, int);
    int64_t (*colInt)(sqlite3_stmt*, int);

    Api() {
#ifdef _WIN32
        void* lib = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
        void* lib = dlopen("libsqlite3.so.0", RTLD_NOW);
#endif
        if (!lib) throw std::runtime_error("Не найдена библиотека SQLite");
        load(lib, open, "sqlite3_open");
        load(lib, close, "sqlite3_close");
        load(lib, exec, "sqlite3_exec");
        load(lib, errmsg, "sqlite3_errmsg");
        load(lib, lastId, "sqlite3_last_insert_rowid");
        load(lib, prepare, "sqlite3_prepare_v2");
        load(lib, finalize, "sqlite3_finalize");
        load(lib, bindText, "sqlite3_bind_text");
        load(lib, bindInt, "sqlite3_bind_int64");
        load(lib, step, "sqlite3_step");
        load(lib, colText, "sqlite3_column_text");
        load(lib, colInt, "sqlite3_column_int64");
    }

    template <class F>
    static void load(void* lib, F& target, const char* name) {
#ifdef _WIN32
        void* address = reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(lib), name));
#else
        void* address = dlsym(lib, name);
#endif
        target = reinterpret_cast<F>(address);
        if (!target) throw std::runtime_error(std::string("В SQLite нет функции ") + name);
    }
};

Api& api() {
    static Api instance;
    return instance;
}

[[noreturn]] void fail(sqlite3* db) {
    throw std::runtime_error(std::string("SQLite: ") + api().errmsg(db));
}

}  // namespace

Database::Database(const std::string& path) {
    if (api().open(path.c_str(), &db_) != kOk) fail(db_);
}
Database::~Database() { api().close(db_); }

void Database::exec(const char* sql) {
    if (api().exec(db_, sql, nullptr, nullptr, nullptr) != kOk) fail(db_);
}
int64_t Database::lastInsertId() { return api().lastId(db_); }

Query::Query(Database& db, const char* sql) : db_(db) {
    if (api().prepare(db.db_, sql, -1, &stmt_, nullptr) != kOk) fail(db.db_);
}
Query::~Query() { api().finalize(stmt_); }

Query& Query::bind(const std::string& v) {
    // -1 (SQLITE_TRANSIENT): SQLite делает собственную копию строки.
    auto transient = reinterpret_cast<void (*)(void*)>(static_cast<intptr_t>(-1));
    if (api().bindText(stmt_, next_++, v.data(), static_cast<int>(v.size()), transient) != kOk) fail(db_.db_);
    return *this;
}
Query& Query::bind(int64_t v) {
    if (api().bindInt(stmt_, next_++, v) != kOk) fail(db_.db_);
    return *this;
}
bool Query::step() {
    int rc = api().step(stmt_);
    if (rc == kRow) return true;
    if (rc == kDone) return false;
    fail(db_.db_);
}
std::string Query::text(int c) {
    auto p = api().colText(stmt_, c);
    return p ? reinterpret_cast<const char*>(p) : "";
}
int64_t Query::integer(int c) { return api().colInt(stmt_, c); }
