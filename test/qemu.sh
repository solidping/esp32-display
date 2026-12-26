#!/bin/sh
# Starts the QEMU build on a new display: console on port 8073, remote access on port 8072. `docker rm -f` ends it.
set -eu
cd "$(dirname "$0")/.."
IDF_VERSION=$(sed -n 's/^IDF_VERSION := //p' Makefile)

cp dist/solidping-display-qemu.bin build-qemu/flash.bin
truncate -s 16M build-qemu/flash.bin
docker rm -f esp32-display-qemu >/dev/null 2>&1 || true
docker run -d --name esp32-display-qemu --network host -v "$PWD/build-qemu:/build" \
	"espressif/idf:$IDF_VERSION" qemu-system-xtensa -display none -machine esp32s3 -m 8M \
	-serial tcp:127.0.0.1:8073,server=on,wait=off \
	-drive file=/build/flash.bin,if=mtd,format=raw \
	-global driver=timer.esp32s3.timg,property=wdt_disable,value=true \
	-object filter-dump,id=dump,netdev=net,file=/build/network.pcap \
	-nic user,id=net,model=open_eth,hostfwd=tcp:127.0.0.1:8072-:80 >/dev/null
