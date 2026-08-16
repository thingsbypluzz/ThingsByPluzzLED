#ifndef SIM_MOCK_ADAFRUIT_NEOPIXEL_H
#define SIM_MOCK_ADAFRUIT_NEOPIXEL_H

// Mock of the subset of the Adafruit_NeoPixel API actually used by
// mustangLEDTailLights.ino. Values are irrelevant here since the mock never
// bit-bangs a real wire protocol - it just stores/pushes logical (r,g,b).
#define NEO_GRB 0
#define NEO_KHZ800 0

#include <stdint.h>

class Adafruit_NeoPixel {
 public:
  Adafruit_NeoPixel(uint16_t count, uint8_t pin, uint16_t type);

  void begin();
  void setBrightness(uint8_t brightness);
  void clear();
  void show();
  void setPixelColor(uint16_t idx, uint32_t color);
  void fill(uint32_t color);
  uint32_t Color(uint8_t r, uint8_t g, uint8_t b);
  uint16_t numPixels() const { return count_; }

 private:
  uint16_t count_;
  uint8_t pin_;
  uint8_t brightness_;
  uint32_t *raw_;  // count_ entries, unscaled 0xRRGGBB - real Adafruit_NeoPixel
                    // also stores raw colors and only applies `brightness`
                    // when transmitting in show(), so setBrightness() called
                    // after setPixelColor() still retroactively applies -
                    // mirrored here for the same reason.
};

#endif
