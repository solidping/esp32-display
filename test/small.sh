#!/bin/sh
# Runs test/small.py with the interface of the small displays in QEMU. It needs the server of test/run.sh on port 4000 and
# `make build BOARD=qemu EXTRA=test/small.defaults`. Its ports are not those of test/qemu.sh: both run at the same time.
set -eu
cd "$(dirname "$0")/.."
IDF_VERSION=$(sed -n 's/^IDF_VERSION := //p' Makefile)

cp dist/solidping-display-qemu-small.bin build-qemu-small/flash.bin
truncate -s 16M build-qemu-small/flash.bin
docker rm -f esp32-display-small >/dev/null 2>&1 || true
trap 'docker rm -f esp32-display-small >/dev/null' EXIT
docker run -d --name esp32-display-small --network host -v "$PWD/build-qemu-small:/build" \
	"espressif/idf:$IDF_VERSION" qemu-system-xtensa -display none -machine esp32s3 \
	-serial tcp:127.0.0.1:8075,server=on,wait=off \
	-drive file=/build/flash.bin,if=mtd,format=raw \
	-global driver=timer.esp32s3.timg,property=wdt_disable,value=true \
	-nic user,id=net,model=open_eth,hostfwd=tcp:127.0.0.1:8074-:80 >/dev/null
test/small.py
