// Sinus LUT + lekkie helpery (AVR bez FPU). 256 = pełny okres 2π.
// Wartość 128 = zero, 255 = +1, 0 = −1 (skala 127).

#ifndef MUSTANG_LUT_H
#define MUSTANG_LUT_H

#include <Arduino.h>
#include <avr/pgmspace.h>

static const uint8_t SIN_LUT256_PGM[256] PROGMEM = {
  128, 131, 134, 137, 140, 144, 147, 150, 153, 156, 159, 162, 165, 168, 171, 174,
  177, 179, 182, 185, 188, 191, 193, 196, 199, 201, 204, 206, 209, 211, 213, 216,
  218, 220, 222, 224, 226, 228, 230, 232, 234, 235, 237, 239, 240, 241, 243, 244,
  245, 246, 248, 249, 250, 250, 251, 252, 253, 253, 254, 254, 254, 255, 255, 255,
  255, 255, 255, 255, 254, 254, 254, 253, 253, 252, 251, 250, 250, 249, 248, 246,
  245, 244, 243, 241, 240, 239, 237, 235, 234, 232, 230, 228, 226, 224, 222, 220,
  218, 216, 213, 211, 209, 206, 204, 201, 199, 196, 193, 191, 188, 185, 182, 179,
  177, 174, 171, 168, 165, 162, 159, 156, 153, 150, 147, 144, 140, 137, 134, 131,
  128, 125, 122, 119, 116, 112, 109, 106, 103, 100,  97,  94,  91,  88,  85,  82,
   79,  77,  74,  71,  68,  65,  63,  60,  57,  55,  52,  50,  47,  45,  43,  40,
   38,  36,  34,  32,  30,  28,  26,  24,  22,  21,  19,  17,  16,  15,  13,  12,
   11,  10,   8,   7,   6,   6,   5,   4,   3,   3,   2,   2,   2,   1,   1,   1,
    1,   1,   1,   1,   2,   2,   2,   3,   3,   4,   5,   6,   6,   7,   8,  10,
   11,  12,  13,  15,  16,  17,  19,  21,  22,  24,  26,  28,  30,  32,  34,  36,
   38,  40,  43,  45,  47,  50,  52,  55,  57,  60,  63,  65,  68,  71,  74,  77,
   79,  82,  85,  88,  91,  94,  97, 100, 103, 106, 109, 112, 116, 119, 122, 125
};

static inline uint8_t sinLut256(uint8_t phase) {
  return pgm_read_byte(&SIN_LUT256_PGM[phase]);
}

/** sin(2π·phase/256) w skali −127…+127 */
static inline int8_t sinLutSigned(uint8_t phase) {
  return (int8_t)((int16_t)sinLut256(phase) - 128);
}

/** Postęp animacji 0…255 w jednym okresie [ms]. */
static inline uint8_t animPhase256(unsigned long tMs, unsigned long periodMs) {
  if (periodMs == 0) return 0;
  return (uint8_t)(((tMs % periodMs) * 256UL) / periodMs);
}

/** sin(progress·π), progress 0…255 → wynik 0…127 (fixed-point). */
static inline uint8_t sinHalfLut255(uint8_t progress255) {
  uint8_t idx = (uint8_t)(((uint16_t)progress255 * 128U) / 255U);
  int8_t s = sinLutSigned(idx);
  return (uint8_t)(s > 0 ? s : 0);
}

/** ease-out: t 0…255 → 0…255, y = 1 − (1−t/255)². */
static inline uint8_t easeOut255(uint8_t t) {
  uint16_t inv = 255U - t;
  return (uint8_t)(255U - (inv * inv / 255U));
}

/** a·b/255. */
static inline uint8_t mul255(uint8_t a, uint8_t b) {
  return (uint8_t)(((uint16_t)a * b) / 255U);
}

/** Jednorazowy postęp animacji 0…255 (255 = koniec). */
static inline uint8_t animProgress255(unsigned long elapsedMs, unsigned long durationMs) {
  if (durationMs == 0 || elapsedMs >= durationMs) return 255;
  return (uint8_t)((elapsedMs * 255UL) / durationMs);
}

/** Integer sqrt 0…65535. */
static inline uint16_t isqrt16(uint16_t n) {
  if (n == 0) return 0;
  uint16_t x = n;
  uint16_t y = (x + 1U) >> 1;
  while (y < x) {
    x = y;
    y = (x + n / x) >> 1;
  }
  return x;
}

/** u·√(u/255) → 0…255 — zamiennik float u*sqrt(u). */
static inline uint8_t smoothFalloff255(uint8_t u) {
  if (u == 0) return 0;
  return (uint8_t)(((uint32_t)u * isqrt16((uint16_t)u * 255U)) / 255U);
}

static inline int iabs(int v) {
  return v < 0 ? -v : v;
}

static inline uint8_t pixelDistManhattan(int col, int row, int cx, int cy) {
  return (uint8_t)(iabs(col - cx) + iabs(row - cy));
}

static inline uint8_t pixelDistCheb(int col, int row, int cx, int cy) {
  int dx = iabs(col - cx);
  int dy = iabs(row - cy);
  return (uint8_t)(dx > dy ? dx : dy);
}

/** Odległość wiersza od środka w połówkach wiersza (centrum 3.5 → jednostki ×2). */
static inline uint8_t rowHalfDist255(int row, int centerY) {
  return (uint8_t)iabs((row << 1) - (centerY * 2 + 1));
}

#endif
