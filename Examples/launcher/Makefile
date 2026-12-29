# WYATT - launcher (choose a firmware from the SD card at power-up)
#
# Requires the WYATT repository (with libDaisy and DaisySP as submodules).
# Default: this folder lives in WYATT/Examples/launcher
# Otherwise pass it when building, e.g.:  make WYATT_DIR=../WYATT

TARGET = launcher

WYATT_DIR ?= ../..

USE_FATFS = 1

APP_TYPE = BOOT_SRAM
LDSCRIPT = daisy.lds

CPP_STANDARD = -std=gnu++17

LIBDAISY_DIR = $(WYATT_DIR)/libDaisy
DAISYSP_DIR  = $(WYATT_DIR)/DaisySP

C_INCLUDES += -I. -I$(WYATT_DIR)

OPT = -Os

LDFLAGS += -Wl,--no-warn-rwx-segments

C_SOURCES = oled_font_9x14.c

CPP_SOURCES = \
	main.cpp \
	menu_view.cpp \
	fw_store.cpp \
	launch.cpp \
	syscalls.cpp \
	$(WYATT_DIR)/daisy_wyatt.cpp \
	$(WYATT_DIR)/libDaisyCustom/encoderNoSwitch.cpp \
	$(WYATT_DIR)/Tft/dma2d.cpp \
	$(WYATT_DIR)/Tft/ili9341_ui_driver.cpp

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile
