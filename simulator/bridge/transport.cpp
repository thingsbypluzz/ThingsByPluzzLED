// Bridge between the real firmware running natively (via EpoxyDuino + the
// mocks in mock_libraries/) and the browser UI in simulator/index.html.
// Everything that touches pin state (mockSetPin/ISR dispatch) happens on
// the main thread, driven from simHeartbeat() - the WebSocket network
// thread (websocket.cpp) only ever enqueues inbound messages, never calls
// mockSetPin() directly. See CLAUDE.md's simulator/ section for why.

#include <Arduino.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <sys/select.h>
#include "../mock_libraries/EpoxyMockInterrupt/EpoxyMockInterrupt.h"
#include "protocol.h"
#include "websocket.h"

using namespace sim;

namespace {

const int kWsPort = 8787;
WebSocketServer g_ws;
bool g_wsStarted = false;

char oledPrev[4][22] = {};
bool oledPrevValid = false;

uint8_t stripPrev[2][128 * 3] = {};
bool stripPrevValid[2] = {false, false};
unsigned long stripLastPushMs[2] = {0, 0};
const unsigned long kFramePushIntervalMs = 16;  // ~60Hz cap per strip

// ---- tiny hand-rolled JSON helpers (our protocol is fixed-shape and
// generated only by our own sim.js, so a real JSON library is unnecessary
// weight for a local single-client dev tool) ----

std::string jsonEscape(const std::string &s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out;
}

// Extracts the raw text of a top-level string value for "key":"value".
// Returns empty string if not found.
std::string jsonGetString(const std::string &json, const std::string &key) {
  std::string needle = "\"" + key + "\"";
  size_t pos = json.find(needle);
  if (pos == std::string::npos) return "";
  pos = json.find(':', pos + needle.size());
  if (pos == std::string::npos) return "";
  pos = json.find('"', pos);
  if (pos == std::string::npos) return "";
  size_t end = json.find('"', pos + 1);
  if (end == std::string::npos) return "";
  return json.substr(pos + 1, end - pos - 1);
}

bool jsonGetBool(const std::string &json, const std::string &key) {
  std::string needle = "\"" + key + "\"";
  size_t pos = json.find(needle);
  if (pos == std::string::npos) return false;
  pos = json.find(':', pos + needle.size());
  if (pos == std::string::npos) return false;
  size_t truePos = json.find("true", pos);
  size_t falsePos = json.find("false", pos);
  size_t commaPos = json.find_first_of(",}", pos);
  if (truePos != std::string::npos && truePos < commaPos) return true;
  (void)falsePos;
  return false;
}

void encoderStep(bool variantA) {
  // Two CLK edges with DT held at a fixed level per edge guarantees both
  // ISR reads of (clk==dt) agree, giving a consistent +/-2 net move instead
  // of the two edges cancelling out. Empirically verified against the real
  // compiled readEncoder() (stage 2): variant A moves the menu cursor DOWN
  // (next item), variant B moves it UP (previous item) - a self-consistent,
  // intuitive CW=next/CCW=previous mapping, wired up below as such. Whether
  // this matches the physical knob's true rotation direction is unverified
  // without real hardware (cosmetic risk only - see CLAUDE.md).
  if (variantA) {
    mockSetPin(kPinEncDt, HIGH);
    mockSetPin(kPinEncClk, LOW);
    mockSetPin(kPinEncDt, LOW);
    mockSetPin(kPinEncClk, HIGH);
  } else {
    mockSetPin(kPinEncDt, LOW);
    mockSetPin(kPinEncClk, LOW);
    mockSetPin(kPinEncDt, HIGH);
    mockSetPin(kPinEncClk, HIGH);
  }
}

void setLevel(int pin, bool active) {
  // Car inputs are active-LOW (INPUT_PULLUP + PC847 optoisolator sinks the
  // pin when the corresponding car signal is present).
  mockSetPin(pin, active ? LOW : HIGH);
}

void handleInboundMessage(const std::string &msg) {
  std::string type = jsonGetString(msg, "type");
  if (type == "input") {
    std::string pinName = jsonGetString(msg, "pin");
    bool value = jsonGetBool(msg, "value");
    int pin = pinName == "STOP" ? kPinStop
              : pinName == "LIGHTS_ON" ? kPinLights
              : pinName == "LEFT_TURN" ? kPinLeft
              : pinName == "RIGHT_TURN" ? kPinRight
                                        : -1;
    if (pin >= 0) setLevel(pin, value);
  } else if (type == "encoder") {
    std::string event = jsonGetString(msg, "event");
    if (event == "cw") encoderStep(true);
    else if (event == "ccw") encoderStep(false);
    else if (event == "click") mockSetPin(kPinEncSw, LOW);
    else if (event == "release") mockSetPin(kPinEncSw, HIGH);
  }
}

void sendHello() {
  char buf[256];
  snprintf(buf, sizeof(buf),
           "{\"type\":\"hello\",\"fwVersion\":\"8.3\",\"pins\":{"
           "\"encClk\":%d,\"encDt\":%d,\"encSw\":%d,"
           "\"lights\":%d,\"stop\":%d,\"left\":%d,\"right\":%d}}",
           kPinEncClk, kPinEncDt, kPinEncSw, kPinLights, kPinStop, kPinLeft,
           kPinRight);
  g_ws.sendText(buf);
}

struct PinInit {
  PinInit() {
    // Reflect INPUT_PULLUP idle state (HIGH) for every pin the simulator
    // drives, before firmware's setup()/loop() ever run.
    mockSetPin(kPinStop, HIGH);
    mockSetPin(kPinLights, HIGH);
    mockSetPin(kPinLeft, HIGH);
    mockSetPin(kPinRight, HIGH);
    mockSetPin(kPinEncClk, HIGH);
    mockSetPin(kPinEncDt, HIGH);
    mockSetPin(kPinEncSw, HIGH);
  }
} g_pinInit;

}  // namespace

