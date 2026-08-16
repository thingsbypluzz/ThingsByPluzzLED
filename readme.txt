MUSTANG LED — SYMULATOR FIRMWARE (simulator/)
===============================================

Symulator uruchamia PRAWDZIWY, niezmodyfikowany kod firmware
(firmware/mustangLEDTailLights/mustangLEDTailLights.ino) natywnie na PC,
z podglądem w przeglądarce (3 panele: OLED, wejścia z auta, wizualizator LED).

Pełny opis architektury: patrz sekcja "simulator/ — natywny symulator
prawdziwego firmware" w CLAUDE.md.


JEDNORAZOWY SETUP
-----------------
sudo apt install build-essential   # gcc, g++, make — jeśli jeszcze nie ma

git clone --branch v1.6.0 https://github.com/bxparks/EpoxyDuino.git EpoxyDuino

WAŻNE: powyższe polecenie odpalasz w katalogu głównym repo (ThingsByPluzzLED/),
NIE w simulator/ — EpoxyDuino/ musi leżeć obok simulator/, nie w środku niego.


KOMPILACJA I URUCHOMIENIE (za każdym razem)
--------------------------------------------
cd simulator
make          # kompiluje prawdziwy firmware/mustangLEDTailLights.ino
make run      # startuje proces: serwer WebSocket na ws://localhost:8787
              # + pętla firmware

"make" trzeba powtórzyć za każdym razem, gdy zmienisz kod w firmware/ —
"make run" sam nie przekompilowuje. Proces zostaje w terminalu na pierwszym
planie — zatrzymujesz go Ctrl+C.


OTWARCIE UI
-----------
Otwórz plik simulator/index.html bezpośrednio w przeglądarce (dwuklik, albo
file://.../simulator/index.html) — nie potrzeba serwera HTTP. Strona sama
łączy się do ws://localhost:8787; u góry widać status "połączony"/
"rozłączony".

Jeśli otworzysz index.html zanim odpalisz "make run", strona pokaże
"rozłączony" i będzie próbować co sekundę — wystarczy potem odpalić
symulator, połączy się automatycznie.


CO MOŻNA KLIKNĄĆ
----------------
- LIGHTS_ON / STOP        — zwykłe przełączniki on/off
- LEFT_TURN / RIGHT_TURN  — kliknięcie włącza symulację pulsu z auta
                             (~500ms wł/wył, jak prawdziwy flasher) —
                             firmware sam decyduje kiedy animacja się
                             kończy (parametr turnTimeout)
- CCW / CLICK / CW        — enkoder menu: klik wchodzi w menu,
                             CW/CCW przewija w dół/górę


UWAGI
-----
- EpoxyDuino/ w katalogu głównym repo jest zależnością build-time,
  nieśledzoną w git (.gitignore) — nie commitować.
- simulator/eeprom.bin (tworzony przy pierwszym "make run") to trwałe
  ustawienia, odpowiednik prawdziwego EEPROM — też nieśledzony w git.
- To jedyne miejsce w repo wymagające lokalnego kompilatora C/C++ — reszta
  projektu (visualiser/) zostaje przy zero-build-step przeglądarkowym JS.
