# The firmware builds in Espressif's Docker image, the simulator with the C compiler of the computer.
# renovate: datasource=docker depName=espressif/idf
IDF_VERSION := v6.1.1
# renovate: datasource=github-releases depName=lvgl/lvgl
LVGL_VERSION := v9.6.1
BOARD ?= fnk0104

UID := $(shell id -u)
GID := $(shell id -g)
# TEST=1: scripts/remote.py also works over the network, without any authentication.
# EXTRA=file.defaults: more options, for a trial.
NAME := $(BOARD)$(if $(TEST),-test)$(if $(EXTRA),-$(basename $(notdir $(EXTRA))))
BUILD := build-$(NAME)
# build-ccache/ keeps what was compiled: a build from scratch, here or in CI, compiles only what changed.
# ESP-IDF writes a -specs file in each build folder: compared by date, as ccache does by default, nothing is ever reused.
IDF = docker run --rm --user $(UID):$(GID) -v $(CURDIR):/project -w /project -e HOME=/tmp \
	-e CCACHE_DIR=/project/build-ccache -e CCACHE_MAXSIZE=200M -e CCACHE_COMPILERCHECK=content \
	-e IDF_GIT_SAFE_DIR=/project espressif/idf:$(IDF_VERSION)
LVGL := components/lvgl/lvgl

.PHONY: build screens test test-unit site clean

# dist/solidping-display-<board>.bin (<board>-test.bin with TEST=1): one file, flashed at address 0.
build: $(LVGL)/lvgl.h
	$(IDF) idf.py -B $(BUILD) -D SDKCONFIG=$(BUILD)/sdkconfig \
		-D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;boards/$(BOARD).defaults$(if $(TEST),;boards/test.defaults)$(if $(EXTRA),;$(EXTRA))" build merge-bin
	mkdir -p dist
	cp $(BUILD)/merged-binary.bin dist/solidping-display-$(NAME).bin

# Only the sources: the whole repository is 500 MB.
$(LVGL)/lvgl.h:
	rm -rf $(LVGL)
	git clone -q --depth 1 --branch $(LVGL_VERSION) --filter=blob:none --sparse https://github.com/lvgl/lvgl.git $(LVGL)
	git -C $(LVGL) sparse-checkout set include src

# build-host/screens/*.png: every screen, drawn by the code of the display.
CFLAGS := -g -O1 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
	-I. -Iui -I$(LVGL)
UI_ALL := $(wildcard ui/*.c ui/fonts/*.c)
UI := $(filter-out ui/small.c,$(UI_ALL))
UI_SMALL := $(filter-out ui/keyboard.c ui/monitor.c ui/report.c ui/settings.c ui/setup.c,$(UI_ALL)) # as in ui/CMakeLists.txt

build-host/lvgl.a: $(LVGL)/lvgl.h lv_conf.h
	mkdir -p build-host/lvgl
	find $(LVGL)/src -name '*.c' | xargs -P 8 -I{} sh -c 'cc -c -O1 -DLV_CONF_INCLUDE_SIMPLE -I. -o build-host/lvgl/$$(echo {} | tr / _).o {}'
	ar rcs $@ build-host/lvgl/*.o

build-host/sim: build-host/lvgl.a $(UI) $(wildcard ui/*.h sim/*)
	cc $(CFLAGS) -o $@ $(UI) sim/sim.c sim/fake.c sim/memory.c build-host/lvgl.a -lm

build-host/sim-small: build-host/lvgl.a $(UI_SMALL) $(wildcard ui/*.h sim/*)
	cc $(CFLAGS) -DUI_SMALL -o $@ $(UI_SMALL) sim/small.c sim/fake.c sim/memory.c build-host/lvgl.a -lm

# build-host/screens/small: those of the displays without touch.
screens: build-host/sim build-host/sim-small
	rm -rf build-host/screens
	mkdir -p build-host/screens/small
	build-host/sim build-host/screens
	build-host/sim-small build-host/screens/small

test-unit:
	node --test test/releases.test.mjs
	mkdir -p build-host
	cc -g -Wall -Werror -Wno-deprecated-declarations -fsanitize=address,undefined -D_GNU_SOURCE -Iui -Imain -Icomponents/cjson -o build-host/unit test/unit.c \
		ui/text.c ui/lang.c ui/ring.c main/chime.c main/form.c main/parse.c main/url.c components/cjson/cJSON.c -lm
	build-host/unit

# Needs the SolidPing server of this version in Docker, or one that already runs in test mode on port 4000.
# renovate: datasource=docker depName=solidping/solidping packageName=ghcr.io/solidping/solidping
SOLIDPING_VERSION := 0.82.0
test: test-unit
	$(MAKE) build BOARD=qemu
	$(MAKE) build BOARD=qemu EXTRA=test/small.defaults
	test/run.sh $(SOLIDPING_VERSION)

# dist/site: https://esp32-display.solidping.io, with the updates and the install button, from the GitHub releases.
# Needs Node, gh and UPDATE_KEY.
site:
	rm -rf dist/site
	mkdir -p dist
	cp -R site dist/site
	npm install --prefix build-site --no-save esp-web-tools@10
	cp -R build-site/node_modules/esp-web-tools/dist/web dist/site/web
	node scripts/releases.mjs dist/site

clean:
	rm -rf build-* dist

# build-host/display.wasm: the same interface for a web page. Needs `pip install ziglang`, for its C library.
WASM := python3 -m ziglang cc -target wasm32-wasi -Os -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -I. -Iui -I$(LVGL)

build-host/display.wasm: $(LVGL)/lvgl.h lv_conf.h $(UI) $(wildcard ui/*.h sim/*)
	mkdir -p build-host/wasm
	find $(LVGL)/src -name '*.c' | xargs -P 4 -I{} sh -c 'o=build-host/wasm/$$(echo {} | tr / _).o; test -f $$o || $(WASM) -c -o $$o {}'
	$(WASM) -mexec-model=reactor -Wall -Wl,--strip-all -o $@ $(UI) sim/web.c sim/fake.c sim/memory.c build-host/wasm/*.o
