// LuzLink core: the cryptography of the channel (docs/kanal.md), on Windows' own CNG (BCrypt), no other library.
// ECDH on P-256 for the key exchange, SHA-256, HMAC-SHA256 and HKDF for the keys, AES-256-GCM for every packet.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace luzlink::crypto {

using Bytes = std::vector<uint8_t>;
using Hash = std::array<uint8_t, 32>;

constexpr size_t kPublicKeySize = 65;  // 0x04 ‖ X ‖ Y
constexpr size_t kKeySize = 32, kNonceSize = 12, kTagSize = 16;

// Fills OUT with N bytes from the system's random generator.
bool random(uint8_t* out, size_t n);
// Windows' DPAPI: only this Windows user on this PC can open it again. Empty when it fails.
Bytes protect(const Bytes& plain);
Bytes unprotect(const Bytes& sealed);
Hash sha256(const uint8_t* data, size_t n);
Hash hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t n);
// RFC 5869, LEN bytes (at most 255 * 32).
Bytes hkdf(const Bytes& salt, const Bytes& ikm, const Bytes& info, size_t len);

// A fresh ECDH P-256 key pair: made once per handshake, never stored.
class KeyPair {
public:
    KeyPair() = default;
    ~KeyPair();
    KeyPair(const KeyPair&) = delete;
    KeyPair& operator=(const KeyPair&) = delete;

    bool generate();
    // S1.10: the host's key kept across a restart (the invite code names it). The private blob is secret: protect()
    // it before it touches the disk.
    Bytes exportPrivate() const;
    bool importPrivate(const Bytes& blob);
    bool valid() const { return key_ != nullptr; }
    const std::array<uint8_t, kPublicKeySize>& publicKey() const { return public_; }
    // The shared secret with the peer's public key (big-endian X of the shared point). False when the peer's key is
    // not a point on the curve.
    bool agree(const uint8_t* peerPublic, size_t n, std::array<uint8_t, 32>& secret) const;

private:
    void* key_ = nullptr;  // BCRYPT_KEY_HANDLE
    std::array<uint8_t, kPublicKeySize> public_{};
};

// AES-256-GCM with one key.
class Aead {
public:
    Aead() = default;
    ~Aead();
    Aead(const Aead&) = delete;
    Aead& operator=(const Aead&) = delete;

    bool setKey(const uint8_t* key32);
    void clear();
    bool ready() const { return key_ != nullptr; }
    // OUT gets the ciphertext and the 16-byte tag (N + 16 bytes).
    bool seal(const uint8_t* nonce12, const uint8_t* aad, size_t aadLen, const uint8_t* plain, size_t n,
              uint8_t* out) const;
    // IN: ciphertext and tag (N >= 16). OUT gets N - 16 bytes. False when anything was changed.
    bool open(const uint8_t* nonce12, const uint8_t* aad, size_t aadLen, const uint8_t* in, size_t n,
              uint8_t* out) const;

private:
    void* key_ = nullptr;  // BCRYPT_KEY_HANDLE
};

}  // namespace luzlink::crypto
