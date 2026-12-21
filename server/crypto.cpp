#include "crypto.hpp"

#include <windows.h>
#include <bcrypt.h>

#include <stdexcept>
#include <vector>

namespace {

constexpr unsigned long long kIterations = 310000;

void check(NTSTATUS status) {
    if (status < 0) throw std::runtime_error("Ошибка криптографической библиотеки");
}

std::string toHex(const std::vector<unsigned char>& bytes) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (unsigned char b : bytes) {
        out += digits[b >> 4];
        out += digits[b & 15];
    }
    return out;
}

struct Algorithm {
    BCRYPT_ALG_HANDLE handle = nullptr;
    explicit Algorithm(ULONG flags) {
        check(BCryptOpenAlgorithmProvider(&handle, BCRYPT_SHA256_ALGORITHM, nullptr, flags));
    }
    ~Algorithm() { BCryptCloseAlgorithmProvider(handle, 0); }
};

unsigned char* raw(const std::string& s) {
    return reinterpret_cast<unsigned char*>(const_cast<char*>(s.data()));
}

}  // namespace

std::string randomHex(int count) {
    std::vector<unsigned char> buf(count);
    check(BCryptGenRandom(nullptr, buf.data(), count, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    return toHex(buf);
}

std::string sha256Hex(const std::string& data) {
    Algorithm alg(0);
    BCRYPT_HASH_HANDLE hash = nullptr;
    check(BCryptCreateHash(alg.handle, &hash, nullptr, 0, nullptr, 0, 0));
    std::vector<unsigned char> out(32);
    NTSTATUS st = BCryptHashData(hash, raw(data), static_cast<ULONG>(data.size()), 0);
    if (st >= 0) st = BCryptFinishHash(hash, out.data(), 32, 0);
    BCryptDestroyHash(hash);
    check(st);
    return toHex(out);
}

std::string hashPassword(const std::string& password, const std::string& salt) {
    Algorithm alg(BCRYPT_ALG_HANDLE_HMAC_FLAG);
    std::vector<unsigned char> out(32);
    check(BCryptDeriveKeyPBKDF2(alg.handle, raw(password), static_cast<ULONG>(password.size()), raw(salt),
                                static_cast<ULONG>(salt.size()), kIterations, out.data(), 32, 0));
    return toHex(out);
}

bool constantTimeEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
