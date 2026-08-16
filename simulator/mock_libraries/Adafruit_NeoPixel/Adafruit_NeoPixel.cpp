#include "Adafruit_NeoPixel.h"
#include <cstring>

// Defined in bridge/transport.cpp; pushes one strip's current buffer out
// over the transport. Kept as a free function (not a hard link dependency)
// so stage-1/2/3 builds work before transport.cpp exists (see bridge/ for
// the real implementation, wired up in stage 4).
extern "C" void simOnStripShow(uint8_t pin, uint16_t count, const uint8_t *rgb);

Adafruit_NeoPixel::Adafruit_NeoPixel(uint16_t count, uint8_t pin, uint16_t type)
    : count_(count), pin_(pin), brightness_(255) {
  (void)type;
  raw_ = new uint32_t[count_];
  memset(raw_, 0, count_ * sizeof(uint32_t));
}

void Adafruit_NeoPixel::begin() {}

void Adafruit_NeoPixel::setBrightness(uint8_t brightness) {
  brightness_ = brightness;
}

void Adafruit_NeoPixel::clear() { memset(raw_, 0, count_ * sizeof(uint32_t)); }

void Adafruit_NeoPixel::show() {
  uint8_t *scaled = new uint8_t[count_ * 3];
  for (uint16_t i = 0; i < count_; i++) {
    uint8_t r = (raw_[i] >> 16) & 0xFF;
    uint8_t g = (raw_[i] >> 8) & 0xFF;
    uint8_t b = raw_[i] & 0xFF;
    scaled[i * 3 + 0] = (uint8_t)(((uint16_t)r * brightness_) / 255);
    scaled[i * 3 + 1] = (uint8_t)(((uint16_t)g * brightness_) / 255);
    scaled[i * 3 + 2] = (uint8_t)(((uint16_t)b * brightness_) / 255);
  }
  simOnStripShow(pin_, count_, scaled);
  delete[] scaled;
}

void Adafruit_NeoPixel::setPixelColor(uint16_t idx, uint32_t color) {
  if (idx >= count_) return;
  raw_[idx] = color;
}

void Adafruit_NeoPixel::fill(uint32_t color) {
  for (uint16_t i = 0; i < count_; i++) raw_[i] = color;
}

uint32_t Adafruit_NeoPixel::Color(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}
