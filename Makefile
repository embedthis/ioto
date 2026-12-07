#
#   Makefile -- Top-level Ioto Makefile
#
#   Uses pre-generated project files from projects/gmake2/.
#   Auto-detects platform. No premake5 required for building.
#
#   Only targets that work in the published source distribution belong here. Targets needing tools
#   the distribution does not carry live in .local.mk.
#
#   Use "make help" for a list of available make variable options.
#

SHELL       := /bin/bash
NAME        := ioto
APPS        := blank http unit
APP         ?= http
OPTIMIZE    ?= release
override TOP := $(shell realpath .)
BUILD       := build
BIN         := $(TOP)/$(BUILD)/bin
LOCAL       := $(strip $(wildcard ./.local.mk))

#
#   Detect make command (prefer gmake)
#
MAKE        := $(shell if which gmake >/dev/null 2>&1; then echo gmake ; else echo make ; fi) --no-print-directory

#
#   Auto-detect platform from host OS
#
UNAME       := $(shell uname -s)
ifeq ($(UNAME),Darwin)
    PLATFORM := macosx
else ifeq ($(UNAME),Linux)
    PLATFORM := linux
else ifeq ($(UNAME),FreeBSD)
    PLATFORM := freebsd
else
    $(error Unsupported platform: $(UNAME). Use premake5 to regenerate for your OS.)
endif

CONFIG      := $(OPTIMIZE)_$(PLATFORM)
PATH        := $(TOP)/bin:$(BIN):$(PATH)
CDPATH      :=

.EXPORT_ALL_VARIABLES:

.PHONY: all app app-build apps build clean config config-esp32 dump help info lib library path run switch-config \
        test test-linux verify-projects

ifndef SHOW
.SILENT:
endif

all: build

build: lib apps

#
#   Debug and release share build/bin. build/bin/.config records the configuration that built it,
#   and a different configuration removes it so no stale library, tools or apps remain.
#
switch-config:
	@if [ -f $(BIN)/.config ] && [ "$$(cat $(BIN)/.config)" != "$(CONFIG)" ] ; then \
		echo "      [Info] $(BUILD)/bin was built $$(cat $(BIN)/.config), building $(CONFIG): removing it" ; \
		rm -fr $(BIN) ; \
	fi
	@mkdir -p $(BIN)
	@echo "$(CONFIG)" > $(BIN)/.config

#
#   Build library and tools using pre-generated premake makefiles
#
lib library: switch-config
	@if [ ! -f projects/gmake2/Makefile ] ; then \
		echo "      [Error] projects/gmake2/Makefile not found. Run: cd projects && premake5 gmake" ; exit 255 ; \
	fi
	$(MAKE) -C projects/gmake2 config=$(CONFIG) verbose=$(SHOW)

#
#   Prepare apps (gen-config runs as POSTBUILDCMDS during library build)
#
config:
	@for app in $(APPS); do \
		bash bin/prepare $$app ; \
	done

# ESP_TOP selects the ESP-IDF project; APP selects the app.
config-esp32:
	@bash bin/config-esp32 $(APP) $(ESP_TOP)

#
#   Apps link libioto.a by name from another workspace, so premake omits the library dependency.
#   Name it explicitly so apps relink when the library changes.
#
APP_LDDEPS  := $(BIN)/libioto.a

#
#   Build all app binaries
#
apps: switch-config config
	@for app in $(APPS); do \
		$(MAKE) -C apps/$$app/projects/gmake2 config=$(CONFIG) verbose=$(SHOW) LDDEPS=$(APP_LDDEPS) || exit 1; \
	done

#
#   Build a specific app using pre-generated premake makefiles
#
app app-build: switch-config
	@if [ ! -d apps/$(APP) ]; then \
		echo "      [Error] Unknown app \"$(APP)\""; exit 255; \
	fi
	@if [ ! -f apps/$(APP)/projects/gmake2/Makefile ] ; then \
		echo "      [Error] apps/$(APP)/projects/gmake2/Makefile not found. Run: cd apps/$(APP)/projects && premake5 gmake" ; exit 255 ; \
	fi
	$(MAKE) -C apps/$(APP)/projects/gmake2 config=$(CONFIG) verbose=$(SHOW) LDDEPS=$(APP_LDDEPS)

