#include "luzlink/crypto.h"

#include <windows.h>

#include <bcrypt.h>
#include <dpapi.h>

#include <algorithm>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

namespace luzlink::crypto {

namespace {

bool ok(NTSTATUS s) { return s >= 0; }

}  // namespace

bool random(uint8_t* out, size_t n) {
    return ok(BCryptGenRandom(nullptr, out, static_cast<ULONG>(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}

namespace {

Bytes dpapi(const Bytes& in, bool seal) {
    if (in.empty() || in.size() > 4096) return {};
    DATA_BLOB src{static_cast<DWORD>(in.size()), const_cast<BYTE*>(in.data())}, dst{};
    const BOOL done = seal ? CryptProtectData(&src, L"LuzLink", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst)
                           : CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst);
    if (!done || !dst.pbData) return {};
    Bytes out(dst.pbData, dst.pbData + dst.cbData);
    SecureZeroMemory(dst.pbData, dst.cbData);
    LocalFree(dst.pbData);
    return out;
}

}  // namespace

Bytes protect(const Bytes& plain) { return dpapi(plain, true); }
Bytes unprotect(const Bytes& sealed) { return dpapi(sealed, false); }

Hash sha256(const uint8_t* data, size_t n) {
    Hash h{};
    BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, const_cast<PUCHAR>(data), static_cast<ULONG>(n), h.data(),
               static_cast<ULONG>(h.size()));
    return h;
}

Hash hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t n) {
    Hash h{};
    static const uint8_t kEmpty = 0;
    BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, const_cast<PUCHAR>(keyLen ? key : &kEmpty), static_cast<ULONG>(keyLen),
               const_cast<PUCHAR>(data), static_cast<ULONG>(n), h.data(), static_cast<ULONG>(h.size()));
    return h;
}

Bytes hkdf(const Bytes& salt, const Bytes& ikm, const Bytes& info, size_t len) {
    const Hash prk = hmacSha256(salt.data(), salt.size(), ikm.data(), ikm.size());
    Bytes out, block;
    for (uint8_t i = 1; out.size() < len && i != 0; i++) {
        Bytes in = block;
        in.insert(in.end(), info.begin(), info.end());
        in.push_back(i);
        const Hash t = hmacSha256(prk.data(), prk.size(), in.data(), in.size());
        block.assign(t.begin(), t.end());
        out.insert(out.end(), t.begin(), t.end());
    }
    out.resize(len);
    return out;
}

// ---- KeyPair ----------------------------------------------------------------------------------------------------

KeyPair::~KeyPair() {
    if (key_) BCryptDestroyKey(key_);
}

bool KeyPair::generate() {
    if (key_) BCryptDestroyKey(key_), key_ = nullptr;
    BCRYPT_KEY_HANDLE k = nullptr;
    if (!ok(BCryptGenerateKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, &k, 256, 0))) return false;
    if (!ok(BCryptFinalizeKeyPair(k, 0))) {
        BCryptDestroyKey(k);
        return false;
    }
    uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
    ULONG got = 0;
    if (!ok(BCryptExportKey(k, nullptr, BCRYPT_ECCPUBLIC_BLOB, blob, sizeof(blob), &got, 0)) || got != sizeof(blob)) {
        BCryptDestroyKey(k);
        return false;
    }
    public_[0] = 0x04;
    std::memcpy(public_.data() + 1, blob + sizeof(BCRYPT_ECCKEY_BLOB), 64);
    key_ = k;
    return true;
}

Bytes KeyPair::exportPrivate() const {
    if (!key_) return {};
    uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + 96];
    ULONG got = 0;
    if (!ok(BCryptExportKey(static_cast<BCRYPT_KEY_HANDLE>(key_), nullptr, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof(blob),
                            &got, 0)) ||
        got != sizeof(blob))
        return {};
    Bytes out(blob, blob + sizeof(blob));
    SecureZeroMemory(blob, sizeof(blob));
    return out;
}

bool KeyPair::importPrivate(const Bytes& blob) {
    if (blob.size() != sizeof(BCRYPT_ECCKEY_BLOB) + 96) return false;
    BCRYPT_KEY_HANDLE k = nullptr;
    if (!ok(BCryptImportKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPRIVATE_BLOB, &k,
                                const_cast<PUCHAR>(blob.data()), static_cast<ULONG>(blob.size()), 0)))
        return false;
    if (key_) BCryptDestroyKey(key_);
    key_ = k;
    public_[0] = 0x04;
    std::memcpy(public_.data() + 1, blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), 64);
    return true;
}

