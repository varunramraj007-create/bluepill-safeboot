#!/usr/bin/env bash
# integration_test.sh - the whole update story, end to end, with NO
# hardware: the real sbflash talks over a pseudo-terminal to
# fake_bootloader, which runs the real bootloader code on simulated flash.
#
#   bash tests/integration_test.sh build
#
# Story: flash v1 -> update to v2 -> push a broken v3 that never confirms
# -> watch the automatic rollback -> switch back by hand with "use".
set -euo pipefail

BUILD=${1:-build}
WORK=$(mktemp -d)
FAKE_PID=""
PASS=0

cleanup() {
    [ -n "$FAKE_PID" ] && kill "$FAKE_PID" 2>/dev/null || true
    wait 2>/dev/null || true
    rm -rf "$WORK"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $*"
    echo "---- fake bootloader log ----"
    cat "$WORK/fake.log" 2>/dev/null || true
    exit 1
}

ok() {
    PASS=$((PASS + 1))
    echo "ok - $*"
}

# Fake firmware .bin whose vector table points into the given slot.
make_bin() { # out reset_addr size seed
    python3 - "$@" <<'EOF'
import struct, sys
out, reset, size, seed = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3]), int(sys.argv[4])
data = bytearray((seed + i * 31) & 0xFF for i in range(size))
data[0:8] = struct.pack('<II', 0x20004FF0, reset | 1)
open(out, 'wb').write(data)
EOF
}

make_image() { # name version size seed
    for slot in A B; do
        if [ $slot = A ]; then base=0x08002D00; else base=0x08009900; fi
        make_bin "$WORK/$1.$slot.bin" $base "$3" "$4"
        "$BUILD/sbimage" create --slot $slot --version "$2" --name "$1" \
            "$WORK/$1.$slot.bin" "$WORK/$1.$slot.sbi" > /dev/null
    done
}

start_fake() { # extra args...
    [ -n "$FAKE_PID" ] && { kill "$FAKE_PID"; wait "$FAKE_PID" 2>/dev/null || true; }
    : > "$WORK/fake.log"
    "$BUILD/fake_bootloader" --flash "$WORK/flash.bin" "$@" >> "$WORK/fake.log" 2>&1 &
    FAKE_PID=$!
    for _ in $(seq 50); do
        PTY=$(head -n1 "$WORK/fake.log" 2>/dev/null || true)
        [[ "$PTY" == /dev/* ]] && return 0
        sleep 0.1
    done
    fail "fake bootloader did not start"
}

sbf() { "$BUILD/sbflash" -p "$PTY" -w 3000 -q "$@"; }

make_image blink 1.0.0 1500 1
make_image thermo 2.0.0 3001 2
make_image broken 3.0.0 2000 3

# ---- 1. empty board -----------------------------------------------------
start_fake
sbf -s info > "$WORK/out" || fail "info on empty board"
grep -q "Slot A     : empty" "$WORK/out" || fail "slot A should be empty"
ok "empty board: both slots empty"

# ---- 2. first image goes to slot A, boots on trial, confirms ------------
sbf update "$WORK/blink.A.sbi" "$WORK/blink.B.sbi" > "$WORK/out" || fail "update v1"
grep -q "to slot A" "$WORK/out" || fail "v1 should go to slot A"
sleep 0.3
grep -q "booting slot A (trial 1/3)" "$WORK/fake.log" || fail "v1 trial boot"
grep -q "slot A: self-test passed, CONFIRMED" "$WORK/fake.log" || fail "v1 confirm"
sbf -s info > "$WORK/out"
grep -q "blink .*1.0.0.*<- active" "$WORK/out" || fail "v1 should be active"
ok "v1 installed in slot A, trial boot, confirmed"

# ---- 3. update to v2: must go to the OTHER slot -------------------------
sbf update "$WORK/thermo.A.sbi" "$WORK/thermo.B.sbi" > "$WORK/out" || fail "update v2"
grep -q "to slot B" "$WORK/out" || fail "v2 should go to slot B"
sleep 0.3
grep -q "slot B: self-test passed, CONFIRMED" "$WORK/fake.log" || fail "v2 confirm"
sbf -s info > "$WORK/out"
grep -q "thermo .*2.0.0.*<- active" "$WORK/out" || fail "v2 should be active"
grep -q "blink .*1.0.0" "$WORK/out" || fail "v1 should still be in slot A"
ok "v2 went to slot B (A kept as fallback), confirmed"

# ---- 4. a broken update that never confirms: automatic rollback ---------
start_fake --app-confirms no   # same flash file = same board, new behaviour
sbf update "$WORK/broken.A.sbi" "$WORK/broken.B.sbi" > "$WORK/out" || fail "update v3"
grep -q "to slot A" "$WORK/out" || fail "v3 should go to slot A"
sbf boot > /dev/null   # watchdog reset #1 -> trial 2
sbf boot > /dev/null   # watchdog reset #2 -> trial 3
sbf boot > /dev/null   # watchdog reset #3 -> give up
sleep 0.3
for n in 1 2 3; do
    grep -q "booting slot A (trial $n/3)" "$WORK/fake.log" || fail "v3 trial $n"
done
grep -q "booting slot B: new image never confirmed: ROLLED BACK" "$WORK/fake.log" \
    || fail "rollback to B"
sbf -s info > "$WORK/out"
grep -q "thermo .*<- active" "$WORK/out" || fail "v2 should be active again"
grep -q "broken .*FAILED its trial" "$WORK/out" || fail "v3 should be marked failed"
ok "broken v3: 3 trial boots, then automatic rollback to v2"

# ---- 5. manual switch with "use" ----------------------------------------
sbf -s use A > /dev/null || fail "use A"
sbf -s info > "$WORK/out"
grep -q "broken .*<- active" "$WORK/out" || fail "use A should make A active"
sbf -s use B > /dev/null
ok "'use A' / 'use B' switch the active image by hand"

# ---- 6. refusals --------------------------------------------------------
if sbf -s update "$WORK/blink.B.sbi" > "$WORK/out" 2>&1; then
    fail "an image for the ACTIVE slot B must be refused"
fi
grep -q "holds the running firmware" "$WORK/out" || fail "wrong-slot message"
ok "image built only for the active slot is refused with a clear message"

cp "$WORK/blink.A.sbi" "$WORK/damaged.sbi"
printf '\x00\x00\x00' | dd of="$WORK/damaged.sbi" bs=1 seek=200 conv=notrunc 2>/dev/null
if sbf -s update "$WORK/damaged.sbi" > "$WORK/out" 2>&1; then
    fail "damaged file must be refused"
fi
grep -q "CRC32 mismatch" "$WORK/out" || fail "damaged-file message"
ok "damaged .sbi file is refused before anything is sent"

echo "integration: $PASS scenarios passed"
