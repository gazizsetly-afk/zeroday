// ZeroDay: сервер сайта. Отдаёт страницы из папки public и отвечает на запросы /api/...
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#else
#include <csignal>
#include <unistd.h>
#endif

#include <atomic>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <mutex>
#include <stdexcept>
#include <vector>

#include "crypto.hpp"
#include "db.hpp"
#include "http.hpp"

namespace fs = std::filesystem;

namespace {

constexpr int64_t kSessionSeconds = 7 * 24 * 3600;
constexpr int kMaxFailures = 5;
constexpr int64_t kLockSeconds = 60;
constexpr int kChecklistItems = 8;
constexpr int kMaxHashQueue = 6;             // сколько паролей может одновременно ждать проверки
constexpr int kMaxRegistrationsPerMinute = 20;

// ---------- Вспомогательное ----------

std::string jsonString(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            out += ' ';
        } else {
            out += c;
        }
    }
    return out + "\"";
}

Response json(int status, const std::string& body) {
    Response r;
    r.status = status;
    r.body = body;
    return r;
}

Response error(int status, const std::string& message) {
    return json(status, "{\"error\":" + jsonString(message) + "}");
}

// Целое число от 0 до max, иначе -1.
int parseNumber(const std::string& s, int max) {
    if (s.empty() || s.size() > 6 || s.find_first_not_of("0123456789") != std::string::npos) return -1;
    int n = std::stoi(s);
    return n > max ? -1 : n;
}

// Хеш пароля нарочно медленный. Очередь не даёт завалить сервер тысячами попыток сразу.
class HashSlot {
public:
    HashSlot() : ok_(++waiting() <= kMaxHashQueue) {
        if (ok_) lock_ = std::unique_lock<std::mutex>(mutex());
    }
    ~HashSlot() { --waiting(); }
    HashSlot(const HashSlot&) = delete;
    HashSlot& operator=(const HashSlot&) = delete;
    bool ok() const { return ok_; }

private:
    static std::atomic<int>& waiting() {
        static std::atomic<int> n{0};
        return n;
    }
    static std::mutex& mutex() {
        static std::mutex m;
        return m;
    }
    bool ok_;
    std::unique_lock<std::mutex> lock_;
};

// ---------- Сайт ----------

class App {
public:
    App(const fs::path& root, Database& db) : public_(root / "public"), db_(db) {
        // Номер пользователя каждая база назначает по-своему, остальное одинаково.
        const std::string id = db_.isPostgres() ? "BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY" : "INTEGER PRIMARY KEY";
        if (!db_.isPostgres()) db_.exec("PRAGMA foreign_keys = ON");
        db_.exec(("CREATE TABLE IF NOT EXISTS users(id " + id + ", username TEXT NOT NULL,"
                  "  salt TEXT NOT NULL, hash TEXT NOT NULL, checks INTEGER NOT NULL DEFAULT 0, created BIGINT NOT NULL)").c_str());
        db_.exec("CREATE UNIQUE INDEX IF NOT EXISTS users_name ON users(lower(username))");
        db_.exec("CREATE TABLE IF NOT EXISTS sessions("
                 "  token_hash TEXT PRIMARY KEY, user_id BIGINT NOT NULL REFERENCES users(id), expires BIGINT NOT NULL)");
        db_.exec("CREATE TABLE IF NOT EXISTS scores("
                 "  user_id BIGINT NOT NULL REFERENCES users(id), game TEXT NOT NULL,"
                 "  best INTEGER NOT NULL, plays INTEGER NOT NULL DEFAULT 1, PRIMARY KEY(user_id, game))");
    }

    Response handle(const Request& req) {
        if (req.path.compare(0, 5, "/api/") != 0) return staticFile(req);

        const std::string route = req.method + " " + req.path;
        if (route == "POST /api/register") return registerUser(req);
        if (route == "POST /api/login") return login(req);
        if (route == "POST /api/logout") return logout(req);
        if (route == "GET /api/me") return me(req);
        if (route == "POST /api/score") return saveScore(req);
        if (route == "POST /api/checks") return saveChecks(req);
        if (route == "GET /api/leaderboard") return leaderboard();
        return error(404, "Такого адреса нет");
    }

private:
    struct Failures {
        int count = 0;
        int64_t lockedUntil = 0;
    };

