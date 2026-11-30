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
