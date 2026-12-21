#include "http.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SOCKET = int;
constexpr int INVALID_SOCKET = -1;
constexpr int SD_SEND = SHUT_WR;
static int closesocket(int s) { return close(s); }
#endif

#include <atomic>
#include <cctype>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {

#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;  // обрыв связи не должен завершать программу
#else
constexpr int kSendFlags = 0;
#endif
constexpr size_t kMaxHeader = 16 * 1024;
constexpr size_t kMaxBody = 8 * 1024;
constexpr int kMaxConnections = 64;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out += ' ';
        } else if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0) {
            out += static_cast<char>(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

void parseForm(const std::string& body, std::map<std::string, std::string>& form) {
    size_t pos = 0;
    while (pos < body.size()) {
        size_t end = body.find('&', pos);
        if (end == std::string::npos) end = body.size();
        std::string pair = body.substr(pos, end - pos);
        size_t eq = pair.find('=');
        if (eq != std::string::npos) form[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
        pos = end + 1;
    }
}

const char* statusText(int s) {
    switch (s) {
        case 200: return "OK";
        case 201: return "Created";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 429: return "Too Many Requests";
        default: return "Internal Server Error";
    }
}

// Возвращает 0 при успехе, код ошибки HTTP или -1, если клиент отключился.
int readRequest(SOCKET s, Request& req) {
    std::string data;
    char buf[4096];
    size_t headEnd;
    while ((headEnd = data.find("\r\n\r\n")) == std::string::npos) {
        if (data.size() > kMaxHeader) return 413;
        int n = recv(s, buf, sizeof buf, 0);
        if (n <= 0) return -1;
        data.append(buf, n);
    }

    size_t lineEnd = data.find("\r\n");
    std::string line = data.substr(0, lineEnd);
    size_t a = line.find(' ');
    size_t b = a == std::string::npos ? a : line.find(' ', a + 1);
    if (b == std::string::npos) return 400;
    req.method = line.substr(0, a);
    req.path = line.substr(a + 1, b - a - 1);
    req.path = req.path.substr(0, req.path.find('?'));

    for (size_t pos = lineEnd + 2; pos < headEnd;) {
        size_t end = data.find("\r\n", pos);
        std::string h = data.substr(pos, end - pos);
        size_t colon = h.find(':');
        if (colon != std::string::npos) req.headers[lower(h.substr(0, colon))] = trim(h.substr(colon + 1));
        pos = end + 2;
    }

    size_t length = 0;
    auto it = req.headers.find("content-length");
    if (it != req.headers.end()) {
        const std::string& v = it->second;
        if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos) return 400;
        if (v.size() > 6) return 413;
        length = std::stoul(v);
    }
    if (length > kMaxBody) return 413;
    std::string body = data.substr(headEnd + 4);
    while (body.size() < length) {
        int n = recv(s, buf, sizeof buf, 0);
        if (n <= 0) return -1;
        body.append(buf, n);
    }
    body.resize(length);
    if (req.method == "POST") parseForm(body, req.form);
    return 0;
}

void sendAll(SOCKET s, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        int n = send(s, data.data() + sent, static_cast<int>(data.size() - sent), kSendFlags);
        if (n <= 0) return;
        sent += static_cast<size_t>(n);
    }
}

void serve(SOCKET s, const Handler& handler) {
#ifdef _WIN32
    DWORD timeout = 10000;
#else
    timeval timeout{10, 0};
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);

    Request req;
    Response res;
    int err = readRequest(s, req);
    if (err < 0) return;
    if (err > 0) {
        res.status = err;
        res.body = "{\"error\":\"Некорректный запрос\"}";
    } else {
        try {
            res = handler(req);
        } catch (const std::exception& e) {
            std::cerr << "Ошибка: " << e.what() << std::endl;
            res = Response{};
            res.status = 500;
            res.body = "{\"error\":\"Ошибка сервера. Попробуй ещё раз\"}";
        }
    }

    std::string out = "HTTP/1.1 " + std::to_string(res.status) + " " + statusText(res.status) + "\r\n";
    out += "Content-Type: " + res.type + "\r\nContent-Length: " + std::to_string(res.body.size()) + "\r\n";
    out += "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n";
    out += "X-Frame-Options: SAMEORIGIN\r\nReferrer-Policy: no-referrer\r\n";
    out += "Content-Security-Policy: default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:\r\n";
    if (!res.setCookie.empty()) out += "Set-Cookie: " + res.setCookie + "\r\n";
    out += "\r\n";
    if (req.method != "HEAD") out += res.body;
    sendAll(s, out);
    shutdown(s, SD_SEND);
}

}  // namespace

std::string Request::cookie(const std::string& name) const {
    auto it = headers.find("cookie");
    if (it == headers.end()) return "";
    const std::string& all = it->second;
    size_t pos = 0;
    while (pos < all.size()) {
        size_t end = all.find(';', pos);
        if (end == std::string::npos) end = all.size();
        std::string part = trim(all.substr(pos, end - pos));
        if (part.compare(0, name.size() + 1, name + "=") == 0) return part.substr(name.size() + 1);
        pos = end + 1;
    }
    return "";
}

std::string Request::field(const std::string& name) const {
    auto it = form.find(name);
    return it == form.end() ? "" : it->second;
}

void runServer(int port, bool publicAccess, const Handler& handler, const std::function<void()>& onReady) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) throw std::runtime_error("Не удалось запустить сеть");
#endif
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    int on = 1;
#ifdef _WIN32
    setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&on), sizeof on);
#else
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    addr.sin_addr.s_addr = htonl(publicAccess ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(listener, SOMAXCONN) != 0)
        throw std::runtime_error("Порт " + std::to_string(port) + " занят. Возможно, сайт уже запущен");
    onReady();

    static std::atomic<int> active{0};
    for (;;) {
        SOCKET client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;
        if (active >= kMaxConnections) {
            closesocket(client);
            continue;
        }
        ++active;
        std::thread([client, &handler] {
            try {
                serve(client, handler);
            } catch (const std::exception& e) {
                std::cerr << "Ошибка соединения: " << e.what() << std::endl;
            }
            closesocket(client);
            --active;
        }).detach();
    }
}