    fs::path public_;
    Database& db_;
    std::mutex failuresMutex_;
    std::map<std::string, Failures> failures_;
    std::mutex registerMutex_;
    int64_t registerMinute_ = 0;
    int registerCount_ = 0;

    // ----- Регистрация и вход -----

    static bool validName(const std::string& n) {
        if (n.size() < 3 || n.size() > 20) return false;
        for (unsigned char c : n)
            if (c > 127 || !(std::isalnum(c) || c == '_')) return false;
        return true;
    }

    Response registerUser(const Request& req) {
        const std::string name = req.field("username"), password = req.field("password");
        if (!validName(name)) return error(400, "Имя: от 3 до 20 символов, латинские буквы, цифры и _");
        if (password.size() < 8 || password.size() > 128) return error(400, "Пароль: от 8 до 128 символов");

        {
            std::lock_guard<std::mutex> lock(registerMutex_);
            const int64_t minute = time(nullptr) / 60;
            if (minute != registerMinute_) {
                registerMinute_ = minute;
                registerCount_ = 0;
            }
            if (++registerCount_ > kMaxRegistrationsPerMinute)
                return error(429, "Слишком много регистраций. Попробуй через минуту");
        }

        const std::string salt = randomHex(16);
        std::string hash;
        {
            HashSlot slot;
            if (!slot.ok()) return error(429, "Сервер занят. Попробуй через несколько секунд");
            hash = hashPassword(password, salt);
        }
        int64_t id;
        {
            std::lock_guard<std::mutex> lock(db_.mutex);
            Query exists(db_, "SELECT 1 FROM users WHERE lower(username) = lower(?)");
            if (exists.bind(name).step()) return error(409, "Это имя уже занято");
            Query insert(db_, "INSERT INTO users(username, salt, hash, created) VALUES(?, ?, ?, ?)");
            insert.bind(name).bind(salt).bind(hash).bind(static_cast<int64_t>(time(nullptr))).step();
            Query created(db_, "SELECT id FROM users WHERE lower(username) = lower(?)");
            if (!created.bind(name).step()) throw std::runtime_error("Аккаунт не создан");
            id = created.integer(0);
        }
        return openSession(req, id, 201);
    }

    Response login(const Request& req) {
        const std::string name = req.field("username"), password = req.field("password");
        if (!validName(name) || password.empty() || password.size() > 128)
            return error(401, "Неверное имя или пароль");
        std::string key = name;
        for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        const int64_t now = time(nullptr);
        {
            // Попытка засчитывается до проверки пароля, чтобы параллельные запросы не обошли лимит.
            std::lock_guard<std::mutex> lock(failuresMutex_);
            if (failures_.size() > 10000) failures_.clear();
            Failures& f = failures_[key];
            if (f.lockedUntil > now)
                return error(429, "Слишком много попыток. Подожди " + std::to_string(f.lockedUntil - now) + " сек.");
            if (++f.count >= kMaxFailures) f = {0, now + kLockSeconds};
        }

        int64_t id = 0;
        std::string salt = "0000", hash;
        {
            std::lock_guard<std::mutex> lock(db_.mutex);
            Query q(db_, "SELECT id, salt, hash FROM users WHERE lower(username) = lower(?)");
            if (q.bind(name).step()) {
                id = q.integer(0);
                salt = q.text(1);
                hash = q.text(2);
            }
        }
        // Хеш считается и для несуществующего имени: по времени ответа нельзя узнать, есть ли аккаунт.
        std::string attempt;
        {
            HashSlot slot;
            if (!slot.ok()) return error(429, "Сервер занят. Попробуй через несколько секунд");
            attempt = hashPassword(password, salt);
        }
        if (id == 0 || !constantTimeEqual(attempt, hash)) return error(401, "Неверное имя или пароль");

        {
            std::lock_guard<std::mutex> lock(failuresMutex_);
            failures_.erase(key);
        }
        return openSession(req, id, 200);
    }

