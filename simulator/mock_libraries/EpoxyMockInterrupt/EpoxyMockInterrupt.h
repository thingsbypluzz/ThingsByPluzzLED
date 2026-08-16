#ifndef SIM_EPOXY_MOCK_INTERRUPT_H
#define SIM_EPOXY_MOCK_INTERRUPT_H

#include <stdint.h>

// EpoxyDuino declares attachInterrupt()/detachInterrupt() in Arduino.h but
// ships no implementation, and never defines digitalPinToInterrupt() at all.
// This header is force-included (via -include) into every translation unit
// so the firmware's setupMenu() compiles unmodified; EpoxyMockInterrupt.cpp
// supplies the missing attachInterrupt() body.
//
// We don't need to replicate the real ATmega328P pin->INTx table since we
// are the ones implementing attachInterrupt() too - treat "interrupt number"
// as being the pin number itself.
#define digitalPinToInterrupt(pin) (pin)

#ifdef __cplusplus
extern "C" {
#endif

// Single entry point for all simulated pin-state changes (car inputs and
// the rotary encoder alike). Updates EpoxyDuino's digitalRead() mock state
// via digitalReadValue(), and - if an ISR is registered on this pin with a
// mode that matches the transition - invokes it synchronously, exactly as
// real hardware would from an interrupt context.
void mockSetPin(uint8_t pin, uint8_t value);

#ifdef __cplusplus
}
#endif

#endif
