/* copied unchanged from spotUP/SuperType tests/pcptest.c at commit 22b6f98: the one registry writer, edit it there and copy it again */
/* pcptest.c -- host test of piccopper's pure part (pcpGrab, pcpValid, pcpMerge, pcpDiff, pcpJoin): the merge rule
   of plan 11.8 on small fragments, v2's h ordering and AGA low nibbles; build and run with `make pcptest` */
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

/* the index of (line, h, reg) in a merged table, -1 when no entry */
static int idx(const struct PcpEnt *t, LONG n, WORD line, UWORD h, UWORD reg)
{
    LONG i;
    for (i = 0; i < n; i++) if (t[i].line == line && t[i].h == h && t[i].reg == reg) return (int)i;
    return -1;
}

/* the value of reg at h 0 of line in a merged table, -1 when no entry */
static int at(const struct PcpEnt *t, LONG n, WORD line, UWORD reg)
{
    int i = idx(t, n, line, 0, reg);
    return i < 0 ? -1 : t[i].val;
}

static int sorted(const struct PcpEnt *t, LONG n)
{
    LONG i;
    for (i = 1; i < n; i++)
        if (t[i].line < t[i - 1].line || (t[i].line == t[i - 1].line && t[i].h < t[i - 1].h)) return 0;
    return 1;
}

