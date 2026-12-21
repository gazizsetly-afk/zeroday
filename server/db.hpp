// Небольшая обёртка над SQLite. В Windows используется встроенная winsqlite3.dll, в Linux libsqlite3.
#pragma once
#include <cstdint>
#include <mutex>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

class Database {
public:
    explicit Database(const std::string& utf8Path);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void exec(const char* sql);
    int64_t lastInsertId();

    // Держи этот мьютекс, пока работаешь с запросами: соединение одно на все потоки.
    std::mutex mutex;

private:
    friend class Query;
    sqlite3* db_ = nullptr;
};

// Подготовленный запрос. Значения передаются только через bind(), поэтому SQL-инъекции невозможны.
class Query {
public:
    Query(Database& db, const char* sql);
    ~Query();
    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;

    Query& bind(const std::string& value);
    Query& bind(int64_t value);
    bool step();  // true: есть строка, false: строк больше нет
    std::string text(int column);
    int64_t integer(int column);

private:
    Database& db_;
    sqlite3_stmt* stmt_ = nullptr;
    int next_ = 1;
};
