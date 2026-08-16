// =========================================================================
// MUSTANG LED CONTROLLER
// v8.3 - POSITION: ZIPPER (stały stagger startów, rosnący czas wypełnienia kolumn).
// v8.2 - Poprawiono aniamcje pozycji
// v8.1 - Poprawiono aniamcje kierunków
// v8.0 - Zmieniono wszystkie skale → uint8_t (bez float).
// v7.1 - Ekran główny: diagram stanów wejść (STOP/POSI/LEFT/RIGH) zamiast STATUS + opis.
// v7.0 - POSITION ANIMATION: ORGANIC / FILLPULS / WIPE; osobne czasy ON/OFF; EEPROM 0xAC.
// =========================================================================

#include <Adafruit_NeoPixel.h>
#include <Wire.h>
#include <EEPROM.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>
#include "SSD1306Ascii.h"
#include "SSD1306AsciiWire.h"
#include "mustang_settings.h"
#include "mustang_perceptual.h"  // po settings — prototypy Arduino po całym bloku #include
#include "mustang_lut.h"

#define WATCHDOG_TIMEOUT WDTO_4S

// --- PINY ENKODERA ---
#define ENC_CLK 2
#define ENC_DT  3
#define ENC_SW  5

// --- KONFIGURACJA OLED ---
#define I2C_ADDRESS 0x3C
SSD1306AsciiWire oled;

// --- PINY ---
#define STRIP_PIN_TURN_LEFT      6
#define STRIP_PIN_TURN_RIGHT     8
#define BUTTON_PIN_RIGHT        11
#define BUTTON_PIN_LEFT         12
#define BUTTON_PIN_STOP          7
#define BUTTON_PIN_LIGHTS       10

#define STRIP_TURN_RIGHT         0
#define STRIP_TURN_LEFT          1
#define TURN_BLOCK_COLS          8
#define TURN_BLOCK_ROWS          8
#define LEDS_PER_BLOCK    (TURN_BLOCK_COLS * TURN_BLOCK_ROWS)  // 64
#define TURN_COLS               16
#define TURN_ROWS                8
#define NUMPIXELS_TURN    (2 * LEDS_PER_BLOCK)  // 128 = 2× matryca 8×8
#define TURN_CENTER_X        ((TURN_COLS - 1) / 2)
#define TURN_CENTER_Y        ((TURN_ROWS - 1) / 2)
#define TURN_MAX_MANHATTAN   12   // max |dx|+|dy| na siatce 16×8
#define TURN_MAX_CHEB         8   // max max(|dx|,|dy|)
#define TURN_MAX_DIST10      83   // 8.3 px ×10 — oryginalny TURN_MAX_DIST
#define HEAT_MIN_VISIBLE      5   // ≈0.02 × 255

// --- PARAMETRY JASNOŚCI ---
#define TEST_MAX_BRIGHT        10
#define F1_FLASH_BRIGHT        255

// --- KONFIGURACJA F1 STOP ---
const int stopBlinkNumber   = 3;
const int stopBlinkDuration = 50;
const int stopGap           = 50;

// --- TIMINGI DLA FILTRA KIERUNKOWSKAZÓW ---
unsigned long lastLeftPulseTime  = 0;
unsigned long lastRightPulseTime = 0;

// --- SYSTEM READY DELAY ---
bool systemReady = false;
unsigned long bootTime = 0;
const unsigned long STABILIZATION_DELAY = 750;

// --- DEBOUNCE WEJŚĆ Z AUTA (INPUT_PULLUP, aktywny = LOW) ---
const unsigned long INPUT_DEBOUNCE_MS = 20;

enum { VIN_LEFT = 0, VIN_RIGHT, VIN_STOP, VIN_LIGHTS, VIN_COUNT };

static const uint8_t VIN_PINS[VIN_COUNT] = {
  BUTTON_PIN_LEFT, BUTTON_PIN_RIGHT, BUTTON_PIN_STOP, BUTTON_PIN_LIGHTS
};

static bool     vinStable[VIN_COUNT];
static bool     vinPending[VIN_COUNT];
static unsigned long vinPendingSince[VIN_COUNT];

static void vehicleInputsInit() {
  unsigned long t = millis();
  for (int i = 0; i < VIN_COUNT; i++) {
    bool s = digitalRead(VIN_PINS[i]) == LOW;
    vinPending[i] = vinStable[i] = s;
    vinPendingSince[i] = t;
  }
}

static void vehicleInputsUpdate(unsigned long now) {
  for (int i = 0; i < VIN_COUNT; i++) {
    bool sample = digitalRead(VIN_PINS[i]) == LOW;
    if (sample != vinPending[i]) {
      vinPending[i] = sample;
      vinPendingSince[i] = now;
    }
    if ((unsigned long)(now - vinPendingSince[i]) >= INPUT_DEBOUNCE_MS)
      vinStable[i] = vinPending[i];
  }
}

// --- CENTRALNA KONFIGURACJA KOLORÓW ---
struct LampColors {
  uint32_t turn;
  uint32_t stop;
  uint32_t lightsOn;
};



LampColors colorConfig = { 0xFF5500, 0xFFFFFF, 0x400000 };

// Kolory DEMO — tylko flash (oszczędność RAM)
// 0: Diagonal "/" w prawo, 1: Diagonal "\" w lewo, 2: pulsujący pasek, 3: fala kolumnowa,
// 4: wypełnienie słupkowe, 5: napis "1965 FORD"
static const uint32_t demoColors_PGM[] PROGMEM = {
  0xFFFFFFUL, 0xFFFFFFUL, 0xFF0000UL, 0xFFFFFFUL, 0xFFFFFFUL, 0xFFFFFFUL
};

// =========================================================================
// --- SYSTEM MENU ---
// =========================================================================


enum MenuItemType {
  MENU_INT_RANGE,
  MENU_ENUM,
  MENU_ACTION,
  MENU_YESNO,
  MENU_DEMO_SUBMENU,
  MENU_DIAG_SUBMENU
};


struct MenuItem {
  const char*    lineNav;   // wiersz 0: nazwa w głównym menu (nawigacja)
  const char*    lineSub1;  // wiersz 1: pierwszy wiersz podmenu
  const char*    lineSub2;  // wiersz 2: drugi wiersz podmenu (pytanie YES/NO, może być NULL)
  MenuItemType   type;
  int            minVal;
  int            maxVal;
  int*           valuePointer;
  void           (*onSelect)();
  const char**   enumLabels;
  int            enumCount;
};

// --- PALETA KOLORÓW ENUM ---

const char* colorEnumLabels[] = { "RED", "ORANGE", "WHITE", "YELLOW" };
const int   COLOR_ENUM_COUNT  = 4;
static const uint32_t colorEnumValues_PGM[] PROGMEM = {
  0xFF0000UL, 0xFF5500UL, 0xFFFFFFUL, 0xFFAA00UL
};

// --- ZMIENNE STERUJĄCE ---
int demoModeFlag   = 0;
int f1StopEnabled  = 1;
int brightStop     = 30;
int brightTurn     = 30;
int brightLights   = 25;
int turnTimeout    = 600;
int colorStopIdx   = 2;
int colorTurnIdx   = 1;
int colorLightsIdx = 0;
int turnAnimIdx    = 0;
int turnAnimSpeed  = 900;  // ms — globalne tempo wszystkich animacji kierunkowskazów
int turnPosUnderlay = 1;   // 1 = podkład pozycyjnych pod TURN (gdy światła ON z auta)
int posAnimIdx     = 0;    // animacja LIGHTS ON/OFF (EEPROM: 0–2)
int posAnimMenuIdx = 0;    // menu podglądu: 0,1=ORGANIC ON/OFF, 2,3=ZIPPER…, 4,5=WIPE…


void syncColors() {
  uint8_t si = (uint8_t)constrain(colorStopIdx, 0, COLOR_ENUM_COUNT - 1);
  uint8_t ti = (uint8_t)constrain(colorTurnIdx, 0, COLOR_ENUM_COUNT - 1);
  uint8_t li = (uint8_t)constrain(colorLightsIdx, 0, COLOR_ENUM_COUNT - 1);
  uint32_t sv = pgm_read_dword(&colorEnumValues_PGM[si]);
  uint32_t tv = pgm_read_dword(&colorEnumValues_PGM[ti]);
  uint32_t lv = pgm_read_dword(&colorEnumValues_PGM[li]);
  colorConfig.stop     = sv;
  colorConfig.turn     = tv;
  colorConfig.lightsOn = lv;
}

// =========================================================================
// --- REJESTR ANIMACJI KIERUNKOWSKAZÓW ---
// =========================================================================

typedef void (*TurnAnimFunc)(int stripIdx, uint32_t color);

// Forward declarations
void renderRipple(int sIdx, uint32_t color);
void renderStarFillPulse(int sIdx, uint32_t color);
void renderSequence(int sIdx, uint32_t color);
void renderSeqPulse(int sIdx, uint32_t color);
void renderContinuousOrganicTurn(int sIdx, uint32_t color);
void renderContinuousOrganicTurn2(int sIdx, uint32_t color);

void renderHalfAlternateTurn(int sIdx, uint32_t color);
void renderColumnFillPulse(int sIdx, uint32_t color);
void renderColumnWipe(int sIdx, uint32_t color);

// Wrappery — ujednolicona sygnatura (int, uint32_t), używają globalnego turnAnimSpeed
void anim_Ripple(int sIdx, uint32_t color)      {
  renderRipple(sIdx, color);
}
void anim_StarFill(int sIdx, uint32_t color)     {
  renderStarFillPulse(sIdx, color);
}
void anim_Sequence(int sIdx, uint32_t color)    {
  renderSequence(sIdx, color);
}
void anim_SeqPulse(int sIdx, uint32_t color)    {
  renderSeqPulse(sIdx, color);
}
void anim_ContOrganic(int sIdx, uint32_t color)  {
  renderContinuousOrganicTurn(sIdx, color);
}
void anim_ContOrganic2(int sIdx, uint32_t color) {
  renderContinuousOrganicTurn2(sIdx, color);
}
void anim_HalfAlt(int sIdx, uint32_t color)     {
  renderHalfAlternateTurn(sIdx, color);
}
void anim_FillPulse(int sIdx, uint32_t color)    {
  renderColumnFillPulse(sIdx, color);
}
void anim_Wipe(int sIdx, uint32_t color)       {
  renderColumnWipe(sIdx, color);
}

struct TurnAnimDef {
  TurnAnimFunc func;
};

const TurnAnimDef turnAnimations[] = {
  { anim_Ripple      },
  { anim_StarFill    },
  { anim_Sequence    },
  { anim_SeqPulse    },
  { anim_ContOrganic },
  { anim_ContOrganic2},
  { anim_HalfAlt     },
  { anim_FillPulse   },
  { anim_Wipe        },
};
const int TURN_ANIM_COUNT = sizeof(turnAnimations) / sizeof(TurnAnimDef);


const char* turnAnimLabels[] = {
  "RIPPLE", "STAR", "SEQUENCE", "SEQ PULSE",
  "CONT.ORG", "CONT.ORG2", "HALF ALT", "FILLPULS", "WIPE"
};

const char* turnPosUnderlayLabels[] = { "OFF", "ON" };
const int   TURN_POS_UNDERLAY_COUNT = 2;

// =========================================================================
// --- REJESTR ANIMACJI POZYCYJNYCH (LIGHTS ON / OFF) ---
// =========================================================================

typedef void (*PosAnimFunc)(int stripIdx, uint8_t progress255, uint32_t color, bool filling);

