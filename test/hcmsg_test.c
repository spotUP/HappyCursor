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

    printf(bad ? "[ERROR] %d API checks failed\n" : "[OK] API message checks\n", bad);
    return bad != 0;
}
