/* host test: the rainbow step rate follows HOP (period = SPEED * HOP / 400 ms) and never truncates to zero.
   run: make test */
#include <stdio.h>
#include "../rbstep.h"

static int bad;
/* steps over 1000 ticks fed in chunks of d must equal 1000 * RBHOP / (hop * speed), rounded down */
static void check(short hop, short speed, short d)
{
    long acc = 0, want = 1000L * RBHOP / ((long)hop * speed), got = 0;
    short sub = 0, t;
    for (t = 0; t < 1000; t += d) got += rbSteps(&acc, &sub, d, hop, speed);
    if (got != want) { bad++; printf("FAIL hop=%d speed=%d d=%d: %ld steps, want %ld\n", hop, speed, d, got, want); }
}

int main(void)
{
    static const short hops[] = { 4, 5, 10, 13, 20, 40, 77, 500 }, speeds[] = { 1, 2, 3, 7 }, ds[] = { 1, 2, 5, 10 };
    unsigned i, j, k;
    long acc = 0; short sub = 0;
    for (i = 0; i < sizeof hops / sizeof *hops; i++)
        for (j = 0; j < sizeof speeds / sizeof *speeds; j++)
            for (k = 0; k < sizeof ds / sizeof *ds; k++) check(hops[i], speeds[j], ds[k]);
    /* HOP=200 (10 ticks) SPEED=1: two steps every tick, not zero */
    if (rbSteps(&acc, &sub, 1, 10, 1) != 2) { bad++; printf("FAIL HOP=200 SPEED=1 one tick: not 2 steps\n"); }
    printf(bad ? "[ERROR] %d step-rate cases wrong\n" : "[OK] rainbow step rate follows HOP\n", bad);
    return bad != 0;
}