void renderOrganicTurn(int sIdx, uint8_t progress255, uint32_t color);
void renderPosZipper(int sIdx, uint8_t progress255, uint32_t color);
void renderPosWipe(int sIdx, uint8_t progress255, uint32_t color, bool filling);

void posAnim_Organic(int sIdx, uint8_t p, uint32_t color, bool filling) {
  renderOrganicTurn(sIdx, filling ? p : (uint8_t)(255 - p), color);
}
void posAnim_Zipper(int sIdx, uint8_t p, uint32_t color, bool filling) {
  renderPosZipper(sIdx, filling ? p : (uint8_t)(255 - p), color);
}
void posAnim_Wipe(int sIdx, uint8_t p, uint32_t color, bool filling) {
  renderPosWipe(sIdx, p, color, filling);
}

struct PosAnimDef {
  PosAnimFunc     func;
  unsigned long   durationOnMs;
  unsigned long   durationOffMs;
};

static const unsigned long POS_WIPE_MS_MID   = 500;
static const unsigned long POS_WIPE_MS_GAP   = 0;
static const unsigned long POS_WIPE_MS_EDGE  = 800;
static const unsigned long POS_WIPE_MS_TOTAL = POS_WIPE_MS_MID + POS_WIPE_MS_GAP + POS_WIPE_MS_EDGE;

const PosAnimDef posAnimations[] = {
  { posAnim_Organic,   1500,  600 },
  { posAnim_Zipper,    1500,  1000 },
  { posAnim_Wipe,      POS_WIPE_MS_TOTAL, POS_WIPE_MS_TOTAL },
};
const int POS_ANIM_COUNT = sizeof(posAnimations) / sizeof(PosAnimDef);
const int POS_ANIM_MENU_COUNT = POS_ANIM_COUNT * 2;

const char* posAnimLabels[] = {
  "ORGANIC ON",  "ORGANIC OFF",
  "ZIPPER ON",   "ZIPPER OFF",
  "WIPE ON",     "WIPE OFF",
};

static void syncPosAnimIdxFromMenu() {
  posAnimIdx = constrain(posAnimMenuIdx / 2, 0, POS_ANIM_COUNT - 1);
}

static void syncPosAnimMenuFromEeprom() {
  posAnimMenuIdx = constrain(posAnimIdx, 0, POS_ANIM_COUNT - 1) * 2;
}

static unsigned long posAnimDurationOn(int idx) {
  return posAnimations[constrain(idx, 0, POS_ANIM_COUNT - 1)].durationOnMs;
}

static unsigned long posAnimDurationOff(int idx) {
  return posAnimations[constrain(idx, 0, POS_ANIM_COUNT - 1)].durationOffMs;
}

// Forward declarations akcji menu
void menuActionBack();
void menuActionSave();
void menuActionResetDefault();

// --- Etykiety menu w flash (wskaźniki w configMenu, nie kopie w RAM) ---
const char menuLbl_demo_mode[]      PROGMEM = "DEMO MODE";
const char menuLbl_check_led[]      PROGMEM = "CHECK LED";
const char menuLbl_stop_bright[]    PROGMEM = "STOP BRIGHTNESS";
const char menuLbl_stop_color[]     PROGMEM = "STOP COLOR";
const char menuLbl_f1_break[]       PROGMEM = "F1 STYLE BREAK";
const char menuLbl_turn_bright[]    PROGMEM = "TURN BRIGHTNESS";
const char menuLbl_turn_color[]     PROGMEM = "TURN COLOR";
const char menuLbl_turn_underlay[]  PROGMEM = "TURN UNDERLAY";
const char menuLbl_turn_anim[]      PROGMEM = "TURN ANIMATION";
const char menuLbl_turn_speed[]     PROGMEM = "TURN SPEED MS";
const char menuLbl_pos_bright[]     PROGMEM = "POSITION BRIGHTNESS";
const char menuLbl_pos_color[]      PROGMEM = "POSITION COLOR";
const char menuLbl_pos_anim[]       PROGMEM = "POSITION ANIMATION";
const char menuLbl_flasher_to[]     PROGMEM = "FLASHER TIMEOUT MS";
const char menuLbl_save_set[]       PROGMEM = "SAVE SETTINGS";
const char menuLbl_reset_def[]      PROGMEM = "RESET DEFAULT";
const char menuLbl_back[]           PROGMEM = "BACK";

const char menuLbl_demo[]           PROGMEM = "DEMO";
const char menuLbl_check[]          PROGMEM = "CHECK";
const char menuLbl_stop[]           PROGMEM = "STOP";
const char menuLbl_f1_style[]       PROGMEM = "F1 STYLE";
const char menuLbl_turn[]           PROGMEM = "TURN";
const char menuLbl_position[]       PROGMEM = "POSITION";
const char menuLbl_flasher[]        PROGMEM = "FLASHER";
const char menuLbl_save[]           PROGMEM = "SAVE";
const char menuLbl_reset[]          PROGMEM = "RESET";

const char menuLbl_mode[]           PROGMEM = "MODE";
const char menuLbl_led[]            PROGMEM = "LED";
const char menuLbl_brightness[]     PROGMEM = "BRIGHTNESS";
const char menuLbl_color[]          PROGMEM = "COLOR";
const char menuLbl_f1_stop_q[]      PROGMEM = "F1 STOP?";
const char menuLbl_underlay[]       PROGMEM = "UNDERLAY";
const char menuLbl_animation[]      PROGMEM = "ANIMATION";
const char menuLbl_speed_ms[]       PROGMEM = "SPEED MS";
const char menuLbl_timeout_ms[]     PROGMEM = "TIMEOUT MS";
const char menuLbl_save_q[]         PROGMEM = "SAVE?";
const char menuLbl_reset_q[]        PROGMEM = "RESET?";

const MenuItem configMenu[] PROGMEM = {
  { menuLbl_demo_mode,     menuLbl_demo,     menuLbl_mode,       MENU_DEMO_SUBMENU, 0, 0,    NULL,            NULL,                   NULL,            0 },
  { menuLbl_check_led,     menuLbl_check,    menuLbl_led,        MENU_DIAG_SUBMENU, 0, 0,    NULL,            NULL,                   NULL,            0 },
  { menuLbl_stop_bright,   menuLbl_stop,     menuLbl_brightness, MENU_INT_RANGE,    0, 100,  &brightStop,     NULL,                   NULL,            0 },
  { menuLbl_stop_color,    menuLbl_stop,     menuLbl_color,      MENU_ENUM,         0, 0,    &colorStopIdx,   NULL,                   colorEnumLabels, COLOR_ENUM_COUNT },
  { menuLbl_f1_break,      menuLbl_f1_style, menuLbl_f1_stop_q,  MENU_YESNO,        0, 1,    &f1StopEnabled,  NULL,                   NULL,            0 },
  { menuLbl_turn_bright,   menuLbl_turn,     menuLbl_brightness, MENU_INT_RANGE,    0, 100,  &brightTurn,     NULL,                   NULL,            0 },
  { menuLbl_turn_color,    menuLbl_turn,     menuLbl_color,      MENU_ENUM,         0, 0,    &colorTurnIdx,   NULL,                   colorEnumLabels, COLOR_ENUM_COUNT },
  { menuLbl_turn_underlay, menuLbl_turn,     menuLbl_underlay,   MENU_ENUM,         0, 0,    &turnPosUnderlay,NULL,                   turnPosUnderlayLabels, TURN_POS_UNDERLAY_COUNT },
  { menuLbl_turn_anim,     menuLbl_turn,     menuLbl_animation,  MENU_ENUM,         0, 0,    &turnAnimIdx,    NULL,                   turnAnimLabels,  TURN_ANIM_COUNT },
  { menuLbl_turn_speed,    menuLbl_turn,     menuLbl_speed_ms,   MENU_INT_RANGE,    200, 2000, &turnAnimSpeed, NULL,                   NULL,            0 },
  { menuLbl_pos_bright,    menuLbl_position, menuLbl_brightness, MENU_INT_RANGE,    0, 100,  &brightLights,   NULL,                   NULL,            0 },
  { menuLbl_pos_color,     menuLbl_position, menuLbl_color,      MENU_ENUM,         0, 0,    &colorLightsIdx, NULL,                   colorEnumLabels, COLOR_ENUM_COUNT },
  { menuLbl_pos_anim,      menuLbl_position, menuLbl_animation,  MENU_ENUM,         0, 0,    &posAnimMenuIdx, NULL,                   posAnimLabels,   POS_ANIM_MENU_COUNT },
  { menuLbl_flasher_to,    menuLbl_flasher,  menuLbl_timeout_ms, MENU_INT_RANGE,    100, 2000, &turnTimeout,  NULL,                   NULL,            0 },
  { menuLbl_save_set,      menuLbl_save,     menuLbl_save_q,     MENU_YESNO,        0, 0,    NULL,            menuActionSave,         NULL,            0 },
  { menuLbl_reset_def,     menuLbl_reset,    menuLbl_reset_q,    MENU_YESNO,        0, 0,    NULL,            menuActionResetDefault, NULL,            0 },
  { menuLbl_back,          menuLbl_back,     NULL,               MENU_ACTION,       0, 0,    NULL,            menuActionBack,         NULL,            0 }
};

const int MENU_SIZE = sizeof(configMenu) / sizeof(MenuItem);

#define menuItemLoad(dst, idx) memcpy_P(&(dst), &configMenu[(idx)], sizeof(MenuItem))

// --- ZMIENNE STANU MENU ---
enum MenuMode { NAVIGATE, EDIT };
MenuMode currentMenuMode = NAVIGATE;
int menuIndex = 0;

volatile int encoderPos = 0;
int lastEncoderPos = 0;
bool isInMenu = false;
bool menuNeedsUpdate = true;
MenuMode lastMenuMode = NAVIGATE;

bool menuSaveAckActive = false;
unsigned long menuSaveAckEndMs = 0;

static unsigned long posAnimPreviewStartMs = 0;
static int           posAnimPreviewLastIdx = -1;

static void posAnimPreviewRestart(unsigned long now) {
  posAnimPreviewStartMs = now;
  posAnimPreviewLastIdx = posAnimMenuIdx;
}

// --- STAN YESNO ---
bool pendingYesNo   = false;
int  yesNoSelection = 0;
int  yesNoSourceIdx = -1;

// --- PODMENU DEMO: obrót = wybór NXT/BCK, klik = zatwierdzenie ---
bool pendingDemoSub   = false;
int  demoSubSelection = 0;  // 0 = NXT, 1 = BCK

// --- CHECK LED: TEST / BACK (jak DEMO); sekwencja diagnostyczna bez delay() ---
bool pendingDiagSub   = false;
int  diagSubSelection = 0;  // 0 = TEST, 1 = BACK
bool diagTestActive   = false;
unsigned long diagRunStartMs = 0;

static const unsigned long DIAG_LED_STEP_MS = 300;
static const int DIAG_LED_STEPS = 2 * TURN_COLS * 4;  // lewa + prawa × kolumny × 4 barwy

void menuActionBack() {
  pendingDemoSub = false;
  pendingDiagSub = false;
  diagTestActive = false;
  demoModeFlag = 0;
  isInMenu = false;
  oled.clear();
}

