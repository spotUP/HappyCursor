/* copied unchanged from spotUP/SuperType tests/pcptest.c at commit 09055a4: the one registry writer, edit it there and copy it again */
/* pcptest.c -- host test of piccopper's pure part (pcpGrab, pcpValid, pcpMerge, pcpDiff, pcpJoin): the merge rule
   of plan 11.8 on small fragments, v2's h ordering and AGA low nibbles, v4's PCP_REST put-back; build and run with `make pcptest` */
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
    n = pcpMerge(f, 1, stock, NULL, 0, out, 64, NULL);
    for (ok = n == 11, k = 0; ok && k < 10; k++) ok = at(out, n, (WORD)(10 + k), 0x186) == 0x100 + k;
    check(ok && at(out, n, 20, 0x186) == stock[3] && sorted(out, n), "single fragment passes through, base after it");

    /* two fragments on disjoint lines both present, each closed by its base */
    f[1].e = far; f[1].n = 1;
    n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
    check(n == 13 && at(out, n, 15, 0x186) == 0x105 && at(out, n, 40, 0x184) == 0x00f && at(out, n, 41, 0x184) == stock[2]
          && at(out, n, 20, 0x186) == stock[3] && sorted(out, n), "two fragments on disjoint lines both present");

    /* overlap: the cursor (2 lines) beats the picture (10 lines) on 15 and 16, in either slot order; pen 1 has no
       other owner and goes back to stock on 16; the picture comes back on 17 */
    f[1].e = cur; f[1].n = 3;
    n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
    ok = at(out, n, 15, 0x186) == 0xf00 && at(out, n, 16, 0x186) == 0xf00 && at(out, n, 14, 0x186) == 0x104
         && at(out, n, 17, 0x186) == 0x107 && at(out, n, 15, 0x182) == 0x0f0 && at(out, n, 16, 0x182) == stock[1];
    f[0].e = cur; f[0].n = 3; f[1].e = pic; f[1].n = 10;
    on = pcpMerge(f, 2, stock, NULL, 0, old, 64, NULL);
    check(ok && on == n && at(old, on, 15, 0x186) == 0xf00 && sorted(out, n), "overlap: fewest lines wins");

    /* close: with the picture gone the cursor's lines are followed by the stock colour, not the picture's */
    f[0].e = cur; f[0].n = 3;
    n = pcpMerge(f, 1, stock, NULL, 0, out, 64, NULL);
    check(n == 5 && at(out, n, 17, 0x186) == stock[3] && at(out, n, 16, 0x182) == stock[1] && at(out, n, 14, 0x186) < 0,
          "close restores the base colour");
    /* the last fragment closed: an empty table, a structural change (the list goes) */
    check(pcpMerge(f, 0, stock, NULL, 0, old, 64, NULL) == 0 && pcpDiff(out, n, old, 0) == PCP_HEAVY, "no fragment: empty, heavy");

    /* compare before store: the same merge again is no store; a value change is light; a moved line is heavy */
    f[0].e = pic; f[0].n = 10; f[1].e = cur; f[1].n = 3;
    on = pcpMerge(f, 2, stock, NULL, 0, old, 64, NULL);
    n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
    check(pcpDiff(old, on, out, n) == PCP_SAME, "unchanged merge: no store");
    pic[2].val = 0xabc;
    n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
    check(pcpDiff(old, on, out, n) == PCP_LIGHT, "value change only: light (poke in place)");
    cur[0].line = 14;   /* still sorted: 14/0x182, 15/0x186, 16/0x186 */
    n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "line moved: heavy (new list)");

    /* room: -1 when out is too small, never past it */
    check(pcpMerge(f, 2, stock, NULL, 0, out, 4, NULL) == -1, "too small an out reports -1");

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
    n = pcpMerge(f, 1, stock, NULL, 0, out, 64, NULL);
    check(n == 6 && sorted(out, n) && out[0].h == 0x50 && out[0].val == 0xf0f && out[1].h == 0x58 && out[1].val == 0x111
          && at(out, n, 16, 0x182) == stock[1] && idx(out, n, 16, 0, 0x182) < idx(out, n, 16, 0x50, 0x182)
          && at(out, n, 17, 0x182) == stock[1], "h: mid-line entries in order, base at h 0 before them");
    /* merge with a line-wide fragment on the same pen: both kept, line-wide at h 0, the cursor at its column;
       the wide fragment's line 17 is not followed by a base on 17 */
    f[1].e = wide; f[1].n = 3;
    n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
    check(sorted(out, n) && at(out, n, 15, 0x182) == 0x234 && at(out, n, 16, 0x182) == 0x234
          && out[idx(out, n, 15, 0x50, 0x182)].val == 0xf0f && out[idx(out, n, 16, 0x58, 0x182)].val == 0x111
          && at(out, n, 17, 0x182) == 0x234 && at(out, n, 18, 0x182) == stock[1] && n == 8, "h: merged with a line-wide fragment");
    /* tie at the same (line, h, reg) with equal line counts: the lower slot wins */
    f[0].e = hc; f[1].n = 4;
    { struct PcpEnt hc2[4]; memcpy(hc2, hc, sizeof(hc2)); hc2[0].val = 0x00f; f[1].e = hc2;
      n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL); ok = out[idx(out, n, 15, 0x50, 0x182)].val == 0xf0f;
      f[0].e = hc2; f[1].e = hc; n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
      check(ok && out[idx(out, n, 15, 0x50, 0x182)].val == 0x00f, "h: same (line, h, reg) tie, lower slot wins"); }
    /* moving the column is a structural change */
    f[0].e = hc; f[0].n = 4;
    on = pcpMerge(f, 1, stock, NULL, 0, old, 64, NULL);
    hc[0].h = 0x52; hc[2].h = 0x52;
    n = pcpMerge(f, 1, stock, NULL, 0, out, 64, NULL);
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "h: moved column is heavy");

    /* v2 lo (G3): kept on AGA, dropped (never written) off AGA; a lo value change is light, lo on/off heavy */
    f[0].e = deep; f[0].n = 1;
    on = pcpMerge(f, 1, stock, NULL, 1, old, 64, NULL);
    n = pcpMerge(f, 1, stock, NULL, 0, out, 64, NULL);
    check(pcpValid(deep, 1) && on == 2 && old[0].lo == (PCP_LO | 0x123) && old[1].lo == 0 && n == 2 && out[0].lo == 0
          && out[0].val == 0xabc, "lo: 24-bit pair kept on AGA, dropped off AGA");
    check(pcpDiff(old, on, out, n) == PCP_HEAVY, "lo: pair on to off is heavy");
    deep[0].lo = PCP_LO | 0x456; n = pcpMerge(f, 1, stock, NULL, 1, out, 64, NULL);
    check(pcpDiff(old, on, out, n) == PCP_LIGHT, "lo: low nibbles change only is light");
    deep[0].lo = 0x123; check(!pcpValid(deep, 1), "lo without PCP_LO refused");

    /* strips (STPC): one WAIT per run the copper reaches by itself; PCHG and line-only tables keep the old count */
    {   static struct PcpEnt st[3 * 6];
        struct PcpEnt pc[] = { { 10, 0, 0x180, 1, 0 }, { 10, 0, 0x182, 2, 0 }, { 11, 0, 0x180, 3, 0 }, { 11, 0, 0x182, 4, 0 } };
        LONG i, k, w = 0, old = 0;
        UWORD a = 0;
        for (i = 0; i < 4; i++) { w += pcpWait(pc, i, &a); old += 1 + (!i || pc[i].line != pc[i - 1].line); }
        check(w == 2 && pcpCount(pc, 4) == old + 2, "strips: PCHG table, WAIT per line as before");
        for (i = 0; i < 3; i++) for (k = 0; k < 6; k++) {   /* back at h 0, then 5 strips one MOVE apart from 0x40 */
            struct PcpEnt *e = &st[i * 6 + k];
            e->line = (WORD)(20 + i); e->h = k ? (UWORD)(0x40 + PCP_MOVE * (k - 1)) : 0; e->reg = k ? 0x182 : 0x180;
            e->val = (UWORD)k; e->lo = 0;
        }
        for (i = 0, w = 0, a = 0; i < 18; i++) w += pcpWait(st, i, &a);
        check(pcpValid(st, 18) && w == 6 && pcpCount(st, 18) == 18 + 6 + 2, "strips: one WAIT for the back, one per strip run");
        st[8].h += 2; for (i = 0, w = 0, a = 0; i < 18; i++) w += pcpWait(st, i, &a);
        check(w == 8, "strips: a gap in the run takes a new WAIT, the next strip too");
        deep[0].lo = PCP_LO | 0x123; a = 0; pcpWait(deep, 0, &a);
        check(a == deep[0].h + PCP_MOVE * 5, "strips: a lo entry advances 4 MOVEs (plus the mark)");
    }

    /* v3 SPRES: no client = build's old instructions word for word (PCHG, STPC, AGA lo); a client's lines get its
       SPRES in every LOCT pair, the first entry after them puts the screen's BPLCON3 back */
    {   static struct PcpEnt st[18], ag[5];
        static struct PcpCop c[7];
        static struct PcpSlot sl[PCP_SLOTS];
        struct PcpEnt pc[] = { { 10, 0, 0x180, 1, 0 }, { 10, 0, 0x182, 2, 0 }, { 11, 0, 0x180, 3, 0 }, { 11, 0, 0x182, 4, 0 } };
        const UWORD b = 0x0c20, bm = 0x0ca0;
        const struct PcpEnt *tb[3];
        LONG nt[3], i, k, m, o, same = 1;
        UWORD a, a2, w;
        WORD m0, m1;
        for (i = 0; i < 18; i++) {
            st[i].line = (WORD)(20 + i / 6); k = i % 6; st[i].h = k ? (UWORD)(0x40 + PCP_MOVE * (k - 1)) : 0;
            st[i].reg = k ? 0x182 : 0x180; st[i].val = (UWORD)k; st[i].lo = 0;
        }
        for (i = 0; i < 5; i++) { ag[i].line = (WORD)(19 + i); ag[i].h = 0; ag[i].reg = 0x182; ag[i].val = (UWORD)(0x111 * i); ag[i].lo = PCP_LO | 0x0f0; }
        tb[0] = pc; nt[0] = 4; tb[1] = st; nt[1] = 18; tb[2] = ag; nt[2] = 5;
        check(!pcpRange(sl, b, &w, &m0, &m1) && w == b && m0 > m1, "SPRES: no client, no range");
#define WANT(O, A, V) do { if (o >= m || c[o].op != (O) || c[o].a != (A) || c[o].v != (V)) same = 0; o++; } while (0)
        for (k = 0; k < 3; k++)   /* the build loop as it was before v3, against pcpIns with no range */
            for (i = 0, a = a2 = 0; i < nt[k]; i++) {
                const struct PcpEnt *t = tb[k];
                m = pcpIns(t, i, b, b, 1, 0, &a2, c); o = 0;
                if (pcpWait(t, i, &a)) WANT(0, t[i].line, t[i].h);
                if (!i) WANT(1, 0x1fe, PCP_MARK);
                WANT(1, t[i].reg, t[i].val);
                if (t[i].lo) { WANT(1, 0x106, b | 0x200); WANT(1, t[i].reg, t[i].lo & 0xfff); WANT(1, 0x106, b); }
                if (o != m) same = 0;
            }
#undef WANT
        check(same, "SPRES: no client, PCHG, STPC and AGA lo instructions as before");
        sl[1].owner = (struct Task *)sl; sl[1].spres = PCP_SPRES | 0x80; sl[1].e = &ag[1]; sl[1].n = 2;   /* lines 20, 21 */
        check(pcpRange(sl, b, &w, &m0, &m1) && w == bm && m0 == 20 && m1 == 21, "SPRES: client range and bits");
        for (i = 0, a = 0, same = 1; i < 5; i++) {
            m = pcpIns(ag, i, b, w, m0, m1, &a, c);
            k = i == 0 || i == 3 ? 2 : 1;   /* the colour MOVE: after the WAIT and the mark (entry 0) or the restore (3) */
            if (i == 3 && (c[1].a != 0x106 || c[1].v != b)) same = 0;
            if (m != k + 4 || c[k].a != 0x182 || c[k + 1].v != ((i == 1 || i == 2 ? bm : b) | 0x200)
                || c[k + 3].v != (i == 1 || i == 2 ? bm : b)) same = 0;
        }
        check(same, "SPRES: client lines get its SPRES in the LOCT pairs, the screen's back after them");
        check(pcpCount(ag, 5) == 1 + 6 + 4 * 5, "SPRES: pcpCount is the no-client count");
    }

    /* v3 24-bit base: the stock low nibbles go back with the base on AGA; NULL (12-bit stock) or off AGA no lo */
    {   static UWORD slo[32];
        struct PcpEnt one[] = { { 30, 0, 0x184, 0x123, PCP_LO | 0x456 } };
        f[0].e = one; f[0].n = 1; slo[2] = PCP_LO | 0x0a0;
        n = pcpMerge(f, 1, stock, slo, 1, out, 64, NULL);
        check(n == 2 && out[1].line == 31 && out[1].val == stock[2] && out[1].lo == (PCP_LO | 0x0a0), "24-bit base: low nibbles back on AGA");
        n = pcpMerge(f, 1, stock, slo, 0, out, 64, NULL);
        check(n == 2 && out[1].lo == 0, "24-bit base: off AGA no lo");
        n = pcpMerge(f, 1, stock, NULL, 1, out, 64, NULL);
        check(n == 2 && out[1].lo == 0, "24-bit base: 12-bit stock as before");
    }

    /* v4 G6: Happy Cursor's screen-pen put-back (PCP_REST) on a pen Super Type's rainbow colours line-wide gives the
       rainbow's colour back right of the cursor, not stock; alone it is the base (24-bit on AGA) */
    {   static UWORD slo[32];
        struct PcpEnt st[] = { { 15, 0, 0x182, 0x234, PCP_LO | 0x567 }, { 16, 0, 0x182, 0x345, 0 }, { 17, 0, 0x182, 0x456, 0 } };
        struct PcpEnt rest[] = { { 15, 0x50, 0x182, 0xf0f, 0 }, { 15, 0x58, 0x182, 0, PCP_REST },
                                 { 16, 0x50, 0x182, 0x0ff, 0 }, { 16, 0x58, 0x182, 0, PCP_REST } };
        LONG j;
        f[0].e = st; f[0].n = 3; f[1].e = rest; f[1].n = 4;
        n = pcpMerge(f, 2, stock, NULL, 1, out, 64, NULL);
        k = idx(out, n, 15, 0x58, 0x182); ok = idx(out, n, 16, 0x58, 0x182);
        check(pcpValid(rest, 4) && k >= 0 && out[k].val == 0x234 && out[k].lo == (PCP_LO | 0x567) && ok >= 0
              && out[ok].val == 0x345 && out[ok].lo == 0, "G6: put-back right of the cursor is the line's merged colour, not stock");
        check(out[idx(out, n, 15, 0x50, 0x182)].val == 0xf0f && at(out, n, 17, 0x182) == 0x456 && at(out, n, 18, 0x182) == stock[1]
              && sorted(out, n), "G6: cursor colour kept, the other lines and the base after them as before");
        for (ok = 1, j = 0; j < n; j++) if (out[j].lo == PCP_REST) ok = 0;
        check(ok, "G6: PCP_REST never reaches the merged table");
        n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
        k = idx(out, n, 15, 0x58, 0x182);
        check(k >= 0 && out[k].val == 0x234 && out[k].lo == 0, "G6: off AGA the merged colour without lo");
        f[0] = f[1]; slo[1] = PCP_LO | 0x0b0;
        n = pcpMerge(f, 1, stock, slo, 1, out, 64, NULL);
        k = idx(out, n, 15, 0x58, 0x182);
        check(k >= 0 && out[k].val == stock[1] && out[k].lo == (PCP_LO | 0x0b0), "G6: put-back alone is the base, 24-bit on AGA");
        rest[1].h = 0; check(!pcpValid(&rest[1], 1), "G6: PCP_REST at h 0 refused");
        rest[1].h = 0x58; rest[1].lo = PCP_REST | 1; check(!pcpValid(rest, 4), "G6: PCP_REST with other bits refused");
    }

    /* a put-back run (the picture's right edge, h 0x8a) whose MOVEs would cover the rainbow band's WAITs at 0x92 and
       0x9a goes after the band's last entry; a band right of the run's reach leaves it where it is */
    {   struct PcpEnt pic[] = { { 82, 0x40, 0x182, 0x111, 0 }, { 82, 0x40, 0x184, 0x222, 0 }, { 82, 0x40, 0x186, 0x333, 0 },
                                { 82, 0x8a, 0x182, 0, PCP_REST }, { 82, 0x8a, 0x184, 0, PCP_REST }, { 82, 0x8a, 0x186, 0, PCP_REST } };
        struct PcpEnt band[] = { { 82, 0x92, 0x18e, 0xf00, 0 }, { 82, 0x9a, 0x18e, 0, PCP_REST } };
        f[0].e = band; f[0].n = 2; f[1].e = pic; f[1].n = 6;
        n = pcpMerge(f, 2, stock, NULL, 1, out, 64, NULL);
        k = idx(out, n, 82, 0x9a, 0x182);
        check(k > idx(out, n, 82, 0x9a, 0x18e) && idx(out, n, 82, 0x8a, 0x182) < 0 && out[k].val == stock[1]
              && idx(out, n, 82, 0x92, 0x18e) >= 0 && sorted(out, n), "put-back run moved after the band's last entry");
        band[0].h = 0xd0; band[1].h = 0xd8;
        n = pcpMerge(f, 2, stock, NULL, 1, out, 64, NULL);
        check(idx(out, n, 82, 0x8a, 0x182) >= 0 && idx(out, n, 82, 0xd8, 0x182) < 0, "band past the run's reach: put-back stays");
    }

    /* OCS own pen (A500 Happy Cursor own mode, KS 1.3 standin): a cursor's line-wide pen 3 (h 0, 2 lines) beats the
       picture's pen run at the window's column (h 0x40, put back at 0x8a, 3 lines) on the same register, as at h 0 */
    {   struct PcpEnt pic[] = { { 100, 0x40, 0x182, 0x111, 0 }, { 100, 0x40, 0x186, 0x333, 0 },
                                { 100, 0x8a, 0x182, 0, PCP_REST }, { 100, 0x8a, 0x186, 0, PCP_REST },
                                { 101, 0x40, 0x186, 0x334, 0 }, { 101, 0x8a, 0x186, 0, PCP_REST },
                                { 102, 0x40, 0x186, 0x335, 0 }, { 102, 0x8a, 0x186, 0, PCP_REST } };
        struct PcpEnt cur[] = { { 100, 0, 0x186, 0xf00, 0 }, { 101, 0, 0x186, 0x0f0, 0 } };
        int j, last;
        f[0].e = pic; f[0].n = 8; f[1].e = cur; f[1].n = 2;
        n = pcpMerge(f, 2, stock, NULL, 0, out, 64, NULL);
        for (ok = 1, j = 100; j <= 101; j++) {   /* the colour pen 3 has from h 0x40 to the right edge: the last write at h <= 0x40 */
            for (last = -1, k = 0; k < n; k++) if (out[k].line == j && out[k].reg == 0x186 && out[k].h <= 0x40) last = out[k].val;
            if (last != (j == 100 ? 0xf00 : 0x0f0)) ok = 0;
        }
        check(ok && out[idx(out, n, 100, 0x40, 0x182)].val == 0x111 && idx(out, n, 102, 0x40, 0x186) >= 0 && sorted(out, n),
              "OCS: cursor's line-wide pen kept inside the picture's columns, the picture's other pens and lines kept");
    }

    /* pcpSet's fast path: colours change, places do not. pcpFill on the old table and sources equals a new merge,
       on AGA with lo and a non-12-bit base; the picture's pen 3 at h 0x40 on line 100 (dropped: the cursor's h 0
       pen 3 beats it) and the picture's line 15 pen 3 (dropped: fewest lines) stay dropped, the put-backs that
       took the cursor's h 0 colour take its new one */
    {   struct PcpEnt pic[] = { { 15, 0, 0x186, 0x101, 0 }, { 16, 0, 0x186, 0x102, 0 }, { 17, 0, 0x186, 0x103, 0 },
                                { 100, 0x40, 0x182, 0x111, PCP_LO | 0x111 }, { 100, 0x40, 0x186, 0x333, 0 },
                                { 100, 0x8a, 0x182, 0, PCP_REST }, { 100, 0x8a, 0x186, 0, PCP_REST },
                                { 101, 0x40, 0x186, 0x334, 0 }, { 101, 0x8a, 0x186, 0, PCP_REST } };
        struct PcpEnt cur[] = { { 15, 0, 0x186, 0xf00, 0 }, { 100, 0, 0x186, 0xf00, 0 }, { 101, 0, 0x186, 0x0f0, 0 },
                                { 101, 0x92, 0x18e, 0xf0f, PCP_LO | 0x0a0 }, { 101, 0x9a, 0x18e, 0, PCP_REST } };
        const struct PcpEnt *src[64];
        struct PcpEnt fill[64];
        UWORD slo[32];
        int j;
        memset(slo, 0, sizeof(slo)); slo[7] = PCP_LO | 0x0c0;
        f[0].e = pic; f[0].n = 9; f[1].e = cur; f[1].n = 5;
        on = pcpMerge(f, 2, stock, slo, 1, old, 64, src);
        check(on > 0 && idx(old, on, 100, 0x40, 0x186) < 0 && at(old, on, 15, 0x186) == 0xf00, "fast: merge drops the beaten entries");
        for (k = 0; k < 9; k++) pic[k].val ^= 0x0ff;
        for (k = 0; k < 5; k++) { cur[k].val ^= 0xf0f; if (cur[k].lo & PCP_LO) cur[k].lo ^= 0x00f; }
        stock[7] ^= 0x00f;
        memcpy(fill, old, on * sizeof(*fill));
        pcpFill(fill, src, on, stock, slo, 1);
        n = pcpMerge(f, 2, stock, slo, 1, out, 64, NULL);
        check(n == on && !memcmp(fill, out, n * sizeof(*out)) && pcpDiff(old, on, fill, on) == PCP_LIGHT,
              "fast: colour-only update equals a full merge");
        for (ok = 1, j = 0; j < n; j++) if (fill[j].val == (0x333 ^ 0x0ff) || fill[j].val == (0x101 ^ 0x0ff)) ok = 0;
        check(ok && idx(fill, n, 100, 0x40, 0x186) < 0 && at(fill, n, 15, 0x186) == (0xf00 ^ 0xf0f)
              && fill[idx(fill, n, 100, 0x8a, 0x186)].val == (0xf00 ^ 0xf0f), "fast: dropped entries stay dropped, put-back follows the cursor");
        memcpy(fill, pic, sizeof(pic)); fill[0].val = 1; fill[3].lo = 0;
        ok = pcpSame(pic, fill, 9);
        fill[5].lo = 0; ok = ok && !pcpSame(pic, fill, 9);
        fill[5].lo = PCP_REST; fill[8].h++; ok = ok && !pcpSame(pic, fill, 9);
        check(ok, "fast: pcpSame takes colours and lo, refuses a moved entry or a lost put-back");
        stock[7] ^= 0x00f;
    }

    /* v2 G5: a NULL UCopIns is reclaimable, a foreign list is not */
    check(pcpOurs((void *)0, &s[0]) && pcpOurs(&s[0], &s[0]) && pcpOurs((void *)0, (void *)0) && !pcpOurs(&s[1], &s[0])
          && !pcpOurs(&s[1], (void *)0), "NULL UCopIns reclaimed, foreign list yields");

    /* v2 join: a version 1 registry or another ViewPort is refused, our own version joins */
    memset(s, 0, sizeof(s));
    check(pcpJoin(1, &s[0], &s[0], s) == -1 && pcpJoin(3, &s[0], &s[0], s) == -1 && pcpJoin(PCP_VERSION, &s[0], &s[1], s) == -1
          && pcpJoin(PCP_VERSION, (void *)0, &s[0], s) == -1 && pcpJoin(PCP_VERSION, &s[0], &s[0], s) == 0,
          "join: version 1 or 3, other or dropped ViewPort refused");

    printf(fails ? "[FAIL] pcptest: %d failed\n" : "[OK] pcptest passed\n", fails);
    return fails != 0;
}
