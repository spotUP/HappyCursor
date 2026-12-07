/* COLOR's "close enough" test, ours and not the ROM's: PRECISION_GUI + OBP_FailIfBad still took lime 9ECE6A for orange
   FF8800 on rig 32's full 16-pen Workbench (owner 2026-11-30: "lime color now"), so the tolerance graphics uses is no
   guard. dist is the squared 8-bit RGB distance; a pen is close when every gun is off by about 48 or less on average
   (3 * 48 * 48). Shared with the host test (test/colnear_test.c); the includer supplies ULONG and LONG. */
#define COLNEAR 6912L
static LONG dist(ULONG a, ULONG b)
{
    LONG r = (LONG)(a >> 16 & 0xff) - (LONG)(b >> 16 & 0xff), g = (LONG)(a >> 8 & 0xff) - (LONG)(b >> 8 & 0xff),
         l = (LONG)(a & 0xff) - (LONG)(b & 0xff);
    return r * r + g * g + l * l;
}
static int colNear(ULONG want, ULONG got) { return dist(want, got) <= COLNEAR; }

/* COLOR with no close pen (planar only): the pen nearest want among those that stand out from the background colour
   bgc, -1 when none does (then the stock pen). No pen's colour is changed, only one is picked. */
#define COLVIS 12288L /* visible: about 64 or more off per gun on average from bg (3 * 64 * 64); rig 0E0E14 on 1A1B26 is 637 */
static int colVisible(ULONG want, ULONG bgc, const ULONG *pal, int n)
{
    int i, best = -1;
    LONG bd = 0, d;
    for (i = 0; i < n; i++) {
        if (dist(pal[i], bgc) < COLVIS) continue;
        d = dist(want, pal[i]);
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}
