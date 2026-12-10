# Blue Pill SafeBoot

**Write your own bootloader for the STM32 Blue Pill, update its firmware
from Ubuntu with a tool you wrote, and make it impossible to "brick" the
board with a bad update.** If a new firmware crashes, hangs, or never proves
it works, the board automatically goes back to the previous one. No button,
no jumper, no human.

```
   Ubuntu laptop                                     Blue Pill (STM32F103C8, 64 KB flash)
 ┌──────────────────────────┐                      ┌───────────────────────────────────────┐
 │ sbimage  .bin -> .sbi    │                      │ 0x08000000  SafeBoot bootloader  8 KB │
 │ sbflash  update/info/use │══ FTDI USB-serial ══▶│ 0x08002000  boot state log       2 KB │
 │ fake_bootloader (tests)  │   115200 baud        │ 0x08002800  slot A: header + app 27 KB│
 └──────────────────────────┘   packets + CRC16    │ 0x08009400  slot B: header + app 27 KB│
                                                   └───────────────────────────────────────┘
```

What you will see on the serial line after pushing a deliberately broken
update:

```
[sb] SafeBoot 1.0.0, reset by software
[sb] trial boot of the new image
[sb] starting slot A v2.1.0 (trial 1/3)
[app] broken v2.1.0 running from slot A, 72 MHz
[app] broken: waiting for a sensor that never answers...
[sb] SafeBoot 1.0.0, reset by WATCHDOG
[sb] starting slot A v2.1.0 (trial 2/3)
   ...
[sb] SafeBoot 1.0.0, reset by WATCHDOG
[sb] new image never confirmed: ROLLED BACK
(beep beep beep)
[sb] starting slot B v2.0.0
[app] thermo v2.0.0 running from slot B, 72 MHz
[app] thermo: 24.81 C, uptime 1 s
```

> **Companion file:** [`HARDWARE_AND_RUN_GUIDE.md`](HARDWARE_AND_RUN_GUIDE.md)
> has the parts, the wiring, the jumper positions and every command. This
> README is the context and the step-by-step journey.

---

## Contents