#
#   Build and run a single app
#
run:
	@if [ ! -d "apps/$(APP)" ]; then \
		echo "      [Error] Unknown app \"$(APP)\""; exit 255; \
	fi
	@$(MAKE) lib
	@bash bin/prepare $(APP)
	@$(MAKE) app APP=$(APP)
	cd apps/$(APP) && $(BIN)/ioto-$(APP) -v

clean:
	@echo '       [Run] $@'
	rm -fr $(BUILD) apps/*/build
	rm -fr ./test/state ./test/*/state/certs ./test/soak/state ./test/stress/state ./test/*/.pidfile
	rm -fr test/.testme test/*/.testme test/*/certs test/scale/*/certs
	rm -f .DS_Store */.DS_Store */*/.DS_Store */*/*/.DS_Store
	rm -fr test/web/fuzz/crashes-archive/*
	find . -name .testme | xargs rm -fr
	find . -name '*K.txt' | xargs rm -f

#
#   TestMe rebuilds a test only when its source changes, so re-link all tests when libioto.a is
#   newer than the cached binaries. The suite needs the debug library (its web tests use debug-only
#   actions), so build that first, whatever OPTIMIZE says.
#
test:
	@$(MAKE) OPTIMIZE=debug build
	@./bin/prep-test.sh
	@if [ -n "$$(find test -type f -perm -u+x ! -newer $(BIN)/libioto.a -print -quit 2>/dev/null)" ] ; then \
		echo "      [Info] library is newer than the test binaries - rebuilding" ; \
		tm --rebuild test ; \
	else \
		tm test ; \
	fi

#
#   Build and run the suite under Linux in a container on a macOS host, against the working tree.
#   ARGS is passed to tm, e.g. 'make test-linux ARGS="web"'. Not in "make help" as it needs
#   Apple's container tool and a script the distribution does not carry.
#
test-linux:
	@bash bin/test-linux.sh $(ARGS)

#
#   Verify projects/gmake2 matches what projects/premake5.lua generates, so hand edits are caught.
#
verify-projects:
	@bash bin/verify-projects.sh

info:
	@VERSION=`$(BIN)/json --default 1.2.3 version package.json` ; \
	echo "      [Info] Built Ioto $${VERSION} $(OPTIMIZE) [$(PLATFORM)] — all apps"
	@echo "      [Info] Run via: \"make run APP=<name>\""

path:
	echo $(PATH)

#
#   Dump the local database contents
#
dump:
	db --schema apps/$(APP)/state/config/schema.json5 apps/$(APP)/state/db/device.db

#
#   Convenience targets for building a single app
#
blank http unit:
	@$(MAKE) lib
	@bash bin/prepare $@
	@$(MAKE) app APP=$@
	@VERSION=`$(BIN)/json --default 1.2.3 version package.json` ; \
	echo "      [Info] Built Ioto $${VERSION} $(OPTIMIZE) [$(PLATFORM)] with the \"$@\" app"
	@echo "      [Info] Run via: \"make run APP=$@\""

help:
	@echo '' >&2
	@echo 'usage: make [clean, build, run, test]' >&2
	@echo '' >&2
	@echo 'The default "make" builds all apps. To build a single app:' >&2
	@echo '' >&2
	@echo '  make http                 Build http app only' >&2
	@echo '  make blank                Build blank app only' >&2
	@echo '' >&2
	@echo 'Available apps:' >&2
	@echo '  blank  Build without an app.' >&2
	@echo '  blink  Simple blink example (ESP32 only).' >&2
	@echo '  http   Run just the web server.' >&2
	@echo '  unit   Run unit tests.' >&2
	@echo '' >&2
	@echo 'Run a specific app:' >&2
	@echo '' >&2
	@echo '  make run APP=http' >&2
	@echo '' >&2
	@echo 'Other targets:' >&2
	@echo '  make lib                  Build libioto.a and the utility tools only' >&2
	@echo '  make apps                 Build all app binaries' >&2
	@echo '  make test                 Build the debug configuration and run the unit tests' >&2
	@echo '  make clean                Remove build artifacts' >&2
	@echo '  make verify-projects      Verify projects/gmake2 matches what premake5.lua generates' >&2
	@echo '' >&2
	@echo 'Make variables:' >&2
	@echo '  OPTIMIZE=release|debug    Build configuration (default: release)' >&2
	@echo '  SHOW=1                    Show build commands' >&2
	@echo '' >&2

ifneq ($(LOCAL),)
include $(LOCAL)
endif

# vim: set expandtab tabstop=4 shiftwidth=4 softtabstop=4:
