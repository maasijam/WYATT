# WYATT - dada (drum machine)
#
# Requires the WYATT repository (with libDaisy and DaisySP as submodules).
# Default: this folder lives in WYATT/Examples/dada
# Otherwise pass it when building, e.g.:  make WYATT_DIR=../WYATT

TARGET = dada

WYATT_DIR ?= ../..

APP_TYPE = BOOT_SRAM
LDSCRIPT = daisy.lds

CPP_STANDARD = -std=gnu++17

LIBDAISY_DIR = $(WYATT_DIR)/libDaisy
DAISYSP_DIR  = $(WYATT_DIR)/DaisySP

C_INCLUDES += -I. -I$(WYATT_DIR)

OPT = -O2

LDFLAGS += -Wl,--no-warn-rwx-segments

C_SOURCES = oled_font_9x14.c

CPP_SOURCES = \
	main.cpp \
	app.cpp \
	params.cpp \
	sounds.cpp \
	voice.cpp \
	fx.cpp \
	pattern.cpp \
	sequencer.cpp \
	generator.cpp \
	dice.cpp \
	sample_io.cpp \
	ui.cpp \
	widgets.cpp \
	cv.cpp \
	follower.cpp \
	preset.cpp \
	midi_map.cpp \
	syscalls.cpp \
	$(WYATT_DIR)/daisy_wyatt.cpp \
	$(WYATT_DIR)/libDaisyCustom/encoderNoSwitch.cpp \
	$(WYATT_DIR)/Tft/dma2d.cpp \
	$(WYATT_DIR)/Tft/ili9341_ui_driver.cpp \
	$(WYATT_DIR)/common/tft_lib.cpp

# Mutable Instruments code, see README "Third-party code"
# (the names of the object files have to be different, therefore plaits_resources.cpp and so on)
CPP_SOURCES += $(wildcard plaits/*.cpp plaits/dsp/*/*.cpp peaks/*.cpp peaks/drums/*.cpp stmlib/*/*.cpp)

# FatFS for the samples on the SD card
USE_FATFS = 1

C_INCLUDES += -Wno-unused-local-typedefs -Wno-return-type -fno-strict-aliasing

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

# UI and storage: optimize for size, the audio code stays at -O2
$(addprefix $(BUILD_DIR)/, ui.o widgets.o preset.o cv.o midi_map.o main.o dice.o generator.o sample_io.o tft_lib.o): OPT = -Os
