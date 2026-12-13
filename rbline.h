/* the colour wheel's length, and the wheel position of one line of the rainbow band. Shared with the host test
   (test/rbline_test.c). */
#define WHEEL 192   /* 6 ramps of 32 */

/* rbCopper's position p for band line k (0 = the band's first line) of a band n lines high, the wheel turned by
   shift: one full wheel top to bottom, advanced as rbCopper's accumulator does, no divide (68000, no C library).
   RTG screens have no copper; fill() paints each row of the cursor in hue(rbLinePos(...)), so the colours are
   the chipset rainbow's. The caller wraps (hue). k >= 0, n >= 1 */
static short rbLinePos(short shift, short k, short n)
{
    short p = shift, acc = 0;
    while (k-- > 0)
        for (acc += WHEEL; acc >= n; acc -= n) p++;
    return p;
}
