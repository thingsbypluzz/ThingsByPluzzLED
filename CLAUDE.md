# Mustang LED Visualizer — Kontekst Projektu

## Czym jest ten projekt

Aplikacja desktopowa do wizualizacji i testowania animacji LED dla tylnych lamp Forda Mustanga 1965.
Zastępuje fizyczny układ testowy podczas pisania i iterowania kodu animacji — bez potrzeby wgrywania firmware na Arduino za każdym razem.

## Kontekst sprzętowy (fizyczny układ docelowy)

### Architektura układu
- **Mikrokontroler:** Arduino Nano (ATmega328P)
- **Dwie lampy** (lewa / prawa), każda złożona z **2× matrycy 8×8 WS2812B (NeoPixel)**
- **128 diod na lampę, 256 diod łącznie**
- **Układ serpentyny:** fizyczny pasek biegnie wężem przez kolumny — mapowanie koryguje funkcja `generateSerpentineMaps()` w firmware
- **Klosze:** oryginalne czerwone klosze Mustanga — diody świecą przez czerwony filtr

### Sygnały wejściowe (z instalacji samochodowej, przez optoizolator PC847)
| Sygnał       | Opis                                                                 |
|--------------|----------------------------------------------------------------------|
| LIGHTS_ON    | Światła pozycyjne włączone                                           |
| STOP         | Sygnał z czujnika pedału hamulca (dedykowany przewód, niezależny)   |
| LEFT_TURN    | Kierunkowskaz lewy (sygnał przerywany przez flasher ~500ms on/off)  |
| RIGHT_TURN   | Kierunkowskaz prawy (j.w.)                                           |

### Specyfika Mustanga '65
W oryginalnej instalacji STOP i TURN idą tym samym kablem (LEFT/RIGHT świeci ciągłe przy STOP, migające przy kierunku). W tym projekcie problem rozwiązany przez **dedykowany przewód STOP** — Arduino otrzymuje 4 niezależne sygnały.

### Układ matrycy (ważne dla wizualizatora)
```
Lampa lewa i prawa mają identyczną strukturę:
- 2 matryce 8×8 = 128 diod
- Ułożone obok siebie: razem tworzą prostokąt 8 wierszy × 16 kolumn
- Dane lecą jako jeden ciągły pasek NeoPixel (serpentyna)
- Kolumny parzyste: diody idą od góry do dołu (indeks 0..7)
- Kolumny nieparzyste: diody idą od dołu do góry (indeks 7..0)
```

Widok z zewnątrz auta (to co widzi obserwator):
```
[ LEWA LAMPA          ] [ PRAWA LAMPA         ]
[ col0 col1 ... col15 ] [ col0 col1 ... col15 ]
```

---

## Stan aplikacji (czerwiec 2026)

### Zaimplementowane funkcje
1. **Panel podglądu LED** — dwie siatki 8×16 (lewa/prawa lampa), każda dioda to kolorowe kółko z efektem glow
2. **Symulator sygnałów** — przyciski: LIGHTS_ON, STOP, LEFT_TURN, RIGHT_TURN; kierunkowskazy symulują flasher (~500ms)
3. **Symulator state machine** — IDLE, TURN_L/R, HAZARD, BRAKING, ANIM_ON/OFF (identyczna logika co firmware)
4. **Edytor kodu animacji** — textarea z JS-owym kodem ciała funkcji; Apply (lub Ctrl+Enter) re-kompiluje przez `eval` i podmienia funkcję na żywo
5. **Panel parametrów per-animacja** — suwaki dla każdej animacji (np. Wave Scale, Head Width, Fill Frac); zmiany działają natychmiast bez recompile (parametry `p.xxx` przekazywane przy każdej klatce)
6. **Edytor kolorów i jasności** — osobne color pickery + suwaki dla Turn, Stop, Lights
7. **Parametry F1 Stop** — konfigurowalne: liczba błysków, czas on/off
8. **Podkład pozycyjnych** — toggle Underlay (pozycyjne pod animacją kierunkowskazów)
9. **Kontrola prędkości animacji** — suwak turnAnimSpeed (200–2000ms)

### Funkcje na później
- Zapis edytowanej animacji do osobnego pliku `.js` w `visualiser/` + ładowanie przy starcie
- Dodawanie nowych animacji z poziomu UI
- Połączenie przez Serial USB z fizycznym Arduino
- Eksport GIF/wideo animacji

---

## Stack technologiczny

