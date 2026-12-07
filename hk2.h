/* SW-9c K2: an app's own cursor drawn as a one-cell pen RectFill (JAM1/JAM2), straight into its window (MUI
   TextEditor) or into an offscreen bitmap later blitted into the window (MUI BetterString). Plain C, no library
   calls, so the host test (test/hk2_test.c) runs the same code. Carries code: include after entry().
   Spec: thoughts/spot/sw9-design.md sections 3.1-3.3, "SW-9a follow-up results (2026-12-04)" */
#define HK2_K 2          /* hits that confirm a cursor (decision D4) */
#define HK2_REPEAT 100   /* frames a repeat may take to count as the next hit (2 s PAL) */

enum { HK2_NONE, HK2_SHOW, HK2_HIDE };

/* the gate's test (cheap, runs in the patch): not COMPLEMENT, not in the background pen, one font high, 2 px to
   two glyphs wide. The 2 px floor keeps out the DOpus lister's 1-pixel font-high JAM2 fills (144 false hits/min,
   SW-9a) yet takes TextEditor's 2-3 px cursor on a narrow glyph. A fill with FgPen == BgPen is an erase:
   TextEditor clears the old cell (JAM1, pen 0 = BgPen 0) in the same frame it draws the cursor (JAM2 pen 2),
   and counting both made every move a two-candidate frame (rig 32 RTG, SW-9c-fix 2026-12-04) */
static int hk2Size(UBYTE mode, UBYTE fg, UBYTE bg, LONG w, LONG h, WORD fx, WORD fy)
{
    return !(mode & COMPLEMENT) && fg != bg && h == fy && w >= 2 && w <= fx + fx;
}

/* a cell (cx, cy, cw, ch) drawn into an offscreen bitmap, then the blit of (sx, sy, bw, bh) from it to (dx, dy):
   the cell in the blit's destination, if the blit carries all of it */
static int hk2Map(WORD cx, WORD cy, WORD cw, WORD ch, WORD sx, WORD sy, WORD dx, WORD dy, WORD bw, WORD bh, WORD *ox, WORD *oy)
{
    if (cx < sx || cy < sy || cx + cw > sx + bw || cy + ch > sy + bh) return 0;
    *ox = dx + (cx - sx); *oy = dy + (cy - sy);
    return 1;
}

/* are the rects (x, y, w, h) and (a, b, c, d) the same cell? */
static int hk2Same(WORD x, WORD y, WORD w, WORD h, WORD a, WORD b, WORD c, WORD d)
{
    return x == a && y == b && w == c && h == d;
}

/* do the rects (x, y, w, h) and (a, b, c, d) overlap? */
static int hk2Hit(WORD x, WORD y, WORD w, WORD h, WORD a, WORD b, WORD c, WORD d)
{
    return x < a + c && a < x + w && y < b + d && b < y + h;
}

/* the main loop's classifier, once a frame. n: K2 candidates in the active window since the last frame, ch the
   height of the last one; cov: a foreign draw covered the shown cell with no candidate. A cursor is unique: one
   candidate in a frame, then the same height again within HK2_REPEAT frames, HK2_K times. Several in a frame (a
   selection, a list) unconfirm. Width is not compared: TextEditor's cell follows the glyph (5..8 x 11, SW-9a) */
struct Hk2Cls { ULONG t; WORD h; UBYTE hits; };
static int hk2Frame(struct Hk2Cls *c, int n, WORD ch, int cov, ULONG now)
{
    if (n > 1) { c->hits = 0; return HK2_HIDE; }
    if (n == 0) return cov ? HK2_HIDE : HK2_NONE;
    if (c->hits && ch == c->h && (c->hits >= HK2_K || now - c->t <= HK2_REPEAT)) { if (c->hits < HK2_K) c->hits++; }
    else { c->hits = 1; c->h = ch; }
    c->t = now;
    return c->hits >= HK2_K ? HK2_SHOW : HK2_NONE;
}
