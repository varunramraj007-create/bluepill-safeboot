# Blue Pill firmware: the SafeBoot bootloader + three demo apps.
#
#   make                         build bootloader + every app for both slots
#   make flash-bootloader        ONE time, over the FTDI with BOOT0 = 1
#   make update APP=thermo       send an app with sbflash (BOOT0 = 0)
#   make test                    unit-test the DS18B20 maths on the PC
#   make size                    how full is each program?
#   make clean
#
#   PORT=/dev/ttyUSB1 make ...   use another serial port
#
# Each app is linked TWICE (slot A and slot B addresses) and wrapped into
# a .sbi image by sbimage:  build/thermo.A.sbi  build/thermo.B.sbi

APPS := blink thermo broken
VERSION_blink   := 1.0.0
VERSION_thermo  := 2.0.0
VERSION_broken  := 2.1.0

PORT ?= /dev/ttyUSB0

CROSS_COMPILE ?= arm-none-eabi-
CC      := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
SIZE    := $(CROSS_COMPILE)size

BUILD := build
SBIMAGE := ../linux/build/sbimage
SBFLASH := ../linux/build/sbflash

CPUFLAGS := -mcpu=cortex-m3 -mthumb
CFLAGS := $(CPUFLAGS) -std=gnu11 -Os -g3 -Wall -Wextra \
          -ffreestanding -fno-tree-loop-distribute-patterns \
          -ffunction-sections -fdata-sections \
          -Isrc -I../common -Iapps
CFLAGS += $(if $(WERROR),-Werror)
LDFLAGS := $(CPUFLAGS) -nostdlib -Llinker -Wl,--gc-sections
LDLIBS := -lgcc

DRIVERS := src/startup.c src/clock.c src/gpio.c src/uart.c src/flash.c \
           src/system.c src/board_io.c src/libc_min.c
COMMON  := ../common/sb_crc.c ../common/sb_image.c ../common/sb_boot.c \
           ../common/sb_packet.c ../common/sb_core.c
HEADERS := $(wildcard src/*.h apps/*.h ../common/*.h)
LDCOMMON := linker/sections.ld

IMAGES := $(foreach a,$(APPS),$(BUILD)/$(a).A.sbi $(BUILD)/$(a).B.sbi)

.PHONY: all bootloader apps flash-bootloader erase-all update size test clean

HOSTCC ?= gcc
.SECONDARY:

all: bootloader apps

bootloader: $(BUILD)/bootloader.bin
apps: $(IMAGES)

$(BUILD):
	mkdir -p $(BUILD)

# ---- the bootloader ------------------------------------------------------
$(BUILD)/bootloader.elf: bootloader/main.c $(DRIVERS) $(COMMON) $(HEADERS) \
                         linker/bootloader.ld $(LDCOMMON) | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -T bootloader.ld -Wl,-Map=$(BUILD)/bootloader.map \
		-Wl,--print-memory-usage $(filter %.c,$^) $(LDLIBS) -o $@

# ---- apps, once per slot ------------------------------------------------
SENSOR  := src/ds18b20.c src/ds18b20_math.c
APP_SRCS = apps/$*.c apps/app.c $(SENSOR) $(DRIVERS) $(COMMON)
APP_DEFS = -DAPP_NAME=\"$*\" -DAPP_VERSION=\"$(VERSION_$*)\"

$(BUILD)/%.A.elf: apps/%.c apps/app.c $(SENSOR) $(DRIVERS) $(COMMON) $(HEADERS) \
                  linker/app_slot_a.ld $(LDCOMMON) | $(BUILD)
	$(CC) $(CFLAGS) $(APP_DEFS) $(LDFLAGS) -T app_slot_a.ld $(APP_SRCS) $(LDLIBS) -o $@

$(BUILD)/%.B.elf: apps/%.c apps/app.c $(SENSOR) $(DRIVERS) $(COMMON) $(HEADERS) \
                  linker/app_slot_b.ld $(LDCOMMON) | $(BUILD)
	$(CC) $(CFLAGS) $(APP_DEFS) $(LDFLAGS) -T app_slot_b.ld $(APP_SRCS) $(LDLIBS) -o $@

$(BUILD)/%.bin: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $@

# ---- wrap into SafeBoot images -----------------------------------------
$(SBIMAGE):
	$(MAKE) -C ../linux build/sbimage

$(BUILD)/%.A.sbi: $(BUILD)/%.A.bin $(SBIMAGE)
	$(SBIMAGE) create --slot A --version $(VERSION_$*) --name $* $< $@

$(BUILD)/%.B.sbi: $(BUILD)/%.B.bin $(SBIMAGE)
	$(SBIMAGE) create --slot B --version $(VERSION_$*) --name $* $< $@

# ---- putting it on the board -------------------------------------------
# ONE time: BOOT0 jumper = 1, press RESET. Uses ST's ROM bootloader.
flash-bootloader: $(BUILD)/bootloader.bin
	stm32flash -w $< -v -g 0x08000000 $(PORT)

# Wipe the whole chip (old projects' firmware too). BOOT0 = 1 first.
erase-all:
	stm32flash -o $(PORT)

# Every update after that: BOOT0 = 0, no jumper changes ever again.
APP ?= thermo
update: $(BUILD)/$(APP).A.sbi $(BUILD)/$(APP).B.sbi
	$(MAKE) -C ../linux build/sbflash
	$(SBFLASH) -p $(PORT) update $^

# The pure sensor maths, compiled for the PC and tested there.
test: | $(BUILD)
	mkdir -p $(BUILD)/host
	$(HOSTCC) -std=gnu11 -Wall -Wextra -Werror -Isrc -I../linux/tests \
		tests/test_ds18b20_math.c src/ds18b20_math.c -o $(BUILD)/host/test_ds18b20_math
	./$(BUILD)/host/test_ds18b20_math

size: all
	$(SIZE) $(BUILD)/*.elf

clean:
	rm -rf $(BUILD)
