# Mustang LED — Firmware Simulator

Runs the **real, unmodified** `firmware/mustangLEDTailLights/*.ino`/`*.h` natively
on your PC (via [EpoxyDuino](https://github.com/bxparks/EpoxyDuino)), with hardware
libraries (NeoPixel, OLED, EEPROM, GPIO/interrupts) replaced by mocks. A browser
UI (`index.html`) connects over a local WebSocket to show 3 panels: OLED menu,
car inputs (LIGHTS/STOP/LEFT/RIGHT + rotary encoder), and the LED lamp visualizer.

See `CLAUDE.md`'s "`simulator/` — natywny symulator prawdziwego firmware" section
for the full architecture writeup.

## One-time setup

```bash
sudo apt install build-essential   # gcc, g++, make
git clone --branch v1.6.0 https://github.com/bxparks/EpoxyDuino.git ../EpoxyDuino
```

EpoxyDuino must end up as a **sibling** of `simulator/` (i.e. cloned to the repo
root, not inside `simulator/`) — see the Makefile comment for why.

## Running

```bash
make          # compiles the real .ino (via VPATH into ../firmware/)
make run      # starts the process: WebSocket server on ws://localhost:8787
              # + the firmware's loop()
```

Then open `index.html` in a browser (a plain `file://` open works fine).

## Files

- `Makefile` — EpoxyDuino build config
- `mock_libraries/` — hardware library replacements
- `bridge/` — our WebSocket server + JSON protocol glue code
- `index.html` — the 3-panel browser UI
- `eeprom.bin` (gitignored, created on first `make run`) — persisted Settings,
  same as real EEPROM would be