void loadSettings() {
  Settings s;
  EEPROM.get(0, s);

  // Legacy: magic 0xAA — jasności zapisane liniowo 0–255 → % (LUT w mustang_perceptual.h)
  if (s.magic == 0xAA) {
    s.brightStop     = snapPercentStep5(constrain(percentFromStoredLinearNeo((uint8_t)constrain(s.brightStop, 0, 255)), 0, 100));
    s.brightTurn     = snapPercentStep5(constrain(percentFromStoredLinearNeo((uint8_t)constrain(s.brightTurn, 0, 255)), 0, 100));
    s.brightLights   = snapPercentStep5(constrain(percentFromStoredLinearNeo((uint8_t)constrain(s.brightLights, 0, 255)), 0, 100));
    s.magic          = SETTINGS_MAGIC;
    s.turnPosUnderlay = 1;
    s.posAnimIdx     = 0;
    EEPROM.put(0, s);
  } else if (s.magic == 0xAB) {
    s.magic      = SETTINGS_MAGIC;
    s.posAnimIdx = 0;
    EEPROM.put(0, s);
  } else if (s.magic != SETTINGS_MAGIC) {
    memcpy_P(&s, &DEFAULT_SETTINGS, sizeof(Settings));
  }

  if (s.turnPosUnderlay != 0 && s.turnPosUnderlay != 1)
    s.turnPosUnderlay = 1;

  brightStop     = snapPercentStep5(constrain(s.brightStop, 0, 100));
  brightTurn     = snapPercentStep5(constrain(s.brightTurn, 0, 100));
  brightLights   = snapPercentStep5(constrain(s.brightLights, 0, 100));
  turnTimeout    = s.turnTimeout;
  colorStopIdx   = s.colorStopIdx;
  colorTurnIdx   = s.colorTurnIdx;
  colorLightsIdx = s.colorLightsIdx;
  f1StopEnabled  = s.f1StopEnabled;
  turnAnimIdx    = constrain(s.turnAnimIdx, 0, TURN_ANIM_COUNT - 1);
  turnAnimSpeed  = constrain(s.turnAnimSpeed, 200, 2000);
  turnPosUnderlay = constrain(s.turnPosUnderlay, 0, 1);
  posAnimIdx     = constrain(s.posAnimIdx, 0, POS_ANIM_COUNT - 1);
  syncPosAnimMenuFromEeprom();
}


Settings currentSettings() {
  Settings s;
  s.magic          = SETTINGS_MAGIC;
  s.brightStop     = brightStop;
  s.brightTurn     = brightTurn;
  s.brightLights   = brightLights;
  s.turnTimeout    = turnTimeout;
  s.colorStopIdx   = colorStopIdx;
  s.colorTurnIdx   = colorTurnIdx;
  s.colorLightsIdx = colorLightsIdx;
  s.f1StopEnabled  = f1StopEnabled;
  s.turnAnimIdx    = turnAnimIdx;
  s.turnAnimSpeed  = turnAnimSpeed;
  s.turnPosUnderlay = turnPosUnderlay;
  s.posAnimIdx     = posAnimIdx;
  return s;
}


void menuActionSave() {
  Settings s = currentSettings();
  EEPROM.put(0, s);

  menuSaveAckActive = true;
  menuSaveAckEndMs = millis() + 1000;
  menuNeedsUpdate = true;
}


void menuActionResetDefault() {
  Settings def;
  memcpy_P(&def, &DEFAULT_SETTINGS, sizeof(Settings));
  brightStop     = def.brightStop;
  brightTurn     = def.brightTurn;
  brightLights   = def.brightLights;
  turnTimeout    = def.turnTimeout;
  colorStopIdx   = def.colorStopIdx;
  colorTurnIdx   = def.colorTurnIdx;
  colorLightsIdx = def.colorLightsIdx;
  f1StopEnabled  = def.f1StopEnabled;
  turnAnimIdx    = def.turnAnimIdx;
  turnAnimSpeed  = def.turnAnimSpeed;
  turnPosUnderlay = def.turnPosUnderlay;
  posAnimIdx     = def.posAnimIdx;
  syncPosAnimMenuFromEeprom();
  syncColors();
}


void readEncoder() {
  int clkValue = digitalRead(ENC_CLK);
  int dtValue  = digitalRead(ENC_DT);
  if (clkValue == dtValue) encoderPos--;
  else                     encoderPos++;
}


bool isButtonPressed() {
  static unsigned long lastPress = 0;
  if (digitalRead(ENC_SW) == LOW && millis() - lastPress > 300) {
    lastPress = millis();
    return true;
  }
  return false;
}

// =========================================================================
// --- ZMIENNE GLOBALNE ---
// =========================================================================

Adafruit_NeoPixel stripArray[] = {
  Adafruit_NeoPixel(NUMPIXELS_TURN, STRIP_PIN_TURN_RIGHT, NEO_GRB + NEO_KHZ800),
  Adafruit_NeoPixel(NUMPIXELS_TURN, STRIP_PIN_TURN_LEFT,  NEO_GRB + NEO_KHZ800),
};

// Skalowanie koloru jasnością (0–255), strip brightness = 255 — używane pod kierunki + podkład pozycyjnych.
static uint32_t scaleRgbBrightness(uint32_t color, int bright) {
  bright = constrain(bright, 0, 255);
  uint16_t r = ((uint16_t)(color >> 16) & 0xFF) * bright / 255;
  uint16_t g = ((uint16_t)(color >> 8) & 0xFF) * bright / 255;
  uint16_t b = ((uint16_t)color & 0xFF) * bright / 255;
  return stripArray[0].Color((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

// heat255: 0…255; jasność kierunku z neoFromPercent(brightTurn), strip = 255.
static uint32_t turnLedColor(uint8_t rM, uint8_t gM, uint8_t bM, uint8_t heat255) {
  uint8_t bt = neoFromPercent(brightTurn);
  uint16_t e = ((uint16_t)heat255 * bt) / 255U;
  return stripArray[0].Color(
           (uint8_t)(((uint16_t)rM * e) / 255U),
           (uint8_t)(((uint16_t)gM * e) / 255U),
           (uint8_t)(((uint16_t)bM * e) / 255U));
}

enum VehicleState { IDLE, TURN_LEFT, TURN_RIGHT, HAZARD, BRAKING, DEMO, ANIMATING_LIGHTS_ON, ANIMATING_LIGHTS_OFF };
VehicleState currentState = IDLE;

bool flagLightsOn = false, prevLightsOnFlag = false, prevBrakeInput = false;
unsigned long animationStartTime = 0, brakeStartTime = 0;

// =========================================================================
// --- MAPOWANIE ---
// =========================================================================

/** Wadliwe / pominięte diody (mostek, brak chipa) — osobno na każdą lampę.
 *  Numery FIZYCZNE na linii danych (0 … NUMPIXELS_TURN−1), rosnąco, −1 = koniec.
 *  Przykład: { 42, -1 }   Brak usterek: { -1 } */
static const int8_t FAULTY_LED_RIGHT_PGM[] PROGMEM = { 31, -1 };
static const int8_t FAULTY_LED_LEFT_PGM[]  PROGMEM = { -1 };

/** Indeks poza zakresem — setPixelColor() ignoruje (dziura w siatce logicznej). */
#define MAPPED_PIXEL_NONE  NUMPIXELS_TURN

/** Idealny indeks fizyczny → indeks wysyłany do NeoPixel (korekta po wadliwych). */
static inline int remapStripIndex(int stripIdx, int ideal) {
  const int8_t* table = (stripIdx == STRIP_TURN_RIGHT)
                        ? FAULTY_LED_RIGHT_PGM
                        : FAULTY_LED_LEFT_PGM;
  int8_t shift = 0;
  for (uint8_t i = 0; ; i++) {
    int8_t fault = pgm_read_byte(&table[i]);
    if (fault < 0) break;
    if (ideal == fault) return MAPPED_PIXEL_NONE;
    if (ideal > fault) shift++;
  }
  return ideal - shift;
}

/** Logiczna siatka 16×8 → 2 bloki 8×8 na linii danych (128 LED).
 *  Blok 0 (col 0–7, wewnętrzna): LED 0–63; blok 1 (col 8–15): LED 64–127.
 *  W bloku: wiersz 0 u góry, row-major (idx = row×8 + col_w_bloku).
 *  Lewa lampa: lustrzane odbicie (col → 15−col). */
static inline int getMappedPixel(int stripIdx, int col, int row) {
  if (stripIdx == STRIP_TURN_LEFT)
    col = TURN_COLS - 1 - col;
  int ideal = (col / TURN_BLOCK_COLS) * LEDS_PER_BLOCK
              + row * TURN_BLOCK_COLS
              + (col % TURN_BLOCK_COLS);
  return remapStripIndex(stripIdx, ideal);
}

// =========================================================================
// --- CHECK LED (diagnostyka kolumn, menu) ---
// =========================================================================

static void diagLedTestStart() {
  demoModeFlag       = 0;
  diagTestActive     = true;
  diagRunStartMs     = millis();
}

/** Jedna pętla: lewa lampa kolumny 0..N−1 (R,G,B,W każda), potem prawa — bez delay(). */
static void renderLedCheckDiag(unsigned long now) {
  if (!diagTestActive) return;

  unsigned long t = now - diagRunStartMs;
  unsigned step = (unsigned)(t / DIAG_LED_STEP_MS);
  if (step >= (unsigned)DIAG_LED_STEPS) {
    diagTestActive = false;
    for (int s = 0; s < 2; s++) {
      stripArray[s].clear();
      stripArray[s].show();
    }
    menuNeedsUpdate = true;
    return;
  }

  const int colorsPerCol = 4;
  const int stepsPerStrip = TURN_COLS * colorsPerCol;
  uint8_t stripIdx = (step < (unsigned)stepsPerStrip) ? (uint8_t)STRIP_TURN_LEFT : (uint8_t)STRIP_TURN_RIGHT;
  unsigned local = (step < (unsigned)stepsPerStrip) ? step : (step - (unsigned)stepsPerStrip);
  int col = (int)(local / (unsigned)colorsPerCol);
  int colorIdx = (int)(local % (unsigned)colorsPerCol);

  uint32_t pal[4] = {
    stripArray[0].Color(255, 0, 0),
    stripArray[0].Color(0, 255, 0),
    stripArray[0].Color(0, 0, 255),
    stripArray[0].Color(255, 255, 255)
  };

  for (int s = 0; s < 2; s++) {
    stripArray[s].clear();
    stripArray[s].setBrightness(255);
  }
  uint32_t c = pal[colorIdx];
  for (int row = 0; row < TURN_ROWS; row++)
    stripArray[stripIdx].setPixelColor(getMappedPixel(stripIdx, col, row), c);
  for (int s = 0; s < 2; s++)
    stripArray[s].show();
}

// =========================================================================
// --- SILNIKI RENDERUJĄCE ---
// =========================================================================

static uint32_t posHeatPixel(int sIdx, byte rM, byte gM, byte bM, uint8_t heat255) {
  return stripArray[sIdx].Color(
    (uint8_t)(((uint16_t)rM * heat255) / 255U),
    (uint8_t)(((uint16_t)gM * heat255) / 255U),
    (uint8_t)(((uint16_t)bM * heat255) / 255U));
}

/** Wypełnienie kolumnowe jak CONT.ORG2 — jasność z neoFromPercent(brightLights) na stripie. */
void renderOrganicTurn(int sIdx, uint8_t progress255, uint32_t color) {
  byte rM = (color >> 16) & 0xFF; byte gM = (color >> 8) & 0xFF; byte bM = color & 0xFF;
  // colStep ≈ 0.7/(TURN_COLS−1) w skali 255 → 178/15 na kolumnę
  for (int c = 0; c < TURN_COLS; c++) {
    int delta = (int)progress255 - (int)((178U * (unsigned)c) / (TURN_COLS - 1));
    uint8_t colProg = (delta <= 0) ? 0 : (uint8_t)min(255, (delta * 5) >> 1);
    if (colProg > 0) {
      for (int r = 0; r < TURN_ROWS; r++) {
        uint8_t rowHalf = rowHalfDist255(r, TURN_CENTER_Y);
        int heat = ((int)colProg * 3 >> 1) - ((int)rowHalf * 51 >> 1);
        uint8_t heat255 = (heat <= 0) ? 0 : (uint8_t)min(255, heat);
        if (heat255 > HEAT_MIN_VISIBLE)
          stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, c, r), posHeatPixel(sIdx, rM, gM, bM, heat255));
      }
    }
  }
}

// --- ZIPPER: równy odstęp startów + rosnący czas wypełnienia per kolumna ---
static const uint8_t ZIPPER_STAGGER255  = 4;   // odstęp startów kolejnych kolumn (0…255)
static const uint8_t ZIPPER_FILL_MIN255 = 12;  // czas wypełnienia kolumny 0
static const uint8_t ZIPPER_FILL_MAX255 = 255U - (uint8_t)(TURN_COLS - 1) * ZIPPER_STAGGER255;

static uint16_t zipperColStart255(int col) {
  return (uint16_t)col * ZIPPER_STAGGER255;
}

static uint8_t zipperColDur255(int col) {
  if (TURN_COLS <= 1) return ZIPPER_FILL_MAX255;
  return (uint8_t)(ZIPPER_FILL_MIN255
    + ((uint16_t)(ZIPPER_FILL_MAX255 - ZIPPER_FILL_MIN255) * col) / (TURN_COLS - 1));
}

/** Postęp wypełnienia kolumny — start co ZIPPER_STAGGER255, czas rośnie z numerem kolumny. */
static uint8_t zipperColFill255(uint8_t progress255, int col) {
  const uint16_t colStart = zipperColStart255(col);
  const uint8_t  colDur   = zipperColDur255(col);
  const uint16_t colEnd   = colStart + colDur;
  if (progress255 <= colStart) return 0;
  if (progress255 >= colEnd) return 255;
  return (uint8_t)(((uint16_t)(progress255 - colStart) * 255U) / colDur);
}

/** W kolumnie: jednocześnie od góry (row 0) i od dołu (row 7) — spotkanie w środku. */
static uint8_t zipperRowHeat255(int row, uint8_t colFill255) {
  if (colFill255 == 0) return 0;
  if (colFill255 >= 255) return 255;
  const int edgeOrder = min(row, TURN_ROWS - 1 - row);
  const int ringCount = TURN_ROWS / 2;
  uint16_t rowStart = ((uint16_t)edgeOrder * 255U) / ringCount;
  uint16_t rowEnd   = ((uint16_t)(edgeOrder + 1) * 255U) / ringCount;
  if (colFill255 <= rowStart) return 0;
  if (colFill255 >= rowEnd) return 255;
  return (uint8_t)(((uint16_t)(colFill255 - rowStart) * 255U) / (rowEnd - rowStart));
}

/** ZIPPER: kolumny 0→15; w każdej od góry i dołu; stały stagger, fill rośnie z kol. */
void renderPosZipper(int sIdx, uint8_t progress255, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  for (int col = 0; col < TURN_COLS; col++) {
    uint8_t colFill = easeOut255(zipperColFill255(progress255, col));
    if (colFill == 0) continue;
    for (int row = 0; row < TURN_ROWS; row++) {
      uint8_t heat255 = zipperRowHeat255(row, colFill);
      if (heat255 > HEAT_MIN_VISIBLE)
        stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row),
                                       posHeatPixel(sIdx, rM, gM, bM, heat255));
    }
  }
}

