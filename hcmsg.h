/* the cursor-report API's checks and ARexx command parser: plain C, no library calls, so the host test
   (test/hcmsg_test.c) runs the same code. Include after include/happycursor.h. */
#define HCX_CELL 100                       /* ARexx CELL: hm_X,hm_Y = column,row; hm_Width,hm_Height = origin offsets */
#define HC_ACTIVE ((struct Window *)1)     /* ARexx ACTIVE: the server puts in the active window */

/* the fields before any window is looked at. Only called when mn_Length and hm_Magic said "ours" */
static LONG hcCheckHead(const struct HappyCursorMsg *m)
{
    if (m->hm_Msg.mn_Length < sizeof(*m)) return HCERR_LENGTH;
    if (m->hm_Magic != HC_MAGIC) return HCERR_MAGIC;
    if (m->hm_Version != HC_VERSION) return HCERR_VERSION;
    if (m->hm_Type < HC_SHOW || m->hm_Type > HC_GONE) return HCERR_TYPE;
    return HCERR_OK;
}

/* a SHOW cell inside a window of winW x winH */
static LONG hcCheckCell(LONG x, LONG y, LONG w, LONG h, LONG winW, LONG winH)
{
    if (w <= 0 || h <= 0 || w > HC_MAXCELL || h > HC_MAXCELL) return HCERR_SIZE;
    if (x < 0 || y < 0 || x > winW - w || y > winH - h) return HCERR_SIZE;
    return HCERR_OK;
}

/* a HIDE that names a cell (hm_Width > 0) hides only while that cell is the one shown (gx,gy gw x gh); one that
   names none hides whatever is shown. An app with several panes in one window (UP-Term) may send an old pane's
   HIDE after another pane's SHOW moved the window's cursor: that HIDE must not take the new cursor away */
static int hcHideMine(const struct HappyCursorMsg *m, LONG gx, LONG gy, LONG gw, LONG gh)
{
    return m->hm_Width <= 0 || (m->hm_X == gx && m->hm_Y == gy && m->hm_Width == gw && m->hm_Height == gh);
}

/* the documented ARexx test (rexxsyslib IsRexxMsg): ln_Name points to "REXX" */
static int hcIsRexx(const char *n)
{
    return n && n[0] == 'R' && n[1] == 'E' && n[2] == 'X' && n[3] == 'X' && !n[4];
}

static const char *hcSkip(const char *s) { while (*s == ' ' || *s == '\t') s++; return s; }

/* a number: $hex, 0xhex or decimal, ending at a blank or the end; NULL if none or too long */
static const char *hcNum(const char *s, ULONG *v)
{
    ULONG n = 0;
    int base = 10, digits = 0;
    s = hcSkip(s);
    if (*s == '$') { base = 16; s++; }
    else if (s[0] == '0' && (s[1] | 32) == 'x') { base = 16; s += 2; }
    for (;; s++, digits++) {
        int c = *s, d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (base == 16 && (c | 32) >= 'a' && (c | 32) <= 'f') d = (c | 32) - 'a' + 10;
        else break;
        n = base == 16 ? (n << 4) | (ULONG)d : (n << 3) + (n << 1) + (ULONG)d;   /* no 32-bit multiply on 68000 */
    }
    if (!digits || digits > (base == 16 ? 8 : 9) || (*s && *s != ' ' && *s != '\t')) return NULL;
    *v = n;
    return s;
}

