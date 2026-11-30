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
