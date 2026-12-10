# Hardware and Run Guide - Blue Pill SafeBoot

Parts, wiring, jumpers, every command, and what every file is for.
The story and the "why" are in [`README.md`](README.md).

---

## 1. Parts

### Already on your desk (from projects 1-3)

| Part | Used for |
|---|---|
| Blue Pill (STM32F103C8) | Bootloader + apps |
| FTDI USB-serial adapter (jumper on **3.3 V**) | Flashes the bootloader once, then every update + the log |
| Micro-USB cable, breadboard, jumper wires | Power, connections |

### New parts for this project (all cheap, none used in projects 1-3)

| Part | Approx. price (India) | Why it is in this project |
|---|---|---|
| **DS18B20** temperature sensor, TO-92 (or a waterproof probe version) | ₹60-120 | Digital 1-Wire sensor with a presence pulse and a CRC8: the v2 app's **real self-test**. No sensor or damaged data means the app never confirms, so the update is rolled back. |
| **4.7 kΩ resistor** | ₹1 | Pull-up for the 1-Wire data line (required) |
| **Tactile push button** (6x6 mm) | ₹2-5 | **Recovery button**: hold it at reset to force update mode, whatever firmware is installed |
| **Active buzzer**, 5 V (the kind that beeps on DC, with a sticker on top) | ₹10-20 | Audible boot status: update mode, confirm, **rollback** |
| **NPN transistor** BC547 or 2N2222 | ₹2-5 | Switches the buzzer (a GPIO pin can't supply its current) |
| **1 kΩ resistor** | ₹1 | Transistor base resistor |

Total new parts: roughly **₹80-150**. The DHT22, LDR, PIR, HC-SR04 and IR
sensors from earlier projects are **not used** here.

## 2. Wiring

```
                         Blue Pill
                 ┌──────────────────────────┐
  FTDI GND ──────┤ GND                      │
  FTDI RX  ◀─────┤ PA9  (USART1 TX)         │
  FTDI TX  ─────▶┤ PA10 (USART1 RX)         │
                 │                          │
                 │ 3.3 ├────┬──────────────────── DS18B20 VDD (right leg)
                 │          │
                 │          4.7 kΩ
                 │          │
                 │ PA1 ├────┴──────────────────── DS18B20 DQ  (middle leg)
                 │ GND ├───────────────────────── DS18B20 GND (left leg)
                 │                          │
                 │ PB0 ├──── button ──── GND      (internal pull-up, no resistor)
                 │                          │
                 │ PB1 ├── 1 kΩ ──▶ base  ┐
                 │                        │ BC547 / 2N2222 (NPN)
                 │ 5V  ├── buzzer (+)     │
                 │       buzzer (−) ─▶ collector
                 │ GND ├──────────────▶ emitter
                 └──────────────────────────┘
```

**DS18B20 legs** (TO-92, flat side facing you, legs pointing down):
left = GND, middle = DQ (data), right = VDD. Waterproof probes: red = VDD,
black = GND, yellow (or white) = DQ.

**BC547 legs** (flat side facing you, legs down): collector, base, emitter.
**2N2222 (TO-92)**: emitter, base, collector. **Check your part's
datasheet**: pinouts differ between makers.

**Buzzer polarity:** the longer leg / `+` mark goes to 5 V.

Power the Blue Pill from its own micro-USB, **not** from the FTDI's VCC
pin, and always connect FTDI GND to Blue Pill GND.

## 3. Jumpers

The Blue Pill has two yellow jumpers, BOOT0 and BOOT1. BOOT1 stays at 0.

| BOOT0 | What runs after RESET | When |
|---|---|---|
| **1** | ST's ROM bootloader (`stm32flash` talks to it) | **Only once**, to flash SafeBoot (Step 4) |
| **0** | Flash at 0x08000000 = **SafeBoot** | Always, from then on |

## 4. What the board tells you

### LED (PC13)

| LED | Meaning |
|---|---|
| On briefly at reset | Bootloader running |
| Fast blink (5/s) | Bootloader **update mode**, waiting for `sbflash` |
| 4 blinks/s | `blink` app |
| Toggles every ~1 s | `thermo` app (one toggle per reading) |
| Stuck on | `broken` app is hung: the watchdog will reset it |

### Buzzer

| Beeps | Meaning |
|---|---|
| 1 short | Entered update mode |
| 1 long | The running app just **confirmed** itself (an update succeeded) |
| 3 short | **Rollback**: a new image failed 3 trials, the old one is back |

### Serial log (115200 baud, `sbflash monitor`)

Lines starting with `[sb]` come from the bootloader, `[app]` from an app.
`reset by WATCHDOG` means the previous program stopped kicking the watchdog.

## 5. Commands

### Once

```bash
sudo apt install -y build-essential gcc-arm-none-eabi stm32flash python3
sudo usermod -aG dialout $USER          # then log out and in
make                                    # build tools + firmware
make test                               # every test, no hardware needed
```

Flash the bootloader (BOOT0 = 1, press RESET):

```bash
make -C firmware erase-all
make -C firmware flash-bootloader
```

Then **BOOT0 = 0** forever.

### Every day

| Command | What it does |
|---|---|
| `make -C firmware update APP=blink` | Build + send `blink` v1.0.0 |
| `make -C firmware update APP=thermo` | Build + send `thermo` v2.0.0 (needs the DS18B20) |
| `make -C firmware update APP=broken` | Send the deliberately bad v2.1.0: watch the rollback |
| `./linux/build/sbflash info` | Show both slots and the boot state |
| `./linux/build/sbflash use A` | Make slot A the active image (manual rollback) |
| `./linux/build/sbflash boot` | Leave update mode |
| `./linux/build/sbflash monitor` | Print the board's log (Ctrl-C quits) |
| `./linux/build/sbflash -s info` | Show info and **stay** in update mode |
| `PORT=/dev/ttyUSB1 make -C firmware update APP=...` | Use another port |
| `export SBFLASH_PORT=/dev/bluepill` | After `sudo make -C linux install` (udev rule) |

### When nothing answers: the recovery button

1. Hold the button on PB0.
2. Press and release RESET.
3. Release the button after the short beep (LED blinking fast).
4. Run any `sbflash` command.

### No hardware at all

```bash
./linux/build/fake_bootloader --flash /tmp/flash.bin --link /tmp/bluepill
./linux/build/sbflash -p /tmp/bluepill info          # in another terminal
```

Add `--app-confirms no` to the fake to simulate a firmware that never
confirms.

## 6. Experiments to try

| Experiment | What you should see |
|---|---|
| Push `thermo` with the DS18B20's DQ wire unplugged | `SENSOR MISSING`, no confirm beep. Press RESET 3 times: 3 short beeps, rollback. |
| Pull the USB power at 50 % of an update | Old image still boots; the update can be re-run |
| Push `broken` | 3 watchdog resets, then 3 short beeps and the previous app is back |
| Hold the button during RESET | Update mode, whatever is installed |
| Warm the DS18B20 in your fingers | Temperature rises within seconds |

## 7. What every file does

### `common/` - shared by the bootloader, the apps and the Linux tools

| File | Purpose |
|---|---|
| `sb_layout.h` | Flash map (addresses and sizes), RAM mailbox, policy numbers (3 trials, 2 s watchdog, 5 s confirm) |
| `sb_flash.h` | The flash HAL: read pointer + erase + program |
| `sb_crc.c/.h` | CRC16-CCITT (packets) and CRC32 (images, records) |
| `sb_image.c/.h` | 40-byte image header, slot addresses, `sb_slot_verify()` |
| `sb_boot.c/.h` | Boot state log (ping-pong pages), `sb_decide()` policy, `sb_confirm()` |
| `sb_packet.c/.h` | Packet encode + byte-by-byte parser, command and status codes |
| `sb_core.c/.h` | What the bootloader does with HELLO/INFO/BEGIN/DATA/END/BOOT/SET_ACTIVE |

### `firmware/` - runs on the Blue Pill

| File | Purpose |
|---|---|
| `bootloader/main.c` | SafeBoot: button/mailbox/knock checks, boot decision, jump, update mode |
| `apps/app.c/.h` | Every app's duties: watchdog kicks, confirm after 5 s healthy, "bootloader" command, confirm beep |
| `apps/blink.c` | v1.0.0: blink + uptime |
| `apps/thermo.c` | v2.0.0: DS18B20 thermometer, health = sensor present + CRC OK |
| `apps/broken.c` | v2.1.0: hangs after 1.5 s on purpose |
| `src/stm32f103.h` | Registers: RCC, FLASH, IWDG, GPIO, USART1, TIM2, SysTick, SCB |
| `src/startup.c` | Vector table, Reset_Handler (sets VTOR for apps) |
| `src/clock.c/.h` | 8 MHz (bootloader) or 72 MHz (apps), 1 ms SysTick, 1 µs TIM2 delays |
| `src/gpio.c/.h` | Pin configuration, LED |
| `src/uart.c/.h` | USART1 polling, number printing |
| `src/flash.c/.h` | Real flash erase/program, refuses to touch the bootloader |
| `src/system.c/.h` | Watchdog, reset, reset reason, the jump into an app |
| `src/board_io.c/.h` | Recovery button (debounced) and buzzer |
| `src/ds18b20.c/.h` | 1-Wire bit-banging: reset/presence, write/read bits, convert, read scratchpad |
| `src/ds18b20_math.c/.h` | CRC8 + temperature decoding (pure, unit-tested on the PC) |
| `src/libc_min.c` | memcpy/memset/memmove/memcmp (we link without a C library) |
| `linker/*.ld` | Where each program lives: bootloader at 0x08000000, apps at 0x08002C00 / 0x08009800 |
| `tests/test_ds18b20_math.c` | Host test: CRC8 against Maxim's example, datasheet temperature table |

### `linux/` - runs on Ubuntu

| File | Purpose |
|---|---|
| `src/sbflash.c` | The updater: info, update, use, boot, monitor |
| `src/sb_client.c/.h` | Request/reply with retries, knocking, showing the board's log |
| `src/serial_port.c/.h` | termios raw mode, `poll()` reads |
| `src/sbimage.c` | `.bin` -> `.sbi`, checks the vector table matches the slot |
| `src/image_file.c/.h` | Reads/writes/validates `.sbi` files, version strings |
| `src/flash_sim.c/.h` | Simulated NOR flash with power-cut injection |
| `tools/fake_bootloader.c` | Pretend Blue Pill on a pseudo-terminal, running the real `common/` code |
| `tests/test_*.c` | Unit tests (packets, images, boot policy + power cuts, core) |
| `tests/integration_test.sh` | The whole update story end to end, no hardware |
| `udev/99-bluepill-safeboot.rules` | `/dev/bluepill` symlink for the FTDI adapter |
