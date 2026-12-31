#!/bin/sh
# Runs test/e2e.py with a SolidPing server in test mode (the one on port 4000 if there is one) and the QEMU build.
# The server takes reports of a problem: a made-up repository, and a GitHub it never reaches.
# It does not reach the sites of its made-up checks either: those that answer would resolve their incident two minutes
# after the start, in the middle of the test.
set -eu
cd "$(dirname "$0")/.."

if ! curl -sf http://localhost:4000/api/mgmt/version >/dev/null; then
	docker rm -f esp32-display-server >/dev/null 2>&1 || true
	docker run -d --name esp32-display-server -p 4000:4000 -e SP_RUNMODE=test \
		-e SP_APP_GITHUB_ISSUES_TOKEN=made-up -e SP_APP_GITHUB_REPO=acme/reports --add-host api.github.com:127.0.0.1 \
		--add-host acme.com:127.0.0.1 --add-host example.com:127.0.0.1 \
		"ghcr.io/solidping/solidping:$1" >/dev/null
	started=esp32-display-server
	for _ in $(seq 60); do
		curl -sf http://localhost:4000/api/mgmt/version >/dev/null && break
		sleep 1
	done
fi
test/qemu.sh
trap 'docker rm -f esp32-display-qemu ${started:-} >/dev/null' EXIT
SOLIDPING_CONTAINER=${started:-} test/e2e.py
test/small.sh
