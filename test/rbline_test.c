/* host test: rbLinePos gives each band line the wheel position rbCopper's accumulator gives it, so the RTG
   rainbow painted by fill() has the chipset rainbow's colours. run: make test */
#include <stdio.h>
#include "../rbline.h"

static int bad;

/* rbCopper's own walk, copied: start rbOff lines in, then one line at a time */
static void check(short shift, short off, short n)
{
    short p = shift, acc = 0, i, k;
    for (i = 0; i < off; i++) for (acc += WHEEL; acc >= n; acc -= n) p++;
    for (k = 0; k < n; k++) {
        short got = rbLinePos(shift, off + k, n);
        if (got != p) { bad++; printf("FAIL shift=%d off=%d n=%d k=%d: %d, want %d\n", shift, off, n, k, got, p); return; }
        for (acc += WHEEL; acc >= n; acc -= n) p++;
    }
}

int main(void)
{
    static const short ns[] = { 1, 2, 7, 8, 16, 24, 40, 64, 191, 192, 193, 400 }, shifts[] = { 0, 1, 95, 191 };
    unsigned i, j;
    short off;
    for (i = 0; i < sizeof ns / sizeof *ns; i++)
        for (j = 0; j < sizeof shifts / sizeof *shifts; j++)
            for (off = 0; off <= ns[i]; off += ns[i] > 16 ? 7 : 1) check(shifts[j], off, ns[i]);
    /* one full wheel over the band: line n is line 0 turned once */
    for (i = 0; i < sizeof ns / sizeof *ns; i++)
        if (rbLinePos(5, ns[i], ns[i]) != 5 + WHEEL) { bad++; printf("FAIL full turn n=%d\n", ns[i]); }
    printf(bad ? "rbline_test: %d FAILED\n" : "rbline_test: OK\n", bad);
    return bad != 0;
}
