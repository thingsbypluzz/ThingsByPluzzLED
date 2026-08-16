#include "sha1.h"
#include <cstring>

namespace sim {
namespace {

struct Sha1Ctx {
  uint32_t state[5];
  uint64_t count;
  uint8_t buffer[64];
};

uint32_t rol(uint32_t value, int bits) {
  return (value << bits) | (value >> (32 - bits));
}

void sha1Transform(uint32_t state[5], const uint8_t buffer[64]) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++) {
    w[i] = (uint32_t(buffer[i * 4]) << 24) | (uint32_t(buffer[i * 4 + 1]) << 16) |
           (uint32_t(buffer[i * 4 + 2]) << 8) | uint32_t(buffer[i * 4 + 3]);
  }
  for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

  uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];

  for (int i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
    else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
    else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
    else { f = b ^ c ^ d; k = 0xCA62C1D6; }

    uint32_t temp = rol(a, 5) + f + e + k + w[i];
    e = d; d = c; c = rol(b, 30); b = a; a = temp;
  }

  state[0] += a; state[1] += b; state[2] += c; state[3] += d; state[4] += e;
}

void sha1Init(Sha1Ctx *ctx) {
  ctx->state[0] = 0x67452301;
  ctx->state[1] = 0xEFCDAB89;
  ctx->state[2] = 0x98BADCFE;
  ctx->state[3] = 0x10325476;
  ctx->state[4] = 0xC3D2E1F0;
  ctx->count = 0;
}

void sha1Update(Sha1Ctx *ctx, const uint8_t *data, size_t len) {
  size_t bufLen = ctx->count % 64;
  ctx->count += len;
  size_t i = 0;
  if (bufLen > 0) {
    size_t need = 64 - bufLen;
    size_t take = need < len ? need : len;
    memcpy(ctx->buffer + bufLen, data, take);
    i += take;
    if (bufLen + take == 64) sha1Transform(ctx->state, ctx->buffer);
  }
  for (; i + 64 <= len; i += 64) sha1Transform(ctx->state, data + i);
  if (i < len) memcpy(ctx->buffer, data + i, len - i);
}

std::string sha1Final(Sha1Ctx *ctx) {
  uint64_t bitCount = ctx->count * 8;
  size_t bufLen = ctx->count % 64;
  uint8_t pad = 0x80;
  sha1Update(ctx, &pad, 1);
  uint8_t zero = 0;
  // sha1Update just changed ctx->count, so recompute bufLen fresh.
  while (ctx->count % 64 != 56) sha1Update(ctx, &zero, 1);
  uint8_t lenBytes[8];
  for (int i = 0; i < 8; i++) lenBytes[i] = (uint8_t)(bitCount >> (56 - i * 8));
  // Bypass sha1Update's count tracking for the length field itself.
  size_t finalBufLen = ctx->count % 64;
  memcpy(ctx->buffer + finalBufLen, lenBytes, 8);
  sha1Transform(ctx->state, ctx->buffer);
  (void)bufLen;

  std::string digest(20, '\0');
  for (int i = 0; i < 5; i++) {
    digest[i * 4 + 0] = (char)(ctx->state[i] >> 24);
    digest[i * 4 + 1] = (char)(ctx->state[i] >> 16);
    digest[i * 4 + 2] = (char)(ctx->state[i] >> 8);
    digest[i * 4 + 3] = (char)(ctx->state[i]);
  }
  return digest;
}

}  // namespace

std::string sha1Digest(const std::string &input) {
  Sha1Ctx ctx;
  sha1Init(&ctx);
  sha1Update(&ctx, reinterpret_cast<const uint8_t *>(input.data()), input.size());
  return sha1Final(&ctx);
}

std::string base64Encode(const std::string &input) {
  static const char table[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  size_t n = input.size();
  while (i + 3 <= n) {
    uint32_t v = (uint8_t(input[i]) << 16) | (uint8_t(input[i + 1]) << 8) | uint8_t(input[i + 2]);
    out += table[(v >> 18) & 0x3F];
    out += table[(v >> 12) & 0x3F];
    out += table[(v >> 6) & 0x3F];
    out += table[v & 0x3F];
    i += 3;
  }
  size_t rem = n - i;
  if (rem == 1) {
    uint32_t v = uint8_t(input[i]) << 16;
    out += table[(v >> 18) & 0x3F];
    out += table[(v >> 12) & 0x3F];
    out += "==";
  } else if (rem == 2) {
    uint32_t v = (uint8_t(input[i]) << 16) | (uint8_t(input[i + 1]) << 8);
    out += table[(v >> 18) & 0x3F];
    out += table[(v >> 12) & 0x3F];
    out += table[(v >> 6) & 0x3F];
    out += "=";
  }
  return out;
}

}  // namespace sim
