#include "EpoxyMockInterrupt.h"
#include <Arduino.h>

namespace {

const int kMaxPins = 32;

struct IsrSlot {
  void (*callback)(void);
  int mode;  // CHANGE / RISING / FALLING, or 0 if unregistered
};

IsrSlot isrTable[kMaxPins] = {};

}  // namespace

void attachInterrupt(uint8_t interruptNum, void (*userFunc)(void), int mode) {
  if (interruptNum >= kMaxPins) return;
  isrTable[interruptNum].callback = userFunc;
  isrTable[interruptNum].mode = mode;
}

void detachInterrupt(uint8_t interruptNum) {
  if (interruptNum >= kMaxPins) return;
  isrTable[interruptNum].callback = nullptr;
  isrTable[interruptNum].mode = 0;
}

void mockSetPin(uint8_t pin, uint8_t value) {
  if (pin >= kMaxPins) return;
  uint8_t previous = digitalRead(pin);
  digitalReadValue(pin, value);
  if (previous == value) return;

  const IsrSlot &slot = isrTable[pin];
  if (!slot.callback) return;

  bool fires = (slot.mode == CHANGE) ||
               (slot.mode == RISING && previous == LOW && value == HIGH) ||
               (slot.mode == FALLING && previous == HIGH && value == LOW);
  if (fires) slot.callback();
}
