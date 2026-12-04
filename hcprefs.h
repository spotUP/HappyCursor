/* hcprefs.h -- the HappyCursor prefs line writer (HappyCursorPrefs and test/prefs_test.c). The line is read
 * back with ReadArgs and HC_TEMPLATE (include/happycursor.h), by HappyCursor and HappyCursorPrefs alike.
 * Needs grad.h first. */
#ifndef HCPREFS_H
#define HCPREFS_H
#include "lead.h"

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
    LONG gadgets;          /* string gadgets of other programs get the cursor */
    LONG api;              /* programs that ask over the port (ARexx scripts for editors) get the cursor */
    WORD ngrad;            /* 0: built-in rainbow */
    ULONG grad[GRADMAX];
    char excl[HC_EXCLMAX]; /* EXCLUDE: program names, comma separated; empty: none */
    LONG editors;          /* EDITORS: -1 not in the line (the prefs window has no switch; kept so a hand-added word survives Save), 0 OFF, 1 ON */
};

/* the defaults HappyCursor starts with (happycursor.c: static struct Cfg cfg) */
static const struct HcPrefs hcDefaults = { 500, 500, -1, -1, HCP_BLOCK, 2, 0, 1, 0, 16, 400, LEAD, 0, 1, 0, 1, 1, 0, { 0 }, { 0 }, -1 };

/* ---- the EXCLUDE list as text: names with a comma between ---- */
static WORD hcExCount(const char *l)
{
    WORD n = 1;
    if (!*l) return 0;
    for (; *l; l++) if (*l == ',') n++;
    return n;
}

/* name i into out (HC_EXCLMAX bytes) */
static void hcExGet(const char *l, WORD i, char *out)
{
    while (i > 0 && *l) if (*l++ == ',') i--;
    while (*l && *l != ',') *out++ = *l++;
    *out = 0;
}

static void hcExRemove(char *l, WORD i)
{
    char *s = l, *e;
    while (i > 0 && *s) if (*s++ == ',') i--;
    for (e = s; *e && *e != ','; e++) ;
    if (*e) e++; else if (s > l) s--;   /* the last name takes the comma before it */
    while ((*s++ = *e++) != 0) ;
}

/* 0 when the name is empty, holds a character the prefs line cannot carry, or the list is full */
static int hcExAdd(char *l, const char *name)
{
    WORD n = 0, k = 0;
    while (*name == ' ') name++;
    while (name[k]) { if (name[k] == ',' || name[k] == '"' || name[k] == '*' || (UBYTE)name[k] < ' ') return 0; k++; }
    while (k > 0 && name[k - 1] == ' ') k--;
    while (l[n]) n++;
    if (!k || n + (n > 0) + k >= HC_EXCLMAX) return 0;
    if (n) l[n++] = ',';
    while (k--) l[n++] = *name++;
    l[n] = 0;
    return 1;
}

/* past the '#', '$' or 0x of a colour (as HappyCursor's COLOR); s itself: no prefix, a pen number */
static const char *hcHexSkip(const char *s)
{
    return *s == '#' || *s == '$' ? s + 1 : s[0] == '0' && (s[1] | 32) == 'x' ? s + 2 : s;
}

/* RRGGBB with or without that prefix; -1: not six hex characters */
static LONG hcHexColor(const char *s)
{
    LONG v = 0, n = 0;
    for (s = hcHexSkip(s); *s; s++, n++) {
        char d = *s | 32;
        if (d >= '0' && d <= '9') d -= '0'; else if (d >= 'a' && d <= 'f') d -= 'a' - 10; else return -1;
        v = (v << 4) | d;
    }
    return n == 6 ? v : -1;
}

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

/* the whole line, no newline; out holds HCP_LINEMAX bytes; returns the length */
#define HCP_LINEMAX 600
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
    o = hcWord(o, p->gadgets ? " GADGETS=ON" : " GADGETS=OFF");
    o = hcWord(o, p->api ? " API=ON" : " API=OFF");
    if (p->editors >= 0) o = hcWord(o, p->editors ? " EDITORS=ON" : " EDITORS=OFF");
    o = hcWord(o, " EXCLUDE=\""), o = hcWord(o, p->excl), *o++ = '"';   /* quoted: names may hold spaces; empty clears the running copy's list */
    o = hcWord(o, " GRADIENT=");
    o += gradFormat(p->grad, p->ngrad, o);
    *o = 0;
    return (WORD)(o - out);
}

#endif
