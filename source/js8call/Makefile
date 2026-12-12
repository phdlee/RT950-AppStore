# JS8CALL for the RT-950 Pro (GPL-3.0). 
#   make            -> build/js8call.cpk            uses the radio's keyboard (the Dock's or an installed one): small, no receiving while typing
#   make WITH_KBD=1 -> build_kbd/js8call_kbd.cpk    with keyboard: 16 KB more, goes on receiving while typing
#   make both       -> both versions
# the word list is not in the package: data/js8call.jsc (GPL-3.0, made by tools/mkdict.py) goes to disk0
# make waves -> the PC tools and the WAV files of the tests
PKG       := js8call
COMPS     := main
main_KIND := app
main_SRCS := main.c talk.c js8lib/js8_code.c js8lib/js8_rx.c js8lib/js8_msg.c js8lib/js8_dict.c
main_LDS  := ram30k.ld
ifeq ($(WITH_KBD),1)
PKG       := js8call_kbd
override BUILD := build_kbd
PKG_JSON  := package_kbd.json
main_SRCS += kbd.c
EXTRA_CFLAGS += -DWITH_KBD
endif
include ../../sdk/dock.mk
package_kbd.json: package.json tools/mkvariant.py
	$(PYTHON) -I tools/mkvariant.py package.json $@
.PHONY: both
both:
	$(MAKE) WITH_KBD=0
	$(MAKE) WITH_KBD=1

HOSTCC ?= gcc
LIBS := js8lib/js8_code.c js8lib/js8_msg.c js8lib/js8_dict.c js8lib/js8_rx.c
.PHONY: waves
waves:
	$(HOSTCC) -O2 -DJS8_HOST host/js8wav.c $(LIBS) -o build/js8wav.exe -lm
	$(HOSTCC) -O2 -DJS8_HOST host/js8dec.c $(LIBS) -o build/js8dec.exe -lm
	$(HOSTCC) -O2 -DJS8_HOST host/js8sim.c $(LIBS) -o build/js8sim.exe -lm
	$(HOSTCC) -O2 host/js8msg.c js8lib/js8_msg.c js8lib/js8_dict.c -o build/js8msg.exe
	build/js8wav host/scenes/band.txt build/band.wav 130
	build/js8wav host/scenes/ask.txt build/ask.wav 80
	build/js8wav host/scenes/fast.txt build/fast.wav 45
	build/js8wav host/scenes/turbo.txt build/turbo.wav 35
