#include "crypto.hpp"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif

#include <stdexcept>
#include <vector>

namespace {

constexpr int kIterations = 310000;

void check(bool ok) {
    if (!ok) throw std::runtime_error("Ошибка криптографической библиотеки");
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

#ifdef _WIN32
void checkNt(NTSTATUS status) { check(status >= 0); }

struct Algorithm {
    BCRYPT_ALG_HANDLE handle = nullptr;
    explicit Algorithm(ULONG flags) {
        checkNt(BCryptOpenAlgorithmProvider(&handle, BCRYPT_SHA256_ALGORITHM, nullptr, flags));
    }
    ~Algorithm() { BCryptCloseAlgorithmProvider(handle, 0); }
};

unsigned char* raw(const std::string& s) {
    return reinterpret_cast<unsigned char*>(const_cast<char*>(s.data()));
}
#endif

}  // namespace

#ifdef _WIN32
std::string randomHex(int count) {
    std::vector<unsigned char> buf(count);
    checkNt(BCryptGenRandom(nullptr, buf.data(), count, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    return toHex(buf);
}

std::string sha256Hex(const std::string& data) {
    Algorithm alg(0);
    BCRYPT_HASH_HANDLE hash = nullptr;
    checkNt(BCryptCreateHash(alg.handle, &hash, nullptr, 0, nullptr, 0, 0));
    std::vector<unsigned char> out(32);
    NTSTATUS st = BCryptHashData(hash, raw(data), static_cast<ULONG>(data.size()), 0);
    if (st >= 0) st = BCryptFinishHash(hash, out.data(), 32, 0);
    BCryptDestroyHash(hash);
    checkNt(st);
    return toHex(out);
}

std::string hashPassword(const std::string& password, const std::string& salt) {
    Algorithm alg(BCRYPT_ALG_HANDLE_HMAC_FLAG);
    std::vector<unsigned char> out(32);
    checkNt(BCryptDeriveKeyPBKDF2(alg.handle, raw(password), static_cast<ULONG>(password.size()), raw(salt),
                                static_cast<ULONG>(salt.size()), kIterations, out.data(), 32, 0));
    return toHex(out);
}

#else  // Linux: те же алгоритмы из OpenSSL

std::string randomHex(int count) {
    std::vector<unsigned char> buf(count);
    check(RAND_bytes(buf.data(), count) == 1);
    return toHex(buf);
}

std::string sha256Hex(const std::string& data) {
    std::vector<unsigned char> out(32);
    check(EVP_Digest(data.data(), data.size(), out.data(), nullptr, EVP_sha256(), nullptr) == 1);
    return toHex(out);
}

std::string hashPassword(const std::string& password, const std::string& salt) {
    std::vector<unsigned char> out(32);
    check(PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()),
                            reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()),
                            kIterations, EVP_sha256(), 32, out.data()) == 1);
    return toHex(out);
}
#endif

bool constantTimeEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
