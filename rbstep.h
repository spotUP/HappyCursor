/* the rainbow's step count for d ticks gone. The step period is SPEED ticks scaled by HOP against the default
   hop of RBHOP ticks: the default hop (40 ticks) steps half as fast, a hop of 10 ticks 2x as fast, so BARS=JUMP keeps pace with the hop.
   Fixed point: acc counts hop-scaled ticks in units of 1/RBHOP tick, so a period under one tick (HOP=200 SPEED=1)
   gives more than one step per tick instead of truncating to none. No multiply or divide (68000, no C library).
   hop >= 4 (HOP minimum 80 ms), speed >= 1. Shared with the host test (test/rbstep_test.c). */
#define RBHOP 20
static short rbSteps(long *acc, short *sub, short d, short hop, short speed)
{
    short n = 0;
    *acc += (d << 4) + (d << 2);   /* d * RBHOP */
    while (*acc >= hop) {
        *acc -= hop;
        if (++*sub >= speed) { *sub = 0; n++; }
    }
    return n;
}