    // На хостинге сайт открыт по HTTPS: тогда cookie нельзя отправлять по обычному HTTP.
    static std::string secureFlag(const Request& req) {
        auto it = req.headers.find("x-forwarded-proto");
        return it != req.headers.end() && it->second.compare(0, 5, "https") == 0 ? "; Secure" : "";
    }

    Response openSession(const Request& req, int64_t userId, int status) {
        const std::string token = randomHex(32);
        const int64_t now = time(nullptr);
        std::lock_guard<std::mutex> lock(db_.mutex);
        Query(db_, "DELETE FROM sessions WHERE expires < ?").bind(now).step();
        // В базе лежит только хеш токена: украденная база не даёт войти в чужой аккаунт.
        Query(db_, "INSERT INTO sessions VALUES(?, ?, ?)")
            .bind(sha256Hex(token)).bind(userId).bind(now + kSessionSeconds).step();
        Response r = json(status, userJson(userId));
        r.setCookie = "zd_session=" + token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=" +
                      std::to_string(kSessionSeconds) + secureFlag(req);
        return r;
    }

    Response logout(const Request& req) {
        std::lock_guard<std::mutex> lock(db_.mutex);
        Query(db_, "DELETE FROM sessions WHERE token_hash = ?").bind(sha256Hex(req.cookie("zd_session"))).step();
        Response r = json(200, "{\"user\":null}");
        r.setCookie = "zd_session=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0" + secureFlag(req);
        return r;
    }

    // ----- Данные пользователя (мьютекс базы уже захвачен) -----

    int64_t currentUser(const Request& req) {
        const std::string token = req.cookie("zd_session");
        if (token.empty()) return 0;
        Query q(db_, "SELECT user_id FROM sessions WHERE token_hash = ? AND expires > ?");
        q.bind(sha256Hex(token)).bind(static_cast<int64_t>(time(nullptr)));
        return q.step() ? q.integer(0) : 0;
    }

    std::string userJson(int64_t id) {
        Query u(db_, "SELECT username, checks, created FROM users WHERE id = ?");
        if (!u.bind(id).step()) return "{\"user\":null}";
        std::string scores;
        int64_t points = 0, plays = 0;
        Query s(db_, "SELECT game, best, plays FROM scores WHERE user_id = ?");
        s.bind(id);
        while (s.step()) {
            if (!scores.empty()) scores += ",";
            scores += jsonString(s.text(0)) + ":" + std::to_string(s.integer(1));
            points += s.integer(1);
            plays += s.integer(2);
        }
        return "{\"user\":{\"name\":" + jsonString(u.text(0)) + ",\"checks\":" + std::to_string(u.integer(1)) +
               ",\"created\":" + std::to_string(u.integer(2)) + ",\"points\":" + std::to_string(points) +
               ",\"plays\":" + std::to_string(plays) + ",\"scores\":{" + scores + "}}}";
    }

    Response me(const Request& req) {
        std::lock_guard<std::mutex> lock(db_.mutex);
        const int64_t id = currentUser(req);
        return json(200, id ? userJson(id) : "{\"user\":null}");
    }

    Response saveScore(const Request& req) {
        const std::string game = req.field("game");
        const int score = parseNumber(req.field("score"), 100);
        if ((game != "phish" && game != "pin" && game != "deepfake" && game != "firewall") || score < 0)
            return error(400, "Некорректный результат");
        std::lock_guard<std::mutex> lock(db_.mutex);
        const int64_t id = currentUser(req);
        if (!id) return error(401, "Войди, чтобы сохранить очки");
        Query(db_,
              "INSERT INTO scores(user_id, game, best) VALUES(?, ?, ?) "
              "ON CONFLICT(user_id, game) DO UPDATE SET "
              "best = CASE WHEN excluded.best > scores.best THEN excluded.best ELSE scores.best END, plays = scores.plays + 1")
            .bind(id).bind(game).bind(static_cast<int64_t>(score)).step();
        return json(200, userJson(id));
    }

    Response saveChecks(const Request& req) {
        const int checks = parseNumber(req.field("checks"), (1 << kChecklistItems) - 1);
        if (checks < 0) return error(400, "Некорректный чек-лист");
        std::lock_guard<std::mutex> lock(db_.mutex);
        const int64_t id = currentUser(req);
        if (!id) return error(401, "Войди, чтобы сохранить чек-лист");
        Query(db_, "UPDATE users SET checks = ? WHERE id = ?").bind(static_cast<int64_t>(checks)).bind(id).step();
        return json(200, userJson(id));
    }

