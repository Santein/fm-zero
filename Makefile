# Zerowave: fm1-dock's synths as native programs for the M5Stack CardputerZero.
#   make                 on a Mac (or a Linux desktop): the simulator, build/sim/zerowave, with SDL3
#   make cp0             the CardputerZero's build, build/cp0/ (aarch64 Linux), in Docker (debian:trixie, arm64)
#   make deb             that build as a Debian package, dist/zerowave_<version>_arm64.deb, for the device's apt
#   make check           every synth played headless from tests/<synth>.script: a WAV and the card's screens
# A synth is instruments/<id>/ (an fm1-dock module's sources) with cards/<id>.card beside it: SYNTHS lists them.
VERSION := 0.1.0
SYNTHS  := effin
PLAT    ?= sim
OUT     := build/$(PLAT)
DOCK    := vendor/fm1-dock

CC      ?= cc
CFLAGS  ?= -O2 -g
WARN    := -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers
INC     := -Isrc -I$(DOCK)/firmware/dock -I$(DOCK)/firmware/gen -I$(DOCK)/modules/lib

SRC     := src/main.c src/host.c src/shell.c src/library.c src/card.c src/draw.c
ifeq ($(PLAT),cp0)
SRC     += src/plat_cp0.c
LIBS    := -lasound -lpthread -ldl -lm
else
SRC     += src/plat_sdl.c
CFLAGS  += $(shell pkg-config --cflags sdl3)
LIBS    := $(shell pkg-config --libs sdl3) -lpthread -lm
endif

# a module as fm1-dock builds it (single-precision floats, no fused multiply-adds, integers that wrap), but as a
# shared object whose one export is its descriptor
MODFLAGS := -O2 -fPIC -shared -fvisibility=hidden -ffp-contract=off -fwrapv -fno-strict-aliasing \
            -Wno-unused-parameter -Wno-unused-function \
            '-DHB_DESC=const hb_module_t hb_module __attribute__((used, visibility("default")))'

all: $(OUT)/zerowave $(foreach s,$(SYNTHS),$(OUT)/mods/$(s).so $(OUT)/cards/$(s).card $(OUT)/cards/$(s).thumb)

$(OUT)/zerowave: $(SRC) src/zw.h | $(OUT)
	$(CC) $(CFLAGS) $(WARN) $(INC) -o $@ $(SRC) $(LIBS)

$(OUT)/mods/%.so: instruments/%/*.c | $(OUT)
	@mkdir -p $(OUT)/mods
	$(CC) $(MODFLAGS) $(INC) -Iinstruments/$* -o $@ $(wildcard instruments/$*/*.c)

$(OUT)/cards/%.card: cards/%.card | $(OUT)
	@mkdir -p $(OUT)/cards
	cp $< $@

$(OUT)/cards/%.thumb: tools/thumb.py | $(OUT)
	@mkdir -p $(OUT)/cards
	python3 tools/thumb.py instruments/$*/screen_$*.png $@

$(OUT):
	mkdir -p $@

# ---- the CardputerZero: built on its own Debian (trixie, arm64), in a container
cp0:
	docker run --rm --platform linux/arm64 -v "$(CURDIR)":/zw -w /zw debian:trixie sh -c \
	  'apt-get -qq update >/dev/null && apt-get -qq install -y gcc make libasound2-dev python3-pil >/dev/null && \
	   make PLAT=cp0 CC=gcc'

deb: cp0
	docker run --rm --platform linux/arm64 -v "$(CURDIR)":/zw -w /zw debian:trixie sh tools/deb.sh $(VERSION)

check: all
	@rm -rf build/check && mkdir -p build/check
	@for s in $(SYNTHS); do mkdir -p build/check/$$s; \
	  XDG_DATA_HOME=$(CURDIR)/build/check/data ZEROWAVE_ROOT=$(OUT) $(OUT)/zerowave --render $$s tests/$$s.script build/check/$$s/$$s.wav build/check/$$s || exit 1; \
	  python3 tools/ppm2png.py build/check/$$s/*.ppm; done
	@ZEROWAVE_ROOT=$(OUT) $(OUT)/zerowave --deck-shot build/check/deck.ppm && python3 tools/ppm2png.py build/check/deck.ppm

clean:
	rm -rf build dist

.PHONY: all cp0 deb check clean
