/* copied unchanged from spotUP/SuperType tests/pcptest.c at commit bc0ae6e: the one registry writer, edit it there and copy it again */
/* pcptest.c -- host test of piccopper's pure part (pcpGrab, pcpValid, pcpMerge, pcpDiff): the merge rule of plan
   11.8 on small fragments; build and run with `make pcptest` */
#include <stdio.h>
#include <string.h>
#define PCP_HOST
#include "../piccopper.c"

static int fails;
static UWORD stock[32];
static struct PcpEnt out[64];

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "[OK]" : "[FAIL]", what);
    if (!ok) fails++;
}

/* the value of reg on line in a merged table, -1 when no entry */
static int at(const struct PcpEnt *t, LONG n, WORD line, UWORD reg)
{
    LONG i;
    for (i = 0; i < n; i++) if (t[i].line == line && t[i].reg == reg) return t[i].val;
    return -1;
}

static int sorted(const struct PcpEnt *t, LONG n)
{
    LONG i;
    for (i = 1; i < n; i++) if (t[i].line < t[i - 1].line) return 0;
    return 1;
}

int main(void)
{
    /* picture: lines 10..19, pen 3 (0x186); cursor: lines 15..16, pen 3 and pen 1 (0x182) */
    struct PcpEnt pic[10], cur[] = { { 15, 0x182, 0x0f0 }, { 15, 0x186, 0xf00 }, { 16, 0x186, 0xf00 } };
    struct PcpEnt far[] = { { 40, 0x184, 0x00f } }, bad[] = { { 5, 0x186, 1 }, { 4, 0x186, 1 } };
    struct PcpFrag f[2];
    struct PcpSlot s[PCP_SLOTS];
    struct PcpEnt old[64];
    LONG n, on;
    int k, ok;
    for (k = 0; k < 32; k++) stock[k] = (UWORD)(0x111 * (k & 15));
    for (k = 0; k < 10; k++) { pic[k].line = (WORD)(10 + k); pic[k].reg = 0x186; pic[k].val = (UWORD)(0x100 + k); }

    /* single fragment passes through, the line after it gets the stock colour */
    f[0].e = pic; f[0].n = 10;
    n = pcpMerge(f, 1, stock, out, 64);
    for (ok = n == 11, k = 0; ok && k < 10; k++) ok = at(out, n, (WORD)(10 + k), 0x186) == 0x100 + k;
    check(ok && at(out, n, 20, 0x186) == stock[3] && sorted(out, n), "single fragment passes through, base after it");

    /* two fragments on disjoint lines both present, each closed by its base */
    f[1].e = far; f[1].n = 1;
    n = pcpMerge(f, 2, stock, out, 64);
    check(n == 13 && at(out, n, 15, 0x186) == 0x105 && at(out, n, 40, 0x184) == 0x00f && at(out, n, 41, 0x184) == stock[2]
          && at(out, n, 20, 0x186) == stock[3] && sorted(out, n), "two fragments on disjoint lines both present");

    /* overlap: the cursor (2 lines) beats the picture (10 lines) on 15 and 16, in either slot order; pen 1 has no
       other owner and goes back to stock on 16; the picture comes back on 17 */
    f[1].e = cur; f[1].n = 3;
    n = pcpMerge(f, 2, stock, out, 64);
    ok = at(out, n, 15, 0x186) == 0xf00 && at(out, n, 16, 0x186) == 0xf00 && at(out, n, 14, 0x186) == 0x104
         && at(out, n, 17, 0x186) == 0x107 && at(out, n, 15, 0x182) == 0x0f0 && at(out, n, 16, 0x182) == stock[1];
    f[0].e = cur; f[0].n = 3; f[1].e = pic; f[1].n = 10;
    on = pcpMerge(f, 2, stock, old, 64);
    check(ok && on == n && at(old, on, 15, 0x186) == 0xf00 && sorted(out, n), "overlap: fewest lines wins");

    /* close: with the picture gone the cursor's lines are followed by the stock colour, not the picture's */
    f[0].e = cur; f[0].n = 3;
    n = pcpMerge(f, 1, stock, out, 64);
    check(n == 5 && at(out, n, 17, 0x186) == stock[3] && at(out, n, 16, 0x182) == stock[1] && at(out, n, 14, 0x186) < 0,
          "close restores the base colour");
    /* the last fragment closed: an empty table, a structural change (the list goes) */
    check(pcpMerge(f, 0, stock, old, 64) == 0 && pcpDiff(out, n, old, 0) == PCP_HEAVY, "no fragment: empty, heavy");

    /* compare before store: the same merge again is no store; a value change is light; a moved line is heavy */
    f[0].e = pic; f[0].n = 10; f[1].e = cur; f[1].n = 3;
    on = pcpMerge(f, 2, stock, old, 64);
    n = pcpMerge(f, 2, stock, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_SAME, "unchanged merge: no store");
    pic[2].val = 0xabc;
    n = pcpMerge(f, 2, stock, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_LIGHT, "value change only: light (poke in place)");
    cur[0].line = 14;   /* still sorted: 14/0x182, 15/0x186, 16/0x186 */
    n = pcpMerge(f, 2, stock, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "line moved: heavy (new list)");

    /* room: -1 when out is too small, never past it */
    check(pcpMerge(f, 2, stock, out, 4) == -1, "too small an out reports -1");

    /* validation: unsorted, odd or non-colour registers refused */
    check(pcpValid(pic, 10) && pcpValid(cur, 3) && !pcpValid(bad, 2), "unsorted fragment refused");
    bad[0].reg = 0x1c0; check(!pcpValid(bad, 1), "non-colour register refused");

    /* slots: 4 clients, the 5th refused; a freed slot is taken again */
    memset(s, 0, sizeof(s));
    for (ok = 1, k = 0; k < PCP_SLOTS; k++) { WORD g = pcpGrab(s); ok = ok && g == k; if (g >= 0) s[g].owner = (struct Task *)&s[g]; }
    check(ok && pcpGrab(s) == -1, "5th client refused (4 slots)");
    s[2].owner = NULL;
    check(pcpGrab(s) == 2, "a closed slot is free again");

    printf(fails ? "[FAIL] pcptest: %d failed\n" : "[OK] pcptest passed\n", fails);
    return fails != 0;
}
