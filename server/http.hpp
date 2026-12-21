// Простой HTTP-сервер на сокетах: один поток на соединение.
#pragma once
#include <functional>
#include <map>
#include <string>

struct Request {
    std::string method;
    std::string path;                            // без строки запроса
    std::map<std::string, std::string> headers;  // имена в нижнем регистре
    std::map<std::string, std::string> form;     // поля POST-формы

    std::string cookie(const std::string& name) const;
    std::string field(const std::string& name) const;
};

struct Response {
    int status = 200;
    std::string type = "application/json; charset=utf-8";
    std::string body;
    std::string setCookie;
};

using Handler = std::function<Response(const Request&)>;

// publicAccess = false: сайт доступен только с этого компьютера (127.0.0.1).
// onReady вызывается, когда порт открыт.
void runServer(int port, bool publicAccess, const Handler& handler, const std::function<void()>& onReady);
