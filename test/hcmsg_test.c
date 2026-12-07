/* host test: the cursor-report API's message checks and ARexx parser (hcmsg.h). run: make test */
#include <stdio.h>
#include <string.h>
#define HC_HOST_TEST
typedef unsigned char UBYTE; typedef short WORD; typedef unsigned short UWORD;
typedef int LONG; typedef unsigned int ULONG;   /* 32 bits on the host, as on the Amiga */
struct Message { void *succ, *pred; UBYTE type; char pri; char *name; void *replyPort; UWORD mn_Length; };
#include "../include/happycursor.h"
#include "../hcmsg.h"

static int bad;
#define CHECK(c) do { if (!(c)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static struct HappyCursorMsg good(void)
{
    struct HappyCursorMsg m;
    memset(&m, 0, sizeof(m));
    m.hm_Msg.mn_Length = sizeof(m); m.hm_Magic = HC_MAGIC; m.hm_Version = HC_VERSION; m.hm_Type = HC_SHOW;
    return m;
}

int main(void)
{
    struct HappyCursorMsg m = good();
    CHECK(hcCheckHead(&m) == HCERR_OK);
    m.hm_Msg.mn_Length = sizeof(m) - 1; CHECK(hcCheckHead(&m) == HCERR_LENGTH);
    m = good(); m.hm_Magic = 0x52455858; CHECK(hcCheckHead(&m) == HCERR_MAGIC);
    m = good(); m.hm_Version = 0; CHECK(hcCheckHead(&m) == HCERR_VERSION);
    m = good(); m.hm_Version = 2; CHECK(hcCheckHead(&m) == HCERR_VERSION);
    m = good(); m.hm_Type = 0; CHECK(hcCheckHead(&m) == HCERR_TYPE);
    m = good(); m.hm_Type = HC_GONE + 1; CHECK(hcCheckHead(&m) == HCERR_TYPE);
    m = good(); m.hm_Type = HC_GONE; CHECK(hcCheckHead(&m) == HCERR_OK);

    CHECK(hcCheckCell(10, 10, 8, 8, 640, 200) == HCERR_OK);
    CHECK(hcCheckCell(632, 192, 8, 8, 640, 200) == HCERR_OK);     /* last cell */
    CHECK(hcCheckCell(633, 10, 8, 8, 640, 200) == HCERR_SIZE);    /* past the right edge */
    CHECK(hcCheckCell(0, 193, 8, 8, 640, 200) == HCERR_SIZE);
    CHECK(hcCheckCell(-1, 0, 8, 8, 640, 200) == HCERR_SIZE);
    CHECK(hcCheckCell(0, 0, 0, 8, 640, 200) == HCERR_SIZE);       /* zero size */
    CHECK(hcCheckCell(0, 0, 8, 0, 640, 200) == HCERR_SIZE);
    CHECK(hcCheckCell(0, 0, -8, 8, 640, 200) == HCERR_SIZE);
    CHECK(hcCheckCell(0, 0, HC_MAXCELL + 1, 8, 640, 200) == HCERR_SIZE);
    CHECK(hcCheckCell(0, 0, 8, 8, 4, 4) == HCERR_SIZE);           /* window smaller than the cell */

    CHECK(hcIsRexx("REXX")); CHECK(!hcIsRexx("REXXX")); CHECK(!hcIsRexx("rexx")); CHECK(!hcIsRexx(NULL));

    m = good();
    CHECK(hcParseRexx("SHOW ACTIVE 10 20 8 9", &m) == HCERR_OK);
    CHECK(m.hm_Type == HC_SHOW && m.hm_Window == HC_ACTIVE && m.hm_X == 10 && m.hm_Y == 20 && m.hm_Width == 8
          && m.hm_Height == 9 && m.hm_BgPen == -1 && m.hm_FgPen == -1);
    CHECK(hcParseRexx("  show $1234ABCD 1 2 3 4  ", &m) == HCERR_OK && m.hm_Window == (struct Window *)0x1234abcdUL);
    CHECK(hcParseRexx("SHOW 0x10 1 2 3 4", &m) == HCERR_OK && m.hm_Window == (struct Window *)0x10);
    CHECK(hcParseRexx("SHOW 4096 1 2 3 4", &m) == HCERR_OK && m.hm_Window == (struct Window *)4096);
    CHECK(hcParseRexx("CELL ACTIVE 5 7", &m) == HCERR_OK && m.hm_Type == HCX_CELL && m.hm_X == 5 && m.hm_Y == 7
          && m.hm_Width == 0 && m.hm_Height == 0);
    CHECK(hcParseRexx("cell active 5 7 2 3", &m) == HCERR_OK && m.hm_Width == 2 && m.hm_Height == 3);
    CHECK(hcParseRexx("HIDE ACTIVE", &m) == HCERR_OK && m.hm_Type == HC_HIDE);
    CHECK(hcParseRexx("GONE $c0ffee", &m) == HCERR_OK && m.hm_Type == HC_GONE);
    CHECK(hcParseRexx("CELL ACTIVE 5", &m) == HCERR_TYPE);        /* too few */
    CHECK(hcParseRexx("CELL ACTIVE 5 7 1", &m) == HCERR_TYPE);    /* 3: neither 2 nor 4 */
    CHECK(hcParseRexx("SHOW ACTIVE 1 2 3", &m) == HCERR_TYPE);
    CHECK(hcParseRexx("SHOW ACTIVE 1 2 3 4 5", &m) == HCERR_TYPE);
    CHECK(hcParseRexx("HIDE ACTIVE 1", &m) == HCERR_TYPE);
    CHECK(hcParseRexx("SHOW ACTIVE 1 2 x 4", &m) == HCERR_TYPE);  /* junk */
    CHECK(hcParseRexx("SHOW ACTIVE 1 2 3 40000", &m) == HCERR_SIZE);
    CHECK(hcParseRexx("SHOW ACTIVE 1 2 3 9999999999", &m) == HCERR_TYPE);   /* too long: no wrap */
    CHECK(hcParseRexx("SHOW 0 1 2 3 4", &m) == HCERR_WINDOW);     /* NULL window */
    CHECK(hcParseRexx("SHOW ACTIVEX 1 2 3 4", &m) == HCERR_WINDOW);
    CHECK(hcParseRexx("SHOW", &m) == HCERR_WINDOW);
    CHECK(hcParseRexx("SHOWX ACTIVE", &m) == HCERR_TYPE);
    CHECK(hcParseRexx("QUIT", &m) == HCERR_TYPE);
    CHECK(hcParseRexx("", &m) == HCERR_TYPE);
    CHECK(hcParseRexx(NULL, &m) == HCERR_TYPE);

    /* HIDE with a cell hides only that cell; without one, anything */
    m = good(); m.hm_Type = HC_HIDE; m.hm_X = 0; m.hm_Y = 0; m.hm_Width = 0; m.hm_Height = 0;
    CHECK(hcHideMine(&m, 40, 16, 8, 8));
    m.hm_X = 40; m.hm_Y = 16; m.hm_Width = 8; m.hm_Height = 8; CHECK(hcHideMine(&m, 40, 16, 8, 8));
    CHECK(!hcHideMine(&m, 48, 16, 8, 8));     /* another pane's SHOW moved it */
    CHECK(!hcHideMine(&m, 40, 24, 8, 8));
    m.hm_Height = 2; CHECK(!hcHideMine(&m, 40, 16, 8, 8));   /* a bar or underline strip of the same cell */

    {   /* live cells: every app pixel survives draw, any number of complements by the app, erase */
        static const ULONG set[][3] = { { 0x1a1b26, 0xa9b1d6, 0x7aa2f7 }, { 0x102030, 0xffffff, 0xff8800 },
                                        { 0xaaaaaa, 0x000000, 0x6688bb }, { 0x1a1b26, 0xa9b1d6, 0x1a1b26 } };
        ULONG code[HC_NCODE], from[HC_NCODE], px[4], v, o, want;
        int s, i, k, solid, flips;
        for (s = 0; s < 4; s++) {
            CHECK(hcCodes(set[s][0], set[s][1], set[s][2], code, from));
            px[0] = set[s][0]; px[1] = ~px[0] & HC_RGB; px[2] = set[s][1]; px[3] = ~px[2] & HC_RGB;
            for (i = 0; i < 4; i++) for (solid = 0; solid < 2; solid++) for (flips = 0; flips < 3; flips++) {
                want = flips & 1 ? ~px[i] & HC_RGB : px[i];
                v = hcEncode(px[i], solid, code, from);
                CHECK(v != px[i]);
                CHECK(hcEncode(v, solid, code, from) == v);              /* drawing twice changes nothing */
                for (k = 0; k < flips; k++) v = ~v & HC_RGB;             /* the app complements the cell */
                CHECK(hcEncode(v, solid, code, from) == hcEncode(want, solid, code, from));
                CHECK(hcDecode(v, code, from, &o) && o == want);         /* erase gives the app's pixel back */
                CHECK(!hcDecode(px[i], code, from, &o) && o == px[i]);   /* plain app pixels are left alone */
            }
            CHECK(hcEncode(0x123456, 0, code, from) == 0x123456);        /* a third colour is not ours to draw on */
            /* the mask (blink off over the app's own cursor): complemented pixels look plain, plain ones stay */
            for (i = 0; i < 4; i++) {
                v = hcEncode(px[i], 2, code, from);
                if (!(i & 1)) { CHECK(v == px[i]); CHECK(hcEncode(hcEncode(px[i], 0, code, from), 2, code, from) == px[i]); continue; }
                CHECK(v != px[i - 1] && !((v ^ px[i - 1]) & 0xe0e0e0));                    /* shows as the plain colour */
                CHECK(hcEncode(v, 2, code, from) == v);
                CHECK(hcDecode(v, code, from, &o) && o == px[i]);
                CHECK(hcDecode(~v & HC_RGB, code, from, &o) && o == px[i - 1]);           /* the app's cursor left */
                CHECK(hcEncode(hcEncode(px[i], 0, code, from), 2, code, from) == v);      /* on phase to off phase */
                CHECK(hcEncode(v, 0, code, from) == hcEncode(px[i], 0, code, from));      /* and back */
            }
            /* happycursor.c tells the app's own complement cursor under ours by the odd codes: the app's cursor
               leaving the cell must turn every odd code into an even one */
            for (i = 0; i < 4; i++) for (solid = 0; solid < 2; solid++) {
                v = hcEncode(px[i], solid, code, from);
                for (k = 0; k < HC_NCODE && v != code[k]; k++) ;
                CHECK(k < HC_NCODE && (k & 1) == (i & 1));
                v = hcEncode(~v & HC_RGB, solid, code, from);
                for (o = 0; o < HC_NCODE && v != code[o]; o++) ;
                CHECK(o < HC_NCODE && (o & 1) != (k & 1));
            }
        }
        CHECK(!hcCodes(0x7aa2f7 ^ 0x08, 0xa9b1d6, 0x7aa2f7, code, from)); /* cursor too near the background: saved pixels */
    }
    /* SW-8d: a running copy's Cfg size from its port's ln_Pri; 0 = older copy with v1.0's 30 bytes */
    CHECK(hcCfgFits(0, 30, 30) && !hcCfgFits(0, 30, 32) && !hcCfgFits(0, 30, 34));
    CHECK(hcCfgFits(34, 30, 34) && hcCfgFits(34, 30, 32) && !hcCfgFits(32, 30, 34));
    /* EDITORS: ln_Pri -106 (new copy), 0 and +106 (v1.0, v1.1) against our own 236 */
    CHECK(hcEdFits(-106, 236) && hcEdFits(236, 236) && !hcEdFits(0, 236) && !hcEdFits(106, 236));
    {   /* console handler processes learn() may ask (SW-4b) */
        char kc[2][32] = { "KCON", "KRAW" };
        CHECK(hcKingCon((const UBYTE *)"L:KingCON-handler", 17) && hcKingCon((const UBYTE *)"kingcon-handler", 15));
        CHECK(hcKingCon((const UBYTE *)"Work:C/KINGCON-HANDLER", 22));
        CHECK(!hcKingCon((const UBYTE *)"L:KingCON-handlerX", 18) && !hcKingCon((const UBYTE *)"L:Queue-Handler", 15));
        CHECK(!hcKingCon((const UBYTE *)"L:KingCON-handler", 16) && !hcKingCon((const UBYTE *)"", 0));
        CHECK(hcConName("CON", kc, 0) && hcConName("RAW", kc, 0) && hcConName("KCON", kc, 2) && hcConName("KRAW", kc, 2));
        CHECK(!hcConName("KCON", kc, 0) && !hcConName("CONX", kc, 2) && !hcConName("CO", kc, 2) && !hcConName("", kc, 2));
    }

    {   /* string gadget cells: box 10,20 100x12, font 8 high */
        WORD c[4];
        CHECK(hcSgCell(10, 20, 100, 12, HCJ_LEFT, 40, 16, 8, 8, c) && c[0] == 26 && c[1] == 22 && c[2] == 8 && c[3] == 8);
        CHECK(hcSgCell(10, 20, 100, 12, HCJ_RIGHT, 40, 16, 8, 8, c) && c[0] == 86);        /* 10 + 60 + 16 */
        CHECK(hcSgCell(10, 20, 100, 12, HCJ_CENTER, 40, 16, 8, 8, c) && c[0] == 56);       /* 10 + 30 + 16 */
        CHECK(hcSgCell(10, 20, 100, 12, HCJ_LEFT, 200, 100, 8, 8, c) && c[0] == 102);      /* clamped to the last column */
        CHECK(hcSgCell(10, 20, 100, 6, HCJ_LEFT, 0, 0, 0, 8, c) && c[1] == 20 && c[2] == 1 && c[3] == 6);   /* font taller than box */
        CHECK(hcSgCell(10, 20, 4, 12, HCJ_LEFT, 0, 0, 8, 8, c) && c[0] == 10 && c[2] == 4); /* char wider than box */
        CHECK(!hcSgCell(10, 20, 0, 12, HCJ_LEFT, 0, 0, 8, 8, c));
    }

    {   /* live cell frame: cell 10,20 8x8; a hop lifted ours 5 rows to 10,15 - 17,22 */
        CHECK(hcLiveMode(12, 16, 10, 15, 17, 22, 10, 20, 8, 8, 0, 1) == 1);                  /* ours, above the cell */
        CHECK(hcLiveMode(12, 21, 10, 15, 17, 22, 10, 20, 8, 8, 0, 1) == (1 | HC_INCELL));     /* ours, in the cell */
        CHECK(hcLiveMode(12, 25, 10, 15, 17, 22, 10, 20, 8, 8, 0, 1) == (3 | HC_INCELL));     /* the cell ours left: mask */
        CHECK(hcLiveMode(12, 25, 10, 15, 17, 22, 10, 20, 8, 8, 0, 0) == HC_INCELL);           /* no app cursor: its pixel */
        CHECK(hcLiveMode(12, 21, 10, 15, 17, 22, 10, 20, 8, 8, 1, 1) == (3 | HC_INCELL));     /* blink off: all mask */
        CHECK(hcLiveMode(12, 14, 10, 15, 17, 22, 10, 20, 8, 8, 0, 1) == 0);                  /* old rect only: back */
        CHECK(hcLiveMode(15, 22, 10, 20, 11, 27, 10, 20, 8, 8, 0, 1) == (3 | HC_INCELL));     /* LINE: rest of the cell */
        CHECK(hcLiveMode(12, 22, 1, 0, 0, 0, 10, 20, 8, 8, 0, 1) == (3 | HC_INCELL));         /* empty rect: mask only */
        CHECK(hcLiveMode(9, 22, 9, 15, 18, 22, 10, 20, 8, 8, 0, 1) == 1);                    /* squash: wider than the cell */
    }
    {   /* hcClip: CygnusEd's cursor fill in the cell a hop reaches is mirrored into the saved box only where they meet */
        WORD c[4];
        CHECK(hcClip(36, 46, 43, 53, 36, 51, 43, 61, c) && c[0] == 36 && c[1] == 51 && c[2] == 43 && c[3] == 53);   /* cell above, hop part */
        CHECK(hcClip(36, 54, 43, 61, 36, 51, 43, 61, c) && c[1] == 54 && c[3] == 61);                               /* the cell itself */
        CHECK(!hcClip(44, 54, 51, 61, 36, 51, 43, 61, c));                                                          /* the next cell: untouched */
        CHECK(!hcClip(36, 38, 43, 45, 36, 46, 43, 53, c));                                                          /* above a grounded box */
    }
    {   /* hcAppMask: CygnusEd's white block on a planar cell is found, so the hop and blink-off mask it */
        static const UBYTE plain[2 * 16] = { 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0, 1, 0, 0 };
        static const UBYTE ced[2 * 16] = { 2, 3, 3, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0,  2, 3, 2, 2 };   /* bg 0 ^ 2, text 1 ^ 2 */
        static const UBYTE inv[2 * 16] = { 255, 254, 254, 255, 255, 255, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0,  255, 254, 255, 255 };
        static const UBYTE three[2 * 16] = { 2, 3, 5, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0,  2, 3, 2, 2 };
        static const UBYTE blank[2 * 16] = { 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0,  2, 2, 2, 2 };
        CHECK(hcAppMask(plain, 4, 2, 16, 0, 1) == 0);    /* text on background: no app cursor */
        CHECK(hcAppMask(ced, 8, 1, 16, 0, 1) == 2);      /* the white block over text: mask 2 */
        CHECK(hcAppMask(ced, 4, 2, 16, 0, 1) == 2);      /* two rows, padded stride */
        CHECK(hcAppMask(inv, 4, 2, 16, 0, 1) == 255);    /* 8 planes, Mask 0xff */
        CHECK(hcAppMask(three, 4, 2, 16, 0, 1) == 0);    /* a third pen: not a flip */
        CHECK(hcAppMask(blank, 4, 2, 16, 0, 1) == 2);    /* the block over a space */
        CHECK(hcAppMask(ced, 4, 2, 16, 0, 2) == 0);      /* flipped text pen is not the text pen: no */
        CHECK(hcAppMask(ced, 8, 1, 16, 0, -1) == 2);     /* swallows the cursor on a glyph when the text pen is not known */
        CHECK(hcAppMask(plain, 4, 2, 16, 0, -1) == 0);   /* still no cursor in plain text */
        CHECK(hcAppMask(three, 4, 2, 16, 0, -1) == 0);
    }

    {   /* hcCellBg: the cursor on a marked block or inverse text keeps the glyph and its own pen, not a plain pen 0 block */
        static const UBYTE plain[2 * 16] = { 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0, 1, 0, 0 };
        static const UBYTE mark[2 * 16] = { 8, 9, 9, 8, 8, 8, 8, 8, 0, 0, 0, 0, 0, 0, 0, 0,  8, 9, 8, 8 };   /* background pen 8, text 9 */
        static const UBYTE inv[2 * 16] = { 1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,  1, 0, 1, 1 };    /* inverse video */
        static const UBYTE half[2 * 16] = { 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  1, 1, 0, 0 };
        static const UBYTE many[2 * 16] = { 2, 3, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  2, 3, 4, 5 };
        /* the Shell's 8x8 cells (rig 32, 2026-12-03): "#" and "M" are 34 of 64 pixels in the text pen */
        UBYTE dense[8 * 16], invsp[8 * 16], inva[8 * 16], block[8 * 16], swap[8 * 16];
        int i;
        for (i = 0; i < 8 * 16; i++) {
            int in = i % 16 < 8, k = i / 16 * 8 + i % 16;
            dense[i] = in && k < 34;            /* 34 text pixels on pen 0 */
            invsp[i] = 1;                       /* ESC[7m space: all in the text pen */
            inva[i] = !(in && k < 30);          /* ESC[7m "A": 30 glyph pixels in pen 0 */
            block[i] = in && k < 30 ? 9 : 8;    /* a marked block, pens 8 and 9, none in pen 0 */
            swap[i] = in && k < 34 ? 9 : 8;     /* the same with a dense glyph */
        }
        CHECK(hcCellBg(plain, 4, 2, 16, 0) == 0);   /* text on the reported background: as before */
        CHECK(hcCellBg(mark, 4, 2, 16, 0) == 8);    /* a marked block: its pen is the background */
        CHECK(hcCellBg(mark, 8, 1, 16, 0) == 8);
        CHECK(hcCellBg(inv, 4, 2, 16, 0) == 0);     /* inverse text with a glyph: the reported pen is there, old rule */
        CHECK(hcCellBg(half, 4, 2, 16, 0) == 0);    /* a dense glyph, half the cell: still the reported pen */
        CHECK(hcCellBg(many, 4, 2, 16, 0) == 0);    /* no pen has the majority: the reported pen */
        CHECK(hcCellBg(dense, 8, 8, 16, 0) == 0);   /* dense glyph on pen 0 was a one-colour solid block: the vote took the glyph pen */
        CHECK(hcCellBg(inva, 8, 8, 16, 0) == 0);    /* inverse "A" was a solid block */
        CHECK(hcCellBg(invsp, 8, 8, 16, 0) == 1);   /* inverse space has only the text pen: fill() keeps the reported pen when the cursor has that colour */
        CHECK(hcCellBg(block, 8, 8, 16, 0) == 8);   /* no pixel in the reported pen: the cell's own, glyph kept in two pens */
        CHECK(hcCellBg(swap, 8, 8, 16, 0) == 9);    /* known limit: dense glyph there is colour-swapped, still two pens */
        CHECK(hcCellBg(mark, 4, 2, 16, 8) == 8);
    }

    {   /* hcSwallow: CygnusEd's cursor fills never reach the screen; the white block showed on every move and typed text left ghosts */
        CHECK(hcSwallow(1, 44, 62, 8, 8, 44, 62, 51, 69) == 1);    /* on, same cell: off */
        CHECK(hcSwallow(0, 44, 62, 8, 8, 52, 62, 59, 69) == 2);    /* off, next cell: on there */
        CHECK(hcSwallow(0, 44, 62, 8, 8, 44, 62, 51, 69) == 2);    /* typing: on again at the same cell */
        CHECK(hcSwallow(1, 44, 62, 8, 8, 52, 62, 59, 69) == 2);    /* on elsewhere, off never seen: a move */
        CHECK(hcSwallow(1, 44, 62, 8, 8, 44, 62, 107, 69) == 0);   /* a marked block, not the cursor: drawn */
        CHECK(hcSwallow(1, 44, 62, 8, 8, 44, 62, 51, 62) == 0);    /* another height */
    }
    {   /* EDITORS guess: one font cell only; same-ms pairs only, a lone fill 2-3 ms later is a marked cell */
        ULONG t[6]; WORD x[6] = { 44, 52, 44, 0, 0, 0 }, y[6] = { 62, 62, 62, 0, 0, 0 }, cx = -1, cy = -1;
        CHECK(hcGuessGate(8, 8, 8, 8) && !hcGuessGate(32, 8, 8, 8) && !hcGuessGate(8, 9, 8, 8) && !hcGuessGate(8, 8, 0, 0));
        t[0] = 1000; t[1] = 1300; t[2] = 1000 + 2 * 709;   /* 709 ticks per ms: off 44, on 52 same ms, mark 44 2 ms on */
        CHECK(hcGuessPairs(t, x, y, 3, 709, &cx, &cy) == 1 && cx == 52 && cy == 62);
        CHECK(hcGuessPairs(t, x, y, 1, 709, &cx, &cy) == 0);   /* one lone fill */
        t[1] = 1000 + 3 * 709; cx = -1;                       /* two lone fills 3 ms apart: no pair */
        CHECK(hcGuessPairs(t, x, y, 2, 709, &cx, &cy) == 0 && cx == -1);
        t[0] = 0xfffffe00; t[1] = 0x00000010;                   /* the E-clock low word wrapped between them */
        CHECK(hcGuessPairs(t, x, y, 2, 709, &cx, &cy) == 1 && cx == 52);
        x[0] = x[1] = x[2] = x[3] = 60; t[0] = 5000; t[1] = 5100; t[2] = 5200; t[3] = 5300;   /* a typed character */
        CHECK(hcGuessPairs(t, x, y, 4, 709, &cx, &cy) == 2 && cx == 60);
    }

    /* EXCLUDE names: whole name, any case, blanks around an entry, a path by its file part */
    CHECK(hcExcluded("CED,Shell Process", "ced", -1) && hcExcluded("CED, Shell Process ,x", "Shell Process", -1));
    CHECK(hcExcluded("ced", "Work:Tools/CED", -1) && hcExcluded("ced", "CEDxx", 3));
    CHECK(!hcExcluded("CED", "CE", -1) && !hcExcluded("CED", "CEDX", -1) && !hcExcluded("", "CED", -1) && !hcExcluded("CED,", "", -1));
    {
        char o[40];
        CHECK(hcBareExclude("EXCLUDE=\n", o, 40) == 11 && !strcmp(o, "EXCLUDE=\"\"\n"));
        CHECK(hcBareExclude("exclude= QUIET\n", o, 40) && !strcmp(o, "exclude=\"\" QUIET\n"));
        CHECK(hcBareExclude("RATE=300 Exclude=", o, 40) && !strcmp(o, "RATE=300 Exclude=\"\"\n"));
        CHECK(!hcBareExclude("EXCLUDE=ed\n", o, 40) && !hcBareExclude("EXCLUDE=\"\"\n", o, 40) && !hcBareExclude("\n", o, 40));
        CHECK(!hcBareExclude("NOEXCLUDE=\n", o, 40) && !hcBareExclude("EXCLUDE=\n", o, 12));   /* another word; no room */
    }
    CHECK(!hcExcluded("CED", "CED/", -1) && !hcExcluded(",,", "a", -1) && !hcExcluded("Shell", "Shell Process", -1));

    /* a list entry with a path counts by its file part */
    CHECK(hcExcluded("C:More, Work:Tools/CED", "more", -1) && hcExcluded("C:More,Work:Tools/CED", "SYS:Utilities/ced", -1));
    CHECK(!hcExcluded("C:More", "C", -1) && !hcExcluded("C:", "C", -1) && !hcExcluded("More/x", "More", -1));
    CHECK(hcEdFits(-10, 100) && hcEdFits(100, 100) && !hcEdFits(99, 100));   /* a copy with editors sets ln_Pri < 0 */
    printf(bad ? "[ERROR] %d API checks failed\n" : "[OK] API message checks\n", bad);
    return bad != 0;
}
