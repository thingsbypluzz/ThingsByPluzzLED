#ifndef SIM_MOCK_SSD1306ASCIIWIRE_H
#define SIM_MOCK_SSD1306ASCIIWIRE_H

#include "SSD1306Ascii.h"

// Firmware talks to the OLED purely through the SSD1306Ascii text API (no
// I2C-specific members are ever touched), so the Wire-flavored subclass is
// just an alias in the mock.
class SSD1306AsciiWire : public SSD1306Ascii {};

#endif