**MVP: Pojedynczy plik `animation_preview.html` + vanilla JavaScript + Canvas**
- Zero zależności, zero build step, zero konfiguracji
- Hostowany na GitHub Pages — dostępny z iPhone pod stałym linkiem
- W przyszłości można opakować w Electron dla dostępu do Serial USB

Nie używaj frameworków (React, Vue itp.) na etapie MVP — niepotrzebny overhead.
Jeśli projekt urośnie, migracja jest prosta.

---

## `simulator/` — natywny symulator prawdziwego firmware

### Czym to jest i czym różni się od `visualiser/`

`visualiser/animation_preview.html` i `visualiser/menu_simulator.html` to ręcznie napisane porty JS logiki firmware (animacje LED, menu OLED) — zero współdzielonego kodu między nimi, każda zmiana w `firmware/*.ino` wymaga ręcznego przepisania jej w JS w obu miejscach.

`simulator/` eliminuje to ręczne portowanie: kompiluje i uruchamia **prawdziwy, niezmodyfikowany kod `firmware/mustangLEDTailLights/*.ino`/`*.h` natywnie na PC** (przez [EpoxyDuino](https://github.com/bxparks/EpoxyDuino)), mockując tylko warstwę sprzętową (NeoPixel, OLED, EEPROM, GPIO/przerwania). Ma 3 panele: OLED menu, wejścia z auta (LIGHTS/STOP/LEFT/RIGHT + enkoder), wizualizator LED lewej/prawej lampy — połączone z natywnym procesem przez lokalny WebSocket (`ws://localhost:8787`).

**Kluczowa zasada:** mocki w `simulator/mock_libraries/` aktualizuje się tylko wtedy, gdy zmienia się *powierzchnia API* używanych bibliotek Arduino (np. firmware zaczyna wołać nową metodę `Adafruit_NeoPixel`) — **nie** przy zwykłej zmianie logiki animacji/menu w firmware, bo ta logika i tak jest uruchamiana jako prawdziwy, świeżo skompilowany kod. To jest cały sens istnienia tego narzędzia w kontraście do `visualiser/`.

`firmware/` pozostaje całkowicie nietknięte — brak jakiegokolwiek pliku budowania w środku. `simulator/Makefile` sięga do niego przez `VPATH` z zewnątrz.

### Toolchain (pierwszy raz w tym repo)

To jedyne miejsce w repo wymagające lokalnego kompilatora C/C++ (`gcc`/`g++`/`make`) — reszta projektu (`visualiser/`) świadomie zostaje przy zero-build-step przeglądarkowym JS. Wymóg toolchaina jest ograniczony wyłącznie do `simulator/`.

Jednorazowy setup:
```bash
sudo apt install build-essential   # gcc, g++, make
git clone --branch v1.6.0 https://github.com/bxparks/EpoxyDuino.git EpoxyDuino
```
**Ważne:** EpoxyDuino musi być sklonowane jako SIBLING `simulator/` (czyli bezpośrednio w katalogu repo, obok `simulator/`), nie zagnieżdżone w środku — `EpoxyDuino.mk` rekurencyjnie zbiera pliki źródłowe do 3 poziomów w głąb katalogu builda, więc zagnieżdżenie powoduje podwójną kompilację jego własnych plików core i błąd linkera "multiple definition". Repo root ma `.gitignore` z wpisem `/EpoxyDuino/`.

### Uruchamianie

```bash
cd simulator
make          # kompiluje prawdziwy .ino (przez VPATH) niezmieniony
make run      # startuje proces (WebSocket server + pętla firmware)
# otwórz simulator/index.html w przeglądarce
```

### Architektura

- `simulator/mock_libraries/` — zamienniki bibliotek sprzętowych: `Adafruit_NeoPixel` (bufor pikseli per strip), `SSD1306Ascii`/`SSD1306AsciiWire` (siatka tekstowa 4×21, firmware używa tylko API tekstowego, nigdy pixel-level), `EEPROM` (2-liniowy shim na gotową plikową implementację EpoxyDuino `EpoxyEepromAvr`), `AvrCoreShim` (redirect `avr/pgmspace.h` → wersja EpoxyDuino + no-op `avr/wdt.h`), `EpoxyMockInterrupt` (implementacja `attachInterrupt`/`digitalPinToInterrupt`, których EpoxyDuino nie dostarcza — potrzebne dla enkodera menu).
- `simulator/bridge/` — nasz kod: `websocket.cpp` (minimalny serwer WS, single-client, RFC 6455 — bez TLS/kompresji, wystarczające dla lokalnego dev-tool), `sha1.cpp` (do handshake'u WS), `transport.cpp` (buduje JSON, dispatch wiadomości przychodzących na `mockSetPin()`).
- **Wątkowość:** sieć działa na osobnym wątku, ale cały dostęp do stanu pinów (`mockSetPin()`/wywołania ISR) dzieje się wyłącznie na wątku głównym firmware, przez heartbeat wpięty w `wdt_reset()` (jedyne miejsce wykonywane bezwarunkowo co każdą iterację `loop()`). Wątek sieciowy tylko wrzuca wiadomości do kolejki. To świadome ograniczenie — nie "upraszczać" przez wołanie `mockSetPin()` bezpośrednio z wątku sieciowego.
- **Global-init pułapka:** stan serwera WS (`inboundQueue`/`outboundQueue`/`mutex`) musi żyć jako function-local static (Meyers singleton), nie zwykły globalny obiekt namespace-scope — firmware's globalny `oled` (`SSD1306AsciiWire`) woła `clear()`→`sendText()` z **własnego konstruktora w czasie static-init**, a kolejność inicjalizacji globalnych obiektów między różnymi plikami `.cpp` jest w C++ nieokreślona. Zwykły `std::mutex`/`std::deque` jako namespace-scope global segfaultuje, jeśli `oled` zainicjalizuje się pierwszy.
- Enkoder: kierunek CW/CCW zweryfikowany empirycznie (wysyłanie sekwencji zmian pinów CLK/DT do prawdziwego, skompilowanego `readEncoder()` i obserwacja kursora menu na OLED) — `cw` przesuwa menu w dół, `ccw` w górę, konsekwentnie.
- **Mapowanie pikseli w przeglądarce musi uwzględniać `remapStripIndex()`:** firmware pisze piksele w NeoPixel pod już-przesuniętymi indeksami fizycznymi (kompensacja wadliwych diod, patrz `remapStripIndex()`/`FAULTY_LED_*_PGM` w `mustangLEDTailLights.ino` ok. linii 585-621) — bufor, który dostajemy przez WebSocket, jest w tym przesuniętym porządku. `simulator/index.html`'s `getMappedPixel()` musi więc robić ten sam remap (nie tylko "idealną" formułę col/row→indeks jak w `visualiser/`), inaczej wszystko od wadliwej diody wzwyż wyświetla się przesunięte o jedno miejsce. Tabela wadliwych diod żyje w osobnym pliku `simulator/faulty_leds.js` (celowo, żeby użytkownik edytował usterki w jednym, łatwo namierzalnym miejscu) — **synchronizuj ręcznie z `FAULTY_LED_RIGHT_PGM`/`FAULTY_LED_LEFT_PGM` w firmware**, to jedyny punkt ręcznej duplikacji w całym `simulator/` (świadomy wyjątek od zasady "zero ręcznego portowania" — tabela to 1-2 liczby, zmienia się rzadko, inny kaliber niż logika animacji).
- Kolejność lamp w UI: `visualiser/`'s konwencja to widok z zewnątrz auta — LEWA lampa po lewej stronie ekranu, PRAWA po prawej (`<div id="cvLeft">` przed `<div id="cvRight">` w DOM).

### Protokół WebSocket

JSON, ramki tekstowe. Wychodzące: `{"type":"hello",...}` (raz po połączeniu), `{"type":"frame","strip":0|1,"pixels":[r,g,b,...]}` (z `NeoPixel.show()`, throttlowane ~60Hz), `{"type":"oled","rows":[...]}` (4×21 znaków, z każdą zmianą bufora OLED). Przychodzące: `{"type":"input","pin":"LIGHTS_ON"|"STOP"|"LEFT_TURN"|"RIGHT_TURN","value":bool}`, `{"type":"encoder","event":"cw"|"ccw"|"click"|"release"}`.

---

## Kluczowe struktury danych z firmware (referencja)

### Wersja firmware: v8.3 (mustangLEDTailLights.ino)

### Układ fizyczny matrycy
```
Każda lampa = 2× matryca 8×8 WS2812B = 128 diod = jeden ciągły pasek NeoPixel
Logiczny widok: 16 kolumn × 8 wierszy

Blok 0 (kolumny 0–7):  indeksy NeoPixel 0–63
Blok 1 (kolumny 8–15): indeksy NeoPixel 64–127

Serpentyna (row-major, blok po bloku):
  - kolumny parzyste (0,2,4...):  wiersz 0→7 (góra→dół)
  - kolumny nieparzyste (1,3,5...): wiersz 7→0 (dół→góra)

UWAGA: lewa lampa ma lustrzane mapowanie względem prawej!
```

### Kolory i jasność
```cpp
struct LampColors {
  uint32_t turn;      // kolor kierunkowskazów (domyślnie 0xFF5500 = pomarańczowy)
  uint32_t stop;      // kolor STOP           (domyślnie 0xFFFFFF = biały)
  uint32_t lightsOn;  // kolor pozycyjnych    (domyślnie 0x400000 = ciemna czerwień)
};
LampColors colorConfig;  // jedna wspólna konfiguracja dla obu lamp

// Jasność: EEPROM przechowuje 0–100% (skala percepcyjna γ=2.2)
// Funkcja konwersji: neoFromPercent(int p) → uint8_t 0–255
// Domyślne jasności: stop=30%, turn=30%, lights=25%

// Paleta kolorów (enum):
// 0: RED    0xFF0000
// 1: ORANGE 0xFF5500  ← domyślny TURN
// 2: WHITE  0xFFFFFF  ← domyślny STOP
// 3: YELLOW 0xFFAA00
```

### Stany systemu (state machine)
```
IDLE              → świeci tylko pozycyjne (jeśli LIGHTS_ON)
TURN_LEFT         → animacja lewej lampy
TURN_RIGHT        → animacja prawej lampy
HAZARD            → animacja obu lamp jednocześnie
BRAKING           → STOP (F1 flash + stałe)
DEMO              → tryb demo (z menu)
ANIMATING_LIGHTS_ON  → animacja wejścia świateł (czas zależny od posAnimIdx, patrz niżej — domyślnie 1500ms)
ANIMATING_LIGHTS_OFF → animacja wyjścia świateł (czas zależny od posAnimIdx, patrz niżej — domyślnie 600ms)
```

### Ekran główny OLED (poza menu)
Od v7.1 ekran główny (poza nawigacją menu) nie pokazuje już tekstu statusu state machine (np. dawne "LEWY <<", "STOP", "POZYCYJNE"). Zamiast tego pokazuje siatkę toggle-bar z aktualnym stanem 4 wejść — STOP / POSI (LIGHTS_ON) / LEFT / RIGH — aktualizowaną w czasie rzeczywistym niezależnie od state machine (`drawInputStatusScreen()` / `updateOLEDInputStatus()`, odświeżanie tylko przy zmianie stanu wejść).

### Zarejestrowane animacje kierunkowskazów (turnAnimIdx)
```
0: Ripple                renderRipple()           ← domyślna
1: Star Fill Pulse       renderStarFillPulse()
2: Sequence              renderSequence()
3: Seq Pulse             renderSeqPulse()
4: Continuous Organic    renderContinuousOrganicTurn()
5: Continuous Organic 2  renderContinuousOrganicTurn2()
6: Half Alternate        renderHalfAlternateTurn()
7: Column Fill Pulse     renderColumnFillPulse()
8: Column Wipe           renderColumnWipe()
```
Wszystkie animacje mają sygnaturę: `void func(int stripIdx, uint32_t color)`
Globalny parametr czasu: `turnAnimSpeed` (domyślnie 900ms, krok edycji w menu: 100ms)

### Zarejestrowane animacje pozycyjne (posAnimIdx) — LIGHTS ON/OFF
```
0: Organic   renderOrganicTurn()   durationOn=1500ms  durationOff=600ms   ← domyślna
1: Zipper    renderPosZipper()     durationOn=1500ms  durationOff=1000ms
2: Wipe      renderPosWipe()       durationOn=durationOff=1300ms (POS_WIPE_MS_TOTAL: mid 500 + edge 800)
```
Wszystkie animacje mają sygnaturę: `void func(int stripIdx, uint8_t progress255, uint32_t color, bool filling)`.
Odtwarzane w stanach `ANIMATING_LIGHTS_ON`/`ANIMATING_LIGHTS_OFF` — czas trwania i przebieg zależą od wybranej `posAnimIdx` (już nie stałe 1500ms/600ms jak w starszych wersjach).
Menu: pozycja "POSITION ANIMATION" (enum 6 wartości: ORGANIC ON/OFF, ZIPPER ON/OFF, WIPE ON/OFF) z live-preview animacji na OLED podczas edycji.
Nowe pole EEPROM: `Settings.posAnimIdx` (dodane wraz z `SETTINGS_MAGIC 0xAC`; migracja ze starszego magic `0xAB` ustawia domyślnie 0/ORGANIC).

### Logika kierunkowskazu (ważne dla symulatora)
```
Sygnał LEFT/RIGHT z auta jest przerywany przez flasher (~500ms on/off).
Firmware filtruje ten sygnał przez isTurnActive() z timeoutem turnTimeout (domyślnie 600ms).
W wizualizatorze symuluj to jako przycisk który automatycznie pulsuje co ~500ms.
```

### Efekt F1 Stop
```
Po wciśnięciu hamulca: 3× błysk (50ms on / 50ms off) pełną jasnością (255),
następnie stałe świecenie z jasnością brightStop%.
Konfigurowalne: stopBlinkNumber=3, stopBlinkDuration=50ms, stopGap=50ms
```

### Podkład pozycyjnych pod TURN (turnPosUnderlay)
```
Gdy LIGHTS_ON=true i aktywny kierunkowskaz:
  strip.fill(lightsOn @ brightLights%)   ← najpierw pozycyjne
  turnAnim.func(strip, turn)             ← animacja na wierzch
```

### Piksele — format koloru
```
NeoPixel: 0xRRGGBB (32-bit uint32_t)
Skalowanie jasności: scaleRgbBrightness(color, neo_0_255)
```

### Skala "heat" w animacjach — fixed-point od v8.0
Od v8.0 firmware nie liczy już jasności/"heat" animacji we `float` — wszystko jest w fixed-point `uint8_t`/`uint16_t`, skala **0–255** (wcześniej `float 0.0–1.0`). Nowy plik `mustang_lut.h` dostarcza helpery zastępujące funkcje z `<math.h>`: `sinLut256()`/`sinLutSigned()` (LUT sinusa zamiast `sin()`), `isqrt16()` (całkowity pierwiastek zamiast `sqrt()`), `mul255()`, `easeOut255()`, `animPhase256()`, `animProgress255()`, `smoothFalloff255()` — powód: AVR (ATmega328P) nie ma FPU, `float` był kosztowny pod względem czasu i pamięci flash.
**Ważne przy przenoszeniu nowych animacji firmware do wizualizatora:** `visualiser/animation_preview.html` może zostać przy `float 0–1` w JS (silnik ma FPU, wydajność nie jest problemem) — ale stałe i proporcje w nowym kodzie firmware są wyrażone w skali 0–255, więc przy portowaniu dziel przez 255, nie zakładaj tych samych magicznych liczb co w starym kodzie float (np. `0.7f` w kolumnowym wypełnieniu to teraz `178` w skali 0–255).

---

## Deployment — GitHub Pages

### Struktura repozytorium
```
ThingsByPluzzLED/          ← publiczne repo na GitHubie
├── CLAUDE.md
├── CHANGELOG.md             ← historia zmian firmware i wizualizatora
├── firmware/
│   └── mustangLEDTailLights/     ← nazwa folderu = nazwa .ino (wymóg Arduino IDE)
│       ├── mustangLEDTailLights.ino  ← firmware v8.3
│       ├── mustang_settings.h
│       ├── mustang_perceptual.h
│       └── mustang_lut.h
└── visualiser/
    └── animation_preview.html    ← cała aplikacja (jeden plik HTML+JS)
```

### Repo
- GitHub: https://github.com/thingsbypluzz/ThingsByPluzzLED
- GitHub Pages URL (po włączeniu): https://thingsbypluzz.github.io/ThingsByPluzzLED/

### Konfiguracja GitHub Pages (jednorazowo)
1. Wejdź na github.com/thingsbypluzz/ThingsByPluzzLED → Settings → Pages
2. Source: `Deploy from branch` → branch `main`, folder `/ (root)`
3. Zapisz — strona będzie dostępna pod adresem powyżej w ciągu ~1 minuty

### Workflow przy każdej zmianie
```bash
git add visualiser/animation_preview.html
git commit -m "opis zmiany"
git push
# GitHub Pages automatycznie aktualizuje stronę w ciągu ~1 minuty
```

### Pierwsze uruchomienie (jednorazowa konfiguracja)
```bash
git init
git remote add origin https://github.com/thingsbypluzz/ThingsByPluzzLED.git
git branch -M main
git push -u origin main
```
Następnie włącz GitHub Pages w ustawieniach repo (jak wyżej).

---

## Instrukcje dla Claude Code

### Architektura edytora kodu (ważne przy dalszej pracy)

Animacje w `visualiser/animation_preview.html` są przechowywane jako stringi z ciałem funkcji JS (`ANIM_SOURCES_DEFAULT[]`).
Sygnatura każdej funkcji: `(buf, sIdx, color, now, p)` gdzie:
- `buf` — Uint8Array pikseli lampy
- `sIdx` — indeks paska (0=prawa, 1=lewa)
- `color` — 0xRRGGBB kolor (np. `colorConfig.turn`)
- `now` — timestamp w ms (jak `millis()` w firmware)
- `p` — obiekt parametrów animacji (`animParamVals[idx]`)

**Dostępne globale w kodzie animacji** (eval działa w bieżącym scope):
```
state.turnAnimSpeed, state.brightTurn, colorConfig.turn/stop/lightsOn
TURN_COLS, TURN_ROWS, TURN_CENTER_X, TURN_CENTER_Y, TURN_MAX_DIST
turnLedRGB(rM,gM,bM,heat), lightsLedRGB(), setLed(buf,sIdx,c,r,rv,gv,bv)
neoFromPercent(pct), scaleRgb(color,bright)
```

**Uwaga:** Używamy `eval(...)` bezpośrednio (nie Web Worker) — aplikacja hostowana na zaufanym GitHub Pages, edytor jest narzędziem dewelopera. Upraszcza architekturę i daje dostęp do lokalnego scope.

### Zasady kodowania
- Kod animacji w firmware używa **nieblokującej pętli loop()** — żadnych `delay()`, tylko liczniki czasu (`millis()`)
- Wizualizator odwzorowuje tę samą logikę — `requestAnimationFrame` z `now` (timestamp) jako odpowiednik `millis()`
- Mapowanie `getMappedPixel(stripIdx, col, row)` MUSI być identyczne jak w firmware — lewa lampa lustrzana
- Kolory NeoPixel są w formacie 0xRRGGBB (32-bit uint)

### Czego unikać
- Nie upraszczać mapowania `getMappedPixel` — błędy spowodują że animacje będą wyglądać inaczej niż w aucie
- Nie blokować głównego wątku renderowania
- Parametry animacji przekazywać przez obiekt `p` (nie hardkodować) — to pozwala na suwaki bez recompile

### Changelog
Historia zmian firmware i wizualizatora jest w osobnym pliku **`CHANGELOG.md`** (root repo), nie tutaj.
Przy każdej aktualizacji wersji firmware lub istotnej zmianie w wizualizatorze dopisz wpis do `CHANGELOG.md`.

---

## Pliki projektu na Google Drive

Folder: `LED_TailLights` (Google Drive, właściciel: pluzztezeusz@gmail.com)
- `Mustang LED - podsumowanie` — główny raport projektu z firmware i historią decyzji
- `Opis schematu` — schemat elektryczny i lista połączeń
- `Mustang LED - Stan Faktyczny Projektu` — aktualny stan projektu (czerwiec 2026)
- Arkusz kalkulacyjny — lista zakupów komponentów

## Pliki projektu

```
ThingsByPluzzLED/
├── firmware/
│   └── mustangLEDTailLights/         ← nazwa folderu = nazwa .ino (wymóg Arduino IDE)
│       ├── mustangLEDTailLights.ino  ← główny plik firmware v8.3
│       ├── mustang_settings.h        ← struktura Settings + EEPROM defaults
│       ├── mustang_perceptual.h      ← konwersja jasności % → NeoPixel (γ=2.2)
│       └── mustang_lut.h             ← LUT sinusa + fixed-point helpery (v8.0+)
├── visualiser/
│   └── animation_preview.html    ← wizualizator (gotowy, single-file)
├── simulator/                     ← natywny symulator prawdziwego firmware (EpoxyDuino + WebSocket + UI)
│   ├── Makefile
│   ├── mock_libraries/            ← zamienniki NeoPixel/OLED/EEPROM/GPIO
│   ├── bridge/                    ← WebSocket server + JSON protokół
│   └── index.html                 ← UI: panel OLED, wejść z auta, wizualizator LED
├── CLAUDE.md
└── CHANGELOG.md                  ← historia zmian firmware i wizualizatora
```

Przy zmianach w wizualizatorze czytaj firmware jako źródło prawdy — szczególnie funkcje animacji i `getMappedPixel`.

---

*Projekt: DIY tylne lampy LED, Ford Mustang 1965. Właściciel: pluzztezeusz@gmail.com*
