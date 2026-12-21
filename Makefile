# ThermoPrint for Cardputer Zero
#
# Targets:
#   make            host build (compile check, LVGL framebuffer backend)
#   make device     AArch64 build for the CardputerZero
#   make preview    render 320x170 PNG mockups into build/preview/shots
#   make test       build and run unit tests + CLI harness tests
#   make stage      Debian staging tree under build/stage
#   make deb        build the .deb package (needs a device binary)
#   make install    copy the staged tree into /usr/share/APPLaunch (root only)
#   make check      validate desktop entry, icon and binary
#   make clean

SHELL := /bin/bash

-include local.env

APP_SLUG      ?= thermoprint
APP_TITLE     ?= ThermoPrint
APP_VERSION   := $(shell tr -d '[:space:]' < "$(CURDIR)/VERSION")
APP_SUMMARY   ?= Print text and images on Fichero D11S and Cat thermal printers
MAINTAINER    ?= Publius <liptoon@gmail.com>
HOMEPAGE      ?= https://github.com/Liptoon/cardputerzero-thermoprint
ARCH          ?= arm64

LVGL_DIR      ?= third_party/lvgl
LVGL_REF      ?= v9.5.0
BUILD_ROOT    ?= build
DIST_DIR      ?= dist

DEVICE_CROSS_COMPILE ?= aarch64-linux-gnu-
CROSS_COMPILE ?=
CROSS_SYSROOT ?=
STATIC ?= $(if $(CROSS_COMPILE),$(if $(CROSS_SYSROOT),0,1),0)

TARGET     := $(if $(CROSS_COMPILE),device,host)
BUILD_DIR  := $(BUILD_ROOT)/$(TARGET)
LVGL_BUILD := $(BUILD_DIR)/lvgl
LVGL_LIB   := $(LVGL_BUILD)/lib/liblvgl.a

ifeq ($(CROSS_COMPILE),)
BIN := $(BUILD_DIR)/bin/$(APP_SLUG)
else
BIN := $(DIST_DIR)/$(APP_SLUG)
endif
DIST_BIN := $(DIST_DIR)/$(APP_SLUG)

CC  := $(CROSS_COMPILE)gcc
CXX := $(CROSS_COMPILE)g++
PKG_CONFIG := $(if $(CROSS_COMPILE),$(CROSS_COMPILE)pkg-config,pkg-config)
CMAKE_CROSS_ARGS := $(if $(CROSS_COMPILE),-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64)

CXX_SOURCES := \
	core/settings.cpp \
	core/theme.cpp \
	core/i18n.cpp \
	core/text_layout.cpp \
	core/stb_impl.cpp \
	core/image_pipeline.cpp \
	core/text_file.cpp \
	printers/protocols.cpp \
	printers/print_job.cpp \
	transport/bluez.cpp \
	transport/fake_transport.cpp \
	transport/manager.cpp \
	platform/paths.cpp \
	platform/log.cpp \
	platform/display.cpp \
	platform/keypad.cpp \
	ui/style.cpp \
	ui/bitmap_image.cpp \
	ui/ui.cpp

MAIN_SOURCES := src/main.cpp
ALL_CXX_SOURCES := $(MAIN_SOURCES) $(CXX_SOURCES)
C_SOURCES := ui/icons_gen.c $(sort $(wildcard ui/fonts/lv_font_inter_*.c))

CXX_OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/obj/%.o,$(ALL_CXX_SOURCES))
LIB_CXX_OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/obj/%.o,$(CXX_SOURCES))
C_OBJECTS := $(patsubst %.c,$(BUILD_DIR)/obj/%.o,$(C_SOURCES))

CPPFLAGS := -DLV_CONF_PATH='"$(abspath lv_conf.h)"' -DAPP_TITLE='"$(APP_TITLE)"' -DAPP_VERSION='"$(APP_VERSION)"' \
            -I$(LVGL_DIR) -I. -Ithird_party \
            $(if $(CROSS_SYSROOT),-idirafter $(CROSS_SYSROOT)/usr/include)
CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra $(CPPFLAGS)
CFLAGS   := -O2 -g -Wall -Wextra $(CPPFLAGS)
SYS_LIBS := $(shell $(PKG_CONFIG) --libs libsystemd 2>/dev/null || echo -lsystemd) -lbluetooth
SHLIB_UNDEF := -Wl,--allow-shlib-undefined
LDLIBS   := -L$(dir $(LVGL_LIB)) -llvgl -lm -lpthread $(SYS_LIBS) \
            $(if $(CROSS_SYSROOT),-L$(CROSS_SYSROOT)/usr/lib/aarch64-linux-gnu $(SHLIB_UNDEF))

CHECK_BIN := $(if $(wildcard $(DIST_BIN)),$(DIST_BIN),$(BIN))

STAGE_DIR := $(BUILD_ROOT)/stage
STAGE_BIN ?= $(DIST_BIN)
PREVIEW   := $(BUILD_ROOT)/host/preview
TESTS_DIR := $(BUILD_ROOT)/host/tests

.PHONY: all device dist lvgl lvgl-fetch preview test stage deb install check clean deploy

all: $(BIN)

device:
	@command -v $(DEVICE_CROSS_COMPILE)g++ >/dev/null 2>&1 || { \
		echo "error: $(DEVICE_CROSS_COMPILE)g++ not found (install g++-aarch64-linux-gnu)"; exit 1; }
	$(MAKE) CROSS_COMPILE=$(DEVICE_CROSS_COMPILE) CROSS_SYSROOT=$(CROSS_SYSROOT) STATIC=$(STATIC) all

dist:
	$(MAKE) device

lvgl: $(LVGL_LIB)

lvgl-fetch:
	./tools/fetch-lvgl.sh

$(LVGL_DIR)/CMakeLists.txt:
	LVGL_DIR="$(abspath $(LVGL_DIR))" LVGL_REF="$(LVGL_REF)" ./tools/fetch-lvgl.sh

$(LVGL_LIB): lv_conf.h $(LVGL_DIR)/CMakeLists.txt
	@mkdir -p $(LVGL_BUILD)
	cmake -S $(LVGL_DIR) -B $(LVGL_BUILD) \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_C_COMPILER=$(CC) \
		-DCMAKE_CXX_COMPILER=$(CXX) \
		$(CMAKE_CROSS_ARGS) \
		-DLV_BUILD_CONF_PATH="$(abspath lv_conf.h)" \
		-DCONFIG_LV_BUILD_DEMOS=OFF \
		-DCONFIG_LV_BUILD_EXAMPLES=OFF
	cmake --build $(LVGL_BUILD) -j$(shell nproc)

$(BUILD_DIR)/obj/%.o: %.cpp Makefile lv_conf.h VERSION
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/obj/%.o: %.c Makefile lv_conf.h VERSION
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN): $(CXX_OBJECTS) $(C_OBJECTS) $(LVGL_LIB)
	@mkdir -p $(dir $@)
	$(CXX) $(CXX_OBJECTS) $(C_OBJECTS) -o $@ $(LDLIBS) \
		$(if $(filter 1,$(STATIC)),-static -s,$(if $(CROSS_COMPILE),-static-libstdc++ -static-libgcc -s))
	@echo "built: $@"

$(PREVIEW): tests/preview_screens.cpp $(LIB_CXX_OBJECTS) $(C_OBJECTS) $(LVGL_LIB)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) tests/preview_screens.cpp $(LIB_CXX_OBJECTS) $(C_OBJECTS) -o $@ $(LDLIBS)

