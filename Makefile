# Blue Pill SafeBoot - top-level Makefile.
#
#   make          build the Linux tools, the bootloader and every app image
#   make test     every test that needs no hardware (unit + end-to-end)
#   make clean
#
# Day to day you will use the Makefiles inside linux/ and firmware/.

.PHONY: all linux firmware test clean

all: linux firmware

linux:
	$(MAKE) -C linux all

firmware: linux
	$(MAKE) -C firmware all

test:
	$(MAKE) -C linux test
	$(MAKE) -C firmware test

clean:
	$(MAKE) -C linux clean
	$(MAKE) -C firmware clean
