/* host test: the shared-pen rainbow colour must not start left of the cursor's first pixel, and must still cover
   its last pixel (pad moves). Model: a WAIT at colour clock h is honoured on the even grid (bit 0 ignored), and the
   colour shows at DIW lores coordinate 2 * (h & ~1) + lead (lead = the measured copper/display offset, LEAD).
   run: make test */
#include <stdio.h>
#include "../rbwait.h"

int main(void)
{
    int bad = 0, diw, left, hs, w, lead = LEAD;
    /* measured on the rig (prefs swatches, PAL hires laced, diw 129): the colour began on these lores pixels */
    static const int seen[][2] = { { 96, 67 }, { 110, 95 }, { 124, 123 } };
    for (w = 0; w < 3; w++)
        if (2 * seen[w][0] + LEAD - 129 != seen[w][1]) { printf("FAIL LEAD %d: wait %d colours from %d, measured %d\n", LEAD, seen[w][0], 2 * seen[w][0] + LEAD - 129, seen[w][1]); bad++; }
    for (hs = 0; hs <= 2; hs++)
        for (diw = 0x71; diw <= 0x91; diw++)
            for (left = 0; left < (320 << hs); left++)
                for (w = 1; w <= (16 << hs); w++) {
                    int h = rbWaitH(diw, left, hs, lead) & ~1;
                    int lw = w >> hs;
                    int pad = 1 + ((lw + 3) >> 3), moves = pad + 1;   /* as draw() / rbCopper */
                    long s = ((long)(2 * h + lead - diw)) << hs;       /* colour start, in screen pixels */
                    long e = s + ((long)(8 * moves) << hs);            /* first pixel back to the screen colour */
                    if (s < left || e < left + w) {
                        if (bad++ < 5) printf("FAIL hs=%d diw=%x left=%d w=%d: colour %ld..%ld, cursor %d..%d\n",
                                              hs, diw, left, w, s, e - 1, left, left + w - 1);
                    }
                }
    printf(bad ? "[ERROR] %d cases spill\n" : "[OK] no spill\n", bad);
    return bad != 0;
}
