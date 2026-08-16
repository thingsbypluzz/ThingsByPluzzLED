#ifndef SIM_MOCK_EEPROM_H
#define SIM_MOCK_EEPROM_H

// Firmware includes <EEPROM.h> and uses EEPROM.get()/EEPROM.put(). EpoxyDuino
// already ships a tested, file-persisted EEPROM emulation (EpoxyEepromAvr,
// see ARDUINO_LIBS in ../../Makefile) with templated get<T>()/put<T>() that
// match those call sites exactly - this header just aliases it under the
// name the firmware expects.
#include <EpoxyEepromAvr.h>
#define EEPROM EpoxyEepromAvrInstance

#endif