int main(void)
{
    /* picture: lines 10..19, pen 3 (0x186); cursor: lines 15..16, pen 3 and pen 1 (0x182) */
    struct PcpEnt pic[10], cur[] = { { 15, 0, 0x182, 0x0f0, 0 }, { 15, 0, 0x186, 0xf00, 0 }, { 16, 0, 0x186, 0xf00, 0 } };
    struct PcpEnt far[] = { { 40, 0, 0x184, 0x00f, 0 } }, bad[] = { { 5, 0, 0x186, 1, 0 }, { 4, 0, 0x186, 1, 0 } };
    /* Happy Cursor's screen pen path (G1): pen 1 rainbow from column 0x50, put back at 0x58, on lines 15 and 16 */
    struct PcpEnt hc[] = { { 15, 0x50, 0x182, 0xf0f, 0 }, { 15, 0x58, 0x182, 0x111, 0 },
                           { 16, 0x50, 0x182, 0x0ff, 0 }, { 16, 0x58, 0x182, 0x111, 0 } };
    /* a line-wide pen 1 on lines 15..17 (the picture's shape) and a 24-bit entry (G3) */
    struct PcpEnt wide[] = { { 15, 0, 0x182, 0x234, 0 }, { 16, 0, 0x182, 0x234, 0 }, { 17, 0, 0x182, 0x234, 0 } };
    struct PcpEnt deep[] = { { 30, 0, 0x188, 0xabc, PCP_LO | 0x123 } };
    struct PcpEnt hbad[] = { { 15, 0x58, 0x182, 1, 0 }, { 15, 0x50, 0x182, 1, 0 } };
    struct PcpFrag f[2];
    struct PcpSlot s[PCP_SLOTS];
    struct PcpEnt old[64];
    LONG n, on;
    int k, ok;
    for (k = 0; k < 32; k++) stock[k] = (UWORD)(0x111 * (k & 15));
    for (k = 0; k < 10; k++) { pic[k].line = (WORD)(10 + k); pic[k].h = 0; pic[k].reg = 0x186; pic[k].val = (UWORD)(0x100 + k); pic[k].lo = 0; }

    /* single fragment passes through, the line after it gets the stock colour */
    f[0].e = pic; f[0].n = 10;
    n = pcpMerge(f, 1, stock, 0, out, 64);
    for (ok = n == 11, k = 0; ok && k < 10; k++) ok = at(out, n, (WORD)(10 + k), 0x186) == 0x100 + k;
    check(ok && at(out, n, 20, 0x186) == stock[3] && sorted(out, n), "single fragment passes through, base after it");

    /* two fragments on disjoint lines both present, each closed by its base */
    f[1].e = far; f[1].n = 1;
    n = pcpMerge(f, 2, stock, 0, out, 64);
    check(n == 13 && at(out, n, 15, 0x186) == 0x105 && at(out, n, 40, 0x184) == 0x00f && at(out, n, 41, 0x184) == stock[2]
          && at(out, n, 20, 0x186) == stock[3] && sorted(out, n), "two fragments on disjoint lines both present");

    /* overlap: the cursor (2 lines) beats the picture (10 lines) on 15 and 16, in either slot order; pen 1 has no
       other owner and goes back to stock on 16; the picture comes back on 17 */
    f[1].e = cur; f[1].n = 3;
    n = pcpMerge(f, 2, stock, 0, out, 64);
    ok = at(out, n, 15, 0x186) == 0xf00 && at(out, n, 16, 0x186) == 0xf00 && at(out, n, 14, 0x186) == 0x104
         && at(out, n, 17, 0x186) == 0x107 && at(out, n, 15, 0x182) == 0x0f0 && at(out, n, 16, 0x182) == stock[1];
    f[0].e = cur; f[0].n = 3; f[1].e = pic; f[1].n = 10;
    on = pcpMerge(f, 2, stock, 0, old, 64);
    check(ok && on == n && at(old, on, 15, 0x186) == 0xf00 && sorted(out, n), "overlap: fewest lines wins");

    /* close: with the picture gone the cursor's lines are followed by the stock colour, not the picture's */
    f[0].e = cur; f[0].n = 3;
    n = pcpMerge(f, 1, stock, 0, out, 64);
    check(n == 5 && at(out, n, 17, 0x186) == stock[3] && at(out, n, 16, 0x182) == stock[1] && at(out, n, 14, 0x186) < 0,
          "close restores the base colour");
    /* the last fragment closed: an empty table, a structural change (the list goes) */
    check(pcpMerge(f, 0, stock, 0, old, 64) == 0 && pcpDiff(out, n, old, 0) == PCP_HEAVY, "no fragment: empty, heavy");

    /* compare before store: the same merge again is no store; a value change is light; a moved line is heavy */
    f[0].e = pic; f[0].n = 10; f[1].e = cur; f[1].n = 3;
    on = pcpMerge(f, 2, stock, 0, old, 64);
    n = pcpMerge(f, 2, stock, 0, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_SAME, "unchanged merge: no store");
    pic[2].val = 0xabc;
    n = pcpMerge(f, 2, stock, 0, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_LIGHT, "value change only: light (poke in place)");
    cur[0].line = 14;   /* still sorted: 14/0x182, 15/0x186, 16/0x186 */
    n = pcpMerge(f, 2, stock, 0, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "line moved: heavy (new list)");

    /* room: -1 when out is too small, never past it */
    check(pcpMerge(f, 2, stock, 0, out, 4) == -1, "too small an out reports -1");

    /* validation: unsorted, odd or non-colour registers refused */
    check(pcpValid(pic, 10) && pcpValid(cur, 3) && !pcpValid(bad, 2), "unsorted fragment refused");
    bad[0].reg = 0x1c0; check(!pcpValid(bad, 1), "non-colour register refused");

    /* slots: 4 clients, the 5th refused; a freed slot is taken again */
    memset(s, 0, sizeof(s));
    for (ok = 1, k = 0; k < PCP_SLOTS; k++) { WORD g = pcpGrab(s); ok = ok && g == k; if (g >= 0) s[g].owner = (struct Task *)&s[g]; }
    check(ok && pcpGrab(s) == -1, "5th client refused (4 slots)");
    s[2].owner = NULL;
    check(pcpGrab(s) == 2, "a closed slot is free again");

    /* v2 h (G1/G2): entries at (line, h) sort after h 0; the base of the line before comes at h 0 first */
    check(pcpValid(hc, 4) && !pcpValid(hbad, 2), "h: sorted by (line, h, reg), h out of order refused");
    hbad[0].h = 0xe4; check(!pcpValid(hbad, 1), "h past 0xe2 refused");
    f[0].e = hc; f[0].n = 4;
    n = pcpMerge(f, 1, stock, 0, out, 64);
    check(n == 6 && sorted(out, n) && out[0].h == 0x50 && out[0].val == 0xf0f && out[1].h == 0x58 && out[1].val == 0x111
          && at(out, n, 16, 0x182) == stock[1] && idx(out, n, 16, 0, 0x182) < idx(out, n, 16, 0x50, 0x182)
          && at(out, n, 17, 0x182) == stock[1], "h: mid-line entries in order, base at h 0 before them");
    /* merge with a line-wide fragment on the same pen: both kept, line-wide at h 0, the cursor at its column;
       the wide fragment's line 17 is not followed by a base on 17 */
    f[1].e = wide; f[1].n = 3;
    n = pcpMerge(f, 2, stock, 0, out, 64);
    check(sorted(out, n) && at(out, n, 15, 0x182) == 0x234 && at(out, n, 16, 0x182) == 0x234
          && out[idx(out, n, 15, 0x50, 0x182)].val == 0xf0f && out[idx(out, n, 16, 0x58, 0x182)].val == 0x111
          && at(out, n, 17, 0x182) == 0x234 && at(out, n, 18, 0x182) == stock[1] && n == 8, "h: merged with a line-wide fragment");
    /* tie at the same (line, h, reg) with equal line counts: the lower slot wins */
    f[0].e = hc; f[1].n = 4;
    { struct PcpEnt hc2[4]; memcpy(hc2, hc, sizeof(hc2)); hc2[0].val = 0x00f; f[1].e = hc2;
      n = pcpMerge(f, 2, stock, 0, out, 64); ok = out[idx(out, n, 15, 0x50, 0x182)].val == 0xf0f;
      f[0].e = hc2; f[1].e = hc; n = pcpMerge(f, 2, stock, 0, out, 64);
      check(ok && out[idx(out, n, 15, 0x50, 0x182)].val == 0x00f, "h: same (line, h, reg) tie, lower slot wins"); }
    /* moving the column is a structural change */
    f[0].e = hc; f[0].n = 4;
    on = pcpMerge(f, 1, stock, 0, old, 64);
    hc[0].h = 0x52; hc[2].h = 0x52;
    n = pcpMerge(f, 1, stock, 0, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "h: moved column is heavy");

    /* v2 lo (G3): kept on AGA, dropped (never written) off AGA; a lo value change is light, lo on/off heavy */
    f[0].e = deep; f[0].n = 1;
    on = pcpMerge(f, 1, stock, 1, old, 64);
    n = pcpMerge(f, 1, stock, 0, out, 64);
    check(pcpValid(deep, 1) && on == 2 && old[0].lo == (PCP_LO | 0x123) && old[1].lo == 0 && n == 2 && out[0].lo == 0
          && out[0].val == 0xabc, "lo: 24-bit pair kept on AGA, dropped off AGA");
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "lo: pair on to off is heavy");
    deep[0].lo = PCP_LO | 0x456; n = pcpMerge(f, 1, stock, 1, out, 64);
    check(pcpDiff(old, on, out, n) == PCP_LIGHT, "lo: low nibbles change only is light");
    deep[0].lo = 0x123; check(!pcpValid(deep, 1), "lo without PCP_LO refused");

    /* v2 G5: a NULL UCopIns is reclaimable, a foreign list is not */
    check(pcpOurs((void *)0, &s[0]) && pcpOurs(&s[0], &s[0]) && pcpOurs((void *)0, (void *)0) && !pcpOurs(&s[1], &s[0])
          && !pcpOurs(&s[1], (void *)0), "NULL UCopIns reclaimed, foreign list yields");

    /* v2 join: a version 1 registry or another ViewPort is refused, our own version joins */
    memset(s, 0, sizeof(s));
    check(pcpJoin(1, &s[0], &s[0], s) == -1 && pcpJoin(PCP_VERSION, &s[0], &s[1], s) == -1
          && pcpJoin(PCP_VERSION, (void *)0, &s[0], s) == -1 && pcpJoin(PCP_VERSION, &s[0], &s[0], s) == 0,
          "join: version 1, other or dropped ViewPort refused");

    printf(fails ? "[FAIL] pcptest: %d failed\n" : "[OK] pcptest passed\n", fails);
    return fails != 0;
}
