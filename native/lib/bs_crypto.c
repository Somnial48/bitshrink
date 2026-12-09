/* Criptografia arhivelor .bshk, fara biblioteci externe:
 *   SHA-256 (eticheta de integritate), HMAC-SHA-256 (eticheta cu parola),
 *   scrypt N=2^14, r=8, p=1 (cheia din parola, identic cu hashlib.scrypt din Python),
 *   octeti aleatori din sistemul de operare (sarea parolei, jetoanele aplicatiei). */
#include "bitshrink.h"

#include <string.h>
#include <stdlib.h>

/* ------------------------------------------------------------ SHA-256 (FIPS 180-4) */
static const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(bs_sha256 *s, const uint8_t *p) {
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
void bs_sha256_init(bs_sha256 *s) {
    static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, iv, sizeof(iv)); s->len = 0; s->fill = 0;
}
void bs_sha256_update(bs_sha256 *s, const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    s->len += n;
    if (s->fill) {
        size_t k = 64 - s->fill < n ? 64 - s->fill : n;
        memcpy(s->buf + s->fill, p, k); s->fill += k; p += k; n -= k;
        if (s->fill == 64) { sha_block(s, s->buf); s->fill = 0; }
    }
    while (n >= 64) { sha_block(s, p); p += 64; n -= 64; }
    if (n) { memcpy(s->buf, p, n); s->fill = n; }
}
void bs_sha256_final(bs_sha256 *s, uint8_t out[32]) {
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80, z = 0;
    bs_sha256_update(s, &pad, 1);
    while (s->fill != 56) bs_sha256_update(s, &z, 1);
    uint8_t L[8];
    for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - 8 * i));
    bs_sha256_update(s, L, 8);
    for (int i = 0; i < 8; i++) { out[4 * i] = (uint8_t)(s->h[i] >> 24); out[4 * i + 1] = (uint8_t)(s->h[i] >> 16); out[4 * i + 2] = (uint8_t)(s->h[i] >> 8); out[4 * i + 3] = (uint8_t)s->h[i]; }
}
void bs_sha256_buf(const void *data, size_t n, uint8_t out[32]) {
    bs_sha256 s; bs_sha256_init(&s); bs_sha256_update(&s, data, n); bs_sha256_final(&s, out);
}

/* ------------------------------------------------------------ HMAC-SHA-256 (RFC 2104) */
void bs_hmac_init(bs_hmac *h, const uint8_t *key, size_t klen) {
    uint8_t k[64] = {0}, pad[64];
    if (klen > 64) bs_sha256_buf(key, klen, k); else memcpy(k, key, klen);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    bs_sha256_init(&h->in); bs_sha256_update(&h->in, pad, 64);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    bs_sha256_init(&h->out); bs_sha256_update(&h->out, pad, 64);
}
void bs_hmac_update(bs_hmac *h, const void *d, size_t n) { bs_sha256_update(&h->in, d, n); }
void bs_hmac_final(bs_hmac *h, uint8_t out[32]) {
    uint8_t inner[32];
    bs_sha256_final(&h->in, inner);
    bs_sha256_update(&h->out, inner, 32);
    bs_sha256_final(&h->out, out);
}
void bs_hmac_buf(const uint8_t *key, size_t klen, const void *d, size_t n, uint8_t out[32]) {
    bs_hmac h; bs_hmac_init(&h, key, klen); bs_hmac_update(&h, d, n); bs_hmac_final(&h, out);
}

