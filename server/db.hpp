// Обёртка над базой данных. По умолчанию это файл SQLite. Если адрес начинается с postgres://
// или postgresql://, используется PostgreSQL (только в сборке с флагом USE_POSTGRES).
#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;
struct pg_conn;
struct pg_result;

class Database {
public:
    explicit Database(const std::string& address);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void exec(const char* sql);
    bool isPostgres() const { return pg_ != nullptr; }

    // Держи этот мьютекс, пока работаешь с запросами: соединение одно на все потоки.
    std::mutex mutex;

private:
    friend class Query;
    sqlite3* db_ = nullptr;
    pg_conn* pg_ = nullptr;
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

    // Для PostgreSQL: запрос отправляется при первом step().
    void send();
    std::string sql_;
    std::vector<std::string> values_;
    pg_result* result_ = nullptr;
    int row_ = -1;
};
