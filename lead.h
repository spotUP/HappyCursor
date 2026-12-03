#ifndef LEAD
/* no code in this file: happycursor.c has no startup code, its first function is the program's entry, and it
   needs LEAD above that function */
/* low resolution pixels from a WAIT's grid position to the first pixel the MOVE after it colours: the WAIT wakes
   and the MOVE runs in 2 colour clocks. Chipset timing, the same in every screen mode. Measured on the prefs
   swatches (FS-UAE AGA, PAL hires laced, diw 129): WAITs at 96, 110, 124 coloured from lores pixel 67, 95, 123.
   It was 11, taken from a cursor whose pen had no other pixel to its left: 11 starts the colour 7 lores pixels
   early, which only showed once the swatches put the same pen left of the wait */
#define LEAD 4
#endif
