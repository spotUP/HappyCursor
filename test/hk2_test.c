/* host test: the K2 editor-cursor gate and classifier (hk2.h). run: make test */
#include <stdio.h>
typedef unsigned char UBYTE; typedef short WORD; typedef int LONG; typedef unsigned int ULONG;
#define JAM1 0
#define JAM2 1
#define COMPLEMENT 2
#include "../hk2.h"

static int bad;
#define CHECK(c) do { if (!(c)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    struct Hk2Cls c = { 0, 0, 0 };
    WORD x, y;
    int i;

    /* gate: BetterString 6x11 JAM1 in a 6x11 font; TextEditor 5..8 x 11 */
    CHECK(hk2Size(JAM1, 2, 0, 6, 11, 6, 11));
    CHECK(hk2Size(JAM2, 2, 0, 5, 11, 6, 11) && hk2Size(JAM1, 2, 0, 8, 11, 6, 11));
    CHECK(!hk2Size(COMPLEMENT, 2, 0, 6, 11, 6, 11));          /* K1 / Intuition gadgets: not K2 */
    CHECK(!hk2Size(JAM2, 2, 0, 1, 11, 6, 11));                /* DOpus lister column fill */
    CHECK(!hk2Size(JAM2, 2, 0, 1, 8, 2, 8));                  /* width floor 2 px even for a 2-px-wide font */
    CHECK(hk2Size(JAM2, 2, 0, 2, 11, 6, 11) && hk2Size(JAM2, 2, 0, 3, 11, 6, 11));   /* TextEditor's 2 px cursor on a narrow glyph */
    CHECK(!hk2Size(JAM1, 0, 0, 7, 11, 6, 11) && !hk2Size(JAM2, 0, 0, 9, 11, 6, 11));   /* TextEditor's erase of the old cell (FgPen == BgPen) */
    {   /* TextEditor move: erase 9x11 + cursor 3x11 in one frame is one candidate, so two moves confirm */
        struct Hk2Cls t = {0, 0, 0}; int n;
        n = hk2Size(JAM1, 0, 0, 9, 11, 6, 11) + hk2Size(JAM2, 2, 0, 3, 11, 6, 11); CHECK(hk2Frame(&t, n, 11, 0, 10) == HK2_NONE);
        n = hk2Size(JAM1, 0, 0, 7, 11, 6, 11) + hk2Size(JAM2, 2, 0, 6, 11, 6, 11); CHECK(hk2Frame(&t, n, 11, 0, 20) == HK2_SHOW);
    }
    {   /* TextEditor -> BetterString click: te repaints its confirmed cell (39,60 3x11) in the frame bs blits its first
           cursor (31,40 5x11); the repaint is no candidate, so bs shows at once (SW-9d) */
        struct Hk2Cls t = {0, 0, 0}; int n;
        CHECK(hk2Frame(&t, 1, 11, 0, 10) == HK2_NONE && hk2Frame(&t, 1, 11, 0, 20) == HK2_SHOW);   /* te confirmed */
        n = !hk2Same(39, 60, 3, 11, 39, 60, 3, 11) + 1;
        CHECK(n == 1 && hk2Frame(&t, n, 11, 0, 30) == HK2_SHOW);
        CHECK(!hk2Same(42, 60, 2, 11, 39, 60, 3, 11) && !hk2Same(39, 60, 2, 11, 39, 60, 3, 11));   /* a move is a candidate */
    }
    CHECK(!hk2Size(JAM1, 2, 0, 13, 11, 6, 11) && hk2Size(JAM1, 2, 0, 12, 11, 6, 11)); /* two glyphs at most */
    CHECK(!hk2Size(JAM1, 2, 0, 6, 10, 6, 11) && !hk2Size(JAM1, 2, 0, 396, 11, 6, 11));   /* not font high; the field blit */

    /* BetterString: 6x11 fill at (30,0) offscreen, then 396x11 from (0,0) to window (12,40) */
    CHECK(hk2Map(30, 0, 6, 11, 0, 0, 12, 40, 396, 11, &x, &y) && x == 42 && y == 40);
    CHECK(hk2Map(30, 2, 6, 11, 4, 2, 100, 50, 40, 11, &x, &y) && x == 126 && y == 50);
    CHECK(!hk2Map(392, 0, 6, 11, 0, 0, 12, 40, 396, 11, &x, &y));   /* cell not all inside the blit */
    CHECK(!hk2Map(30, 0, 6, 11, 40, 0, 12, 40, 100, 11, &x, &y));

    CHECK(hk2Hit(10, 10, 6, 11, 0, 10, 400, 11) && !hk2Hit(10, 10, 6, 11, 16, 10, 6, 11));

    /* two-hit rule: one candidate per frame, same height again within 2 s */
    CHECK(hk2Frame(&c, 1, 11, 0, 10) == HK2_NONE);
    CHECK(hk2Frame(&c, 0, 0, 0, 11) == HK2_NONE);
    CHECK(hk2Frame(&c, 1, 11, 0, 30) == HK2_SHOW);
    CHECK(hk2Frame(&c, 1, 11, 0, 5000) == HK2_SHOW);    /* confirmed: a late key still shows at once */
    CHECK(hk2Frame(&c, 0, 0, 1, 5001) == HK2_HIDE);     /* field redrawn without a cursor: object left */
    CHECK(hk2Frame(&c, 1, 11, 0, 9000) == HK2_SHOW);    /* back: still confirmed */
    CHECK(hk2Frame(&c, 2, 11, 0, 9001) == HK2_HIDE);    /* two at once: a selection, not a cursor */
    CHECK(hk2Frame(&c, 1, 11, 0, 9002) == HK2_NONE);    /* starts over */

    /* repeat too late or another height: no confirmation */
    c.hits = 0;
    CHECK(hk2Frame(&c, 1, 11, 0, 100) == HK2_NONE);
    CHECK(hk2Frame(&c, 1, 11, 0, 201) == HK2_NONE);     /* 101 frames: counts as a new first hit */
    CHECK(hk2Frame(&c, 1, 8, 0, 210) == HK2_NONE);      /* other height: new first hit */
    CHECK(hk2Frame(&c, 1, 11, 0, 220) == HK2_NONE);
    CHECK(hk2Frame(&c, 1, 11, 0, 230) == HK2_SHOW);

    /* DOpus lister noise: 144 1-px fills a minute never pass the gate, so never reach the classifier */
    for (c.hits = 0, i = 0; i < 144; i++) if (hk2Size(JAM2, 2, 0, 1, 11, 6, 11)) hk2Frame(&c, 1, 11, 0, (ULONG)i);
    CHECK(c.hits == 0);

    if (bad) { printf("hk2_test: %d failed\n", bad); return 1; }
    printf("hk2_test: ok\n");
    return 0;
}
