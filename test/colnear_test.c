/* host test: COLOR rejects a far pen (orange #FF8800 never takes rig 32's lime 9ECE6A) and keeps a close one.
   run: make test */
#include <stdio.h>
typedef unsigned int ULONG;
typedef int LONG;
#include "../colnear.h"

static int bad;
static void want(ULONG a, ULONG b, int near)
{
    if (colNear(a, b) != near) { bad++; printf("FAIL %06X vs %06X: %s, want %s\n", a, b, near ? "far" : "near", near ? "near" : "far"); }
}

int main(void)
{
    /* rig 32 Workbench pens 0..15 (scratchpad hccolor/pal.txt): none is close to orange */
    static const ULONG wb[] = { 0x1A1B26, 0x414868, 0xA9B1D6, 0x7AA2F7, 0x3E4254, 0x0E0E14, 0x9ECE6A, 0x0E0E14,
                                0x1F2130, 0x414868, 0x61677F, 0x3E4254, 0x3E4254, 0x0E0E14, 0x9ECE6A, 0x0E0E14 };
    unsigned i;
    for (i = 0; i < 16; i++) want(0xFF8800, wb[i], 0);
    want(0xFF8800, 0xFF8800, 1);     /* a free pen set exactly */
    want(0xFF8800, 0xF08010, 1);     /* a shared pen a few steps off */
    want(0xFF8800, 0xDF8E1D, 1);     /* a theme orange-yellow: 1901 */
    want(0x7AA2F7, 0x7AA2F7, 1);
    want(0x000000, 0xFFFFFF, 0);
    printf(bad ? "[ERROR] %d COLOR closeness cases wrong\n" : "[OK] COLOR takes close pens only, never lime for orange\n", bad);
    return bad != 0;
}
