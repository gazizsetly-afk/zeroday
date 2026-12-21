// Криптография через системные библиотеки: bcrypt.dll в Windows, OpenSSL в Linux.
#pragma once
#include <string>

std::string randomHex(int bytes);
std::string sha256Hex(const std::string& data);
// Медленный хеш пароля PBKDF2-HMAC-SHA256: перебор украденной базы становится дорогим.
std::string hashPassword(const std::string& password, const std::string& salt);
bool constantTimeEqual(const std::string& a, const std::string& b);
