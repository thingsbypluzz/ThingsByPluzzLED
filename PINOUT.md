# Mustang LED — Mapowanie pinów Arduino Nano

Źródło: `firmware/mustangLEDTailLights/mustangLEDTailLights.ino` (v8.3), sekcja `--- PINY ---` (linie 24–39) i `--- PINY ENKODERA ---`.

## Wejścia sygnałowe z instalacji samochodowej (przez optoizolator PC847)

Wszystkie 4 wejścia skonfigurowane jako `INPUT_PULLUP` — **aktywne w stanie LOW** (optoizolator zwiera pin do GND, gdy sygnał z auta jest obecny). Odczyt debounce'owany programowo (`INPUT_DEBOUNCE_MS = 20`).

| Sygnał z auta | Stała w firmware      | Pin Arduino Nano | Stan aktywny | Opis |
|----------------|------------------------|:---:|:---:|------|
| Kierunkowskaz LEWY  | `BUTTON_PIN_LEFT`   | **D12** | LOW | Migający sygnał z flashera (~500ms on/off), filtrowany przez `isTurnActive()` |
| Kierunkowskaz PRAWY | `BUTTON_PIN_RIGHT`  | **D11** | LOW | j.w., prawa strona |
| STOP (hamulec)      | `BUTTON_PIN_STOP`   | **D7**  | LOW | Dedykowany przewód z czujnika pedału hamulca (niezależny od TURN — patrz specyfika '65 w CLAUDE.md) |
| Światła pozycyjne (LIGHTS_ON) | `BUTTON_PIN_LIGHTS` | **D10** | LOW | Światła pozycyjne włączone |

```cpp
static const uint8_t VIN_PINS[VIN_COUNT] = {
  BUTTON_PIN_LEFT, BUTTON_PIN_RIGHT, BUTTON_PIN_STOP, BUTTON_PIN_LIGHTS
};
```

## Wyjścia — paski LED (NeoPixel / WS2812B)

| Lampa | Stała w firmware | Pin Arduino Nano | Liczba diod |
|---|---|:---:|:---:|
| Lampa PRAWA (`STRIP_TURN_RIGHT` = strip 0) | `STRIP_PIN_TURN_RIGHT` | **D8** | 128 (2× matryca 8×8) |
| Lampa LEWA (`STRIP_TURN_LEFT` = strip 1)   | `STRIP_PIN_TURN_LEFT`  | **D6** | 128 (2× matryca 8×8) |

## Enkoder menu (obsługa OLED, na płycie sterownika — nie sygnał z auta)

| Sygnał | Stała | Pin | Tryb |
|---|---|:---:|---|
| CLK | `ENC_CLK` | **D2** | `INPUT_PULLUP`, interrupt `CHANGE` (`attachInterrupt`) |
| DT  | `ENC_DT`  | **D3** | `INPUT_PULLUP` |
| SW (przycisk) | `ENC_SW` | **D5** | `INPUT_PULLUP`, odczyt w pętli głównej z debounce 300ms |

## Wyświetlacz OLED (I2C)

| Sygnał | Pin Arduino Nano | Uwagi |
|---|:---:|---|
| SDA | **A4** | standardowy I2C Arduino Nano (nie zdefiniowany jako `#define` w kodzie — sterowany przez bibliotekę `Wire`) |
| SCL | **A5** | j.w. |
| Adres I2C | — | `0x3C` (`I2C_ADDRESS`) |

## Schemat blokowy

```
                    ┌─────────────────────────┐
  Auto ──PC847──►D12│  LEFT_TURN              │
  Auto ──PC847──►D11│  RIGHT_TURN             │
  Auto ──PC847──► D7│  STOP                   │  Arduino Nano
  Auto ──PC847──►D10│  LIGHTS_ON              │  (ATmega328P)
                    │                         │
  Enkoder CLK ──► D2│  (menu, interrupt)      │
  Enkoder DT  ──► D3│  (menu)                 │
  Enkoder SW  ──► D5│  (menu, klik)           │
                    │                         │
                  D6│──► Lampa LEWA  (128 LED)│
                  D8│──► Lampa PRAWA (128 LED)│
                    │                         │
                 A4/A5│──► OLED (I2C, 0x3C)   │
                    └─────────────────────────┘
```

## Uwagi

- Wszystkie 4 wejścia z auta korzystają z wewnętrznego pull-upa (`INPUT_PULLUP`) — brak potrzeby zewnętrznych rezystorów podciągających.
- Piny D0/D1 (RX/TX) pozostają wolne — brak użycia UART w firmware.
- Odwzorowanie tych samych pinów w symulatorze: `simulator/mock_libraries/` mockuje warstwę GPIO/przerwań (`EpoxyMockInterrupt`) — logika `vehicleInputsUpdate()`/debounce jest tym samym, niezmodyfikowanym kodem co w firmware.
