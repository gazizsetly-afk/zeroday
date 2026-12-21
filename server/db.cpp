#include "db.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifdef USE_POSTGRES
#include <libpq-fe.h>
#endif

#include <cstdlib>
#include <stdexcept>

namespace {

constexpr int kOk = 0, kRow = 100, kDone = 101;

// Функции SQLite, которые загружаются из системной библиотеки.
struct Api {
    int (*open)(const char*, sqlite3**);
    int (*close)(sqlite3*);
    int (*exec)(sqlite3*, const char*, void*, void*, char**);
    const char* (*errmsg)(sqlite3*);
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

bool isPostgresAddress(const std::string& s) { return s.rfind("postgres://", 0) == 0 || s.rfind("postgresql://", 0) == 0; }

}  // namespace

Database::Database(const std::string& address) {
    if (isPostgresAddress(address)) {
#ifdef USE_POSTGRES
        pg_ = PQconnectdb(address.c_str());
        if (PQstatus(pg_) != CONNECTION_OK) throw std::runtime_error(std::string("PostgreSQL: ") + PQerrorMessage(pg_));
        return;
#else
        throw std::runtime_error("Эта сборка не поддерживает PostgreSQL");
#endif
    }
    if (api().open(address.c_str(), &db_) != kOk) fail(db_);
}

Database::~Database() {
#ifdef USE_POSTGRES
    if (pg_) PQfinish(pg_);
#endif
    if (db_) api().close(db_);
}

void Database::exec(const char* sql) {
#ifdef USE_POSTGRES
    if (pg_) {
        PGresult* r = PQexec(pg_, sql);
        const bool ok = PQresultStatus(r) == PGRES_COMMAND_OK;
        PQclear(r);
        if (!ok) throw std::runtime_error(std::string("PostgreSQL: ") + PQerrorMessage(pg_));
        return;
    }
#endif
    if (api().exec(db_, sql, nullptr, nullptr, nullptr) != kOk) fail(db_);
}

Query::Query(Database& db, const char* sql) : db_(db) {
    if (db.pg_) {
        // В PostgreSQL место для значения пишется как $1, $2, а не ?
        int n = 0;
        for (const char* p = sql; *p; ++p) sql_ += *p == '?' ? "$" + std::to_string(++n) : std::string(1, *p);
        return;
    }
    if (api().prepare(db.db_, sql, -1, &stmt_, nullptr) != kOk) fail(db.db_);
}
Query::~Query() {
#ifdef USE_POSTGRES
    if (result_) PQclear(result_);
#endif
    if (stmt_) api().finalize(stmt_);
}

void Query::send() {
#ifdef USE_POSTGRES
    std::vector<const char*> params;
    for (const std::string& v : values_) params.push_back(v.c_str());
    // Облачная база засыпает и закрывает соединение: тогда подключаемся снова и повторяем один раз.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (PQstatus(db_.pg_) != CONNECTION_OK) PQreset(db_.pg_);
        result_ = PQexecParams(db_.pg_, sql_.c_str(), static_cast<int>(params.size()), nullptr, params.data(), nullptr, nullptr, 0);
        const ExecStatusType status = PQresultStatus(result_);
        if (status == PGRES_TUPLES_OK || status == PGRES_COMMAND_OK) return;
        const std::string message = PQerrorMessage(db_.pg_);
        PQclear(result_);
        result_ = nullptr;
        if (PQstatus(db_.pg_) == CONNECTION_OK || attempt == 1) throw std::runtime_error("PostgreSQL: " + message);
    }
#endif
}

Query& Query::bind(const std::string& v) {
    if (db_.pg_) {
        values_.push_back(v);
        return *this;
    }
    // -1 (SQLITE_TRANSIENT): SQLite делает собственную копию строки.
    auto transient = reinterpret_cast<void (*)(void*)>(static_cast<intptr_t>(-1));
    if (api().bindText(stmt_, next_++, v.data(), static_cast<int>(v.size()), transient) != kOk) fail(db_.db_);
    return *this;
}
Query& Query::bind(int64_t v) {
    if (db_.pg_) return bind(std::to_string(v));
    if (api().bindInt(stmt_, next_++, v) != kOk) fail(db_.db_);
    return *this;
}
bool Query::step() {
#ifdef USE_POSTGRES
    if (db_.pg_) {
        if (!result_) send();
        return ++row_ < PQntuples(result_);
    }
#endif
    int rc = api().step(stmt_);
    if (rc == kRow) return true;
    if (rc == kDone) return false;
    fail(db_.db_);
}
std::string Query::text(int c) {
#ifdef USE_POSTGRES
    if (db_.pg_) return PQgetvalue(result_, row_, c);
#endif
    auto p = api().colText(stmt_, c);
    return p ? reinterpret_cast<const char*>(p) : "";
}
int64_t Query::integer(int c) {
    if (db_.pg_) return std::strtoll(text(c).c_str(), nullptr, 10);
    return api().colInt(stmt_, c);
}