bool KeyPair::agree(const uint8_t* peerPublic, size_t n, std::array<uint8_t, 32>& secret) const {
    if (!key_ || n != kPublicKeySize || peerPublic[0] != 0x04) return false;
    uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
    auto* head = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob);
    head->dwMagic = BCRYPT_ECDH_PUBLIC_P256_MAGIC;
    head->cbKey = 32;
    std::memcpy(blob + sizeof(BCRYPT_ECCKEY_BLOB), peerPublic + 1, 64);
    BCRYPT_KEY_HANDLE peer = nullptr;
    // CNG checks the point is on the curve when it imports it.
    if (!ok(BCryptImportKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPUBLIC_BLOB, &peer, blob, sizeof(blob),
                                0)))
        return false;
    BCRYPT_SECRET_HANDLE s = nullptr;
    bool good = ok(BCryptSecretAgreement(static_cast<BCRYPT_KEY_HANDLE>(key_), peer, &s, 0));
    ULONG got = 0;
    if (good)
        good = ok(BCryptDeriveKey(s, BCRYPT_KDF_RAW_SECRET, nullptr, secret.data(), 32, &got, 0)) && got == 32;
    if (s) BCryptDestroySecret(s);
    BCryptDestroyKey(peer);
    std::reverse(secret.begin(), secret.end());  // CNG gives the raw secret little-endian
    return good;
}

// ---- Aead -------------------------------------------------------------------------------------------------------

Aead::~Aead() { clear(); }

void Aead::clear() {
    if (key_) BCryptDestroyKey(key_);
    key_ = nullptr;
}

bool Aead::setKey(const uint8_t* key32) {
    clear();
    BCRYPT_KEY_HANDLE k = nullptr;
    if (!ok(BCryptGenerateSymmetricKey(BCRYPT_AES_GCM_ALG_HANDLE, &k, nullptr, 0, const_cast<PUCHAR>(key32),
                                       static_cast<ULONG>(kKeySize), 0)))
        return false;
    key_ = k;
    return true;
}

namespace {

BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO modeInfo(const uint8_t* nonce, const uint8_t* aad, size_t aadLen, uint8_t* tag) {
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(nonce);
    info.cbNonce = static_cast<ULONG>(kNonceSize);
    info.pbAuthData = const_cast<PUCHAR>(aad);
    info.cbAuthData = static_cast<ULONG>(aadLen);
    info.pbTag = tag;
    info.cbTag = static_cast<ULONG>(kTagSize);
    return info;
}

}  // namespace

bool Aead::seal(const uint8_t* nonce12, const uint8_t* aad, size_t aadLen, const uint8_t* plain, size_t n,
                uint8_t* out) const {
    if (!key_) return false;
    auto info = modeInfo(nonce12, aad, aadLen, out + n);
    ULONG got = 0;
    static uint8_t kNone = 0;
    return ok(BCryptEncrypt(static_cast<BCRYPT_KEY_HANDLE>(key_), const_cast<PUCHAR>(n ? plain : &kNone),
                            static_cast<ULONG>(n), &info, nullptr, 0, n ? out : nullptr, static_cast<ULONG>(n), &got,
                            0)) &&
           got == n;
}

bool Aead::open(const uint8_t* nonce12, const uint8_t* aad, size_t aadLen, const uint8_t* in, size_t n,
                uint8_t* out) const {
    if (!key_ || n < kTagSize) return false;
    const size_t len = n - kTagSize;
    uint8_t tag[kTagSize];
    std::memcpy(tag, in + len, kTagSize);
    auto info = modeInfo(nonce12, aad, aadLen, tag);
    ULONG got = 0;
    static uint8_t kNone = 0;
    return ok(BCryptDecrypt(static_cast<BCRYPT_KEY_HANDLE>(key_), const_cast<PUCHAR>(len ? in : &kNone),
                            static_cast<ULONG>(len), &info, nullptr, 0, len ? out : nullptr, static_cast<ULONG>(len),
                            &got, 0)) &&
           got == len;
}

}  // namespace luzlink::crypto
