# HappyCursor: vbcc + vlink, NDK 3.2 headers, 68000, no startup code, no C library.
NDK ?= /Users/spot/Code/UP-Term/vtcon/vendor/ndk-3.2r4-Include_H
CFG ?= /Users/spot/Code/UP-Term/vtcon/build/vbcc-aos68k.cfg

# happycursor.o links first: its entry() must be the first code in the binary
HappyCursor: happycursor.o piccopper.o
	vlink -bamigahunk -x -Bstatic -Cvbcc -nostdlib -s -o $@ happycursor.o piccopper.o

happycursor.o: happycursor.c colnear.h rbwait.h lead.h copgeo.h rbstep.h hcmsg.h grad.h hk2.h piccopper.h include/happycursor.h
	vc +$(CFG) -I$(NDK) -cpu=68000 -O1 -c99 -warn=-1 -dontwarn=79,163,166,167,168,170,306,307,81 -c -o $@ happycursor.c

# piccopper.c/h: copied unchanged from SuperType (the UCopShare registry writer); edit there, copy here
piccopper.o: piccopper.c piccopper.h
	vc +$(CFG) -I$(NDK) -cpu=68000 -O2 -c99 -warn=-1 -dontwarn=79,163,166,167,168,170,306,307,81 -c -o $@ piccopper.c

clean:
	rm -f happycursor.o piccopper.o HappyCursor

.PHONY: test
test:
	cc -O2 -Wall -o test/rbwait_test test/rbwait_test.c && ./test/rbwait_test
	cc -O2 -Wall -o test/rbstep_test test/rbstep_test.c && ./test/rbstep_test
	cc -O2 -Wall -o test/hcmsg_test test/hcmsg_test.c && ./test/hcmsg_test
	cc -O2 -Wall -o test/colnear_test test/colnear_test.c && ./test/colnear_test
	cc -O2 -Wall -o test/prefs_test test/prefs_test.c && ./test/prefs_test
	cc -O2 -Wall -o test/hk2_test test/hk2_test.c && ./test/hk2_test
	cc -O2 -Wall -o test/pcptest test/pcptest.c && ./test/pcptest
	cc -O2 -Wall -o test/rbline_test test/rbline_test.c && ./test/rbline_test

# MUI prefs editor (bebbo gcc + libnix, up-mcc classes opened by name at run time; only the header is needed here)
UPMCC ?= $(HOME)/Code/MusicPlayer/third_party/up-mcc
AGCC ?= $(HOME)/opt/amiga/bin/m68k-amigaos-gcc
HappyCursorPrefs: HappyCursorPrefs.c piccopper.c piccopper.h grad.h hcprefs.h hcpresets.h rbwait.h lead.h copgeo.h include/happycursor.h
	$(AGCC) -m68020 -mcrt=nix20 -fomit-frame-pointer -Os -Wall -I$(UPMCC)/include -o $@ HappyCursorPrefs.c piccopper.c -lmui -lamiga
.PHONY: clean test