void renderPosWipe(int sIdx, uint8_t progress255, uint32_t color, bool filling) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;
  uint32_t px = stripArray[sIdx].Color(rM, gM, bM);

  const uint8_t tMidEnd    = (uint8_t)((POS_WIPE_MS_MID * 255UL) / POS_WIPE_MS_TOTAL);
  const uint8_t tEdgeStart = (uint8_t)(((POS_WIPE_MS_MID + POS_WIPE_MS_GAP) * 255UL) / POS_WIPE_MS_TOTAL);

  for (int row = 0; row < TURN_ROWS; row++) {
    const bool midRow  = (row >= 2 && row <= 5);
    const bool edgeRow = (row <= 1 || row >= 6);
    if (!midRow && !edgeRow) continue;

    for (int col = 0; col < TURN_COLS; col++) {
      bool on = false;

      if (midRow) {
        if (filling) {
          if (progress255 >= tMidEnd)
            on = true;
          else {
            uint8_t p = easeOut255((uint8_t)(((uint16_t)progress255 * 255U) / tMidEnd));
            on = (col >= (int)((255U - p) * TURN_COLS / 255U));
          }
        } else {
          if (progress255 >= tMidEnd)
            on = false;
          else {
            uint8_t p = easeOut255((uint8_t)(((uint16_t)progress255 * 255U) / tMidEnd));
            on = (col >= (int)((uint16_t)p * TURN_COLS / 255U));
          }
        }
      } else {
        if (filling) {
          if (progress255 >= tEdgeStart) {
            uint8_t p = easeOut255((uint8_t)(((uint16_t)(progress255 - tEdgeStart) * 255U)
                                  / (255 - tEdgeStart)));
            on = (col < (int)((uint16_t)p * TURN_COLS / 255U));
          }
        } else {
          if (progress255 < tEdgeStart)
            on = true;
          else {
            uint8_t p = easeOut255((uint8_t)(((uint16_t)(progress255 - tEdgeStart) * 255U)
                                  / (255 - tEdgeStart)));
            on = (col >= (int)((uint16_t)p * TURN_COLS / 255U));
          }
        }
      }

      if (on)
        stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row), px);
    }
  }
}

// Animacje TURN poniżej — RIPPLE: turnAnimSpeed = czas przejścia jednego pierścienia przez matrycę.

// --- RIPPLE: pierścienie wygaszenia od środka ---
static const uint8_t RIPPLE_RING_WIDTH10   = 48;  // grubość pierścienia [0.1 px]
static const uint8_t RIPPLE_RING_SPACING10 = 80;  // odstęp kolejnego od poprzedniego [0.1 px]

void renderRipple(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  const int cx10 = (TURN_COLS - 1) * 5;
  const int cy10 = (TURN_ROWS - 1) * 5;

  const unsigned long maxDist10 = (unsigned long)TURN_MAX_DIST10 + 5U;
  unsigned long msPerUnit10 = (unsigned long)turnAnimSpeed / maxDist10;
  if (msPerUnit10 == 0) msPerUnit10 = 1;

  const unsigned long spawnMs = (unsigned long)RIPPLE_RING_SPACING10 * msPerUnit10;
  const int ringCount = (int)(maxDist10 / RIPPLE_RING_SPACING10) + 2;
  const unsigned long cycleMs = (unsigned long)ringCount * spawnMs + (unsigned long)turnAnimSpeed;
  const unsigned long t = millis() % cycleMs;

  for (int c = 0; c < TURN_COLS; c++) {
    for (int r = 0; r < TURN_ROWS; r++) {
      int dx10 = c * 10 - cx10;
      int dy10 = r * 10 - cy10;
      uint8_t dist10 = (uint8_t)isqrt16((uint16_t)(dx10 * dx10 + dy10 * dy10));

      uint8_t heat255 = 255;
      for (int k = 0; k <= ringCount; k++) {
        unsigned long tk = (unsigned long)k * spawnMs;
        if (t < tk) break;

        unsigned long ringR10 = (t - tk) / msPerUnit10;
        if (ringR10 > maxDist10 + RIPPLE_RING_WIDTH10) continue;

        int delta = iabs((int)dist10 - (int)ringR10);
        if (delta >= (int)RIPPLE_RING_WIDTH10) continue;

        uint8_t dim = (uint8_t)(((int)RIPPLE_RING_WIDTH10 - delta) * 255 / RIPPLE_RING_WIDTH10);
        heat255 = mul255(heat255, (uint8_t)(255 - dim));
      }

      stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, c, r), turnLedColor(rM, gM, bM, heat255));
    }
  }
}

void renderStarFillPulse(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  unsigned long tAnim = millis() % (unsigned long)turnAnimSpeed;
  uint8_t phase = animPhase256(tAnim, (unsigned long)turnAnimSpeed);
  uint8_t growth8 = sinHalfLut255(phase);
  uint8_t currentRadius10 = (uint8_t)(((uint16_t)growth8 * TURN_MAX_DIST10) / 127U);

  // Centrum (7.5, 3.5) — współrzędne ×10; isqrt = odległość euklidesowa ×10
  const int cx10 = (TURN_COLS - 1) * 5;
  const int cy10 = (TURN_ROWS - 1) * 5;

  for (int c = -1; c < TURN_COLS; c++) {
    for (int r = 0; r < TURN_ROWS; r++) {
      int dx10 = c * 10 - cx10;
      int dy10 = r * 10 - cy10;
      uint8_t dist10 = (uint8_t)isqrt16((uint16_t)(dx10 * dx10 + dy10 * dy10));

      int d10 = (int)currentRadius10 - (int)dist10;
      // heat = (d / 0.8 + 0.5) × 255,  d[pk] = d10 / 10
      int h = d10 * 255 / 8 + 128;
      uint8_t heat255 = (h <= 0) ? 0 : (uint8_t)min(255, h);

      if (heat255 > HEAT_MIN_VISIBLE)
        stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, c, r), turnLedColor(rM, gM, bM, heat255));
    }
  }
}

// --- SEQUENCE: 3 sekcje pionowe, wypełnienie od środka, fadeOut 2× dłuższy niż fill ---
// Cykl = turnAnimSpeed ms → fill = T/5, fade = 2·T/5; sekcje przesunięte o fill.
// sec0: [fill][----fade----]  sec1:      [fill][----fade----]  sec2:           [fill][----fade----]

static inline int seqSecColStart(int sec) {
  return (sec * TURN_COLS) / 3;
}

static inline int seqSecColEnd(int sec) {
  return ((sec + 1) * TURN_COLS) / 3;
}

/** Wypełnienie od środka — płynny wzrost bez twardego progu (brak mrugnięcia środka). */
static uint8_t seqRowFillHeat(int row, uint8_t fillP255) {
  if (fillP255 >= 255) return 255;
  if (fillP255 == 0) return 0;
  if (fillP255 >= 220) return 255;  // jednolita pełna jasność przed fadeOut
  uint8_t dHalf = rowHalfDist255(row, TURN_CENTER_Y);
  // Środek jaśniejszy, brzegi ciemniejsze; całość skalowana fillP — bez skoku 0→on
  uint8_t rowFull = (uint8_t)max(0, 255 - (int)dHalf * 14);
  return mul255(rowFull, fillP255);
}

/** Jednolite wygaszenie jasności całej sekcji (nie odwrócenie fill). fadeP255: 0…255. */
static uint8_t seqFadeLevel(uint8_t fadeP255) {
  return (uint8_t)(255 - fadeP255);
}

/** Jasność piksela w sekcji sec (0…2) w chwili tMs od początku cyklu. */
static uint8_t seqSectionHeat(int sec, int row, unsigned long tMs) {
  const unsigned long fillMs = (unsigned long)turnAnimSpeed / 5UL;
  const unsigned long fadeMs = fillMs * 2UL;
  const unsigned long fillStart = (unsigned long)sec * fillMs;
  const unsigned long fillEnd   = fillStart + fillMs;
  const unsigned long fadeEnd   = fillEnd + fadeMs;

  if (tMs < fillStart) return 0;
  if (tMs < fillEnd) {
    uint8_t p = (uint8_t)(((tMs - fillStart) * 255UL) / fillMs);
    return seqRowFillHeat(row, p);
  }
  if (tMs < fadeEnd) {
    uint8_t p = (uint8_t)(((tMs - fillEnd) * 255UL) / fadeMs);
    return seqFadeLevel(p);
  }
  return 0;
}