/* one ARexx command line into m (type, window, cell); HCERR_TYPE on bad syntax */
static LONG hcParseRexx(const char *s, struct HappyCursorMsg *m)
{
    static const char verbs[4][5] = { "SHOW", "HIDE", "GONE", "CELL" };
    static const UWORD types[4] = { HC_SHOW, HC_HIDE, HC_GONE, HCX_CELL };
    static const UBYTE nargs[4] = { 4, 0, 0, 2 };
    ULONG v[4] = { 0, 0, 0, 0 }, wv;
    int i, k, n;
    if (!s) return HCERR_TYPE;
    s = hcSkip(s);
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 4 && (s[k] & ~32) == verbs[i][k]; k++) ;
        if (k == 4 && (!s[4] || s[4] == ' ' || s[4] == '\t')) break;
    }
    if (i == 4) return HCERR_TYPE;
    s = hcSkip(s + 4);
    for (k = 0; k < 6 && (s[k] & ~32) == "ACTIVE"[k]; k++) ;
    if (k == 6 && (!s[6] || s[6] == ' ' || s[6] == '\t')) { m->hm_Window = HC_ACTIVE; s += 6; }
    else if ((s = hcNum(s, &wv)) && wv) m->hm_Window = (struct Window *)(unsigned long)wv;   /* via unsigned long: the 64-bit host test */
    else return HCERR_WINDOW;
    for (n = 0; n < 4; n++) {
        const char *t = hcNum(s, &v[n]);
        if (!t) break;
        if (v[n] > 0x7fff) return HCERR_SIZE;
        s = t;
    }
    if (*hcSkip(s)) return HCERR_TYPE;   /* trailing junk */
    if (types[i] == HCX_CELL ? n != 2 && n != 4 : n != nargs[i]) return HCERR_TYPE;
    m->hm_Type = types[i];
    m->hm_X = (WORD)v[0]; m->hm_Y = (WORD)v[1]; m->hm_Width = (WORD)v[2]; m->hm_Height = (WORD)v[3];
    m->hm_BgPen = m->hm_FgPen = -1;
    return HCERR_OK;
}

/* Live cells: an API cell on a screen deeper than 8 bits is drawn with no saved pixels. An editor that keeps its own
   complement cursor (CygnusEd) flips our cell behind our back and scrolls it away, so pixels saved at draw time were
   wrong by erase time: ghost cursors (rig 32, 2026-12-02). Instead every pixel we draw is a code colour that says what
   the app's pixel under it is: code[i] is drawn over from[i] (background, its complement, text, its complement in the
   cursor's own rows; text and its complement in the solid rows of a hop). A complement by the app turns code[i] into
   ~code[i], which reads as "~from[i] is under here". So erase needs no memory, and finds our pixels after a scroll too.
   The codes of one colour differ in bits 3 and 4 of blue and bit 3 of green: no visible difference, and a 15 or 16 bit
   screen keeps those bits. Colours are compared by the top 5 bits of each gun for the same reason.
   Codes 6 and 7 are the mask: the blink's off phase over the app's own cursor. They look like the plain background
   and text (bit 3 or 4 of red apart) and lie on the app's complemented pixels, so the app's cursor does not show
   while ours is off (owner, rig 32, 2026-12-02: "it blinks between white and blue"). */
#define HC_NCODE 8
#define HC_RGB 0xffffffUL
static int hcSame(ULONG a, ULONG b) { return !((a ^ b) & 0xf8f8f8UL); }

/* the codes for an app drawing fg on bg and a cursor colour cur; 0 when two would read alike (then: saved pixels) */
static int hcCodes(ULONG bg, ULONG fg, ULONG cur, ULONG *code, ULONG *from)
{
    ULONG txt = hcSame(cur, bg) ? fg : bg;   /* the text inside the cursor */
    int i, k;
    from[0] = bg & HC_RGB; from[1] = ~bg & HC_RGB; from[2] = from[4] = fg & HC_RGB; from[3] = from[5] = ~fg & HC_RGB;
    code[0] = cur ^ 0x08; code[1] = cur ^ 0x10; code[2] = txt ^ 0x0800; code[3] = txt ^ 0x1000;
    code[4] = cur ^ 0x0808; code[5] = cur ^ 0x0810;
    from[6] = from[1]; from[7] = from[3]; code[6] = bg ^ 0x080000UL; code[7] = fg ^ 0x100000UL;
    for (i = 0; i < HC_NCODE; i++) {
        code[i] &= HC_RGB;
        for (k = 0; k < 4; k++) if (hcSame(code[i], from[k])) return 0;   /* from[0..3] holds its own complements */
        for (k = 0; k < i; k++) if (hcSame(code[i], code[k]) || hcSame(code[i], ~code[k])) return 0;
    }
    return 1;
}

/* the app's pixel under v; 0 and v itself when v is none of our codes */
static int hcDecode(ULONG v, const ULONG *code, const ULONG *from, ULONG *out)
{
    int i;
    for (i = 0; i < HC_NCODE; i++) {
        if (hcSame(v, code[i])) { *out = from[i]; return 1; }
        if (hcSame(v, ~code[i])) { *out = ~from[i] & HC_RGB; return 1; }
    }
    *out = v;
    return 0;
}

/* what the cursor shows where the screen shows v (solid 1: a hop's rows above the cell; solid 2: the mask, which
   leaves plain pixels plain); v itself where the app's pixel is neither of its two colours nor their complements. The complements are tried first: on black and white
   (~bg == fg) the app's own cursor is under ours as a rule, and there fg is its background */
