# Compiles the REAL, unmodified firmware/mustangLEDTailLights/*.ino + headers
# natively via EpoxyDuino, with hardware libraries replaced by mock_libraries/
# (see CLAUDE.md "simulator/" section for the full explanation).
#
# One-time setup (EpoxyDuino must be a SIBLING of simulator/, not nested
# inside it - EpoxyDuino.mk's own source-file wildcard recurses 3 levels
# into the build directory, so nesting it here causes its own core files
# to be compiled twice and fail to link with "multiple definition" errors):
#   git clone --branch v1.6.0 https://github.com/bxparks/EpoxyDuino.git ../EpoxyDuino
#
# Usage:
#   make          # builds mustangLEDTailLights.out
#   make run      # runs it (stdin-driven pin/encoder injection, stage 1-3)
#   make clean

APP_NAME := mustangLEDTailLights
VPATH := ../firmware/mustangLEDTailLights

MOCK_DIR := $(CURDIR)/mock_libraries

# EpoxyEepromAvr is EpoxyDuino's own bundled library (file-persisted EEPROM
# emulation); found automatically since ARDUINO_LIBS is always searched
# against EpoxyDuino's libraries/ dir. Our EEPROM.h shim (in mock_libraries/)
# just aliases it under the name firmware expects.
ARDUINO_LIBS := EpoxyEepromAvr

EXTRA_CPPFLAGS := \
	-I$(MOCK_DIR)/AvrCoreShim \
	-I$(MOCK_DIR)/EpoxyMockInterrupt \
	-I$(MOCK_DIR)/Adafruit_NeoPixel \
	-I$(MOCK_DIR)/SSD1306Ascii \
	-I$(MOCK_DIR)/EEPROM \
	-include $(MOCK_DIR)/EpoxyMockInterrupt/EpoxyMockInterrupt.h

LDFLAGS += -lpthread

include ../EpoxyDuino/EpoxyDuino.mk

# Overrides EpoxyDuino.mk's default `run` target to set the EEPROM
# persistence file path (keeps it inside simulator/, gitignored).
run: $(APP_NAME).out
	EPOXY_EEPROM_DATA=$(CURDIR)/eeprom.bin ./$(APP_NAME).out
