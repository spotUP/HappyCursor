/* grad.h -- RAINBOW GRADIENT: colour stops to the 192-entry rainbow table. Pure C, no library calls
 * (HappyCursor has no C library and the 68000 no 32-bit divide), shared by HappyCursor, HappyCursorPrefs
 * and test/grad_test.c.
 *
 * Text form: GRADIENT=<pos>:<RRGGBB>[,<pos>:<RRGGBB>...] with pos 0..100 percent of the rainbow, at most
 * GRADMAX stops (include/happycursor.h), '#' or '$' before the colour allowed; NONE means the built-in rainbow. The gradient is a
 * ring: the last stop blends back into the first, because the bars scroll through the table without end.
 * A stop is held as (pos << 24) | 0xRRGGBB. */
#ifndef GRAD_H
#define GRAD_H

#define GRADLEN 192   /* = WHEEL in happycursor.c: the rainbow positions */

/* stops from text, sorted by position; returns the count, 0 for NONE, -1 for bad text */
static WORD gradParse(const UBYTE *s, ULONG *st)
{
    WORD n = 0, i, k;
    if ((s[0] | 32) == 'n') return 0;
    while (*s) {
        ULONG pos = 0, rgb = 0, x;
        WORD d = 0;
        if (n >= GRADMAX) return -1;
        while (*s >= '0' && *s <= '9') { pos = pos * 10 + (*s++ - '0'); if (++d > 3) return -1; }
        if (!d || pos > 100 || *s++ != ':') return -1;
        if (*s == '#' || *s == '$') s++;
        for (d = 0; d < 6; d++, s++) {
            UBYTE c = *s | 32;
            if (c >= '0' && c <= '9') c -= '0'; else if (c >= 'a' && c <= 'f') c -= 'a' - 10; else return -1;
            rgb = (rgb << 4) | c;
        }
        if (*s == ',') { s++; if (!*s) return -1; } else if (*s) return -1;
        x = (pos << 24) | rgb;
        for (i = n++; i > 0 && st[i - 1] > x; i--) st[i] = st[i - 1];   /* insertion sort: few stops */
        st[i] = x;
        for (k = 0; k < i; k++) if (st[k] >> 24 == pos) return -1;   /* two stops at one place */
        if (i + 1 < n && st[i + 1] >> 24 == pos) return -1;
    }
    return n;
}

/* text from stops: "NONE" for 0; out holds GRADMAX * 11 bytes (16 stops: 161); returns the length */
static WORD gradFormat(const ULONG *st, WORD n, char *out)
{
    static const char hx[] = "0123456789ABCDEF";
    char *o = out;
    WORD i, k;
    if (n <= 0) { const char *t = "NONE"; while (*t) *o++ = *t++; *o = 0; return 4; }
    for (i = 0; i < n; i++) {
        WORD p = (WORD)(st[i] >> 24);
        if (i) *o++ = ',';
        if (p >= 100) *o++ = '1', p -= 100, *o++ = '0', *o++ = '0';
        else { if (p >= 10) { k = 0; while (p >= 10) p -= 10, k++; *o++ = (char)('0' + k); } *o++ = (char)('0' + p); }
        *o++ = ':';
        for (k = 20; k >= 0; k -= 4) *o++ = hx[(st[i] >> k) & 15];
    }
    *o = 0;
    return (WORD)(o - out);
}

/* percent to table index, pct * GRADLEN / 100 rounded down, without a divide */
static WORD gradIndex(WORD pct)
{
    WORD i, idx = 0, acc = 0;
    for (i = 0; i < pct; i++) { acc += GRADLEN; while (acc >= 100) acc -= 100, idx++; }
    return idx >= GRADLEN ? GRADLEN - 1 : idx;
}

/* the table: each stop's colour at its index, a straight blend per gun up to the next stop (ring) */
static void gradTable(const ULONG *st, WORD n, ULONG *tab)
{
    WORD k, sh, j;
    for (k = 0; k < GRADLEN; k++) tab[k] = 0;
    for (k = 0; k < n; k++) {
        WORD at = gradIndex((WORD)(st[k] >> 24)), nx = gradIndex((WORD)(st[k + 1 < n ? k + 1 : 0] >> 24));
        WORD len = nx > at ? nx - at : nx + GRADLEN - at;   /* one stop: the whole ring in its colour */
        ULONG a = st[k], b = st[k + 1 < n ? k + 1 : 0];
        for (sh = 0; sh <= 16; sh += 8) {
            WORD ca = (WORD)((a >> sh) & 255), d = (WORD)((b >> sh) & 255) - ca, s = 1, e = 0, v = ca, i = at;
            if (d < 0) d = -d, s = -1;
            for (j = 0; j < len; j++) {   /* Bresenham: v = ca + s * (j * d / len) */
                tab[i] |= (ULONG)v << sh;
                e += d;
                while (e >= len) e -= len, v += s;
                if (++i >= GRADLEN) i = 0;
            }
        }
    }
}

#endif
