# WYATT - grainstorm (granular synth / effect)
#
# Requires the WYATT repository (with libDaisy and DaisySP as submodules,
# DaisySP including its submodule DaisySP-LGPL).
# Default: this folder lives in WYATT/Examples/grainstorm
# Otherwise pass it when building, e.g.:  make WYATT_DIR=../WYATT

TARGET = grainstorm

WYATT_DIR ?= ../..

USE_FATFS = 1
USE_DAISYSP_LGPL = 1

APP_TYPE = BOOT_SRAM
LDSCRIPT = daisy.lds

CPP_STANDARD = -std=gnu++17

LIBDAISY_DIR = $(WYATT_DIR)/libDaisy
DAISYSP_DIR  = $(WYATT_DIR)/DaisySP

C_INCLUDES += -I. -I$(WYATT_DIR)

OPT = -O2

C_SOURCES = oled_font_9x14.c

CPP_SOURCES = \
	main.cpp \
	app.cpp \
	grain_engine.cpp \
	params.cpp \
	ui.cpp \
	cv.cpp \
	follower.cpp \
	sample_io.cpp \
	preset.cpp \
	midi_map.cpp \
	syscalls.cpp \
	$(WYATT_DIR)/daisy_wyatt.cpp \
	$(WYATT_DIR)/libDaisyCustom/encoderNoSwitch.cpp \
	$(WYATT_DIR)/Tft/dma2d.cpp \
	$(WYATT_DIR)/Tft/ili9341_ui_driver.cpp \
	$(WYATT_DIR)/common/tft_lib.cpp

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

# UI, SD and preset code: optimize for size (program memory in SRAM is limited),
# the audio engine stays at -O2
$(BUILD_DIR)/ui.o $(BUILD_DIR)/sample_io.o $(BUILD_DIR)/preset.o $(BUILD_DIR)/cv.o $(BUILD_DIR)/midi_map.o $(BUILD_DIR)/main.o $(BUILD_DIR)/tft_lib.o: OPT = -Os
