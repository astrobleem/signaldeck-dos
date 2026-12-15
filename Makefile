# Build the 8088 DOS executable with Open Watcom.
DOSCC ?= wcl
.PHONY: all dos test clean

all: dos
dos: SIGNAL.EXE SDMOD.EXE

SIGNAL.EXE: tandyplay.c stream.inc dos-timing.inc dos-speaker.inc dos-meters.inc dos-modland.inc fade.inc vgz.c vgz.h
	$(DOSCC) -q -bt=dos -ms -0 -ox -w4 -we -k8192 $(DOSFLAGS) -fe=$@ tandyplay.c vgz.c

SDMOD.EXE: sdmodplay.c dos-sbmod.c dos-sbmod.h
	$(DOSCC) -q -bt=dos -ms -0 -ox -w4 -we -k8192 -dSD_MOD_DOS $(DOSFLAGS) -fe=$@ sdmodplay.c dos-sbmod.c

test: dos
	tests/dos-smoke.sh
	tests/dos-speaker.sh
	python3 tests/dos-meters.py
	tests/dos-modland-smoke.sh
	tests/dos-mod-smoke.sh
	tests/dos-vgz-smoke.sh

clean:
	rm -f SIGNAL.EXE tandyplay.o tandyplay.obj vgz.o vgz.obj SDMOD.EXE sdmodplay.o sdmodplay.obj dos-sbmod.o dos-sbmod.obj
