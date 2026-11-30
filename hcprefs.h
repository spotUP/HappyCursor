/* hcprefs.h -- the HappyCursor prefs line writer (HappyCursorPrefs and test/prefs_test.c). The line is read
 * back with ReadArgs and HC_TEMPLATE (include/happycursor.h), by HappyCursor and HappyCursorPrefs alike.
 * Needs grad.h first. */
#ifndef HCPREFS_H
#define HCPREFS_H

enum { HCP_BLOCK = 1, HCP_LINE, HCP_UNDERLINE };   /* = BLOCK, LINE, UNDERLINE in happycursor.c */

struct HcPrefs {
    LONG on, off;          /* ms */
    LONG pen;              /* -1 none, else 0..255 */
    LONG rgb;              /* -1 none, else 0xRRGGBB */
    LONG style, width, rainbow, speed;
    LONG jump, height, hop, lead;   /* hop: ms */
    LONG bars;             /* 0 SCROLL, 1 JUMP */
    LONG still;            /* TYPING: 0 JUMP, 1 STILL */
    LONG quiet;
    WORD ngrad;            /* 0: built-in rainbow */
    ULONG grad[GRADMAX];
};

/* the defaults HappyCursor starts with (happycursor.c: static struct Cfg cfg) */
static const struct HcPrefs hcDefaults = { 500, 500, -1, -1, HCP_BLOCK, 2, 0, 1, 0, 16, 400, 11, 0, 0, 0, 0, { 0 } };

static char *hcNum(char *o, LONG v)
{
    char t[12];
    WORD n = 0;
    if (v < 0) *o++ = '-', v = -v;
    do { LONG q = 0; while (v >= 10) v -= 10, q++; t[n++] = (char)('0' + v); v = q; } while (v);
    while (n) *o++ = t[--n];
    return o;
}

static char *hcWord(char *o, const char *w)
{
    while (*w) *o++ = *w++;
    return o;
}

/* the whole line, no newline; out holds 300 bytes; returns the length */
static WORD hcWrite(const struct HcPrefs *p, char *out)
{
    static const char *const styles[] = { "BLOCK", "LINE", "UNDERLINE" };
    char *o = out;
    o = hcWord(o, "ON="), o = hcNum(o, p->on);
    o = hcWord(o, " OFF="), o = hcNum(o, p->off);
    o = hcWord(o, " STYLE="), o = hcWord(o, styles[p->style >= 1 && p->style <= 3 ? p->style - 1 : 0]);
    o = hcWord(o, " WIDTH="), o = hcNum(o, p->width);
    if (p->pen >= 0) o = hcWord(o, " PEN="), o = hcNum(o, p->pen);
    if (p->rgb >= 0) { WORD k; o = hcWord(o, " COLOR=#"); for (k = 20; k >= 0; k -= 4) *o++ = "0123456789ABCDEF"[(p->rgb >> k) & 15]; }
    if (p->pen < 0 && p->rgb < 0) o = hcWord(o, " COLOR=NONE");   /* clears a colour the running copy holds */
    o = hcWord(o, p->rainbow ? " RAINBOW" : " NORAINBOW");
    o = hcWord(o, " SPEED="), o = hcNum(o, p->speed);
    o = hcWord(o, p->jump ? " JUMP" : " NOJUMP");
    o = hcWord(o, " HEIGHT="), o = hcNum(o, p->height);
    o = hcWord(o, " HOP="), o = hcNum(o, p->hop);
    o = hcWord(o, " LEAD="), o = hcNum(o, p->lead);
    o = hcWord(o, p->bars ? " BARS=JUMP" : " BARS=SCROLL");
    o = hcWord(o, p->still ? " TYPING=STILL" : " TYPING=JUMP");
    if (p->quiet) o = hcWord(o, " QUIET");
    o = hcWord(o, " GRADIENT=");
    o += gradFormat(p->grad, p->ngrad, o);
    *o = 0;
    return (WORD)(o - out);
}

#endif