    Response leaderboard() {
        std::lock_guard<std::mutex> lock(db_.mutex);
        Query q(db_,
                "SELECT u.username, SUM(s.best) AS points, COUNT(*) FROM users u JOIN scores s ON s.user_id = u.id "
                "GROUP BY u.id HAVING SUM(s.best) > 0 ORDER BY points DESC, u.created LIMIT 20");
        std::string rows;
        while (q.step()) {
            if (!rows.empty()) rows += ",";
            rows += "{\"name\":" + jsonString(q.text(0)) + ",\"points\":" + std::to_string(q.integer(1)) +
                    ",\"games\":" + std::to_string(q.integer(2)) + "}";
        }
        return json(200, "{\"players\":[" + rows + "]}");
    }

    // ----- Файлы сайта -----

    Response staticFile(const Request& req) {
        if (req.method != "GET" && req.method != "HEAD") return error(405, "Метод не поддерживается");
        const std::string path = req.path == "/" ? "/index.html" : req.path;
        // Только простые имена: так нельзя выйти из папки public.
        for (unsigned char c : path)
            if (c > 127 || !(std::isalnum(c) || c == '/' || c == '.' || c == '-' || c == '_'))
                return error(404, "Не найдено");
        if (path[0] != '/' || path.find("..") != std::string::npos || path.find("//") != std::string::npos)
            return error(404, "Не найдено");

        static const std::map<std::string, std::string> types = {
            {".html", "text/html; charset=utf-8"}, {".css", "text/css; charset=utf-8"},
            {".js", "text/javascript; charset=utf-8"}, {".svg", "image/svg+xml"}};
        const fs::path file = public_ / path.substr(1);
        auto type = types.find(file.extension().string());
        if (type == types.end()) return error(404, "Не найдено");
        std::ifstream in(file, std::ios::binary);
        if (!in) return error(404, "Не найдено");

        Response r;
        r.type = type->second;
        r.body.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return r;
    }
};

fs::path programFolder() {
#ifdef _WIN32
    std::vector<wchar_t> buf(32768);
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    return fs::path(std::wstring(buf.data(), n)).parent_path();
#else
    return fs::read_symlink("/proc/self/exe").parent_path();
#endif
}

}  // namespace

// Запуск: zeroday.exe [порт] [--no-open]
int main(int argc, char** argv) {
    int port = 8080;
    bool publicAccess = false;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#else
    // Хостинг просит завершиться сигналом SIGTERM и сообщает порт через переменную PORT.
    std::signal(SIGTERM, [](int) { _exit(0); });
    if (const char* env = std::getenv("PORT")) {
        if (parseNumber(env, 65535) > 0) port = parseNumber(env, 65535);
        publicAccess = true;
    }
#endif
    bool openBrowser = true;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--no-open") openBrowser = false;
        else if (parseNumber(arg, 65535) > 0) port = parseNumber(arg, 65535);
    }

    try {
        const fs::path root = programFolder();
        fs::create_directories(root / "data");
        // На хостинге адрес постоянной базы лежит в секретной переменной DATABASE_URL.
        const char* url = std::getenv("DATABASE_URL");
        Database db(url && *url ? std::string(url) : (root / "data" / "zeroday.db").u8string());
        std::cout << "База: " << (db.isPostgres() ? "PostgreSQL" : "SQLite") << std::endl;
        App app(root, db);
        runServer(port, publicAccess, [&app](const Request& r) { return app.handle(r); }, [&] {
            std::cout << "ZeroDay работает: http://localhost:" << port << std::endl;
#ifdef _WIN32
            std::cout << "Чтобы закрыть сайт, закрой это окно или запусти stop.bat" << std::endl;
            const std::wstring url = L"http://localhost:" + std::to_wstring(port);
            if (openBrowser) ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
            (void)openBrowser;
#endif
        });
    } catch (const std::exception& e) {
        std::cerr << "Не удалось запустить сайт: " << e.what() << std::endl;
        return 1;
    }
}