void renderSequence(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;
  const unsigned long tMs = millis() % (unsigned long)turnAnimSpeed;

  for (int sec = 0; sec < 3; sec++) {
    const int col0 = seqSecColStart(sec);
    const int col1 = seqSecColEnd(sec);
    for (int col = col0; col < col1; col++) {
      for (int row = 0; row < TURN_ROWS; row++) {
        uint8_t heat255 = seqSectionHeat(sec, row, tMs);
        if (heat255 > HEAT_MIN_VISIBLE)
          stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row),
                                         turnLedColor(rM, gM, bM, heat255));
      }
    }
  }
}

// --- SEQ PULSE: 3 sekcje pionowe, wypełnienie od środka i zwrotne zamknięcie do zera ---
// Cykl = turnAnimSpeed ms → każda sekcja: fill = T/6, collapse = T/6; sekcje kolejno bez nakładania.

/** Jasność piksela w sekcji sec (0…2) — expand od środka, potem ten sam profil wstecz. */
static uint8_t seqPulseSectionHeat(int sec, int row, unsigned long tMs) {
  const unsigned long secDur  = (unsigned long)turnAnimSpeed / 3UL;
  const unsigned long fillMs  = secDur / 2UL;
  const unsigned long secStart = (unsigned long)sec * secDur;
  const unsigned long fillEnd  = secStart + fillMs;
  const unsigned long secEnd   = secStart + secDur;

  if (tMs < secStart || fillMs == 0) return 0;
  if (tMs < fillEnd) {
    uint8_t p = (uint8_t)(((tMs - secStart) * 255UL) / fillMs);
    return seqRowFillHeat(row, p);
  }
  if (tMs < secEnd) {
    uint8_t p = (uint8_t)(((tMs - fillEnd) * 255UL) / fillMs);
    return seqRowFillHeat(row, (uint8_t)(255 - p));
  }
  return 0;
}

void renderSeqPulse(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;
  const unsigned long tMs = millis() % (unsigned long)turnAnimSpeed;

  for (int sec = 0; sec < 3; sec++) {
    const int col0 = seqSecColStart(sec);
    const int col1 = seqSecColEnd(sec);
    for (int col = col0; col < col1; col++) {
      for (int row = 0; row < TURN_ROWS; row++) {
        uint8_t heat255 = seqPulseSectionHeat(sec, row, tMs);
        if (heat255 > HEAT_MIN_VISIBLE)
          stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row),
                                         turnLedColor(rM, gM, bM, heat255));
      }
    }
  }
}

static uint8_t halfAltFadeLevel(uint8_t t255, uint8_t fadeDur255, uint8_t overlap255, bool rising) {
  const uint8_t start = rising ? (uint8_t)(((uint16_t)fadeDur255 * (255U - overlap255)) / 255U) : 0;
  const uint8_t end   = rising ? (uint8_t)(((uint16_t)fadeDur255 * (510U - overlap255)) / 255U) : fadeDur255;
  if (t255 <= start) return rising ? 0 : 255;
  if (t255 >= end)   return rising ? 255 : 0;
  uint8_t p = (uint8_t)(((uint16_t)(t255 - start) * 255U) / (end - start));
  return rising ? easeOut255(p) : (uint8_t)(255 - easeOut255(p));
}

void renderHalfAlternateTurn(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  static const uint8_t HALF_FADE_FR = 115;
  static const uint8_t HALF_OVERLAP = 46;

  uint8_t cycle255 = animPhase256(millis() % (unsigned long)turnAnimSpeed,
                                   (unsigned long)turnAnimSpeed);
  uint8_t halfT = (cycle255 < 128) ? (uint8_t)(cycle255 * 2U) : (uint8_t)((cycle255 - 128) * 2U);
  bool upperRising = (cycle255 < 128);

  uint8_t upperMult = upperRising
                    ? halfAltFadeLevel(halfT, HALF_FADE_FR, HALF_OVERLAP, true)
                    : halfAltFadeLevel(halfT, HALF_FADE_FR, HALF_OVERLAP, false);
  uint8_t lowerMult = upperRising
                    ? halfAltFadeLevel(halfT, HALF_FADE_FR, HALF_OVERLAP, false)
                    : halfAltFadeLevel(halfT, HALF_FADE_FR, HALF_OVERLAP, true);

  const int midRow = TURN_ROWS / 2;
  for (int col = 0; col < TURN_COLS; col++) {
    for (int row = 0; row < TURN_ROWS; row++) {
      uint8_t mult255 = (row < midRow) ? upperMult : lowerMult;
      if (mult255 > HEAT_MIN_VISIBLE)
        stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row),
                                       turnLedColor(rM, gM, bM, mult255));
    }
  }
}

void renderContinuousOrganicTurn(int sIdx, uint32_t color) {
  static const int CONT_ORG_SOURCE_COL  = -3;
  static const int CONT_ORG_TRAVEL_DIST = 21;
  static const uint8_t CONT_ORG_RING_W  = 2;    // ≈1.4 px Manhattan
  static const uint8_t CONT_ORG_GHOST   = 8;
  static const uint8_t CONT_ORG_PULSE   = 16;

  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;
  unsigned long msPerUnit = (unsigned long)turnAnimSpeed / (unsigned long)CONT_ORG_TRAVEL_DIST;
  if (msPerUnit == 0) msPerUnit = 1;
  uint8_t rRem = (uint8_t)((millis() / msPerUnit) % CONT_ORG_PULSE);

  uint8_t farDist = pixelDistManhattan(TURN_COLS - 1, TURN_ROWS - 1,
                                       CONT_ORG_SOURCE_COL, TURN_CENTER_Y);
  uint8_t maxDist = farDist + CONT_ORG_RING_W + CONT_ORG_GHOST;
  int pulsesOnScreen = (int)maxDist / CONT_ORG_PULSE + 2;

  for (int c = 0; c < TURN_COLS; c++) {
    for (int r = 0; r < TURN_ROWS; r++) {
      uint8_t dist = pixelDistManhattan(c, r, CONT_ORG_SOURCE_COL, TURN_CENTER_Y);
      uint8_t heat255 = 0;
      for (int k = 0; k < pulsesOnScreen; k++) {
        uint16_t ringR = (uint16_t)rRem + (uint16_t)k * CONT_ORG_PULSE;
        if (ringR > maxDist)
          break;

        int delta = (int)dist - (int)ringR;
        if (delta < 0) delta = -delta;
        if (delta < (int)CONT_ORG_RING_W) {
          uint8_t u = (uint8_t)(((int)CONT_ORG_RING_W - delta) * 255 / CONT_ORG_RING_W);
          uint8_t h = smoothFalloff255(u);
          if (h > heat255)
            heat255 = h;
        }

        int behind = (int)ringR - (int)dist - 1;
        if (behind > 0 && behind <= (int)CONT_ORG_GHOST) {
          uint8_t g = (uint8_t)(((int)CONT_ORG_GHOST - behind) * 255 / CONT_ORG_GHOST);
          g = smoothFalloff255(g);
          if (g > heat255)
            heat255 = g;
        }
      }
      if (heat255 > HEAT_MIN_VISIBLE)
        stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, c, r),
                                       turnLedColor(rM, gM, bM, heat255));
    }
  }
}

void renderContinuousOrganicTurn2(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  // sweepNorm ≈ 1.5 × turnAnimSpeed (0.7 + 0.4 + margines kolumn)
  unsigned long sweepMs = ((unsigned long)turnAnimSpeed * 3UL) / 2UL;
  unsigned long fadeMs  = (unsigned long)turnAnimSpeed / 5UL;
  unsigned long gapMs   = fadeMs;
  unsigned long cycleMs = sweepMs + fadeMs + gapMs;
  unsigned long t = millis() % cycleMs;

  uint8_t fadeMul = 255;
  if (t >= sweepMs + fadeMs)
    return;
  if (t >= sweepMs) {
    fadeMul = (uint8_t)(255U - ((t - sweepMs) * 255UL / fadeMs));
    t = sweepMs;
  }

  uint8_t globalProgress = (uint8_t)min(255UL, (t * 255UL) / (unsigned long)turnAnimSpeed);

  for (int c = 0; c < TURN_COLS; c++) {
    int delta = (int)globalProgress - (int)((178U * (unsigned)c) / (TURN_COLS - 1));
    uint8_t colProg = (delta <= 0) ? 0 : (uint8_t)min(255, (delta * 5) >> 1);
    colProg = mul255(colProg, fadeMul);

    if (colProg > 0) {
      for (int r = 0; r < TURN_ROWS; r++) {
        uint8_t rowHalf = rowHalfDist255(r, TURN_CENTER_Y);
        int heat = ((int)colProg * 3 >> 1) - ((int)rowHalf * 51 >> 1);
        uint8_t heat255 = (heat <= 0) ? 0 : (uint8_t)min(255, heat);
        if (heat255 > HEAT_MIN_VISIBLE)
          stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, c, r), turnLedColor(rM, gM, bM, heat255));
      }
    }
  }
}

void renderColumnFillPulse(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  const uint8_t fillFrac = 77;  // 0.30 × 255
  const int edgeSpan = TURN_COLS + 1;  // kolumny −1…15 → 17 kroków
  uint8_t cycle255 = animPhase256(millis() % (unsigned long)turnAnimSpeed,
                                  (unsigned long)turnAnimSpeed);
  int edge10;  // próg ×10: świeci gdy col×10 < edge10

  if (cycle255 < fillFrac)
    edge10 = -10 + (int)((uint16_t)cycle255 * edgeSpan * 10U / fillFrac);
  else
    edge10 = -10 + (int)((uint16_t)(255 - cycle255) * edgeSpan * 10U / (255 - fillFrac));

  for (int col = 0; col < TURN_COLS; col++) {
    if (col * 10 >= edge10) continue;
    for (int row = 0; row < TURN_ROWS; row++)
      stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row), turnLedColor(rM, gM, bM, 255));
  }
}

void renderColumnWipe(int sIdx, uint32_t color) {
  byte rM = (color >> 16) & 0xFF, gM = (color >> 8) & 0xFF, bM = color & 0xFF;

  const uint8_t tFillEnd = 77;   // 0.30 × 255
  const uint8_t tHoldOn  = 102;  // 0.40 × 255
  const uint8_t tWipeEnd = 230;  // 0.90 × 255
  uint8_t cycle255 = animPhase256(millis() % (unsigned long)turnAnimSpeed,
                                  (unsigned long)turnAnimSpeed);

  for (int col = 0; col < TURN_COLS; col++) {
    bool on = false;
    if (cycle255 < tFillEnd) {
      int edge = (int)((uint16_t)cycle255 * TURN_COLS / tFillEnd);
      on = (col < edge);
    } else if (cycle255 < tHoldOn) {
      on = true;
    } else if (cycle255 < tWipeEnd) {
      int darkEdge = (int)((uint16_t)(cycle255 - tHoldOn) * TURN_COLS / (tWipeEnd - tHoldOn));
      on = (col >= darkEdge);
    }
    if (!on) continue;
    for (int row = 0; row < TURN_ROWS; row++)
      stripArray[sIdx].setPixelColor(getMappedPixel(sIdx, col, row), turnLedColor(rM, gM, bM, 255));
  }
}

// =========================================================================
// --- DEMO (auto: hold → fade → następna scena; NXT z menu = skok + reset timera) ---
// =========================================================================

