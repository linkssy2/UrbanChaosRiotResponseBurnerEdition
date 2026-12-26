#pragma once
// Native OpenSSL adapter for the same transport as the Windows BCrypt backend.
#include <array>
#include <climits>
#include <memory>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <stdexcept>
#include <vector>

namespace trial_nat {
using Bytes = std::vector<uint8_t>;
struct Crypto {
    static void Random(uint8_t* data, size_t size) {
        if (size > INT_MAX || RAND_bytes(data, int(size)) != 1)
            throw std::runtime_error("NAT random generator failed");
    }
    static std::array<uint8_t, 32> Hmac(const uint8_t* key, size_t key_size,
                                        const uint8_t* data, size_t size) {
        std::array<uint8_t, 32> out{};
        unsigned written = 0;
        if (key_size > INT_MAX || !HMAC(EVP_sha256(), key, int(key_size), data, size,
                                        out.data(), &written) || written != out.size())
            throw std::runtime_error("NAT HMAC failed");
        return out;
    }
    static bool Open(const std::array<uint8_t,32>& secret, const uint8_t* nonce,
                     const uint8_t* aad, size_t aad_size, const uint8_t* encrypted,
                     size_t size, Bytes& out) {
        if (size < 16 || size > INT_MAX || aad_size > INT_MAX) return false;
        std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(
            EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
        int written = 0, final = 0;
        Bytes plain(size);
        if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, secret.data(), nonce) != 1 ||
            EVP_DecryptUpdate(ctx.get(), nullptr, &written, aad, int(aad_size)) != 1 ||
            EVP_DecryptUpdate(ctx.get(), plain.data(), &written, encrypted, int(size - 16)) != 1 ||
            EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, 16,
                                const_cast<uint8_t*>(encrypted + size - 16)) != 1 ||
            EVP_DecryptFinal_ex(ctx.get(), plain.data() + written, &final) != 1 ||
            size_t(written + final) != size - 16) {
            OPENSSL_cleanse(plain.data(), plain.size());
            return false;
        }
        plain.resize(size - 16);
        out = std::move(plain);
        return true;
    }
};
}
