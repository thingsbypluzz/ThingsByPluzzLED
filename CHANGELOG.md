# Changelog

Historia zmian projektu Mustang LED Tail Lights. Dwie ścieżki, bo firmware i wizualizator
bywają aktualizowane niezależnie (firmware czasem edytowany poza tym repo/narzędziem).

## Firmware (`firmware/mustangLEDTailLights/mustangLEDTailLights.ino`)

- **v8.3** — POSITION: ZIPPER (stały stagger startów, rosnący czas wypełnienia kolumn)
- **v8.2** — Poprawiono animacje pozycji
- **v8.1** — Poprawiono animacje kierunków
- **v8.0** — Zmieniono wszystkie skale animacji → `uint8_t` fixed-point (bez `float`); nowy `mustang_lut.h` (LUT sinusa, `isqrt16`, `mul255`, `easeOut255` itd.) — AVR nie ma FPU
- **v7.1** — Ekran główny OLED: siatka toggle-bar stanu wejść (STOP/POSI/LEFT/RIGH) zamiast tekstu statusu
- **v7.0** — POSITION ANIMATION: ORGANIC / ZIPPER / WIPE dla LIGHTS ON/OFF, osobne czasy ON/OFF per animacja; nowe pole EEPROM `posAnimIdx`; `SETTINGS_MAGIC` 0xAB→0xAC
- **v6.24** — Wadliwe LED: osobna tabela PROGMEM na lampę lewą i prawą
- **v6.23** — Tabela wadliwych LED (PROGMEM): pominięcie + przesunięcie indeksów fizycznych
- **v6.22** — Krok 2: mapa 2×8×8 (blok0=0–63 wewn., blok1=64–127); row-major; lewa lustrzana
- **v6.21** — Krok 1: 128 LED/pin (2× blok 64); TURN_COLS 16
- **v6.20** — Etykiety configMenu w PROGMEM (osobne stringi); OLED czyta strncpy_P
- **v6.19** — updateOLED + F() (flash); NeoPixel→begin() (heap, nie BSS)
- **v6.18** — 2× osobny bufor statyczny (nie współdzielony); beginStatic bez cichego fail
- **v6.17** — 1× bufor NeoPixel (render+show/strip); configMenu w PROGMEM; colorConfig×1
- **v6.16** — Bufory NeoPixel statyczne (BSS, bez malloc); mapa inline (−192 B RAM)
- **v6.15** — Układ 12×8 (96 LED/pin); TURN_COLS 8→12
- **v6.14** — Cofnięto statyczne bufory NeoPixel (korupcja RAM); stripy→begin() na starcie setup
- **v6.13** — Statyczne bufory NeoPixel (bez malloc); stripy przed OLED; poprawiony boot-check
- **v6.12** — 8×8/pin: pełne pętle TURN_COLS; mapa row-major; boot-check stripów + RAM na OLED
- **v6.11** — Układ 16×8 (2× matryca 8×8, 128 LED/pin); mapa row-major
- **v6.10** — Menu CHECK LED: podmenu TEST/BACK; sekwencja R-G-B-W × kolumna × lewa/prawa

## Symulator (`simulator/`)

- **2026-08-16** — Dodano `simulator/` — natywny build prawdziwego, niezmodyfikowanego firmware przez [EpoxyDuino](https://github.com/bxparks/EpoxyDuino) (mockowane biblioteki: `Adafruit_NeoPixel`, `SSD1306Ascii`, `EEPROM`, GPIO/przerwania) + lokalny WebSocket server (`bridge/`) + przeglądarkowy UI (`index.html`, 3 panele: OLED, wejścia z auta, wizualizator LED, reużywa kod renderowania z `visualiser/`). Eliminuje ręczne portowanie logiki firmware do JS przy każdej zmianie — patrz `CLAUDE.md`.
- **2026-08-16** — Poprawki po pierwszym teście użytkownika: (1) zamienione miejscami lampy w UI (lewa/prawa były odwrócone względem konwencji z `visualiser/`); (2) `getMappedPixel()` w `index.html` nie uwzględniał `remapStripIndex()`/wadliwych diod, przez co animacje na prawej lampie były przesunięte od diody #31 wzwyż — dodano port tej logiki + osobny plik `simulator/faulty_leds.js` na tabelę wadliwych diod (edytowalny niezależnie od reszty UI, do ręcznej synchronizacji z `FAULTY_LED_*_PGM` w firmware).

## Wizualizator / repo

- **2026-07-04** — Firmware zaktualizowany do v8.3 poza tym repo (dostarczony przez usera), zsynchronizowano `CLAUDE.md` i `visualiser/` krok po kroku z weryfikacją wizualną po każdej animacji, na końcu zacommitowano też firmware. Sketch przeniesiony do `firmware/mustangLEDTailLights/` (wymóg Arduino IDE: folder = nazwa .ino). `visualiser/index.html` przemianowany na `visualiser/animation_preview.html`.
- **2026-06-29 (ok.)** — Dodano symulator menu OLED (`visualiser/menu_simulator.html`) na bazie firmware v6.24
- Dodano zapis/odczyt animacji: localStorage, export/import JSON
- Dodano edytor kodu na żywo i suwaki parametrów per-animacja w wizualizatorze
- Dodano wizualizator LED (lustrzana lampa lewa, przełącznik Stop, bez filtra czerwieni)