static const unsigned long DEMO_ANIM_MS   = 20000;
static const unsigned long DEMO_FADE_MS  = 5000;
static const unsigned long DEMO_CYCLE_MS = DEMO_ANIM_MS + DEMO_FADE_MS;
static const int DEMO_SCENE_COUNT = 6;

// --- Sceny 0/1: "Diagonal Stripes" ("/" w prawo, "\" w lewo — osobne sceny, każda ma pełen czas DEMO_CYCLE_MS) ---
static const int STRIPE_W      = 3;   // szerokość paska (px)
static const int STRIPE_GAP_W  = 4;   // odstęp między paskami (px)
static const int STRIPE_PERIOD = STRIPE_W + STRIPE_GAP_W;  // 7
static const unsigned long STRIPE_FLOW_MS_PER_PX = 140;  // prędkość przepływu: 1 px / 140 ms

// --- Scena 5: napis "1965 FORD" — własny bitmap 5x8 (bez bibliotek/czcionek), tylko znaki użyte w tekście.
// Kolumny bitmapy (bit0=wiersz 0/góra .. bit7=wiersz 7/dół), sklejone ze znaków z 1px odstępem; spacja = 3 puste kolumny.
static const uint8_t TEXT_BITMAP_PGM[] PROGMEM = {
  0x84, 0x82, 0xFF, 0x80, 0x80,                          // '1'
  0x00,
  0x0E, 0x91, 0x91, 0xD1, 0x3E,                          // '9'
  0x00,
  0x7C, 0x8A, 0x89, 0x89, 0x70,                          // '6'
  0x00,
  0x4F, 0x89, 0x89, 0x89, 0x71,                          // '5'
  0x00, 0x00, 0x00,                                      // ' '
  0x00,
  0xFF, 0x09, 0x09, 0x09, 0x01,                          // 'F'
  0x00,
  0x7E, 0x81, 0x81, 0x81, 0x7E,                          // 'O'
  0x00,
  0xFF, 0x11, 0x31, 0x51, 0x8E,                          // 'R'
  0x00,
  0xFF, 0x81, 0x81, 0x81, 0x7E,                          // 'D'
};
static const int TEXT_BITMAP_W = sizeof(TEXT_BITMAP_PGM);  // 51 kolumn
static const unsigned long TEXT_SCROLL_MS_PER_PX = 120;    // prędkość przewijania: 1 px / 120 ms

static uint8_t         demoSceneIdx   = 0;
static unsigned long   demoAnchorMs   = 0;
static uint32_t        demoAutoCycles = 0;

static void demoSubmenuEnter() {
  diagTestActive   = false;
  demoModeFlag     = 1;
  demoSceneIdx     = 0;
  demoAnchorMs     = millis();
  demoAutoCycles   = 0;
}

void demoForceNextImmediate() {
  diagTestActive   = false;
  demoSceneIdx   = (uint8_t)((demoSceneIdx + 1) % DEMO_SCENE_COUNT);
  demoAnchorMs   = millis();
  demoAutoCycles   = 0;
}

void renderDemoMode() {
  unsigned long cur = millis();
  unsigned long elapsed = cur - demoAnchorMs;
  uint32_t fullC = (uint32_t)(elapsed / DEMO_CYCLE_MS);
  if (fullC > demoAutoCycles) {
    uint32_t d = fullC - demoAutoCycles;
    demoSceneIdx = (uint8_t)((demoSceneIdx + d) % DEMO_SCENE_COUNT);
    demoAutoCycles = fullC;
  }
  unsigned long cycleProgress = elapsed % DEMO_CYCLE_MS;

  /* Stan demoSceneIdx podbija się na początku *następnego* cyklu (granica pełnego CYCLE).
     W fade-in (trans >= 2750) masterFade rośnie — bez tego nadal rysowalibyśmy starą scenę,
     więc wizualnie: stara animacja wraca z czerni, dopiero potem skok indeksu w stanie. */
  uint8_t renderScene = demoSceneIdx;
  uint8_t masterFade = 255;
  if (cycleProgress > DEMO_ANIM_MS) {
    unsigned long trans = cycleProgress - DEMO_ANIM_MS;
    if (trans >= 2750)
      renderScene = (uint8_t)((demoSceneIdx + 1) % DEMO_SCENE_COUNT);
    if (trans < 2250)
      masterFade = (uint8_t)(255U - (trans * 255UL / 2250UL));
    else if (trans < 2750)
      masterFade = 0;
    else
      masterFade = (uint8_t)((trans - 2750UL) * 255UL / 2250UL);
  }

  uint32_t activeCol = pgm_read_dword(&demoColors_PGM[renderScene]);
  byte rM = (activeCol >> 16) & 0xFF, gM = (activeCol >> 8) & 0xFF, bM = activeCol & 0xFF;

  for (int s = 0; s < 2; s++) {
    stripArray[s].setBrightness(255);
    stripArray[s].clear();

    if (renderScene == 0) {
      // Deseń "/" płynie w prawo — pełen czas trwania sceny (DEMO_ANIM_MS + crossfade)
      int shift = (int)((cur / STRIPE_FLOW_MS_PER_PX) % STRIPE_PERIOD);
      for (int col = 0; col < TURN_COLS; col++) {
        for (int row = 0; row < TURN_ROWS; row++) {
          int globalCol = (s == STRIP_TURN_LEFT) ? (TURN_COLS - 1 - col) : (TURN_COLS + col);
          int raw = (globalCol + row) - shift;
          if (raw < 0) raw += STRIPE_PERIOD;
          int d = raw % STRIPE_PERIOD;
          if (d < STRIPE_W) {
            uint8_t heat255 = mul255(255, masterFade);
            stripArray[s].setPixelColor(getMappedPixel(s, col, row), turnLedColor(rM, gM, bM, heat255));
          }
        }
      }

    } else if (renderScene == 1) {
      // Deseń "\" płynie w lewo — pełen czas trwania sceny (DEMO_ANIM_MS + crossfade)
      int shift = (int)((cur / STRIPE_FLOW_MS_PER_PX) % STRIPE_PERIOD);
      for (int col = 0; col < TURN_COLS; col++) {
        for (int row = 0; row < TURN_ROWS; row++) {
          int globalCol = (s == STRIP_TURN_LEFT) ? (TURN_COLS - 1 - col) : (TURN_COLS + col);
          int raw = (globalCol - row) + shift;
          raw %= STRIPE_PERIOD;
          if (raw < 0) raw += STRIPE_PERIOD;
          if (raw < STRIPE_W) {
            uint8_t heat255 = mul255(255, masterFade);
            stripArray[s].setPixelColor(getMappedPixel(s, col, row), turnLedColor(rM, gM, bM, heat255));
          }
        }
      }

    } else if (renderScene == 2) {
      uint8_t phase = (uint8_t)((cur * 256UL) / 2200UL);  // ~1.9x szybciej niż poprzednio (było 4189)
      // Jednostki pół-wiersza (0..14), żeby czoło fali sięgało dokładnie wiersza 0 i TURN_ROWS-1
      // (TURN_CENTER_Y=3 to zaokrąglony środek 3.5 — w pełnych wierszach fala nie dotykała dołu).
      int pulse2 = (TURN_ROWS - 1) + ((int)sinLutSigned(phase) * (TURN_ROWS - 1) / 127);
      for (int col = 0; col < TURN_COLS; col++)
        for (int row = 0; row < TURN_ROWS; row++) {
          int h = 255 - iabs(row * 2 - pulse2) * 51;  // szerokość czoła jak poprzednio (×102 na pełny wiersz)
          uint8_t heat255 = (h <= 0) ? 0 : (uint8_t)min(255, h);
          heat255 = mul255(heat255, masterFade);
          stripArray[s].setPixelColor(getMappedPixel(s, col, row), turnLedColor(rM, gM, bM, heat255));
        }

    } else if (renderScene == 3) {
      const int globalSpan = TURN_COLS * 2 - 1;
      uint8_t phase = (uint8_t)((cur * 256UL) / 6283UL);
      int waveCenter = globalSpan / 2 + ((int)sinLutSigned(phase) * globalSpan / 254);
      for (int col = 0; col < TURN_COLS; col++) {
        int globalCol = (s == STRIP_TURN_LEFT) ? (TURN_COLS - 1 - col) : (TURN_COLS + col);
        int ci = 255 - iabs(globalCol - waveCenter) * 102;
        uint8_t colIntensity = (ci <= 0) ? 0 : (uint8_t)min(255, ci);
        colIntensity = mul255(colIntensity, masterFade);
        if (colIntensity > 13)
          for (int row = 0; row < TURN_ROWS; row++) {
            int rh = 255 - iabs(row - TURN_CENTER_Y) * 64;
            uint8_t rowH = (rh <= 0) ? 0 : (uint8_t)min(255, rh);
            rowH = mul255(rowH, colIntensity);
            stripArray[s].setPixelColor(getMappedPixel(s, col, row), turnLedColor(rM, gM, bM, rowH));
          }
      }

    } else if (renderScene == 4) {
      const int globalSpan = TURN_COLS * 2 - 1;
      uint8_t phase = (uint8_t)((cur * 256UL) / 6283UL);
      int waveCenter = globalSpan / 2 + ((int)sinLutSigned(phase) * globalSpan / 254);
      for (int col = 0; col < TURN_COLS; col++) {
        int globalCol = (s == STRIP_TURN_LEFT) ? (TURN_COLS - 1 - col) : (TURN_COLS + col);
        int fi = 255 - iabs(globalCol - waveCenter) * 77;
        uint8_t floorInt = (fi <= 0) ? 0 : (uint8_t)min(255, fi);
        floorInt = mul255(floorInt, masterFade);
        int headH = (int)((uint16_t)floorInt * (TURN_ROWS - 1) / 255U);
        for (int h = 0; h <= headH; h++)
          stripArray[s].setPixelColor(getMappedPixel(s, col, (TURN_ROWS - 1) - h),
                                      turnLedColor(rM, gM, bM, floorInt));
      }

    } else {
      // Scena 5: napis "1965 FORD" (własny bitmap 5x7, bez bibliotek/czcionek) scrolluje z prawej do lewej
      int scrollRange = (TURN_COLS * 2) + TEXT_BITMAP_W + 1;
      int scrollX = (TURN_COLS * 2) - (int)((cur / TEXT_SCROLL_MS_PER_PX) % scrollRange);
      for (int col = 0; col < TURN_COLS; col++) {
        int globalCol = (s == STRIP_TURN_LEFT) ? (TURN_COLS - 1 - col) : (TURN_COLS + col);
        int tcol = globalCol - scrollX;
        if (tcol < 0 || tcol >= TEXT_BITMAP_W) continue;
        uint8_t colBits = pgm_read_byte(&TEXT_BITMAP_PGM[tcol]);
        for (int row = 0; row < TURN_ROWS; row++) {
          if (!(colBits & (1 << row))) continue;
          uint8_t heat255 = mul255(255, masterFade);
          stripArray[s].setPixelColor(getMappedPixel(s, col, row), turnLedColor(rM, gM, bM, heat255));
        }
      }
    }
  }
}

// =========================================================================
// --- LOGIKA ŚWIATEŁ ---
// =========================================================================

uint32_t getBrakeColor(int sIdx, bool b) {
  if (!b) return 0;

  if (f1StopEnabled) {
    unsigned long elapsed = millis() - brakeStartTime;
    unsigned long cycleTime = stopBlinkDuration + stopGap;
    if (elapsed < (unsigned long)stopBlinkNumber * cycleTime)

      return (elapsed % cycleTime < (unsigned long)stopBlinkDuration) ? colorConfig.stop : 0x000000;

  }

  return colorConfig.stop;
}