/* ------------------------------------------------------------ PBKDF2-HMAC-SHA-256 si scrypt (RFC 7914) */
static void pbkdf2(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint8_t *out, size_t olen) {
    bs_hmac base; bs_hmac_init(&base, pw, pwlen);
    for (uint32_t blk = 1; olen; blk++) {
        uint8_t ctr[4] = {(uint8_t)(blk >> 24), (uint8_t)(blk >> 16), (uint8_t)(blk >> 8), (uint8_t)blk}, u[32];
        bs_hmac h = base;                                  /* c = 1: scrypt nu cere iteratii */
        bs_hmac_update(&h, salt, slen); bs_hmac_update(&h, ctr, 4); bs_hmac_final(&h, u);
        size_t k = olen < 32 ? olen : 32;
        memcpy(out, u, k); out += k; olen -= k;
    }
}
#define R32(a, b) (((a) << (b)) | ((a) >> (32 - (b))))
static void salsa8(uint32_t B[16]) {
    uint32_t x[16];
    memcpy(x, B, 64);
    for (int i = 0; i < 8; i += 2) {
        x[4] ^= R32(x[0] + x[12], 7); x[8] ^= R32(x[4] + x[0], 9); x[12] ^= R32(x[8] + x[4], 13); x[0] ^= R32(x[12] + x[8], 18);
        x[9] ^= R32(x[5] + x[1], 7); x[13] ^= R32(x[9] + x[5], 9); x[1] ^= R32(x[13] + x[9], 13); x[5] ^= R32(x[1] + x[13], 18);
        x[14] ^= R32(x[10] + x[6], 7); x[2] ^= R32(x[14] + x[10], 9); x[6] ^= R32(x[2] + x[14], 13); x[10] ^= R32(x[6] + x[2], 18);
        x[3] ^= R32(x[15] + x[11], 7); x[7] ^= R32(x[3] + x[15], 9); x[11] ^= R32(x[7] + x[3], 13); x[15] ^= R32(x[11] + x[7], 18);
        x[1] ^= R32(x[0] + x[3], 7); x[2] ^= R32(x[1] + x[0], 9); x[3] ^= R32(x[2] + x[1], 13); x[0] ^= R32(x[3] + x[2], 18);
        x[6] ^= R32(x[5] + x[4], 7); x[7] ^= R32(x[6] + x[5], 9); x[4] ^= R32(x[7] + x[6], 13); x[5] ^= R32(x[4] + x[7], 18);
        x[11] ^= R32(x[10] + x[9], 7); x[8] ^= R32(x[11] + x[10], 9); x[9] ^= R32(x[8] + x[11], 13); x[10] ^= R32(x[9] + x[8], 18);
        x[12] ^= R32(x[15] + x[14], 7); x[13] ^= R32(x[12] + x[15], 9); x[14] ^= R32(x[13] + x[12], 13); x[15] ^= R32(x[14] + x[13], 18);
    }
    for (int i = 0; i < 16; i++) B[i] += x[i];
}
static void blockmix(uint32_t *B, uint32_t *Y, int r) {      /* B: 2r blocuri de 64 octeti */
    uint32_t X[16];
    memcpy(X, &B[(2 * r - 1) * 16], 64);
    for (int i = 0; i < 2 * r; i++) {
        for (int k = 0; k < 16; k++) X[k] ^= B[i * 16 + k];
        salsa8(X);
        memcpy(&Y[i * 16], X, 64);
    }
    for (int i = 0; i < r; i++) memcpy(&B[i * 16], &Y[(2 * i) * 16], 64);
    for (int i = 0; i < r; i++) memcpy(&B[(r + i) * 16], &Y[(2 * i + 1) * 16], 64);
}
int bs_scrypt(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint8_t out[32]) {
    enum { N = 1 << 14, R = 8 };
    size_t blen = 128 * R;
    uint8_t *Bb = malloc(blen);
    uint32_t *X = malloc(blen), *Y = malloc(blen), *V = malloc((size_t)N * blen);
    if (!Bb || !X || !Y || !V) { free(Bb); free(X); free(Y); free(V); return -1; }
    pbkdf2(pw, pwlen, salt, slen, Bb, blen);
    for (size_t k = 0; k < blen / 4; k++) X[k] = (uint32_t)Bb[4 * k] | (uint32_t)Bb[4 * k + 1] << 8 | (uint32_t)Bb[4 * k + 2] << 16 | (uint32_t)Bb[4 * k + 3] << 24;
    for (int i = 0; i < N; i++) { memcpy(&V[(size_t)i * blen / 4], X, blen); blockmix(X, Y, R); }
    for (int i = 0; i < N; i++) {
        uint32_t j = X[(2 * R - 1) * 16] & (N - 1);
        for (size_t k = 0; k < blen / 4; k++) X[k] ^= V[(size_t)j * blen / 4 + k];
        blockmix(X, Y, R);
    }
    for (size_t k = 0; k < blen / 4; k++) { Bb[4 * k] = (uint8_t)X[k]; Bb[4 * k + 1] = (uint8_t)(X[k] >> 8); Bb[4 * k + 2] = (uint8_t)(X[k] >> 16); Bb[4 * k + 3] = (uint8_t)(X[k] >> 24); }
    pbkdf2(pw, pwlen, Bb, blen, out, 32);
    memset(V, 0, (size_t)N * blen); memset(Bb, 0, blen);
    free(Bb); free(X); free(Y); free(V);
    return 0;
}

/* ------------------------------------------------------------ octeti aleatori */
#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
int bs_random(void *out, size_t n) { return BCryptGenRandom(NULL, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? 0 : -1; }
#elif defined(__EMSCRIPTEN__)
#include <unistd.h>
int getentropy(void *buf, size_t n);                    /* emscripten: crypto.getRandomValues din browser */
int bs_random(void *out, size_t n) {
    uint8_t *p = (uint8_t *)out;
    for (size_t k = 0; k < n; k += 256) if (getentropy(p + k, n - k < 256 ? n - k : 256)) return -1;
    return 0;
}
#elif defined(__APPLE__) || defined(__OpenBSD__) || defined(__FreeBSD__)
int bs_random(void *out, size_t n) { arc4random_buf(out, n); return 0; }
#else
#include <stdio.h>
int bs_random(void *out, size_t n) {
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return -1;
    size_t r = fread(out, 1, n, f);
    fclose(f);
    return r == n ? 0 : -1;
}
#endif

int bs_ct_equal(const uint8_t *a, const uint8_t *b, size_t n) {   /* comparatie in timp constant */
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
    return d == 0;
}
