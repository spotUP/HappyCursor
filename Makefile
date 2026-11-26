# BlinkMofoBlink: vbcc + vlink, NDK 3.2 headers, 68000, no startup code, no C library.
NDK ?= /Users/spot/Code/UP-Term/vtcon/vendor/ndk-3.2r4-Include_H
CFG ?= /Users/spot/Code/UP-Term/vtcon/build/vbcc-aos68k.cfg

BlinkMofoBlink: blinkmofoblink.o
	vlink -bamigahunk -x -Bstatic -Cvbcc -nostdlib -s -o $@ blinkmofoblink.o

blinkmofoblink.o: blinkmofoblink.c
	vc +$(CFG) -I$(NDK) -cpu=68000 -O2 -c99 -warn=-1 -dontwarn=79,163,166,167,168,170,306,307,81 -c -o $@ blinkmofoblink.c

clean:
	rm -f blinkmofoblink.o BlinkMofoBlink
