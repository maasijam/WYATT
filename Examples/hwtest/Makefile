# WYATT - hwtest (hardware test)
#
# Requires the WYATT repository (with libDaisy and DaisySP as submodules).
# Default: this folder lives in WYATT/Examples/hwtest
# Otherwise pass it when building, e.g.:  make WYATT_DIR=../WYATT

TARGET = hwtest

WYATT_DIR ?= ../..

APP_TYPE = BOOT_SRAM
LDSCRIPT = daisy.lds

CPP_STANDARD = -std=gnu++17

LIBDAISY_DIR = $(WYATT_DIR)/libDaisy

C_INCLUDES += -I. -I$(WYATT_DIR)

OPT = -Os

LDFLAGS += -Wl,--no-warn-rwx-segments

C_SOURCES = oled_font_9x14.c

CPP_SOURCES = \
	main.cpp \
	ui.cpp \
	analog.cpp \
	midi_test.cpp \
	card.cpp \
	memory.cpp \
	$(WYATT_DIR)/daisy_wyatt.cpp \
	$(WYATT_DIR)/libDaisyCustom/encoderNoSwitch.cpp \
	$(WYATT_DIR)/Tft/dma2d.cpp \
	$(WYATT_DIR)/Tft/ili9341_ui_driver.cpp

# FatFS for the SD card
USE_FATFS = 1

C_INCLUDES += -Wno-unused-local-typedefs -Wno-return-type -fno-strict-aliasing

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile
