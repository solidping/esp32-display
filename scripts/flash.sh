#!/bin/sh
# Flashes a display plugged in by USB: scripts/flash.sh <port> <firmware.bin>. Needs uv. Its settings are kept.
set -eu
PORT=$1
FIRMWARE=$2

# The file is an image of the flash from address 0. The settings are at 0x9000 (partitions.csv): that part
# is not written.
PARTS=$(mktemp -d)
trap 'rm -rf "$PARTS"' EXIT
dd if="$FIRMWARE" of="$PARTS/boot.bin" bs=4096 count=9 2>/dev/null
dd if="$FIRMWARE" of="$PARTS/slot.bin" bs=4096 skip=25 count=2 2>/dev/null
dd if="$FIRMWARE" of="$PARTS/app.bin" bs=4096 skip=32 2>/dev/null

uvx esptool --chip esp32s3 --port "$PORT" write-flash \
	0x0 "$PARTS/boot.bin" 0x19000 "$PARTS/slot.bin" 0x20000 "$PARTS/app.bin"
