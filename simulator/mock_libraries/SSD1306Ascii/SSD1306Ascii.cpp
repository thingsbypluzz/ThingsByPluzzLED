#include "SSD1306Ascii.h"
#include <cstring>

// Placeholder device/font descriptors - contents are never read, only their
// addresses are passed through begin()/setFont(). See SSD1306Ascii.h for why
// these have different declared shapes (object vs array).
const uint8_t Adafruit128x32 = 0;
const uint8_t Adafruit5x7[1] = {0};

// Defined in bridge/transport.cpp; pushes the current 4-row text grid out
// over the transport. See Adafruit_NeoPixel.cpp for why this is a plain
// extern "C" function rather than a hard link dependency.
extern "C" void simOnOledChange(const char rows[4][22]);

SSD1306Ascii::SSD1306Ascii() : cursorRow_(0), cursorCol_(0) { clear(); }

bool SSD1306Ascii::begin(const uint8_t *dev, uint8_t i2cAddr) {
  (void)dev;
  (void)i2cAddr;
  return true;
}

void SSD1306Ascii::setFont(const uint8_t *font) { (void)font; }

void SSD1306Ascii::set1X() {}

void SSD1306Ascii::clear() {
  for (int r = 0; r < kRows; r++) {
    memset(rows_[r], ' ', kCols);
    rows_[r][kCols] = '\0';
  }
  cursorRow_ = 0;
  cursorCol_ = 0;
  simOnOledChange(rows_);
}

void SSD1306Ascii::setCursor(uint8_t col, uint8_t row) {
  cursorCol_ = (col < kCols) ? col : kCols;
  cursorRow_ = (row < kRows) ? row : kRows - 1;
}

void SSD1306Ascii::clearToEOL() {
  if (cursorRow_ >= kRows) return;
  for (uint8_t c = cursorCol_; c < kCols; c++) rows_[cursorRow_][c] = ' ';
  simOnOledChange(rows_);
}

void SSD1306Ascii::putChar(char c) {
  if (cursorRow_ >= kRows) return;
  if (cursorCol_ < kCols) {
    rows_[cursorRow_][cursorCol_] = c;
    cursorCol_++;
  }
}

void SSD1306Ascii::writeStr(const char *s) {
  if (!s) return;
  while (*s) putChar(*s++);
  simOnOledChange(rows_);
}

size_t SSD1306Ascii::print(const char *s) {
  size_t n = s ? strlen(s) : 0;
  writeStr(s);
  return n;
}

size_t SSD1306Ascii::print(const __FlashStringHelper *s) {
  return print(reinterpret_cast<const char *>(s));
}

size_t SSD1306Ascii::println() {
  cursorCol_ = 0;
  cursorRow_ = (cursorRow_ + 1 < kRows) ? cursorRow_ + 1 : kRows - 1;
  return 0;
}

size_t SSD1306Ascii::println(const char *s) {
  size_t n = print(s);
  println();
  return n;
}

size_t SSD1306Ascii::println(const __FlashStringHelper *s) {
  size_t n = print(s);
  println();
  return n;
}
