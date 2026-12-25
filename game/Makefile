CFLAGS ?= -O2 -Wall -Wextra -std=c11
PKG_CONFIG ?= pkg-config
PKGS := sdl2
# GPIO=1: read the arcade buttons from the Raspberry Pi's pins (needs libgpiod 2)
ifeq ($(GPIO),1)
PKGS += libgpiod
override CFLAGS += -DHAVE_GPIOD
endif
PKG_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(PKGS))
PKG_LIBS := $(shell $(PKG_CONFIG) --libs $(PKGS))

flipper: flipper.c display.h settings.h racer.h circuits.h comb.h floe.h abyss.h glim.h kettle.h tump.h questions.h magpie.h plop.h umzug.h games.h
	$(CC) $(CFLAGS) $(PKG_CFLAGS) -o $@ $< $(PKG_LIBS) -lm

test: flipper
	./flipper --selftest

clean:
	rm -f flipper

.PHONY: test clean