1. [The context: why this project exists](#the-context-why-this-project-exists)
2. [Where it fits next to your projects 1-3](#where-it-fits-next-to-your-projects-1-3)
3. [What you will learn](#what-you-will-learn)
4. [How it works](#how-it-works)
5. [Hardware](#hardware)
6. [Project layout](#project-layout)
7. [Step 0 - Get the project onto Ubuntu](#step-0---get-the-project-onto-ubuntu)
8. [Step 1 - Set up Ubuntu (once)](#step-1---set-up-ubuntu-once)
9. [Step 2 - Run the whole system with no hardware](#step-2---run-the-whole-system-with-no-hardware)
10. [Step 3 - Build the firmware](#step-3---build-the-firmware)
11. [Step 4 - Flash the bootloader (the last time you touch BOOT0)](#step-4---flash-the-bootloader-the-last-time-you-touch-boot0)
12. [Step 5 - First app: trial boot and confirm](#step-5---first-app-trial-boot-and-confirm)
13. [Step 6 - Update to v2: A/B slots](#step-6---update-to-v2-ab-slots)
14. [Step 7 - A broken update rolls itself back](#step-7---a-broken-update-rolls-itself-back)
15. [Step 8 - Pull the plug in the middle of an update](#step-8---pull-the-plug-in-the-middle-of-an-update)
16. [Step 9 - Manual rollback, udev, and CI](#step-9---manual-rollback-udev-and-ci)
17. [Troubleshooting](#troubleshooting)
18. [What next](#what-next)
19. [What was tested, and where](#what-was-tested-and-where)

---

## The context: why this project exists

Every device that can be updated after it leaves the factory, like a phone,
a car's ECU, a smart bulb, a drone or a pacemaker, has the same problem:

> *What happens if the update goes wrong?*

The power can fail halfway through. The cable can be pulled. The new
firmware can contain a bug that crashes it 2 seconds after starting. If
the device only had one copy of its firmware, it is now a **brick**: it
can't run, and it can't receive a fix either. For a product with 100,000
units in the field, that is a recall.

The industry answer has three parts, and you build all three here:

| Idea | What it means | Where in this project |
|---|---|---|
| **A bootloader** | A small program that runs first at every reset and decides what to start. It is never overwritten by updates. | `firmware/bootloader/` |
| **A/B slots** | Two places for firmware. The update always goes into the slot that is *not* running, so the old firmware is untouched until the new one is proven good. | `common/sb_layout.h`, `common/sb_core.c` |
| **Trial boot + watchdog + rollback** | A new image boots "on trial". It must **confirm** itself after a self-test. If it crashes or hangs, the hardware **watchdog** resets the chip. After 3 failed trials the bootloader **rolls back**. | `common/sb_boot.c`, `firmware/apps/app.c` |

Real versions of this are MCUboot (Zephyr, many IoT chips), U-Boot's
`bootcount` + A/B rootfs (embedded Linux), Android A/B "seamless updates",
and Mender/SWUpdate/RAUC on Linux gateways. This project is a small but
complete one you can read in an evening and explain in a job interview.

In project 1 you flashed the Blue Pill with **ST's** bootloader (in ROM,
`BOOT0 = 1`, `stm32flash`). In this project you replace that role with
**your own**, and after Step 4 you never move the BOOT0 jumper again.

## Where it fits next to your projects 1-3

| | Project 1 Smart Room Monitor | Project 2 Kernel Sensor Lab | Project 3 USB Sensor Station | **Project 4 SafeBoot** |
|---|---|---|---|---|
| Board | Blue Pill | ESP32 | Blue Pill | **Blue Pill** |
| Data goes | MCU -> Linux | MCU -> Linux kernel | MCU <-> Linux (USB) | **Linux -> MCU's own flash** |
| Main topic | bare metal, daemon | kernel driver, U-Boot | USB, Python, web | **bootloaders, flash, reliability** |
| New MCU skills | registers, UART, ADC | FreeRTOS, ESP-IDF | libopencm3, USB CDC | **flash programming, linker placement, VTOR, jumping between programs, IWDG watchdog, reset causes** |
| New Linux skills | termios, systemd | Buildroot, kernel | pyserial, sqlite | **binary protocol client with retries, host-side simulation, file formats** |

The first three projects all **read sensors**. This one is about the
thing every one of those products also needs: **getting new firmware onto
it safely**. It is a different kind of embedded work, and a very
employable one.

## What you will learn

| Area | Skills |
|---|---|
| Memory layout | Splitting flash into regions, writing **three linker scripts** for three programs, why Cortex-M code is not position-independent, vector table alignment |
| New components | **DS18B20** 1-Wire protocol (bit timing in microseconds, presence pulse, CRC8), a **debounced recovery button**, driving a **buzzer through a transistor** |
| Bootloader mechanics | Running at reset, checking images, **relocating the vector table (SCB->VTOR)**, setting the stack pointer and jumping into another program, cleaning up peripherals before the jump, passing a message across a reset through RAM |
| Flash memory | Unlock keys, page erase, half-word programming, read-back verification, why flash must be erased before writing, **wear** |
| Reliability | **Power-fail-safe write ordering** ("commit last"), an append-only **log** with sequence numbers, CRC32 integrity, the **independent watchdog**, reset-cause registers, trial boots and **automatic rollback** |
| Protocol design | Binary framing (start byte, length, CRC16), stop-and-wait with retries, idempotent retries (a duplicate packet does no harm), status codes |
| Software design | A **hardware abstraction layer** (`sb_flash_t`) so the same bootloader code runs on the chip **and** in Linux unit tests, against a flash simulator that enforces NOR flash rules |
| Linux | termios raw mode, `poll()`, **pseudo-terminals** for a fake device, a CLI tool with `getopt`, udev symlinks, bash end-to-end tests, GitHub Actions |

## How it works

### 1. The memory map

64 pages of 1 KB. The numbers live in ONE header, `common/sb_layout.h`,
used by the bootloader, the apps and the Linux tools.

```
0x08000000 ┌──────────────────────┐
           │ bootloader     8 KB  │  flashed once, never touched by updates
0x08002000 ├──────────────────────┤  (the flash driver refuses to write here)
           │ boot state log 2 KB  │  two pages of 16-byte records
0x08002800 ├──────────────────────┤
           │ slot A header  1 KB  │  40-byte header, written LAST
0x08002C00 │ slot A app    26 KB  │  vector table, code, constants
0x08009400 ├──────────────────────┤
           │ slot B header  1 KB  │
0x08009800 │ slot B app    26 KB  │
0x08010000 └──────────────────────┘
```

Each app is **linked twice**, once for slot A's address and once for slot
B's (`linker/app_slot_a.ld`, `app_slot_b.ld`), because the code contains
absolute addresses. `sbflash` sends whichever copy fits the free slot, and
the bootloader refuses an A-build sent to slot B.

### 2. The firmware image (`.sbi`)

```
[ magic "SBI1" | load_addr | size | crc32 | version | name[16] | header_crc ][ app .bin ... ]
  \______________________________ 40 bytes ________________________________/
```

`sbimage` builds it from the `.bin`. It also looks inside the `.bin`: if
the reset vector is not inside the slot, the image was linked for the
other slot and is refused.

### 3. Boot flow (every reset)

```
reset ─▶ bootloader prints "[sb] SafeBoot 1.0.0, reset by <cause>"
          │
          ├─ RAM mailbox says "stay in update mode"? ─────────────▶ UPDATE MODE
          ├─ HELLO packet from sbflash within 500 ms? ────────────▶ UPDATE MODE
          │
          ├─ verify slot A and slot B (header CRC, slot match, CRC32 of all bytes)
          ├─ load newest boot record, run sb_decide():
          │     pending image & attempts < 3  -> attempts+1, TRIAL boot it
          │     pending image & attempts = 3  -> mark FAILED, ROLL BACK
          │     else                          -> boot the active image
          │     no record                     -> newest valid image
          ├─ SAVE the record (before booting: the counter must survive a crash)
          ├─ start the watchdog (2 s), set VTOR, set SP, jump ──────▶ APP
          │
          └─ nothing bootable ────────────────────────────────────▶ UPDATE MODE
```

`sb_decide()` is a **pure function**: no flash, no registers. That's why
`linux/tests/test_boot.c` can check every case in milliseconds.

### 4. Update flow (sbflash -> bootloader)

```
sbflash                                bootloader
  "bootloader\r\n" (text) ──────────▶  (app sees it, writes RAM magic, resets)
  HELLO, HELLO, ... ────────────────▶  update mode ◀── HELLO reply
  INFO ─────────────────────────────▶  boot state + both slots
  BEGIN slot B + header ────────────▶  erase header page FIRST (old image dead)
  DATA offset 0, 256 bytes ─────────▶  program, read back
  DATA offset 256 ... ──────────────▶  ...
  END ──────────────────────────────▶  CRC32 of flash == header? write header (COMMIT)
                                       append record: pending = B, attempts = 0
  BOOT ─────────────────────────────▶  reset -> trial boot of B
```

Each packet is `0xA5 | cmd | len(2) | payload | CRC16(2)`. sbflash waits
for each reply and resends on timeout. A resent DATA packet that was
already written is answered "OK" without writing twice.

### 5. Why a power cut can't brick it

| Power cut during... | Result after power returns |
|---|---|
| BEGIN (erasing) | New slot has no valid header: ignored. Old slot boots. |
| DATA | Same: no header yet. Old slot boots. |
| END, before the header is written | Same. |
| END, after the header, before the record | New image is valid but not "pending": active (old) image boots. Re-run the update. |
| Writing a boot record | A half-written record fails its CRC and is ignored; the previous one wins. |
| Erasing a full log page | Only the page with OLDER records is ever erased. |
| Anything, in the bootloader itself | The bootloader is never written by an update. |

`linux/tests/test_boot.c` checks this for real: it cuts the (simulated)
power at **every single flash operation** of an update, 59 different
points, and checks that the board always still boots.

### 6. Confirm, watchdog, rollback

The bootloader starts the **independent watchdog** (IWDG) before every
jump. It runs from its own oscillator and **cannot be stopped** by
software. Every app calls `app_poll()` in its main loop, which:

1. kicks the watchdog,
2. after 5 s of good health, calls `sb_confirm()`: the image becomes the
   active one (one flash record, only once),
3. reboots into the bootloader if the line `bootloader` arrives.

A crash (HardFault handler loops forever) or a hang means no kicks, so the
watchdog resets the chip, the bootloader counts a failed trial, and after
3 the old image is back.

## Hardware

| Part | Used for |
|---|---|
| Blue Pill (STM32F103C8) | Runs the bootloader and the apps |
| FTDI USB-serial adapter, **set to 3.3 V** | Flashes the bootloader once, then carries every update and the log |
| Micro-USB cable | Powers the Blue Pill |
| Jumper wires, breadboard | Connections |

**New, cheap parts (about ₹80-150 in total), none used in projects 1-3:**

| New part | Job in SafeBoot |
|---|---|
| **DS18B20** digital temperature sensor + 4.7 kΩ | The v2 app's **self-test**: presence pulse + CRC8. No sensor or bad data = never confirms = rollback |
| **Tactile push button** | **Recovery button**: hold during RESET to force update mode, whatever is installed |
| **Active buzzer** + BC547/2N2222 NPN + 1 kΩ | Beeps: 1 short = update mode, 1 long = confirmed, **3 short = rollback** |

The DHT22, LDR, PIR, HC-SR04 and IR sensors from earlier projects are not used.
**No ST-Link, no ESP32, no Raspberry Pi.** Wiring and jumper
pictures are in [`HARDWARE_AND_RUN_GUIDE.md`](HARDWARE_AND_RUN_GUIDE.md).

## Project layout

```
bluepill-safeboot/
├── README.md                    you are here
├── HARDWARE_AND_RUN_GUIDE.md    wiring, jumpers, every command, file guide
├── Makefile                     make / make test
├── common/                      SHARED by the bootloader, apps AND Linux
│   ├── sb_layout.h              the memory map + policy numbers
│   ├── sb_flash.h               the flash HAL (3 function pointers)
│   ├── sb_crc.c/.h              CRC16 (packets), CRC32 (images, records)
│   ├── sb_image.c/.h            image header, slot verify
│   ├── sb_boot.c/.h             boot state log, sb_decide(), sb_confirm()
│   ├── sb_packet.c/.h           packet framing + streaming parser
│   └── sb_core.c/.h             bootloader command handling
├── firmware/                    runs on the Blue Pill
│   ├── Makefile                 make / flash-bootloader / update APP=...
│   ├── linker/                  bootloader.ld, app_slot_a.ld, app_slot_b.ld, sections.ld
│   ├── src/                     registers, startup, clock, gpio, uart, flash, system (IWDG, jump),
│   │                            board_io (button, buzzer), ds18b20 (1-Wire) + ds18b20_math
│   ├── tests/                   DS18B20 maths, tested on the PC
│   ├── bootloader/main.c        SafeBoot itself
│   └── apps/                    app.c (shared duties), blink.c v1.0.0,
│                                thermo.c v2.0.0, broken.c v2.1.0
├── linux/                       runs on Ubuntu
│   ├── Makefile                 make / make test / make install
│   ├── src/sbflash.c            the updater CLI
│   ├── src/sbimage.c            .bin -> .sbi
│   ├── src/sb_client.c          request/reply with retries
│   ├── src/serial_port.c        termios
│   ├── src/image_file.c         .sbi read/write
│   ├── src/flash_sim.c          NOR flash simulator (tests + fake)
│   ├── tools/fake_bootloader.c  a pretend Blue Pill on a pseudo-terminal
│   ├── tests/                   unit tests + integration_test.sh
│   └── udev/                    /dev/bluepill symlink rule
└── .github/workflows/ci.yml     build + test on every push
```

---

## Step 0 - Get the project onto Ubuntu

The project is in `D:\Linux\PROJECT 4\bluepill-safeboot`. On a dual-boot
Ubuntu, copy it from the Windows partition, or from WSL:

```bash
cp -r "/mnt/d/Linux/PROJECT 4/bluepill-safeboot" ~/
cd ~/bluepill-safeboot
```

(Working directly on `/mnt/d` also works, just slower.)

## Step 1 - Set up Ubuntu (once)

```bash
sudo apt update
sudo apt install -y build-essential gcc-arm-none-eabi stm32flash python3 git
sudo usermod -aG dialout $USER     # access /dev/ttyUSB0 without sudo
```

Log out and in again for the group change to take effect. Check:

```bash
arm-none-eabi-gcc --version
groups | grep dialout
```

## Step 2 - Run the whole system with no hardware

**Goal:** see every part work before touching the board.

```bash
make -C linux             # builds build/sbflash, build/sbimage, build/fake_bootloader
make -C linux test        # 732 unit checks + 7 end-to-end scenarios
make -C firmware test     # 16 checks of the DS18B20 maths (CRC8, decoding)
```

Then play with it by hand, in two terminals:

```bash
# terminal 1: a pretend Blue Pill, flash kept in a file
./linux/build/fake_bootloader --flash /tmp/flash.bin --link /tmp/bluepill

# terminal 2
make -C firmware          # builds the real .sbi images (needs gcc-arm-none-eabi)
./linux/build/sbflash -p /tmp/bluepill info
./linux/build/sbflash -p /tmp/bluepill update firmware/build/blink.A.sbi firmware/build/blink.B.sbi
./linux/build/sbflash -p /tmp/bluepill update firmware/build/thermo.A.sbi firmware/build/thermo.B.sbi
./linux/build/sbflash -p /tmp/bluepill info
```

Restart terminal 1 with `--app-confirms no`, push `broken`, and run
`sbflash ... boot` three times: terminal 1 prints the trial boots and the
rollback. The fake runs the **same** `common/` code as the real bootloader.

**Read now:** `common/sb_boot.c` `sb_decide()` and `linux/tests/test_boot.c`.
The whole policy is ~60 lines.

## Step 3 - Build the firmware

```bash
make -C firmware
```

Output (sizes may differ slightly):

```
Memory region   Used Size  Region Size  %age Used
       FLASH:      5488 B         8 KB     66.99%      <- bootloader fits in 8 KB
build/blink.A.sbi: blink 1.0.0 for slot A, 2988 bytes
build/blink.B.sbi: blink 1.0.0 for slot B, 2988 bytes
build/thermo.A.sbi: thermo 2.0.0 for slot A, 3768 bytes
...
```

Look at the difference between the two builds of one app:

```bash
arm-none-eabi-objdump -h firmware/build/thermo.A.elf | grep isr_vector   # 08002c00
arm-none-eabi-objdump -h firmware/build/thermo.B.elf | grep isr_vector   # 08009800
od -A x -t x4 -N 8 firmware/build/thermo.A.bin    # 20004ff0 080030xx = stack, Reset_Handler
```

`0x20004ff0` is the top of RAM minus the 16-byte mailbox. The second word
is Reset_Handler inside slot A (it is odd: bit 0 = 1 means Thumb mode).

## Step 4 - Flash the bootloader (the last time you touch BOOT0)

Wire the FTDI (see the guide), then:

1. Set the **BOOT0 jumper to 1**, press **RESET**.
2. Wipe the chip (old firmware from earlier projects), then flash SafeBoot:
   ```bash
   make -C firmware erase-all
   make -C firmware flash-bootloader
   ```
3. Set **BOOT0 back to 0**. It stays there from now on.
4. Watch the log:
   ```bash
   ./linux/build/sbflash monitor
   ```
   Press RESET:
   ```
   [sb] SafeBoot 1.0.0, reset by RESET button
   [sb] no valid image: waiting for an update
   [sb] update mode: nothing to boot
   ```
   The green LED blinks fast and the buzzer gives one short beep: update
   mode. Ctrl-C to quit.
5. Try the **recovery button**: hold it, press RESET, and the log says
   `update mode: recovery button held`.

## Step 5 - First app: trial boot and confirm

```bash
make -C firmware update APP=blink
```

```
Connected to SafeBoot bootloader 1.0.0 on /dev/ttyUSB0
Boot state : (no record yet) active=- pending=- attempts=0 failed=-
Slot A     : empty
Slot B     : empty
Sending blink 1.0.0 (2988 bytes) to slot A
Erasing slot A...
Writing    [########################################] 100%
Verifying CRC32 and committing...
Done. Slot A is now PENDING: it gets 3 trial boots to confirm itself,
otherwise the bootloader rolls back to the previous image.
Board is booting. Watch it with: sbflash -p /dev/ttyUSB0 monitor
```

Run `./linux/build/sbflash monitor` quickly:

```
[sb] trial boot of the new image
[sb] starting slot A v1.0.0 (trial 1/3)
[app] blink v1.0.0 running from slot A, 72 MHz
[app] blink: uptime 2 s
[app] blink: uptime 4 s
[app] healthy for 5 s: CONFIRMED, this image is now the active one
```

The buzzer gives one long beep at the confirm. Press RESET now: `booting the confirmed image`, no trial any more.

## Step 6 - Update to v2: A/B slots

```bash
make -C firmware update APP=thermo
```

Wire the DS18B20 first (see the guide). `sbflash` sees that slot A is
active, so it sends `thermo.B.sbi` to slot B. Blink stays in slot A as the fallback. `sbflash info`:

```
Slot A     : blink           1.0.0      2988 bytes
Slot B     : thermo          2.0.0      3768 bytes  <- active
```

Notice that the update did not need RESET or the jumper: `sbflash` sent
the text line `bootloader`, the running app wrote the magic word into
the RAM mailbox and reset itself, and the bootloader saw it.

## Step 7 - A broken update rolls itself back

```bash
make -C firmware update APP=broken
./linux/build/sbflash monitor
```

Watch the log at the top of this README happen: three trials, three
watchdog resets, three short beeps, rollback to `thermo` in slot B, all
within ~10 s.
`sbflash info` then shows `broken ... <- FAILED its trial`.

**Experiment:** unplug the DS18B20's DQ wire, then push `thermo` again
(build it as version 2.0.1 in the Makefile so it is a new image). It runs
and prints `SENSOR MISSING`, but never confirms. Press RESET three times:
three short beeps, rollback. The watchdog
catches hangs; the confirm step catches "runs but doesn't work".

## Step 8 - Pull the plug in the middle of an update

Start `make -C firmware update APP=blink` and unplug the Blue Pill's USB
power when the progress bar is at 50 %. Plug it back in, open `monitor`,
press RESET: the previous image boots. Run the update again: it completes.

(`linux/tests/test_boot.c` "power cut at EVERY step" is the automated
version of this experiment.)

## Step 9 - Manual rollback, udev, and CI

```bash
./linux/build/sbflash use A      # make slot A the active image, then boot it
./linux/build/sbflash -s info    # -s: stay in update mode afterwards
```

Fixed device name instead of guessing ttyUSB0/1:

```bash
sudo make -C linux install       # installs sbflash, sbimage, the udev rule
sudo udevadm control --reload-rules && sudo udevadm trigger
export SBFLASH_PORT=/dev/bluepill
sbflash info
```

Push the project to GitHub: `.github/workflows/ci.yml` builds the tools,
runs every test, cross-compiles the firmware and uploads the images.

---

## Troubleshooting

| Symptom | Fix |
|---|---|
| `cannot open /dev/ttyUSB0: Permission denied` | `sudo usermod -aG dialout $USER`, log out/in |
| `No answer yet. Press RESET on the Blue Pill now.` | The running firmware doesn't understand `bootloader` (e.g. it's hung, or not a SafeBoot app). Press RESET: the bootloader listens for 500 ms after every reset. |
| `stm32flash: Failed to init device` | BOOT0 must be 1 and you must press RESET before `flash-bootloader`. TX/RX crossed? |
| Nothing at all on `monitor` | FTDI RX goes to PA9, FTDI TX to PA10, and GND to GND. FTDI jumper on 3.3 V. |
| `slot A holds the running firmware...` | You gave only the A build. Pass both: `app.A.sbi app.B.sbi` (the Makefile's `update` does). |
| App prints `8 MHz (no crystal?)` | Some clones have a bad 8 MHz crystal. It still works on the internal clock. |
| Bootloader too big (link error) | You added code: it must stay under 8 KB. `make -C firmware size`. |
| Clone chip (CKS32/GD32/APM32) | They also use 1 KB pages and the same flash registers. If `stm32flash` complains about the chip ID, update stm32flash. |

## What next

Each of these is a project-sized step up:

1. **Signed images.** Anyone with the cable can install anything right now.
   Add an Ed25519 signature to the header (e.g. the *monocypher* or
   *TweetNaCl* library), check it in the bootloader, and keep the private
   key on Linux only. This is "secure boot".
2. **Read-out protection.** Lock the chip with option bytes so the firmware
   can't be read back, and learn why that changes your update strategy.
3. **Over-the-air.** Put an ESP32 next to the Blue Pill as a Wi-Fi bridge:
   it downloads the `.sbi` from a server on your Ubuntu laptop and speaks
   the SafeBoot protocol to the Blue Pill over UART.
4. **A fleet updater on embedded Linux.** Cross-compile `sbflash` with
   Buildroot (you did this in projects 1-3) and run it on a gateway that
   updates several boards.
5. **Compare with MCUboot.** Port a Blue Pill app to Zephyr + MCUboot and
   compare its swap-based design with your A/B design.

## What was tested, and where

| What | Where | Result |
|---|---|---|
| Linux tools build with `-Wall -Wextra -Werror` | Ubuntu 24.04 (WSL2), gcc | clean |
| Unit tests: packets, images, boot policy, state log, power cuts, core | Ubuntu 24.04 (WSL2) | 732 checks, 0 failed |
| DS18B20 maths: CRC8 vs Maxim's published example, datasheet temperature table | Ubuntu 24.04 (WSL2) | 16 checks, 0 failed |
| End-to-end: sbflash <-> fake_bootloader over a pseudo-terminal (install, A/B update, broken update + rollback, manual switch, refusals) | Ubuntu 24.04 (WSL2) | 7/7 scenarios pass |
| Firmware cross-compile with `-Werror`: bootloader + 3 apps x 2 slots | arm-none-eabi-gcc 12.3 | clean; bootloader 5.5 KB / 8 KB |
| Linking check: vector tables at 0x08002C00 / 0x08009800, reset vectors inside their slot | objdump, sbimage | correct |
| **On a real Blue Pill** | not yet: no board was attached when this was built | **Steps 4-8 are yours to run first** |

The bootloader logic that runs on the chip is the exact same C code the
Linux tests exercise. The parts that only exist on the chip (flash
registers, watchdog, the jump, UART, 1-Wire timing) follow RM0008 and the
DS18B20 datasheet and are small enough to
read in one sitting: `firmware/src/flash.c`, `system.c`, `ds18b20.c`.