extern "C" void simOnStripShow(uint8_t pin, uint16_t count, const uint8_t *rgb) {
  int slot = (pin == kPinStripRight) ? 0 : (pin == kPinStripLeft) ? 1 : -1;
  if (slot < 0) return;
  size_t bytes = (size_t)count * 3;

  bool changed = !stripPrevValid[slot] || memcmp(stripPrev[slot], rgb, bytes) != 0;
  if (!changed) return;
  unsigned long now = millis();
  if (now - stripLastPushMs[slot] < kFramePushIntervalMs) return;
  memcpy(stripPrev[slot], rgb, bytes);
  stripPrevValid[slot] = true;
  stripLastPushMs[slot] = now;

  // {"type":"frame","strip":0|1,"pixels":[r,g,b,r,g,b,...]} - flat array
  // (not nested [[r,g,b],...]) to keep JSON generation/parsing trivial on
  // both ends; sim.js reshapes it into triples when drawing.
  std::string json = "{\"type\":\"frame\",\"strip\":";
  json += std::to_string(slot);
  json += ",\"pixels\":[";
  for (uint16_t i = 0; i < (uint16_t)bytes; i++) {
    if (i) json += ',';
    json += std::to_string(rgb[i]);
  }
  json += "]}";
  g_ws.sendText(json);
}

extern "C" void simOnOledChange(const char rows[4][22]) {
  if (oledPrevValid && memcmp(oledPrev, rows, sizeof(oledPrev)) == 0) return;
  memcpy(oledPrev, rows, sizeof(oledPrev));
  oledPrevValid = true;

  fprintf(stderr, "[oled] +---------------------+\n");
  for (int r = 0; r < 4; r++) fprintf(stderr, "[oled] |%s|\n", rows[r]);
  fprintf(stderr, "[oled] +---------------------+\n");

  std::string json = "{\"type\":\"oled\",\"rows\":[";
  for (int r = 0; r < 4; r++) {
    if (r) json += ',';
    json += '"';
    json += jsonEscape(rows[r]);
    json += '"';
  }
  json += "]}";
  g_ws.sendText(json);
}

extern "C" void simHeartbeat(void) {
  if (!g_wsStarted) {
    g_wsStarted = true;
    g_ws.start(kWsPort);
    sendHello();
  }
  g_ws.drainInbound(handleInboundMessage);
  usleep(2000);  // throttle to ~500Hz - EpoxyDuino's loop() has no I2C/SPI
                  // latency to naturally rate-limit it like real hardware.
}