bool isTurnActive(bool currentInput, unsigned long &lastPulseTime) {

  if (currentInput) {
    lastPulseTime = millis();
    return true;
  }

  return (millis() - lastPulseTime < (unsigned long)turnTimeout);

}

// =========================================================================
// --- MENU: SETUP & OBSŁUGA ---
// =========================================================================

void setupMenu() {
  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), readEncoder, CHANGE);
}

void handleMenu() {
  if (isButtonPressed()) {
    if (!isInMenu) {
      isInMenu = true;
      currentMenuMode = NAVIGATE;
      menuNeedsUpdate = true;
      return;
    }

    if (pendingYesNo) {
      if (yesNoSelection == 0) {
        MenuItem src;
        menuItemLoad(src, yesNoSourceIdx);
        if (src.onSelect != NULL)        src.onSelect();

        else if (src.valuePointer != NULL) *(src.valuePointer) = !(*(src.valuePointer));
      }
      pendingYesNo = false; yesNoSourceIdx = -1;
      menuNeedsUpdate = true; oled.clear();
      return;
    }

    if (pendingDemoSub) {
      if (demoSubSelection == 0) {
        demoForceNextImmediate();
      } else {
        demoModeFlag = 0;
        pendingDemoSub = false;
        for (int i = 0; i < 2; i++) {
          stripArray[i].clear();
          stripArray[i].show();
        }
      }
      menuNeedsUpdate = true;
      oled.clear();
      return;
    }

    if (pendingDiagSub) {
      if (diagSubSelection == 0) {
        diagLedTestStart();
      } else {
        diagTestActive = false;
        for (int i = 0; i < 2; i++) {
          stripArray[i].clear();
          stripArray[i].show();
        }
      }
      pendingDiagSub = false;
      menuNeedsUpdate = true;
      oled.clear();
      return;
    }

    MenuItem item;
    menuItemLoad(item, menuIndex);

    if (item.type == MENU_DEMO_SUBMENU) {
      demoSubmenuEnter();
      pendingDemoSub     = true;
      demoSubSelection   = 0;
      menuNeedsUpdate = true;
      oled.clear();
      return;
    }

    if (item.type == MENU_DIAG_SUBMENU) {
      diagTestActive     = false;
      demoModeFlag       = 0;
      pendingDiagSub     = true;
      diagSubSelection   = 0;
      menuNeedsUpdate = true;
      oled.clear();
      return;
    }

    if (item.type == MENU_YESNO) {

      pendingYesNo = true; yesNoSelection = 1; yesNoSourceIdx = menuIndex;
      menuNeedsUpdate = true; oled.clear();

      return;
    }

    if (item.type == MENU_ACTION) {
      if (item.onSelect != NULL) item.onSelect();
      return;
    }

    // INT_RANGE / ENUM: NAVIGATE <-> EDIT
    if (currentMenuMode == NAVIGATE) {
      currentMenuMode = EDIT;
      if (item.valuePointer == &posAnimMenuIdx) {
        syncPosAnimIdxFromMenu();
        posAnimPreviewRestart(millis());
      }
    } else {
      currentMenuMode = NAVIGATE;
      // Zgaś strips po wyjściu z edycji brightness lub animacji
      if (item.valuePointer == &brightStop || item.valuePointer == &brightTurn ||
          item.valuePointer == &brightLights || item.valuePointer == &turnAnimIdx ||
          item.valuePointer == &turnAnimSpeed || item.valuePointer == &turnPosUnderlay ||
          item.valuePointer == &posAnimMenuIdx) {
        for (int i = 0; i < 2; i++) {
          stripArray[i].clear();
          stripArray[i].show();
        }
      }
      if (item.type == MENU_ENUM) syncColors();
    }
    menuNeedsUpdate = true;
  }

  if (!isInMenu) return;

  int step = encoderPos - lastEncoderPos;
  if (abs(step) >= 2) {
    int dir = (step > 0) ? 1 : -1;


    if (pendingYesNo) {
      yesNoSelection = (yesNoSelection == 0) ? 1 : 0;

      menuNeedsUpdate = true; lastEncoderPos = encoderPos;
      return;
    }

    if (pendingDemoSub) {
      demoSubSelection = (demoSubSelection == 0) ? 1 : 0;
      menuNeedsUpdate = true;
      lastEncoderPos = encoderPos;
      return;
    }

    if (pendingDiagSub) {
      diagSubSelection = (diagSubSelection == 0) ? 1 : 0;
      menuNeedsUpdate = true;
      lastEncoderPos = encoderPos;
      return;
    }

    if (currentMenuMode == NAVIGATE) {

      menuIndex = (menuIndex + dir + MENU_SIZE) % MENU_SIZE;


    } else {
      MenuItem item;
      menuItemLoad(item, menuIndex);

      if (item.type == MENU_ENUM) {
        int newIdx = (*(item.valuePointer) + dir + item.enumCount) % item.enumCount;


        *(item.valuePointer) = newIdx;

        if (item.valuePointer == &posAnimMenuIdx) {
          syncPosAnimIdxFromMenu();
          posAnimPreviewRestart(millis());
        }

        // Live preview: kolor — fill; animacja — renderowanie w loop()


        if (item.valuePointer != &turnAnimIdx && item.valuePointer != &turnPosUnderlay &&
            item.valuePointer != &posAnimMenuIdx) {


          syncColors();
          uint32_t previewColor = (item.valuePointer == &colorTurnIdx) ? colorConfig.turn
                                  : (item.valuePointer == &colorStopIdx) ? colorConfig.stop
                                  : colorConfig.lightsOn;
          for (int s = 0; s < 2; s++) {
            stripArray[s].setBrightness(TEST_MAX_BRIGHT);
            stripArray[s].fill(previewColor);
            stripArray[s].show();
          }
        }
        // turnAnimIdx / posAnimMenuIdx: live preview dzieje się w loop()

      } else {
        // INT_RANGE: krok 5 (jasności %) lub 100 (ms: turnAnimSpeed, turnTimeout)
        int step_size = (item.valuePointer == &turnTimeout || item.valuePointer == &turnAnimSpeed) ? 100 : 5;
        int newValue = *(item.valuePointer) + dir * step_size;
        if (newValue >= item.minVal && newValue <= item.maxVal)
          *(item.valuePointer) = newValue;

        // Live preview brightness
        if (item.valuePointer == &brightStop || item.valuePointer == &brightTurn || item.valuePointer == &brightLights) {

          uint32_t previewColor = (item.valuePointer == &brightTurn)  ? colorConfig.turn
                                  : (item.valuePointer == &brightStop)  ? colorConfig.stop
                                  : colorConfig.lightsOn;
          for (int s = 0; s < 2; s++) {
            int pct = (item.valuePointer == &brightTurn) ? brightTurn
                      : (item.valuePointer == &brightStop) ? brightStop : brightLights;
            stripArray[s].setBrightness(neoFromPercent(pct));
            stripArray[s].fill(previewColor);
            stripArray[s].show();
          }
        }
        // turnAnimSpeed: live preview dzieje się w loop() (animacja na żywo)
      }
    }

    menuNeedsUpdate = true;
    lastEncoderPos = encoderPos;
  }
}

// =========================================================================
// --- MENU: RYSOWANIE ---
// =========================================================================

static const int OLED_MENU_COLS = 21;
static const int MENU_ROW_SUB1  = 0;  // wiersz 1 podmenu
static const int MENU_ROW_SUB2  = 1;  // wiersz 2
static const int MENU_ROW_VALUE = 2;  // wiersz 3: wartość / wybór
static const int MENU_ROW_BAR   = 3;  // wiersz 4: pasek postępu

static void printOledMenuLineRam(int row, const char* text) {
  oled.setCursor(0, row);
  if (text) oled.print(text);
  oled.clearToEOL();
  oled.println("");
}

/** Tekst wskaźnikiem do PROGMEM (etykiety configMenu). */
static void printOledMenuLine(int row, const char* textP) {
  if (!textP) {
    printOledMenuLineRam(row, NULL);
    return;
  }
  char buf[OLED_MENU_COLS + 1];
  strncpy_P(buf, textP, OLED_MENU_COLS);
  buf[OLED_MENU_COLS] = '\0';
  printOledMenuLineRam(row, buf);
}

static void printOledMenuLineCentered(int row, const char* text) {
  oled.setCursor(0, row);
  if (!text) {
    oled.clearToEOL();
    oled.println("");
    return;
  }
  int len = (int)strlen(text);
  int pad = (OLED_MENU_COLS - len) / 2;
  if (pad < 0) pad = 0;
  for (int p = 0; p < pad; p++) oled.print(" ");
  oled.print(text);
  oled.clearToEOL();
  oled.println("");
}

static void drawSubmenuHeader(const char* lineSub1P, const char* lineSub2P) {
  printOledMenuLine(MENU_ROW_SUB1, lineSub1P);
  printOledMenuLine(MENU_ROW_SUB2, lineSub2P);
}

void drawProgressBar(int value, int minVal, int maxVal) {
  const int BAR_WIDTH = OLED_MENU_COLS - 2;
  int filled = map(value, minVal, maxVal, 0, BAR_WIDTH);
  oled.print("[");
  for (int i = 0; i < BAR_WIDTH; i++) oled.print(i < filled ? "#" : "-");
  oled.print("]");
}

// Wiersze 1–2: nagłówek; 3: row3 (wyśrodkowany); 4: opcjonalny pasek
static void drawSubmenuScreen(const char* lineSub1, const char* lineSub2,
                              const char* row3, bool showBar,
                              int barValue, int barMin, int barMax) {
  oled.setCursor(0, 0);
  oled.set1X();
  drawSubmenuHeader(lineSub1, lineSub2);
  printOledMenuLineCentered(MENU_ROW_VALUE, row3);
  if (showBar) {
    oled.setCursor(0, MENU_ROW_BAR);
    drawProgressBar(barValue, barMin, barMax);
    oled.clearToEOL();
  }
}

static void formatMenuIntValue(int* valuePointer, char* buf, size_t bufSize) {
  (void)bufSize;
  int val = *valuePointer;
  bool isMs = (valuePointer == &turnTimeout || valuePointer == &turnAnimSpeed);
  bool isBrightPct = (valuePointer == &brightStop || valuePointer == &brightTurn
                      || valuePointer == &brightLights);

  itoa(val, buf, 10);
  if (isMs)
    strcat(buf, "ms");
  else if (isBrightPct)
    strcat(buf, "%");
}

static void drawMenuEditScreen(int menuIdx) {
  MenuItem item;
  menuItemLoad(item, menuIdx);
  char valBuf[16];
  const char* row3 = NULL;
  bool showBar = false;
  int barValue = 0;
  int barMin = 0;
  int barMax = 0;

  if (item.type == MENU_INT_RANGE && item.valuePointer != NULL) {
    formatMenuIntValue(item.valuePointer, valBuf, sizeof(valBuf));
    row3 = valBuf;
    showBar = true;
    barValue = *(item.valuePointer);
    barMin = item.minVal;
    barMax = item.maxVal;
  } else if (item.type == MENU_ENUM && item.valuePointer != NULL) {
    row3 = item.enumLabels[*(item.valuePointer)];
    showBar = true;
    barValue = *(item.valuePointer);
    barMin = 0;
    barMax = item.enumCount - 1;
  }

  drawSubmenuScreen(item.lineSub1, item.lineSub2, row3, showBar, barValue, barMin, barMax);
}

