/* the rainbow's copper WAIT position (colour clocks) for a cursor whose first pixel is screen pixel left.
   The colour shows at DIW lores coordinate 2 h + lead, and the copper honours a WAIT only on the even colour clock
   grid (4 lores pixels). Rounding down put the shared pen's colour up to 3 lores pixels (7 hires) left of the
   cursor, on other pixels in that pen (owner: "it spills copper colors to the left of the cursor"); so both the
   pixel-to-lores step and the grid step round up: the colour starts on the cursor's first pixel or up to 3 lores
   pixels inside it, never before. Shared with the host test (test/rbwait_test.c). */
#ifndef RBWAIT_H
#define RBWAIT_H
/* low resolution pixels from a WAIT's grid position to the first pixel the MOVE after it colours: the WAIT wakes
   and the MOVE runs in 2 colour clocks. Chipset timing, the same in every screen mode. Measured on the prefs
   swatches (FS-UAE AGA, PAL hires laced, diw 129): WAITs at 96, 110, 124 coloured from lores pixel 67, 95, 123.
   It was 11, taken from a cursor whose pen had no other pixel to its left: 11 starts the colour 7 lores pixels
   early, which only showed once the swatches put the same pen left of the wait */
#define LEAD 4
static inline short rbWaitH(short diw, short left, short hs, short lead)
{
    short v = diw + ((left + (1 << hs) - 1) >> hs) - lead;
    return v < 0 ? 0 : ((v + 3) >> 2) << 1;
}
#endif
