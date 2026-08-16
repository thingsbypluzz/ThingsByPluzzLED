#ifndef SIM_BRIDGE_PROTOCOL_H
#define SIM_BRIDGE_PROTOCOL_H

// Pin map mirrored from firmware/mustangLEDTailLights/mustangLEDTailLights.ino
// (#defines near the top of the file). Keep in sync if firmware ever
// reassigns pins - this is the one place in the mock layer that hardcodes
// firmware-specific numbers rather than being generically reusable.
namespace sim {

constexpr int kPinEncClk = 2;
constexpr int kPinEncDt = 3;
constexpr int kPinEncSw = 5;
constexpr int kPinStripLeft = 6;
constexpr int kPinStop = 7;
constexpr int kPinStripRight = 8;
constexpr int kPinLights = 10;
constexpr int kPinRight = 11;
constexpr int kPinLeft = 12;

}  // namespace sim

#endif