void drawMenu() {

  if (menuSaveAckActive) {
    oled.clear();
    oled.set1X();
    oled.setCursor(0, 0);
    oled.println("");
    oled.println("  SAVED!");
    return;
  }

  if (pendingYesNo && yesNoSourceIdx >= 0) {
    MenuItem src;
    menuItemLoad(src, yesNoSourceIdx);
    const char* choices = (yesNoSelection == 0) ? "[YES] NO" : " YES [NO]";
    drawSubmenuScreen(src.lineSub1, src.lineSub2, choices, false, 0, 0, 0);
    return;
  }

  if (pendingDemoSub) {
    MenuItem src;
    menuItemLoad(src, menuIndex);
    const char* choices = (demoSubSelection == 0) ? "[NXT] BACK" : " NXT [BACK]";
    drawSubmenuScreen(src.lineSub1, src.lineSub2, choices, false, 0, 0, 0);
    return;
  }

  if (pendingDiagSub) {
    MenuItem src;
    menuItemLoad(src, menuIndex);
    const char* choices = (diagSubSelection == 0) ? "[TEST] BACK" : " TEST [BACK]";
    drawSubmenuScreen(src.lineSub1, src.lineSub2, choices, false, 0, 0, 0);
    return;
  }

  if (currentMenuMode != lastMenuMode) {
    oled.clear();
    lastMenuMode = currentMenuMode;
  }

  oled.setCursor(0, 0); oled.set1X();

  if (currentMenuMode == EDIT) {
    drawMenuEditScreen(menuIndex);
    return;
  }

  // NAVIGATE

  const int VISIBLE = 4;
  int scrollTop = menuIndex - 1;
  if (scrollTop < 0) scrollTop = 0;
  if (scrollTop > MENU_SIZE - VISIBLE) scrollTop = MENU_SIZE - VISIBLE;

  for (int v = 0; v < VISIBLE; v++) {
    int i = scrollTop + v;
    if (i >= MENU_SIZE) break;


    MenuItem navItem;
    menuItemLoad(navItem, i);
    oled.print(menuIndex == i ? ">" : " ");
    if (navItem.lineNav) {
      char navBuf[OLED_MENU_COLS + 1];
      strncpy_P(navBuf, navItem.lineNav, OLED_MENU_COLS);
      navBuf[OLED_MENU_COLS] = '\0';
      oled.print(navBuf);
    }
    oled.clearToEOL(); oled.println("");

  }
}

// =========================================================================
// --- SETUP & LOOP ---
// =========================================================================

void setup() {
  wdt_disable();

  /* Stripy przed Wire/OLED — bufor pikseli na heap (nie w global RAM). */
  for (int i = 0; i < 2; i++) {
    stripArray[i].begin();
    stripArray[i].setBrightness(TEST_MAX_BRIGHT);
    stripArray[i].clear();
    stripArray[i].show();
  }

  setupMenu();
  pinMode(BUTTON_PIN_RIGHT, INPUT_PULLUP);
  pinMode(BUTTON_PIN_LEFT,  INPUT_PULLUP);
  pinMode(BUTTON_PIN_STOP,  INPUT_PULLUP);
  pinMode(BUTTON_PIN_LIGHTS, INPUT_PULLUP);

  vehicleInputsInit();
  bootTime = millis();

  loadSettings();
  syncColors();

  Wire.begin();
  Wire.setClock(400000L);
  oled.begin(&Adafruit128x32, I2C_ADDRESS);
  oled.setFont(Adafruit5x7);
  oled.clear();
  oled.println(F("MUSTANG SYSTEM OK"));
  oled.println(F("Czekam na sygnal..."));

  /* Brak resetu WDT >4 s w jednej iteracji loop() → reset MCU (zawieszka / I2C). */
  wdt_enable(WATCHDOG_TIMEOUT);
}



static const int OLED_INPUT_COLS = 21;

static void appendInputCell(char* row, int& pos, bool active, bool topRow) {
  const bool fill = topRow ? active : !active;
  row[pos++] = '|';
  row[pos++] = fill ? '#' : ' ';
  row[pos++] = fill ? '#' : ' ';
  row[pos++] = '|';
}

static void buildInputIndicatorRow(char* row, bool topRow) {
  static const uint8_t vinMap[4] = { VIN_STOP, VIN_LIGHTS, VIN_LEFT, VIN_RIGHT };
  int pos = 0;
  row[pos++] = ' ';
  for (int i = 0; i < 4; i++) {
    if (i > 0) row[pos++] = ' ';
    appendInputCell(row, pos, vinStable[vinMap[i]], topRow);
  }
  while (pos < OLED_INPUT_COLS) row[pos++] = ' ';
  row[OLED_INPUT_COLS] = '\0';
}

static void drawInputStatusScreen() {
  oled.clear();
  oled.set1X();
  oled.println(F(" STOP POSI LEFT RIGH "));
  oled.println(F("---------------------"));
  char row[OLED_INPUT_COLS + 1];
  buildInputIndicatorRow(row, true);
  oled.println(row);
  buildInputIndicatorRow(row, false);
  oled.println(row);
}

static void updateOLEDInputStatus() {
  static bool lastVin[VIN_COUNT];
  static bool initialized = false;
  bool changed = !initialized;
  for (int i = 0; i < VIN_COUNT; i++) {
    if (vinStable[i] != lastVin[i]) {
      changed = true;
      lastVin[i] = vinStable[i];
    }
  }
  if (!changed) return;
  initialized = true;
  drawInputStatusScreen();
}

void loop() {
  wdt_reset();

  const unsigned long now = millis();
  vehicleInputsUpdate(now);
  bool rawL = vinStable[VIN_LEFT];
  bool rawR = vinStable[VIN_RIGHT];
  bool b = vinStable[VIN_STOP];
  flagLightsOn = vinStable[VIN_LIGHTS];

  if (!(isInMenu && menuSaveAckActive))
    handleMenu();

  if (isInMenu) {
    if (menuSaveAckActive && (long)(now - menuSaveAckEndMs) >= 0) {
      menuSaveAckActive = false;
      oled.clear();
      menuNeedsUpdate = true;
    }
    if (menuNeedsUpdate) {
      drawMenu();
      menuNeedsUpdate = false;
    }

    // Diagnostyka LED ma pierwszeństwo przed podglądem edycji (spójny pełnoekranowy test).
    MenuItem cur;
    menuItemLoad(cur, menuIndex);
    if (diagTestActive) {
      renderLedCheckDiag(now);
    } else if (currentMenuMode == EDIT &&
        (cur.valuePointer == &turnAnimIdx || cur.valuePointer == &turnAnimSpeed ||
         cur.valuePointer == &turnPosUnderlay)) {
      for (int s = 0; s < 2; s++) {
        stripArray[s].clear();
        stripArray[s].setBrightness(255);
        if (flagLightsOn && turnPosUnderlay)
          stripArray[s].fill(scaleRgbBrightness(colorConfig.lightsOn, neoFromPercent(brightLights)));
        turnAnimations[turnAnimIdx].func(s, colorConfig.turn);
        stripArray[s].show();
      }
    } else if (currentMenuMode == EDIT && cur.valuePointer == &posAnimMenuIdx) {
      if (posAnimPreviewLastIdx != posAnimMenuIdx)
        posAnimPreviewRestart(now);
      const bool filling = (posAnimMenuIdx % 2) == 0;
      const int  animIdx = posAnimMenuIdx / 2;
      const unsigned long dur = filling ? posAnimDurationOn(animIdx) : posAnimDurationOff(animIdx);
      uint8_t p = animProgress255(now - posAnimPreviewStartMs, dur);
      for (int s = 0; s < 2; s++) {
        stripArray[s].clear();
        stripArray[s].setBrightness(neoFromPercent(brightLights));
        posAnimations[animIdx].func(s, p, colorConfig.lightsOn, filling);
        stripArray[s].show();
      }
    } else if (demoModeFlag) {
      renderDemoMode();
      for (int i = 0; i < 2; i++) stripArray[i].show();
    }

    return;
  }

  bool l = isTurnActive(rawL, lastLeftPulseTime);
  bool r = isTurnActive(rawR, lastRightPulseTime);

  updateOLEDInputStatus();

  if (b && !prevBrakeInput) brakeStartTime = now;
  prevBrakeInput = b;


  if (!systemReady) {
    if (now - bootTime > STABILIZATION_DELAY) systemReady = true;


    else {
      currentState = IDLE;
      return;
    }


  }

  // --- LOGIKA STANU ---
  VehicleState ns = IDLE;

  if (b || l || r) {
    if (demoModeFlag) demoModeFlag = 0;
    if (l && r)      ns = HAZARD;
    else if (l)      ns = TURN_LEFT;
    else if (r)      ns = TURN_RIGHT;
    else             ns = BRAKING;
  } else if (demoModeFlag) {
    ns = DEMO;
  } else if (!flagLightsOn) {
    ns = (prevLightsOnFlag || currentState == ANIMATING_LIGHTS_OFF) ? ANIMATING_LIGHTS_OFF : IDLE;
  } else {
    if (!prevLightsOnFlag) ns = ANIMATING_LIGHTS_ON;
    else ns = (currentState == ANIMATING_LIGHTS_ON) ? currentState : IDLE;
  }

  if (ns != currentState) {


    for (int i = 0; i < 2; i++) {
      stripArray[i].clear();
      stripArray[i].setBrightness(TEST_MAX_BRIGHT);
    }

    currentState = ns;
    animationStartTime = now;
  }

  // --- RENDEROWANIE ---
  if (currentState == ANIMATING_LIGHTS_ON) {
    unsigned long dur = posAnimDurationOn(posAnimIdx);
    uint8_t p = animProgress255(now - animationStartTime, dur);
    for (int s = 0; s < 2; s++) {
      stripArray[s].setBrightness(neoFromPercent(brightLights));
      stripArray[s].clear();
      posAnimations[posAnimIdx].func(s, p, colorConfig.lightsOn, true);
    }
    if ((now - animationStartTime) >= dur) currentState = IDLE;

  } else if (currentState == ANIMATING_LIGHTS_OFF) {
    unsigned long dur = posAnimDurationOff(posAnimIdx);
    uint8_t p = animProgress255(now - animationStartTime, dur);
    for (int s = 0; s < 2; s++) {
      stripArray[s].setBrightness(neoFromPercent(brightLights));
      stripArray[s].clear();
      posAnimations[posAnimIdx].func(s, p, colorConfig.lightsOn, false);
    }

    if ((now - animationStartTime) >= dur) {
      for (int s = 0; s < 2; s++) stripArray[s].clear();
      currentState = IDLE;
    }


  } else if (currentState == DEMO) {
    renderDemoMode();

  } else {
    for (int i = 0; i < 2; i++) {
      stripArray[i].clear();
      bool turn = (i == STRIP_TURN_RIGHT && r) || (i == STRIP_TURN_LEFT && l) || (currentState == HAZARD);
      if (turn) {

        stripArray[i].setBrightness(255);
        if (flagLightsOn && turnPosUnderlay)
          stripArray[i].fill(scaleRgbBrightness(colorConfig.lightsOn, neoFromPercent(brightLights)));
        turnAnimations[turnAnimIdx].func(i, colorConfig.turn);
      } else if (b) {
        stripArray[i].setBrightness(neoFromPercent(brightStop));
        stripArray[i].fill(getBrakeColor(i, b));
      } else if (flagLightsOn) {
        stripArray[i].setBrightness(neoFromPercent(brightLights));
        stripArray[i].fill(colorConfig.lightsOn);
      }
    }
  }

  for (int i = 0; i < 2; i++) stripArray[i].show();
  prevLightsOnFlag = flagLightsOn;
}
