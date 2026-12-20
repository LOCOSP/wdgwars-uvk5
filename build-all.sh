#!/bin/sh
# Builds all four WDGWARS images. Every profile is compiled in its own clean copy of
# the tree, so objects from one profile can never leak into another image.
# usage: ./build-all.sh [version]      output: ./release-bin/
# needs: arm-none-eabi-gcc (tested with 13.3.1), make, python3 with crcmod
set -e
VER=${1:-0.4.1}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/release-bin
mkdir -p "$OUT"
COMMON="ENABLE_WDG_FIXES=1 ENABLE_HUD_MAIN=1 ENABLE_HUD_STATUS=1 ENABLE_HUD_MENU=1 ENABLE_UART_STREAM=1 ENABLE_BOOT_LOGO=1 ENABLE_BOOT_ANIM=1 AUTHOR_STRING=WDGWARS"
APRS="ENABLE_APRS_RX=1 ENABLE_APRS_TX=1 ENABLE_SCAN_RANGES=0 ENABLE_COPY_CHAN_TO_VFO=0"
FM="ENABLE_DTMF_CALLING=0 ENABLE_VOX=0"
one() {
    name=$1; shift
    work=$(mktemp -d)
    (cd "$HERE" && tar cf - --exclude ./.git --exclude ./release-bin .) | tar xf - -C "$work"
    (cd "$work" && make clean >/dev/null 2>&1; make -j4 "$@" >/dev/null)
    cp "$work/firmware.bin" "$OUT/$name.bin"
    [ -f "$work/firmware.packed.bin" ] && cp "$work/firmware.packed.bin" "$OUT/$name.packed.bin"
    size=$(wc -c < "$OUT/$name.bin")
    echo "$name: $size bytes, $((61440 - size)) free"
    rm -rf "$work"
}
one wdgwars-${VER}A-aprs-rxonly $COMMON $APRS ENABLE_RX_ONLY=1 VERSION_STRING=${VER}A
one wdgwars-${VER}A-aprs-full   $COMMON $APRS VERSION_STRING=${VER}A
one wdgwars-${VER}F-fm-rxonly   $COMMON $FM ENABLE_RX_ONLY=1 VERSION_STRING=${VER}F
one wdgwars-${VER}F-fm-full     $COMMON $FM VERSION_STRING=${VER}F
(cd "$OUT" && shasum -a 256 *.bin > SHA256SUMS.txt 2>/dev/null || sha256sum *.bin > SHA256SUMS.txt)
