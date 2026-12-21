# Pollen: 16-step groovebox for the Daisy Seed3 Desktop DevKit
TARGET = pollen

# DEBUG = 1 / OPT = -Og for debugging, DEBUG = 0 / OPT = -O3 for performance
DEBUG = 0
OPT = -O3

# Run from SRAM via the Daisy bootloader
APP_TYPE = BOOT_SRAM

CPP_SOURCES = src/main.cpp

LIBDAISY_DIR = lib/libDaisy
DAISYSP_DIR = lib/DaisySP

# SD card support (pattern storage in milestone 6)
USE_FATFS = 1

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core

# Bootloader variant that takes DFU over the DevKit's external USB-C port,
# which is also the port that powers the kit.
BOOT_BIN = $(SYSTEM_FILES_DIR)/dsy_bootloader_v6_4-extdfu-2000ms.bin

include $(SYSTEM_FILES_DIR)/Makefile

# Build the two libraries if they have not been built yet
.PHONY: libs
libs:
	$(MAKE) -C $(LIBDAISY_DIR)
	$(MAKE) -C $(DAISYSP_DIR)
