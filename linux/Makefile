# Linux side: sbflash (updater), sbimage (image builder), fake_bootloader
# (a pretend Blue Pill) and the tests.
#
#   make                  build everything into build/
#   make test             unit tests + end-to-end integration test
#   sudo make install     install sbflash, sbimage and the udev rule
#   make clean

CC ?= gcc
CFLAGS ?= -O2 -g
SB_CFLAGS := -std=gnu11 -Wall -Wextra -Wshadow -D_GNU_SOURCE \
             -Isrc -I../common -Itests
SB_CFLAGS += $(if $(WERROR),-Werror)

PREFIX ?= /usr/local
DESTDIR ?=
UDEV_DIR ?= /etc/udev/rules.d

BUILD := build
COMMON := ../common/sb_crc.c ../common/sb_image.c ../common/sb_boot.c \
          ../common/sb_packet.c ../common/sb_core.c
HEADERS := $(wildcard ../common/*.h src/*.h tests/*.h)

PROGRAMS := $(BUILD)/sbflash $(BUILD)/sbimage $(BUILD)/fake_bootloader
TESTS := $(BUILD)/test_packet $(BUILD)/test_image $(BUILD)/test_boot $(BUILD)/test_core

.PHONY: all test unit-test integration-test install uninstall clean

all: $(PROGRAMS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/sbflash: src/sbflash.c src/sb_client.c src/serial_port.c src/image_file.c \
                  $(COMMON) $(HEADERS) | $(BUILD)
	$(CC) $(CFLAGS) $(SB_CFLAGS) $(filter %.c,$^) -o $@

$(BUILD)/sbimage: src/sbimage.c src/image_file.c $(COMMON) $(HEADERS) | $(BUILD)
	$(CC) $(CFLAGS) $(SB_CFLAGS) $(filter %.c,$^) -o $@

$(BUILD)/fake_bootloader: tools/fake_bootloader.c src/flash_sim.c src/serial_port.c \
                          $(COMMON) $(HEADERS) | $(BUILD)
	$(CC) $(CFLAGS) $(SB_CFLAGS) $(filter %.c,$^) -o $@

# Every test links the real common/ code plus the flash simulator.
$(BUILD)/test_%: tests/test_%.c src/flash_sim.c src/image_file.c $(COMMON) $(HEADERS) | $(BUILD)
	$(CC) $(CFLAGS) $(SB_CFLAGS) -Werror $(filter %.c,$^) -o $@

unit-test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

integration-test: $(PROGRAMS)
	bash tests/integration_test.sh $(BUILD)

test: unit-test integration-test

install: $(BUILD)/sbflash $(BUILD)/sbimage
	install -D -m 0755 $(BUILD)/sbflash $(DESTDIR)$(PREFIX)/bin/sbflash
	install -D -m 0755 $(BUILD)/sbimage $(DESTDIR)$(PREFIX)/bin/sbimage
	install -D -m 0644 udev/99-bluepill-safeboot.rules \
		$(DESTDIR)$(UDEV_DIR)/99-bluepill-safeboot.rules
	@echo "Now run: sudo udevadm control --reload-rules && sudo udevadm trigger"

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/sbflash $(DESTDIR)$(PREFIX)/bin/sbimage
	rm -f $(DESTDIR)$(UDEV_DIR)/99-bluepill-safeboot.rules

clean:
	rm -rf $(BUILD)
