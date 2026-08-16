#ifndef SIM_MOCK_SSD1306ASCII_H
#define SIM_MOCK_SSD1306ASCII_H

// Mock of the (text-only) subset of Bill Greiman's SSD1306Ascii API used by
// mustangLEDTailLights.ino. The firmware never does pixel-level drawing -
// only setCursor/print/println/clearToEOL/clear/set1X - so this mock keeps
// a plain 4-row x 21-col character grid instead of a real framebuffer.
#include <stdint.h>
#include <stddef.h>

class __FlashStringHelper;

// Opaque placeholder device/font descriptors - firmware only ever passes
// their addresses through to begin()/setFont(), never reads fields.
// Adafruit128x32 is called as `&Adafruit128x32` (a single object in the
// real library), Adafruit5x7 as a bare `Adafruit5x7` (an array that decays
// to a pointer in the real library) - mirrored here so both call sites
// compile unchanged.
extern const uint8_t Adafruit128x32;
extern const uint8_t Adafruit5x7[];

class SSD1306Ascii {
 public:
  static const int kRows = 4;
  static const int kCols = 21;

  SSD1306Ascii();

  bool begin(const uint8_t *dev, uint8_t i2cAddr);
  void setFont(const uint8_t *font);
  void clear();
  void set1X();
  void setCursor(uint8_t col, uint8_t row);
  void clearToEOL();

  size_t print(const char *s);
  size_t print(const __FlashStringHelper *s);
  size_t println(const char *s);
  size_t println(const __FlashStringHelper *s);
  size_t println();

  // Simulator-only accessor for the bridge layer (not part of the real API).
  const char *rowText(int row) const { return rows_[row]; }

 protected:
  char rows_[kRows][kCols + 1];
  uint8_t cursorRow_;
  uint8_t cursorCol_;

 private:
  void putChar(char c);
  void writeStr(const char *s);
};

#endif
