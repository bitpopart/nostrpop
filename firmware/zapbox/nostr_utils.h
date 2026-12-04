// Pure C/C++ helpers with no Arduino dependency, so they can be unit tested on a PC.
#pragma once
#include <stdint.h>
#include <string.h>

// ---------------------------------------------------------------- bech32 (npub -> hex)

static inline int bech32_charval(char c) {
  static const char *CHARSET = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
  if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
  const char *p = strchr(CHARSET, c);
  return (p && c != 0) ? (int)(p - CHARSET) : -1;
}

// Decodes "npub1..." (or any bech32 string with a 32 byte payload) into 64 lowercase hex chars.
// out_hex must hold at least 65 bytes. Returns true on success.
static inline bool npub_to_hex(const char *npub, char *out_hex) {
  const char *sep = strrchr(npub, '1');
  if (!sep) return false;
  size_t dlen = strlen(sep + 1);
  if (dlen < 6 + 52) return false;  // 52 groups of 5 bits = 260 bits >= 256
  size_t nvals = dlen - 6;          // drop the 6 checksum chars
  uint32_t acc = 0;
  int bits = 0;
  uint8_t bytes[40];
  size_t nb = 0;
  for (size_t i = 0; i < nvals; i++) {
    int v = bech32_charval(sep[1 + i]);
    if (v < 0) return false;
    acc = (acc << 5) | (uint32_t)v;
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      if (nb >= sizeof(bytes)) return false;
      bytes[nb++] = (acc >> bits) & 0xFF;
    }
  }
  if (nb != 32) return false;
  static const char *H = "0123456789abcdef";
  for (int i = 0; i < 32; i++) {
    out_hex[i * 2] = H[bytes[i] >> 4];
    out_hex[i * 2 + 1] = H[bytes[i] & 15];
  }
  out_hex[64] = 0;
  return true;
}

// ---------------------------------------------------------------- bolt11 amount

// Returns the invoice amount in millisatoshi, or 0 when the invoice has no amount.
static inline uint64_t bolt11_msat(const char *inv) {
  if (!inv) return 0;
  const char *sep = strrchr(inv, '1');  // last '1' separates the human readable part from data
  if (!sep) return 0;
  const char *p = inv;
  if ((p[0] != 'l' && p[0] != 'L') || (p[1] != 'n' && p[1] != 'N')) return 0;
  p += 2;
  while (p < sep && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))) p++;  // currency: bc, tb, bcrt
  uint64_t digits = 0;
  bool any = false;
  while (p < sep && *p >= '0' && *p <= '9') {
    digits = digits * 10 + (uint64_t)(*p - '0');
    any = true;
    p++;
  }
  if (!any) return 0;
  char m = (p < sep) ? *p : 0;
  switch (m) {
    case 0:   return digits * 100000000000ULL;  // whole bitcoin
    case 'm': return digits * 100000000ULL;
    case 'u': return digits * 100000ULL;
    case 'n': return digits * 100ULL;
    case 'p': return digits / 10ULL;
    default:  return 0;
  }
}

// ---------------------------------------------------------------- text helpers

// Copies only printable ASCII from src into dst (the built in GFX font has no emoji or accents).
static inline void ascii_only(const char *src, char *dst, size_t cap) {
  size_t o = 0;
  for (size_t i = 0; src && src[i] && o + 1 < cap; i++) {
    unsigned char c = (unsigned char)src[i];
    if (c >= 32 && c < 127) dst[o++] = (char)c;
    else if (c == '\n' || c == '\t') dst[o++] = ' ';
  }
  dst[o] = 0;
}

// Reads the first 16 hex chars of an event id into a 64 bit key for de-duplication.
static inline uint64_t hex16_key(const char *hex) {
  uint64_t k = 0;
  for (int i = 0; i < 16 && hex && hex[i]; i++) {
    char c = hex[i];
    uint8_t v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 0;
    k = (k << 4) | v;
  }
  return k;
}