static ULONG hcEncode(ULONG v, int solid, const ULONG *code, const ULONG *from)
{
    static const UBYTE order[4] = { 1, 3, 0, 2 };
    ULONG t;
    int i, k;
    hcDecode(v, code, from, &t);
    if (solid == 2) return hcSame(t, from[1]) ? code[6] : hcSame(t, from[3]) ? code[7] : t;
    for (i = 0; i < 4; i++) {
        k = order[i];
        if (hcSame(t, from[k])) return code[k > 1 && solid ? k + 2 : k];
    }
    return v;
}

/* One frame of a live cell, for every cursor mode: a hop, a squash, LINE or UNDERLINE draw a rect x0,y0 - x1,y1
   (empty when x0 > x1 or y0 > y1) that need not cover the reported cell gx,gy gw x gh. What the pixel px,py gets:
   1 our cursor, 3 the mask (an app with its own complement cursor, own: the part of the cell ours leaves open; else
   CygnusEd's white block showed there while ours hopped, owner 2026-12-02), 0 the app's own pixel back. HC_INCELL
   is added inside the cell: only there the app's own cursor is looked for */
#define HC_INCELL 8
static int hcLiveMode(WORD px, WORD py, WORD x0, WORD y0, WORD x1, WORD y1, WORD gx, WORD gy, WORD gw, WORD gh,
                      int off, int own)
{
    int in = px >= gx && px < gx + gw && py >= gy && py < gy + gh ? HC_INCELL : 0;
    if (px >= x0 && px <= x1 && py >= y0 && py <= y1) return (off ? 3 : 1) | in;
    return (in && own ? 3 : 0) | in;
}

/* The part of rect (x0,y0)-(x1,y1) inside box (bx0,by0)-(bx1,by1), into c[4] as x0, y0, x1, y1; 0: they do not meet.
   An app's complement fill is mirrored into a pen cell's saved pixels only there (compMirror) */
static int hcClip(LONG x0, LONG y0, LONG x1, LONG y1, WORD bx0, WORD by0, WORD bx1, WORD by1, WORD *c)
{
    c[0] = (WORD)(x0 > bx0 ? x0 : bx0); c[1] = (WORD)(y0 > by0 ? y0 : by0);
    c[2] = (WORD)(x1 < bx1 ? x1 : bx1); c[3] = (WORD)(y1 < by1 ? y1 : by1);
    return c[0] <= c[2] && c[1] <= c[3];
}

/* A pen cell (planar or 8-bit screen) under an app's own COMPLEMENT cursor: every pen flipped by one mask, so no pixel
   in the background pen and each one flipped back is background or text. Returns that mask, 0 when the cell shows no
   such cursor. The commonest pen is the flipped background: a flipped text pen fits as well, swapping the two.
   Without it the planar path saved and put back CygnusEd's white block, which showed in the cell while ours hopped
   or blinked off (owner, AGA rig 32, 2026-12-02). fg < 0: the text pen is not known, and the second pen is not
   checked. A script's report names no pens, and the window's FgPen is the app's last draw pen: CygnusEd leaves -1
   there, so a cell with a glyph never matched pen 1, its cursor was not swallowed, ours came only with the polled
   report frames later and its flips stayed in the text (AGA rig 32, 2026-12-02). shortcut: a cell all in one other pen (a block glyph) reads as a
   cursor too; upgrade: take the mask from the app's RectFill call */
static UBYTE hcAppMask(const UBYTE *p, WORD w, WORD h, WORD stride, UBYTE bg, WORD fg)
{
    UBYTE a = p[0], b = p[0], m;
    LONG na = 0, nb = 0;
    WORD x, y;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            UBYTE v = p[(LONG)y * stride + x];
            if (v == bg) return 0;
            if (v == a) na++;
            else if (!nb || v == b) { b = v; nb++; }
            else return 0;   /* a third pen: not one flip of background and text */
        }
    m = (UBYTE)((nb > na ? b : a) ^ bg);
    if (nb && fg >= 0 && (UBYTE)((nb > na ? a : b) ^ m) != fg) return 0;
    return m;
}

