#!/bin/sh
# Runs test/e2e.py with a SolidPing server in test mode (the one on port 4000 if there is one) and the QEMU build.
set -eu
cd "$(dirname "$0")/.."

if ! curl -sf http://localhost:4000/api/mgmt/version >/dev/null; then
	docker rm -f esp32-display-server >/dev/null 2>&1 || true
	docker run -d --name esp32-display-server -p 4000:4000 -e SP_RUNMODE=test "ghcr.io/solidping/solidping:$1" >/dev/null
	started=esp32-display-server
	for _ in $(seq 60); do
		curl -sf http://localhost:4000/api/mgmt/version >/dev/null && break
		sleep 1
	done
fi
test/qemu.sh
trap 'docker rm -f esp32-display-qemu ${started:-} >/dev/null' EXIT
test/e2e.py