preview: $(LVGL_LIB) $(PREVIEW)
	@rm -rf $(BUILD_ROOT)/preview/shots
	@mkdir -p $(BUILD_ROOT)/preview/shots
	cd "$(CURDIR)" && THERMOPRINT_ASSETS="$(CURDIR)/assets" ./$(PREVIEW) $(BUILD_ROOT)/preview/shots
	@if command -v magick >/dev/null 2>&1; then \
		for f in $(BUILD_ROOT)/preview/shots/*.ppm; do magick "$$f" "$${f%.ppm}.png"; done; \
	else echo "install ImageMagick to convert PPM snapshots to PNG"; fi

test: $(LIB_CXX_OBJECTS) $(C_OBJECTS) $(BIN)
	@mkdir -p $(TESTS_DIR)
	@bash tests/run_tests.sh

stage:
	@test -f $(STAGE_BIN) || { echo "error: $(STAGE_BIN) missing; run 'make device' first"; exit 1; }
	rm -rf $(STAGE_DIR)
	mkdir -p $(STAGE_DIR)/usr/share/APPLaunch/applications \
	         $(STAGE_DIR)/usr/share/APPLaunch/bin \
	         $(STAGE_DIR)/usr/share/APPLaunch/share/images \
	         $(STAGE_DIR)/usr/share/APPLaunch/share/thermoprint \
	         $(STAGE_DIR)/DEBIAN
	install -m 755 $(STAGE_BIN) $(STAGE_DIR)/usr/share/APPLaunch/bin/$(APP_SLUG)
	install -m 755 applaunch/bin/run-thermoprint $(STAGE_DIR)/usr/share/APPLaunch/bin/
	install -m 644 applaunch/applications/$(APP_SLUG).desktop \
		$(STAGE_DIR)/usr/share/APPLaunch/applications/
	install -m 644 applaunch/share/images/$(APP_SLUG).png \
		$(STAGE_DIR)/usr/share/APPLaunch/share/images/
	cp -a assets/fonts assets/samples $(STAGE_DIR)/usr/share/APPLaunch/share/thermoprint/
	@printf '%s\n' \
		'Package: $(APP_SLUG)' \
		'Version: $(APP_VERSION)' \
		'Architecture: $(ARCH)' \
		'Maintainer: $(MAINTAINER)' \
		'Section: APPLaunch' \
		'Priority: optional' \
		'Homepage: $(HOMEPAGE)' \
		'Description: $(APP_SUMMARY)' \
		> $(STAGE_DIR)/DEBIAN/control
	@echo "staged: $(STAGE_DIR)"

deb: dist stage
	@command -v dpkg-deb >/dev/null 2>&1 || { echo "error: dpkg-deb not installed"; exit 1; }
	dpkg-deb --root-owner-group -b $(STAGE_DIR) $(DIST_DIR)/$(APP_SLUG)_$(APP_VERSION)_$(ARCH).deb
	@echo "deb: $(DIST_DIR)/$(APP_SLUG)_$(APP_VERSION)_$(ARCH).deb"

install: stage
	@test "$$(id -u)" -eq 0 || { echo "error: run as root, no sudo wrapper here"; exit 1; }
	cp -a $(STAGE_DIR)/usr/share/APPLaunch/. /usr/share/APPLaunch/
	@if systemctl list-unit-files APPLaunch.service 2>/dev/null | grep -q '^APPLaunch.service'; then \
		systemctl restart APPLaunch.service; \
	elif systemctl list-unit-files applaunch.service 2>/dev/null | grep -q '^applaunch.service'; then \
		systemctl restart applaunch.service; \
	else \
		echo "no APPLaunch systemd unit; launcher detects new entries by itself"; \
	fi
	@echo "installed; APPLaunch restarted when a matching unit exists"

deploy:
	./tools/deploy.sh \
		$(if $(HOST),--host $(HOST)) \
		$(if $(PORT),--port $(PORT)) \
		$(if $(KEY),--key $(KEY)) \
		$(if $(METHOD),--method $(METHOD)) \
		$(if $(NO_BUILD),--no-build) \
		$(if $(DRY_RUN),--dry-run)

check: $(if $(wildcard $(DIST_BIN)),,$(BIN))
	@test -x $(CHECK_BIN) && echo "binary ok: $(CHECK_BIN)"
	@grep -q '^\[Desktop Entry\]$$' applaunch/applications/$(APP_SLUG).desktop && echo "desktop header ok"
	@grep -q '^Name=.\+' applaunch/applications/$(APP_SLUG).desktop && echo "desktop Name ok"
	@grep -q '^Exec=.\+' applaunch/applications/$(APP_SLUG).desktop && echo "desktop Exec ok"
	@test -f applaunch/share/images/$(APP_SLUG).png && echo "icon ok"
	@test "$$(python3 -c 'import json; print(json.load(open("app-builder.json")).get("version",""))')" = "$(APP_VERSION)" \
		&& echo "version ok: $(APP_VERSION)"
	@file $(CHECK_BIN)

clean:
	rm -rf $(BUILD_ROOT) $(DIST_DIR)