/* The background pen of the w x h pixels our cursor covers: the reported bg while any pixel has it. Only a cell with
   none (a marked block, a coloured line, an app's flips left in the text) is read from its pixels: the pen that fills
   more than half of them. fill() took every pixel not in bg for text and drew it in bg, so on such a cell the cursor
   was a plain bg block: glyph lost, no cursor pen (AGA rig 32, 2026-12-02). Voting on every cell took the glyph pen
   of a dense glyph ("#", "M": 34 of 64 pixels) for the background and the Shell cursor lost the glyph (rig 32,
   2026-12-03). shortcut: a dense glyph on a cell without the reported pen is drawn colour-swapped, shape kept;
   upgrade: the app reports its pens. One vote pass and one count pass, no table: fill() also runs on an app's stack
   (newRectFill) */
static UBYTE hcCellBg(const UBYTE *p, WORD w, WORD h, WORD stride, UBYTE bg)
{
    UBYTE c = bg;
    LONG n = 0;
    WORD x, y;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            UBYTE v = p[(LONG)y * stride + x];
            if (v == bg) return bg;
            if (!n) { c = v; n = 1; } else n += v == c ? 1 : -1;
        }
    for (n = 0, y = 0; y < h; y++)
        for (x = 0; x < w; x++) n += p[(LONG)y * stride + x] == c;
    return n * 2 > (LONG)w * h ? c : bg;
}

/* An app's COMPLEMENT RectFill x0,y0..x1,y1 while its cursor fills are swallowed for the cell gx,gy,gw x gh; on: the
   app's cursor is on there as far as the app knows. 0: not a cursor fill (another size), it is drawn as it is.
   1: the cursor goes off (the app is about to draw). 2: it comes on at x0,y0, also when the "off" was never seen */
static int hcSwallow(int on, WORD gx, WORD gy, WORD gw, WORD gh, LONG x0, LONG y0, LONG x1, LONG y1)
{
    if (x1 - x0 + 1 != gw || y1 - y0 + 1 != gh) return 0;
    return on && x0 == gx && y0 == gy ? 1 : 2;
}

/* EDITORS=ON (SW-9b): an editor without a report (CygnusEd without HappyCED.rexx) toggles its own cursor with a
   COMPLEMENT RectFill of exactly one cell of its font. A marked block row (32x8) or any other size is not it */
static int hcGuessGate(LONG w, LONG h, LONG cw, LONG ch) { return cw > 0 && ch > 0 && w == cw && h == ch; }

/* The gate's fills of one frame, in order: t in E-clock ticks, tpm ticks per ms. Only two fills in the same ms are a
   cursor step (off at the old cell, on at the new; a typed character is two such pairs on one cell). A lone fill
   2-3 ms after a pair is CygnusEd marking a cell: it stays the app's. Returns the pairs; *cx, *cy: the last one's
   "on" cell. shortcut: a pair split across two frames is lost, the next key's pair counts instead */
static int hcGuessPairs(const ULONG *t, const WORD *x, const WORD *y, int n, ULONG tpm, WORD *cx, WORD *cy)
{
    int i = 0, p = 0;
    while (i + 1 < n) {
        if (t[i + 1] - t[i] < tpm) { *cx = x[i + 1]; *cy = y[i + 1]; p++; i += 2; }
        else i++;
    }
    return p;
}

/* A rerun writes its settings into the running copy's port. A copy older than GADGETS has a smaller struct Cfg there,
   and writing a newer field went past its port (SW-8d). Since GADGETS the port's ln_Pri holds CFGEND(xgen) (v1.1: +106, now -106, see hcEdFits);
   older copies leave it 0 (MEMF_CLEAR), and then only v1.0's fields (up to still, size old) may be written.
   1 when the field ending at byte end fits */
/* EDITORS sits after excl, so the size in ln_Pri cannot tell it: a copy that has it stores the size negated.
   pri: the port's ln_Pri, or sizeof(struct Cfg) for our own Cfg (positive, larger than any BYTE) */
static int hcEdFits(LONG pri, LONG cfgSize) { return pri < 0 || pri >= cfgSize; }
static int hcCfgFits(LONG pri, LONG old, LONG end) { return end <= (pri > 0 ? pri : old); }

/* EXCLUDE: is name (a task or command name of n characters, n < 0: up to its 0; a path counts by its file part)
   in the comma-separated list? Letter case and blanks around a list entry do not count; an entry with a path
   counts by its file part too */
#define HCLOW(c) ((c) >= 'A' && (c) <= 'Z' ? (c) + 32 : (c))
static int hcExcluded(const char *list, const char *name, int n)
{
    const char *p, *e, *q, *ne;
    if (!list || !name) return 0;
    if (n < 0) for (n = 0; name[n]; n++) ;
    ne = name + n;
    for (q = name; q < ne; q++) if (*q == '/' || *q == ':') name = q + 1;
    if (name == ne) return 0;
    for (p = list; *p; p = *e ? e + 1 : e) {
        for (e = p; *e && *e != ','; e++) ;
        while (*p == ' ') p++;
        for (q = p; q < e; q++) if (*q == '/' || *q == ':') p = q + 1;   /* C:More names More */
        for (q = name; p < e && q < ne && HCLOW(*p) == HCLOW(*q); p++, q++) ;
        while (p < e && *p == ' ') p++;
        if (p == e && q == ne) return 1;
    }
    return 0;
}

/* a string gadget's cursor cell from its box l,t,bw x bh (window pixels), the text justification (HCJ_*), the
   pixel width of the visible text (vis), of the text left of the cursor (pre) and of the cursor's character (cw),
   and the font height fh. The cell stays inside the box. 0 when the box is empty */
enum { HCJ_LEFT, HCJ_CENTER, HCJ_RIGHT };
/* ReadArgs refuses a keyword with nothing after its '=': a bare EXCLUDE= (any case, a whole word) becomes
 * EXCLUDE="" in out (max bytes, newline ended). Returns the length; 0: no bare word in the line or no room, the
 * line is used as it is.
 * shortcut: an EXCLUDE= inside a quoted value is rewritten too, upgrade when an option takes free text. */
static LONG hcBareExclude(const char *in, char *out, LONG max)
{
    static const char key[] = "EXCLUDE=";
    const char *s = in;
    LONG n = 0, hit = 0;
    while (*s && *s != '\n') {
        WORD k = 0;
        if (s == in || s[-1] == ' ' || s[-1] == '\t')
            while (key[k] && (key[k] == '=' ? s[k] == '=' : (s[k] & 0xDF) == key[k])) k++;
        if (k == 8 && (s[8] == ' ' || s[8] == '\t' || s[8] == '\n' || !s[8])) {
            if (n + 12 >= max) return 0;
            while (k--) out[n++] = *s++;
            out[n++] = '"', out[n++] = '"', hit = 1;
        } else {
            if (n + 2 >= max) return 0;
            out[n++] = *s++;
        }
    }
    out[n++] = '\n', out[n] = 0;
    return hit ? n : 0;
}

static int hcSgCell(WORD l, WORD t, WORD bw, WORD bh, WORD just, WORD vis, WORD pre, WORD cw, WORD fh, WORD *c)
{
    WORD x;
    if (bw <= 0 || bh <= 0) return 0;
    if (vis > bw) vis = bw;
    if (cw < 1) cw = 1;
    if (cw > bw) cw = bw;
    if (fh > bh) fh = bh;
    x = l + (just == HCJ_RIGHT ? bw - vis : just == HCJ_CENTER ? (bw - vis) >> 1 : 0) + (pre < 0 ? 0 : pre);
    if (x > l + bw - cw) x = l + bw - cw;   /* end of a full box: the cell sits on the last column */
    c[0] = x; c[1] = t + ((bh - fh) >> 1); c[2] = cw; c[3] = fh;
    return 1;
}

/* learn() asks only console handler processes for their window (another handler type may never answer the packet).
   DOS names a handler's process after its device: "CON" and "RAW" for the ROM's, and for KingCON whatever its
   mount names (KCON, KRAW, or CON itself). hcKingCon: 1 when the mount's handler path (n bytes, not terminated)
   has the file name KingCON-handler, any case. hcConName: 1 when task name nm is CON, RAW or one of the nk names
   in kc (KingCON devices found in the DOS list) */
static int hcKingCon(const UBYTE *p, LONG n)
{
    static const char k[] = "kingcon-handler";
    LONG i, f = 0;
    for (i = 0; i < n; i++) if (p[i] == ':' || p[i] == '/') f = i + 1;
    if (n - f != (LONG)sizeof(k) - 1) return 0;
    for (i = 0; f < n; i++, f++) if ((p[f] | 0x20) != k[i]) return 0;   /* | 0x20: lower case; '-' already is */
    return 1;
}
static int hcEq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static int hcConName(const char *nm, char (*kc)[32], WORD nk)
{
    if (hcEq(nm, "CON") || hcEq(nm, "RAW")) return 1;
    while (nk-- > 0) if (hcEq(nm, kc[nk])) return 1;
    return 0;
}
