/* HappyCursorPrefs: MUI editor for ENV:HappyCursor.prefs, built from the up-mcc classes (opened by name).
 * The prefs are one ReadArgs line of the HappyCursor CLI words (hcprefs.h writes it, HC_TEMPLATE reads it).
 * Use writes ENV:, Save writes ENV: and ENVARC:; both then run "HappyCursor <the line>" when a copy is running
 * (a rerun does not read the prefs file). Every size comes from MUI and the font: no pixel numbers. */
#include <stdarg.h>
#include <string.h>

#include <clib/alib_protos.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/rdargs.h>
#include <dos/var.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <exec/types.h>
#include <graphics/copper.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/layers.h>
#include <graphics/view.h>
#include <intuition/screens.h>
#include <libraries/mui.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>

#include <mcc/up.h>

#include "include/happycursor.h"
#include "grad.h"
#include "hcprefs.h"
#include "hcpresets.h"
#include "rbwait.h"
#include "copgeo.h"
#include "piccopper.h"

struct Library *MUIMasterBase;

static const char *const styleNames[] = { "Block", "Line", "Underline", NULL };
static const char *const barsNames[] = { "Scroll", "Jump", NULL };
static const char *const typingNames[] = { "Jump", "Still", NULL };
static const char *const tabNames[] = { "Presets", "Cursor", "Effects", "Gradient", "Programs", NULL };
/* the built-in rainbow as stops, the start point of a custom gradient */
static const ULONG rainbowStops[] = { 0xFF0000, (17UL << 24) | 0xFFFF00, (33UL << 24) | 0x00FF00, (50UL << 24) | 0x00FFFF,
                                      (67UL << 24) | 0x0000FF, (83UL << 24) | 0xFF00FF };
/* 8 swatches, SWGAP pixels apart: on a native screen one pen shows them all and a copper list changes its colour in
   the gap before each swatch (swCopper). A copper wait and move take 20 low resolution pixels (40 hires), so 12
   swatches in a 453 pixel window (33 pixels each) were too narrow for one clean colour change each. */
#define NSWATCH 8
#define SWGAP 8

enum { ID_STOP = 1, ID_COLOR, ID_POS, ID_ADD, ID_REMOVE, ID_UP, ID_DOWN, ID_MODE, ID_SAVE, ID_USE, ID_CANCEL, ID_EXADD, ID_EXREMOVE, ID_PRESET };   /* ID_PRESET + family */

static struct HcPrefs P;
static Object *oStyle, *oWidth, *oOn, *oOff, *oPen, *oColor, *oRainbow, *oSpeed, *oBars, *oLead, *oJump, *oHeight, *oHop,
    *oTyping, *oQuiet, *oGadgets, *oApi, *oExList, *oExName, *oMode, *oList, *oAdjust, *oPos, *oSwatch[NSWATCH], *oPreset[HCP_NFAMILY], *oApp, *oWin, *oPages, *oScroll;
static const char *presetNames[HCP_NFAMILY][HCP_PRESETMAX + 1];
static const char *gradNames[HCP_PRESETMAX + 1];   /* the named gradients of hcpresets.h, then Custom Gradient */
static struct Hook rowHook, exHook;
static char rowText[24], exText[HC_EXCLMAX];

static ULONG get1(Object *o, ULONG tag) { ULONG v = 0; GetAttr(tag, o, &v); return v; }

/* ---- prefs line in and out ---- */
/* reads a prefs line (n characters, room for two more) into P, on top of what P holds: only the words in the line
   change P. The prefs file and the presets both come in here. Returns 0 when ReadArgs refuses the line,
   else 1, plus 2 when the line has GRADIENT. */
static LONG readLine(char *line, LONG n)
{
    LONG a[HC_NARGS], r = 0;
    struct RDArgs *rd;
    line[n] = '\n', line[n + 1] = 0;
    if (!(rd = AllocDosObject(DOS_RDARGS, NULL))) return 0;
    rd->RDA_Source.CS_Buffer = (STRPTR)line, rd->RDA_Source.CS_Length = n + 1, rd->RDA_Flags = RDAF_NOPROMPT;
    memset(a, 0, sizeof(a));
    if (ReadArgs((STRPTR)HC_TEMPLATE, a, rd)) {
        const char *s;
        if (a[0]) P.on = P.off = *(LONG *)a[0];
        if (a[1]) P.on = *(LONG *)a[1];
        if (a[2]) P.off = *(LONG *)a[2];
        if ((s = (const char *)a[3]) != NULL) {
            if ((*s | 32) == 'n') P.pen = P.rgb = -1;
            else if (hcHexSkip(s) != s) P.rgb = hcHexColor(s);
            else { LONG v; P.pen = StrToLong((STRPTR)s, &v) > 0 && v >= 0 && v <= 255 ? v : -1; }
        }
        if (a[4]) { s = (const char *)a[4]; P.style = (*s | 32) == 'l' ? HCP_LINE : (*s | 32) == 'u' ? HCP_UNDERLINE : HCP_BLOCK; }
        if (a[5]) P.width = *(LONG *)a[5];
        if (a[6]) P.rainbow = 1;
        if (a[7]) P.rainbow = 0;
        if (a[8]) P.speed = *(LONG *)a[8];
        if (a[10]) P.jump = 1;
        if (a[11]) P.jump = 0;
        if (a[12]) P.height = *(LONG *)a[12];
        if (a[13]) P.hop = *(LONG *)a[13];
        if (a[14]) P.lead = *(LONG *)a[14];
        if (a[15]) P.bars = (*(char *)a[15] | 32) == 'j';
        if (a[16]) P.still = (*(char *)a[16] | 32) == 's';
        if (a[17]) P.pen = *(LONG *)a[17];
        if (a[18]) P.quiet = 1;
        if (a[19]) P.gadgets = (((char *)a[19])[1] | 32) == 'n';   /* ON / OFF */
        if (a[20]) { WORD g = gradParse((const UBYTE *)a[20], P.grad); P.ngrad = g < 0 ? 0 : g; r |= 2; }
        if (a[21]) P.api = (((char *)a[21])[1] | 32) == 'n';
        if ((s = (const char *)a[22]) != NULL && strlen(s) < HC_EXCLMAX) { memset(P.excl, 0, sizeof(P.excl)); strcpy(P.excl, s); }
        if (a[23]) P.editors = (((char *)a[23])[1] | 32) == 'n';
        FreeArgs(rd);
        r |= 1;
    }
    FreeDosObject(DOS_RDARGS, rd);
    return r;
}

static void readPrefs(void)
{
    static char line[HCP_LINEMAX];
    LONG n;
    P = hcDefaults;
    if ((n = GetVar((STRPTR)HC_PREFSNAME, (STRPTR)line, sizeof(line) - 2, GVF_GLOBAL_ONLY)) > 0) readLine(line, n);
}

static void collect(void)
{
    const char *s;
    P.style = (LONG)get1(oStyle, UPA_Cycle_Active) + 1;
    P.width = (LONG)get1(oWidth, MUIA_Numeric_Value);
    P.on = (LONG)get1(oOn, MUIA_Numeric_Value);
    P.off = (LONG)get1(oOff, MUIA_Numeric_Value);
    s = (const char *)get1(oPen, MUIA_String_Contents);
    P.pen = -1;
    if (s && *s) { LONG v; if (StrToLong((STRPTR)s, &v) > 0 && v >= 0 && v <= 255) P.pen = v; }
    s = (const char *)get1(oColor, MUIA_String_Contents);
    P.rgb = s && *s ? hcHexColor(s) : -1;
    P.rainbow = get1(oRainbow, MUIA_Selected) != 0;
    P.speed = (LONG)get1(oSpeed, MUIA_Numeric_Value);
    P.bars = (LONG)get1(oBars, UPA_Cycle_Active);
    P.lead = (LONG)get1(oLead, MUIA_Numeric_Value);
    P.jump = get1(oJump, MUIA_Selected) != 0;
    P.height = (LONG)get1(oHeight, MUIA_Numeric_Value);
    P.hop = (LONG)get1(oHop, MUIA_Numeric_Value);
    P.still = (LONG)get1(oTyping, UPA_Cycle_Active);
    P.quiet = get1(oQuiet, MUIA_Selected) != 0;
    P.gadgets = get1(oGadgets, MUIA_Selected) != 0;
    P.api = get1(oApi, MUIA_Selected) != 0;
    /* P.excl is kept current by the Programs page. P.ngrad and P.grad are kept current by the gradient editor; Built-in Rainbow writes GRADIENT=NONE */
}

static void store(ULONG save)
{
    static char line[HCP_LINEMAX];
    WORD keep = P.ngrad;
    struct MsgPort *port;
    collect();
    if (get1(oMode, UPA_Cycle_Active) == 0) P.ngrad = 0;
    hcWrite(&P, line);
    P.ngrad = keep;
    SetVar((STRPTR)HC_PREFSNAME, (STRPTR)line, -1, GVF_GLOBAL_ONLY | (save ? GVF_SAVE_VAR : 0));
    Forbid();
    port = FindPort((STRPTR)HC_PORTNAME);
    Permit();
    if (port) {   /* a rerun does not read the prefs file: the line goes as its arguments */
        static char cmd[12 + HCP_LINEMAX];
        BPTR nil = Open((STRPTR) "NIL:", MODE_NEWFILE);
        if (nil) {
            strcpy(cmd, "HappyCursor "), strcat(cmd, line);
            SystemTags((STRPTR)cmd, SYS_Input, (ULONG)nil, SYS_Output, 0UL, TAG_DONE);
            Close(nil);   /* a synchronous System() leaves its handles open */
        }
    }
}

/* ---- programs that never get the cursor ---- */
static LONG exFn(struct Hook *h, Object *o, UP_ListCell *c)
{
    (void)h, (void)o;
    hcExGet(P.excl, (WORD)(c->row < 0 ? 0 : c->row), exText);
    return (LONG)exText;
}

static void showExclude(LONG active)
{
    LONG n = hcExCount(P.excl);
    SetAttrs(oExList, UPA_List_Count, 0UL, TAG_DONE);   /* as showGradient: redraw at the same count */
    SetAttrs(oExList, UPA_List_Count, (ULONG)n, TAG_DONE);
    if (active >= n) active = n - 1;
    SetAttrs(oExList, UPA_List_Active, (ULONG)active, TAG_DONE);
}

static void editExclude(ULONG id)
{
    LONG i = (LONG)get1(oExList, UPA_List_Active);
    if (id == ID_EXADD) {
        const char *s = (const char *)get1(oExName, MUIA_String_Contents);
        if (!s || !hcExAdd(P.excl, s)) { DisplayBeep(NULL); return; }   /* empty, a comma or quote in it, or the list is full */
        SetAttrs(oExName, MUIA_String_Contents, (ULONG) "", TAG_DONE);
        i = hcExCount(P.excl) - 1;
    } else {
        if (i < 0 || i >= hcExCount(P.excl)) return;
        hcExRemove(P.excl, (WORD)i);
    }
    showExclude(i);
}

/* ---- gradient editor ---- */
static LONG rowFn(struct Hook *h, Object *o, UP_ListCell *c)
{
    ULONG s = c->row >= 0 && c->row < P.ngrad ? P.grad[c->row] : 0;
    char *t = rowText;
    WORD k, pos = (WORD)(s >> 24);
    (void)h, (void)o;
    if (pos >= 100) *t++ = '1', *t++ = '0', *t++ = '0';
    else { if (pos >= 10) *t++ = (char)('0' + pos / 10); *t++ = (char)('0' + pos % 10); }
    *t++ = '%', *t++ = ' ', *t++ = ' ', *t++ = '#';
    for (k = 20; k >= 0; k -= 4) *t++ = "0123456789ABCDEF"[(s >> k) & 15];
    *t = 0;
    return (LONG)rowText;
}

/* ---- the swatches on a native (planar) screen: one pen, coloured by a copper list ----
   A 16-colour screen has no pen per swatch (the class then draws each in the nearest pen), so all swatches are
   drawn in one pen and a user copper list sets that pen's colour in the gap left of each swatch on every line of
   the row, and puts the screen's colour back right of the last one (as the rainbow cursor's shared pen,
   happycursor.c rbCopper; the wait rounds up, rbWaitH, so the colour never starts left of the gap).
   The pen is the one the Colorfield class picks for a key colour (it takes no pen number), read back from the
   window. swPoll follows the window, the page and the scroll position and takes the list away when the row is
   covered, the page hidden or the window closed; RTG screens keep UPA_Colorfield_RGB.
   shortcut: 12-bit colours (the 24-bit pair is 4 moves, 64 hires pixels a swatch), upgrade: fewer, wider swatches.
   shortcut: a viewport has one user copper list and the rainbow cursor's wins: while HappyCursor RAINBOW runs on
   the same screen the swatches show nearest pens, upgrade: HappyCursor builds both from one list (port message).
   shortcut: the gap fits hires and lores; on super hires the colour can start up to 8 pixels inside a swatch. */
static ULONG swCol[NSWATCH];
static WORD swPen = -1;               /* >= 0: the copper shows the swatches in this pen */
static struct UCopList *swList;      /* our own list: only when no UCopShare slot (full, another ViewPort or version) */
static WORD swSlot = -1;              /* our UCopShare slot (piccopper.c), -1 none */
static struct Screen *swScr;
static struct Window *swBad;          /* no usable pen in this window: nearest pens until the page or window changes */
static UBYTE swWatch;                 /* the Gradient page shows on a native screen: poll, moves and depth changes send no input */
static struct { struct Window *w; WORD wx, wy, x0, x1, pitch, y0, y1, lead; } swKey;   /* what the list was made for */

static void swPaint(LONG key)   /* every swatch in the key colour (>= 0), or each in its own */
{
    WORD i;
    for (i = 0; i < NSWATCH; i++) SetAttrs(oSwatch[i], UPA_Colorfield_RGB, key >= 0 ? (ULONG)key : swCol[i], TAG_DONE);
}

static void swRemove(void)
{
    struct UCopList *old = swList;
    if (swSlot >= 0) { pcpClose(swSlot); swSlot = -1; }   /* the last client out puts the old UCopIns back */
    if (!old) return;
    Forbid(); if (swScr->ViewPort.UCopIns == old) swScr->ViewPort.UCopIns = NULL; Permit();   /* not ours any more: the rainbow cursor put its own there */
    RethinkDisplay();
    FreeCopList(old->FirstCopList);
    FreeMem(old, sizeof(*old));
    swList = NULL;
}

static void swOff(void)
{
    swRemove();
    if (swPen >= 0) { swPen = -1; swPaint(-1); }
    swKey.w = NULL;
}

/* window rows y0..y1 of the swatch row, cut to the scroll view; 0 when none shows */
static int swRows(WORD *y0, WORD *y1)
{
    *y0 = _top(oSwatch[0]); *y1 = *y0 + _height(oSwatch[0]) - 1;
    if (*y0 < _top(oScroll)) *y0 = _top(oScroll);
    if (*y1 > _top(oScroll) + _height(oScroll) - 1) *y1 = _top(oScroll) + _height(oScroll) - 1;
    return *y0 + 4 <= *y1;
}

/* nothing lies over the swatch row: under another window the shared pen would colour that window's pixels */
static int swClear(struct Window *w, WORD y0, WORD y1)
{
    struct ClipRect *cr;
    WORD x0 = w->LeftEdge + _left(oSwatch[0]) - SWGAP, x1 = w->LeftEdge + _left(oSwatch[NSWATCH - 1]) + _width(oSwatch[NSWATCH - 1]) + 64;
    int ok = 1;
    y0 += w->TopEdge; y1 += w->TopEdge;
    LockLayer(0, w->WLayer);
    for (cr = w->WLayer->ClipRect; cr; cr = cr->Next)
        if (cr->obscured && cr->bounds.MinX <= x1 && cr->bounds.MaxX >= x0 && cr->bounds.MinY <= y1 && cr->bounds.MaxY >= y0) ok = 0;
    UnlockLayer(w->WLayer);
    return ok;
}

/* the one pen the class draws every swatch in for some key colour: not the outline's, not the card's, a plain
   COLORxx register (pens 0-31, no AGA bank switch); -1 when no key colour gives one */
static WORD swFind(struct Window *w, WORD y)
{
    static const ULONG keys[] = { 0xFF00FF, 0x00FF00, 0xFFFF00, 0x00FFFF, 0xFF0000, 0x0000FF };
    WORD k, i;
    for (k = 0; k < (WORD)(sizeof(keys) / sizeof(keys[0])); k++) {
        LONG p, edge, face;
        swPaint((LONG)keys[k]);
        p = ReadPixel(w->RPort, _left(oSwatch[0]) + 2, y);
        edge = ReadPixel(w->RPort, _left(oSwatch[0]), y);
        face = ReadPixel(w->RPort, _left(oSwatch[0]) + _width(oSwatch[0]) + SWGAP / 2, y);
        for (i = 1; i < NSWATCH; i++) if (ReadPixel(w->RPort, _left(oSwatch[i]) + 2, y) != p) p = -1;
        if (p >= 0 && p < 32 && p != edge && p != face) return (WORD)p;
    }
    return -1;
}

#define SWMAX 1024   /* entries of the shared fragment: NSWATCH + 1 per field line */
static struct PcpEnt swEnt[SWMAX];

/* a list on vp that is neither ours nor the registry's (a v2 registry merges ours in) */
static int swForeign(struct ViewPort *vp)
{
    struct UCopShare *s;
    int f;
    Forbid();
    s = (struct UCopShare *)FindPort(PCP_PORT);
    f = vp->UCopIns && vp->UCopIns != swList && !(s && s->version == PCP_VERSION && s->vp == vp && s->list == vp->UCopIns);
    Permit();
    return f;
}

static void swCopper(struct Window *w, WORD y0, WORD y1, WORD lead)
{
    struct UCopList *ucl = NULL, *old = swList;
    struct ViewPort *vp = &w->WScreen->ViewPort;
    WORD hs = (vp->Modes & SUPERHIRES) ? 2 : (vp->Modes & HIRES) ? 1 : 0, lace = (vp->Modes & LACE) ? 1 : 0, aga = isAGA();
    WORD bc = aga ? bplcon3(vp) : 0, diw = diwLeft(vp), span = (4 << hs) - 1, y, i, h[NSWATCH + 1];
    UWORD *reg = (UWORD *)(0xdff180 + 2 * swPen), *bc3 = (UWORD *)0xdff106, hi[NSWATCH], sHi, sLo;
    ULONG t[3];
    GetRGB32(vp->ColorMap, swPen, 1, t);
    sHi = (UWORD)(((t[0] >> 20) & 0xf00) | ((t[1] >> 24) & 0xf0) | (t[2] >> 28));
    sLo = (UWORD)(((t[0] >> 16) & 0xf00) | ((t[1] >> 20) & 0xf0) | ((t[2] >> 24) & 0xf));
    /* the colour starts on the pixel given to rbWaitH or up to span pixels right of it: all of that is gap and outline */
    for (i = 0; i < NSWATCH; i++) {
        h[i] = rbWaitH(diw, w->LeftEdge + _left(oSwatch[i]) - span, hs, lead);
        hi[i] = (UWORD)(((swCol[i] >> 12) & 0xf00) | ((swCol[i] >> 8) & 0xf0) | ((swCol[i] >> 4) & 0xf));
    }
    h[NSWATCH] = rbWaitH(diw, w->LeftEdge + _left(oSwatch[NSWATCH - 1]) + _width(oSwatch[NSWATCH - 1]), hs, lead);
    /* a wait line is a screen row on an interlaced screen too and graphics puts it in both fields: one set of waits
       per field line (every second row); a second set runs late and scrambles the colours */
    y0 = (y0 + w->TopEdge) & ~lace; y1 += w->TopEdge;
    if (swSlot >= 0 && swScr != w->WScreen) { pcpClose(swSlot); swSlot = -1; }   /* another screen: a slot there */
    /* the shared list (UCopShare): the same waits as entries at h > 0 on the even rows, put back by us; a Super Type
       picture or Happy Cursor rainbow on this screen keeps its colours. No slot: our own list as before */
    if (!old && (swSlot >= 0 || (swSlot = pcpOpen(vp)) >= 0)) {
        WORD k = 0;
        for (y = y0; y <= y1 && k + NSWATCH + 1 <= SWMAX; y += 1 + lace) {
            for (i = 0; i <= NSWATCH; i++) {
                swEnt[k].line = y; swEnt[k].h = (UWORD)h[i]; swEnt[k].reg = (UWORD)(0x180 + 2 * swPen);
                swEnt[k].val = i < NSWATCH ? hi[i] : 0; swEnt[k].lo = i == NSWATCH ? PCP_REST : 0;   /* the line's h 0 colour back */
                k++;
            }
        }
        swScr = w->WScreen;
        if (pcpSet(swSlot, swEnt, k) >= PCP_FAIL) { swOff(); swBad = w; }   /* foreign list or no memory: nearest pens until the window changes */
        return;
    }
    if (!(ucl = AllocMem(sizeof(*ucl), MEMF_PUBLIC | MEMF_CLEAR))) return;
    UCopperListInit(ucl, (2 * NSWATCH + 6) * (y1 - y0 + 1) + 4);
    for (y = y0; y <= y1; y += 1 + lace) {
        for (i = 0; i < NSWATCH; i++) { CWAIT(ucl, y, h[i]); CMOVE(ucl, *reg, hi[i]); }
        CWAIT(ucl, y, h[NSWATCH]);
        CMOVE(ucl, *reg, sHi);
        if (aga) {
            CMOVE(ucl, *bc3, bc | 0x200);
            CMOVE(ucl, *reg, sLo);
            CMOVE(ucl, *bc3, bc);
        }
    }
    CEND(ucl);
    swScr = w->WScreen;
    Forbid(); vp->UCopIns = ucl; Permit();
    swList = ucl;
    RethinkDisplay();
    if (old) { FreeCopList(old->FirstCopList); FreeMem(old, sizeof(*old)); }
}

/* once per main loop turn: the copper list follows the window, or goes */
static void swPoll(void)
{
    struct Window *w = (struct Window *)get1(oWin, MUIA_Window_Window);
    __typeof__(swKey) k;
    swWatch = 0;
    if (!w || get1(oPages, MUIA_Group_ActivePage) != 3) { swOff(); swBad = NULL; return; }
    if (!(GetBitMapAttr(w->WScreen->RastPort.BitMap, BMA_FLAGS) & BMF_STANDARD)) return;   /* RTG: the class shows true colours */
    swWatch = 1;
    memset(&k, 0, sizeof(k));
    k.w = w; k.wx = w->LeftEdge; k.wy = w->TopEdge; k.x0 = _left(oSwatch[0]); k.x1 = _left(oSwatch[NSWATCH - 1]);
    k.pitch = _left(oSwatch[1]) - k.x0; k.lead = (WORD)get1(oLead, MUIA_Numeric_Value);
    if (!swRows(&k.y0, &k.y1) || !swClear(w, k.y0, k.y1) || swForeign(&w->WScreen->ViewPort)) { swOff(); return; }
    if (swPen < 0) {
        if (swBad == w) return;
        if ((swPen = swFind(w, (WORD)((k.y0 + k.y1) / 2))) < 0) { swBad = w; swPaint(-1); return; }
    }
    if (memcmp(&k, &swKey, sizeof(k))) { swCopper(w, k.y0, k.y1, k.lead); swKey = k; }
}

static void showGradient(LONG active)
{
    static ULONG tab[GRADLEN];
    WORD i;
    if (P.ngrad == 0) { memcpy(P.grad, rainbowStops, sizeof(rainbowStops)); P.ngrad = 6; }
    gradTable(P.grad, P.ngrad, tab);
    for (i = 0; i < NSWATCH; i++) swCol[i] = tab[i * (GRADLEN / NSWATCH)];
    if (swPen >= 0) swKey.w = NULL;   /* copper swatches: swPoll makes the list again with the new colours */
    else swPaint(-1);
    SetAttrs(oList, UPA_List_Count, 0UL, TAG_DONE);   /* the list redraws only when the count changes; rows may change at the same count */
    SetAttrs(oList, UPA_List_Count, (ULONG)P.ngrad, TAG_DONE);
    if (active >= P.ngrad) active = P.ngrad - 1;
    SetAttrs(oList, UPA_List_Active, (ULONG)active, TAG_DONE);
}

static void showStop(LONG i)
{
    ULONG rgb[3], s;
    if (i < 0 || i >= P.ngrad) return;
    s = P.grad[i];
    rgb[0] = ((s >> 16) & 255) * 0x01010101UL, rgb[1] = ((s >> 8) & 255) * 0x01010101UL, rgb[2] = (s & 255) * 0x01010101UL;
    SetAttrs(oAdjust, MUIA_NoNotify, TRUE, MUIA_Coloradjust_RGB, (ULONG)rgb, TAG_DONE);
    SetAttrs(oPos, MUIA_NoNotify, TRUE, MUIA_Numeric_Value, s >> 24, TAG_DONE);
}

static LONG posFree(LONG pos, LONG skip)
{
    LONG i;
    for (i = 0; i < P.ngrad; i++) if (i != skip && (LONG)(P.grad[i] >> 24) == pos) return 0;
    return 1;
}

/* stops stay sorted by position: re-sort after a move and return the new index of stop i */
static LONG resort(LONG i)
{
    while (i > 0 && P.grad[i - 1] >> 24 > P.grad[i] >> 24) { ULONG t = P.grad[i]; P.grad[i] = P.grad[i - 1]; P.grad[--i] = t; }
    while (i < P.ngrad - 1 && P.grad[i + 1] >> 24 < P.grad[i] >> 24) { ULONG t = P.grad[i]; P.grad[i] = P.grad[i + 1]; P.grad[++i] = t; }
    return i;
}

static void editStop(ULONG id)
{
    LONG i = (LONG)get1(oList, UPA_List_Active), j;
    ULONG *rgb;
    if (id == ID_ADD) {   /* new stop in the middle of the widest gap, coloured as the gradient is there */
        static ULONG tab[GRADLEN];
        LONG best = 0, at = 0, gap;
        if (P.ngrad >= GRADMAX) return;
        for (j = 0; j < P.ngrad; j++) {
            gap = (j + 1 < P.ngrad ? (LONG)(P.grad[j + 1] >> 24) : 100 + (LONG)(P.grad[0] >> 24)) - (LONG)(P.grad[j] >> 24);
            if (gap > best) best = gap, at = (LONG)(P.grad[j] >> 24) + gap / 2;
        }
        if (at > 100) at -= 100;
        if (best < 2 || !posFree(at, -1)) return;
        gradTable(P.grad, P.ngrad, tab);
        P.grad[P.ngrad] = ((ULONG)at << 24) | (tab[gradIndex((WORD)at) % GRADLEN] & 0xFFFFFF);
        i = resort(P.ngrad++);
    } else if (i < 0 || i >= P.ngrad) {
        return;
    } else if (id == ID_REMOVE) {
        if (P.ngrad <= 1) return;
        for (j = i; j < P.ngrad - 1; j++) P.grad[j] = P.grad[j + 1];
        P.ngrad--;
    } else if (id == ID_UP || id == ID_DOWN) {   /* move = trade colours with the neighbour; positions stay sorted */
        LONG k = id == ID_UP ? i - 1 : i + 1;
        ULONG t;
        if (k < 0 || k >= P.ngrad) return;
        t = P.grad[i] & 0xFFFFFF;
        P.grad[i] = (P.grad[i] & 0xFF000000UL) | (P.grad[k] & 0xFFFFFF);
        P.grad[k] = (P.grad[k] & 0xFF000000UL) | t;
        i = k;
    } else if (id == ID_COLOR) {
        rgb = (ULONG *)get1(oAdjust, MUIA_Coloradjust_RGB);
        if (!rgb) return;
        P.grad[i] = (P.grad[i] & 0xFF000000UL) | ((rgb[0] >> 8) & 0xFF0000) | ((rgb[1] >> 16) & 0xFF00) | (rgb[2] >> 24);
    } else if (id == ID_POS) {
        LONG pos = (LONG)get1(oPos, MUIA_Numeric_Value);
        if (!posFree(pos, i)) { showStop(i); return; }   /* two stops never share a position (gradParse refuses it) */
        P.grad[i] = ((ULONG)pos << 24) | (P.grad[i] & 0xFFFFFF);
        i = resort(i);
    }
    SetAttrs(oMode, MUIA_NoNotify, TRUE, UPA_Cycle_Active, (ULONG)hcGradCount(), TAG_DONE);   /* edited stops are a Custom Gradient */
    showGradient(i);
    showStop(i);
}

/* the Gradient page dropdown: a named gradient loads its stops into the editor and the swatches (Built-in Rainbow
   shows the rainbow's stops and is written as GRADIENT=NONE, see store). Custom Gradient keeps the stops shown. */
static void pickGradient(LONG m)
{
    static ULONG st[GRADMAX];
    WORD n;
    if (m < 0 || m >= hcGradCount() || (n = hcGradStops((WORD)m, st)) < 0) return;
    memcpy(P.grad, st, sizeof(st));
    P.ngrad = n;
    showGradient(0);
    showStop(0);
}

/* ---- presets ---- */
/* the Pen Number and Colour field texts for P (empty: none) */
static void colourTexts(char *penText, char *colText)
{
    penText[0] = colText[0] = 0;
    if (P.pen >= 0) { char *t = penText; if (P.pen >= 100) *t++ = (char)('0' + P.pen / 100); if (P.pen >= 10) *t++ = (char)('0' + P.pen / 10 % 10); *t++ = (char)('0' + P.pen % 10); *t = 0; }
    if (P.rgb >= 0) { WORD k; colText[0] = '#'; for (k = 0; k < 6; k++) colText[1 + k] = "0123456789ABCDEF"[(P.rgb >> (20 - 4 * k)) & 15]; colText[7] = 0; }
}

/* every Cursor gadget from P (the gradient editor redraws through showGradient) */
static void showPrefs(void)
{
    static char penText[8], colText[8];
    colourTexts(penText, colText);
#define SETV(o, tag, v) SetAttrs(o, MUIA_NoNotify, TRUE, tag, (ULONG)(v), TAG_DONE)
    SETV(oStyle, UPA_Cycle_Active, P.style - 1);
    SETV(oWidth, MUIA_Numeric_Value, P.width);
    SETV(oOn, MUIA_Numeric_Value, P.on);
    SETV(oOff, MUIA_Numeric_Value, P.off);
    SETV(oPen, MUIA_String_Contents, penText);
    SETV(oColor, MUIA_String_Contents, colText);
    SETV(oRainbow, MUIA_Selected, P.rainbow != 0);
    SETV(oSpeed, MUIA_Numeric_Value, P.speed);
    SETV(oBars, UPA_Cycle_Active, P.bars);
    SETV(oLead, MUIA_Numeric_Value, P.lead);
    SETV(oJump, MUIA_Selected, P.jump != 0);
    SETV(oHeight, MUIA_Numeric_Value, P.height);
    SETV(oHop, MUIA_Numeric_Value, P.hop);
    SETV(oTyping, UPA_Cycle_Active, P.still);
    SETV(oQuiet, MUIA_Selected, P.quiet != 0);
    SETV(oGadgets, MUIA_Selected, P.gadgets != 0);
    SETV(oApi, MUIA_Selected, P.api != 0);
#undef SETV
}

/* preset i of family f into the gadgets: the Quick Preset starts from the defaults, the others from the window */
static void applyPreset(LONG f, LONG i)
{
    static char line[HCP_LINEMAX];
    const char *src = i > 0 && i < HCP_PRESETMAX ? hcFamilies[f].p[i].line : NULL;
    LONG n = 0, r;
    struct HcPrefs keep;
    if (!src) return;
    while (src[n] && n < (LONG)sizeof(line) - 2) line[n] = src[n], n++;
    collect();
    keep = P;
    if (f == 0) {   /* QUIET and the Programs page are not part of a look */
        P = hcDefaults, P.quiet = keep.quiet, P.gadgets = keep.gadgets, P.api = keep.api, P.editors = keep.editors;
        memcpy(P.excl, keep.excl, sizeof(P.excl));
    }
    if (!(r = readLine(line, n))) return;
    if (f == 0 || (r & 2)) SetAttrs(oMode, MUIA_NoNotify, TRUE, UPA_Cycle_Active, (ULONG)hcGradFind(P.grad, P.ngrad), TAG_DONE);
    showPrefs();
    showGradient(0);
    showStop(0);
}

/* ---- layout helpers (as UP-Demo) ---- */
static Object *text(const char *s) { return MUI_NewObject((char *)MUIC_UP_Text, UPA_Text_Contents, (ULONG)s, TAG_DONE); }
static Object *slider(LONG lo, LONG hi, LONG v)
{
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return MUI_NewObject((char *)MUIC_UP_Slider, MUIA_Numeric_Min, (ULONG)lo, MUIA_Numeric_Max, (ULONG)hi, MUIA_Numeric_Value, (ULONG)v, TAG_DONE);
}
static Object *cycle(const char *const *e, LONG v) { return MUI_NewObject((char *)MUIC_UP_Cycle, UPA_Cycle_Entries, (ULONG)e, UPA_Cycle_Active, (ULONG)v, TAG_DONE); }
static Object *check(const char *l, LONG v) { return MUI_NewObject((char *)MUIC_UP_Checkmark, UPA_Checkmark_Label, (ULONG)l, MUIA_Selected, (ULONG)(v != 0), TAG_DONE); }
static Object *field(const char *s, const char *hint)
{
    return MUI_NewObject((char *)MUIC_UP_Field, MUIA_String_Contents, (ULONG)s, UPA_Field_Placeholder, (ULONG)hint, MUIA_String_MaxLen, 10UL, TAG_DONE);
}
static Object *nameField(const char *hint)
{
    return MUI_NewObject((char *)MUIC_UP_Field, MUIA_String_Contents, (ULONG) "", UPA_Field_Placeholder, (ULONG)hint, MUIA_String_MaxLen, 40UL, TAG_DONE);
}
static Object *button(const char *s) { return MUI_NewObject((char *)MUIC_UP_Button, UPA_Button_Caption, (ULONG)s, TAG_DONE); }
/* cards keep their natural height (weight 0); a page's last child, a Rectangle, takes the spare rows the scroll view hands it */
static Object *cardAt(const char *title, Object *body, ULONG flat)
{
    return MUI_NewObject((char *)MUIC_UP_Panel, UPA_Panel_Role, (ULONG)UPV_Panel_Role_Raised, UPA_Panel_FlatTopLeft, flat, MUIA_VertWeight, 0UL, MUIA_Group_Child,
                         (ULONG)MUI_NewObject((char *)MUIC_UP_Text, UPA_Text_Contents, (ULONG)title, UPA_Text_Tone, (ULONG)UPV_Text_Tone_Title, TAG_DONE),
                         MUIA_Group_Child, (ULONG)body, TAG_DONE);
}
static Object *card(const char *title, Object *body) { return cardAt(title, body, FALSE); }
/* a page's first card: the tabs sit on its top left corner, so that corner is square */
static Object *topCard(const char *title, Object *body) { return cardAt(title, body, TRUE); }
/* cols columns: label, control, ...; children in pairs, NULL ends */
#define form(...) formN(2, __VA_ARGS__)
static Object *formN(LONG cols, Object *first, ...)
{
    struct TagItem t[24];
    Object *o;
    va_list ap; /* never walk from &first: in an inlined copy that is a local, and the children came out as stack garbage */
    int n = 0;
    t[n].ti_Tag = MUIA_Group_Columns, t[n++].ti_Data = cols;
    t[n].ti_Tag = MUIA_FillArea, t[n++].ti_Data = FALSE;
    va_start(ap, first);
    for (o = first; o && n < 23; o = va_arg(ap, Object *)) t[n].ti_Tag = MUIA_Group_Child, t[n++].ti_Data = (ULONG)o;
    va_end(ap);
    t[n].ti_Tag = TAG_DONE;
    return MUI_NewObjectA((char *)MUIC_Group, t);
}

static Object *build(void)
{
    static char penText[8], colText[8];
    Object *tabs, *pages, *presets, *cursor, *effects, *grad, *programs, *row, *stopButtons, *bottom, *listGroup, *exGroup, *bAdd, *bRem, *bUp, *bDown,
        *bExAdd, *bExRem, *bSave, *bUse, *bCancel, *root;
    struct TagItem xt[] = { { UPA_List_RowHook, (ULONG)&exHook }, { UPA_List_Count, 0 }, { UPA_List_MaxRows, 5 }, { TAG_DONE, 0 } };
    struct TagItem st[NSWATCH + 4];
    struct TagItem lt[] = { { UPA_List_RowHook, (ULONG)&rowHook }, { UPA_List_Count, 0 }, { TAG_DONE, 0 } };
    WORD i, n = 0;
    colourTexts(penText, colText);

    cursor = MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
        MUIA_Group_Child, (ULONG)topCard("Cursor", form(
            text("Style"), oStyle = cycle(styleNames, P.style - 1),
            text("Width"), oWidth = slider(HCR_WIDTH, P.width),
            text("On Time (ms)"), oOn = slider(HCR_TIME, P.on),
            text("Off Time (ms)"), oOff = slider(HCR_TIME, P.off),
            text("Pen Number"), oPen = field(penText, "Default"),
            text("Colour (#RRGGBB)"), oColor = field(colText, "Default"),
            text("Messages"), oQuiet = check("Quiet", P.quiet), NULL)),
        MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE),
        TAG_DONE);
    /* its own page: on the Cursor page the two cards made every page taller than a 512 row screen */
    effects = MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
        MUIA_Group_Child, (ULONG)topCard("Rainbow and Jump", form(
            text("Rainbow"), oRainbow = check("Colour bars", P.rainbow),
            text("Speed"), oSpeed = slider(HCR_SPEED, P.speed),
            text("Bars"), oBars = cycle(barsNames, P.bars),
            text("Lead"), oLead = slider(HCR_LEAD, P.lead),
            text("Jump"), oJump = check("Hop on typing", P.jump),
            text("Height"), oHeight = slider(HCR_HEIGHT, P.height),
            text("Hop Time (ms)"), oHop = slider(HCR_HOP, P.hop),
            text("Typing"), oTyping = cycle(typingNames, P.still), NULL)),
        MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE),
        TAG_DONE);

    for (i = 0; i < hcGradCount(); i++) gradNames[i] = hcGradients[i + 1].name;
    gradNames[i] = HCG_CUSTOM, gradNames[i + 1] = NULL;
    st[n].ti_Tag = MUIA_Group_Horiz, st[n++].ti_Data = TRUE;
    st[n].ti_Tag = MUIA_Group_Spacing, st[n++].ti_Data = SWGAP;
    st[n].ti_Tag = MUIA_UserData, st[n++].ti_Data = UPV_Panel_KeepSpacing;   /* else the panel spreads the swatches a gap apart */
    for (i = 0; i < NSWATCH; i++) st[n].ti_Tag = MUIA_Group_Child, st[n++].ti_Data = (ULONG)(oSwatch[i] = MUI_NewObject((char *)MUIC_UP_Colorfield, TAG_DONE));
    st[n].ti_Tag = TAG_DONE;
    row = MUI_NewObjectA((char *)MUIC_Group, st);
    listGroup = UP_NewList(lt, &oList);
    stopButtons = MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE, MUIA_Group_Child, (ULONG)(bAdd = button("Add")), MUIA_Group_Child,
                                (ULONG)(bRem = button("Remove")), MUIA_Group_Child, (ULONG)(bUp = button("Move Up")), MUIA_Group_Child,
                                (ULONG)(bDown = button("Move Down")), TAG_DONE);
    grad = MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
        MUIA_Group_Child, (ULONG)topCard("Rainbow Colours", MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
            MUIA_Group_Child, (ULONG)(oMode = cycle(gradNames, hcGradFind(P.grad, P.ngrad))), MUIA_Group_Child, (ULONG)row, TAG_DONE)),
        MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_FillArea, FALSE, MUIA_VertWeight, 0UL,
            MUIA_Group_Child, (ULONG)card("Stops", MUI_NewObject((char *)MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_FillArea, FALSE,
                MUIA_Group_Child, (ULONG)listGroup, MUIA_Group_Child, (ULONG)stopButtons, TAG_DONE)),
            MUIA_Group_Child, (ULONG)card("Stop Colour", MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
                MUIA_Group_Child, (ULONG)(oAdjust = MUI_NewObject((char *)MUIC_UP_Penadjust, UPA_Penadjust_Coloradjust, TRUE, TAG_DONE)),
                MUIA_Group_Child, (ULONG)form(text("Position (%)"), oPos = slider(0, 100, 0), NULL), TAG_DONE)),
            TAG_DONE),
        MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE),
        TAG_DONE);

    for (i = 0; i < HCP_NFAMILY; i++) {
        WORD k;
        for (k = 0; k < HCP_PRESETMAX && hcFamilies[i].p[k].name; k++) presetNames[i][k] = hcFamilies[i].p[k].name;
        presetNames[i][k] = NULL;
        oPreset[i] = cycle(presetNames[i], 0);
    }
    presets = MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
        MUIA_Group_Child, (ULONG)topCard("Whole Look", form(text(hcFamilies[0].label), oPreset[0], NULL)),
        MUIA_Group_Child, (ULONG)card("One Part at a Time", formN(4,
            text(hcFamilies[1].label), oPreset[1], text(hcFamilies[2].label), oPreset[2],
            text(hcFamilies[3].label), oPreset[3], text(hcFamilies[4].label), oPreset[4],
            text(hcFamilies[5].label), oPreset[5], text(hcFamilies[6].label), oPreset[6],
            text(hcFamilies[7].label), oPreset[7], MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE),
            MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE), NULL)),
        MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE),
        TAG_DONE);

    exGroup = UP_NewList(xt, &oExList);
    programs = MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
        MUIA_Group_Child, (ULONG)topCard("Where the Cursor Shows", form(
            text("Shell Windows"), text("Always"),
            text("String Gadgets"), oGadgets = check("Text fields of other programs", P.gadgets),
            text("Editors"), oApi = check("Programs that ask through ARexx", P.api), NULL)),
        MUIA_Group_Child, (ULONG)card("Programs Without the Cursor", MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE,
            MUIA_Group_Child, (ULONG)exGroup,
            MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_FillArea, FALSE,
                MUIA_Group_Child, (ULONG)(oExName = nameField("Program Name")),
                MUIA_Group_Child, (ULONG)(bExAdd = button("Add")), MUIA_Group_Child, (ULONG)(bExRem = button("Remove")), TAG_DONE),
            TAG_DONE)),
        MUIA_Group_Child, (ULONG)MUI_NewObject((char *)MUIC_Rectangle, TAG_DONE),
        TAG_DONE);

    oPages = pages = MUI_NewObject((char *)MUIC_Group, MUIA_Group_PageMode, TRUE, MUIA_Group_Child, (ULONG)presets, MUIA_Group_Child, (ULONG)cursor, MUIA_Group_Child, (ULONG)effects, MUIA_Group_Child, (ULONG)grad,
                          MUIA_Group_Child, (ULONG)programs, TAG_DONE);
    tabs = MUI_NewObject((char *)MUIC_UP_Tabs, UPA_Tabs_Captions, (ULONG)tabNames, TAG_DONE);
    bottom = MUI_NewObject((char *)MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_FillArea, FALSE, MUIA_Group_Child, (ULONG)(bSave = button("Save")),
                           MUIA_Group_Child, (ULONG)(bUse = button("Use")), MUIA_Group_Child, (ULONG)(bCancel = button("Cancel")), TAG_DONE);
    /* the pages scroll: their minimum (the Cursor page) is taller than a 512 row screen, and MUI opens no window larger than the screen */
    root = MUI_NewObject((char *)MUIC_UP_Panel, UPA_Panel_Role, (ULONG)UPV_Panel_Role_Panel, MUIA_Group_Child,
                         /* tabs sit on their page: KeepSpacing stops the panel from setting its two unit card gap between them */
                         (ULONG)MUI_NewObject((char *)MUIC_Group, MUIA_FillArea, FALSE, MUIA_Group_Spacing, 0UL, MUIA_UserData, UPV_Panel_KeepSpacing,
                             MUIA_Group_Child, (ULONG)tabs,
                             MUIA_Group_Child, (ULONG)(oScroll = MUI_NewObject((char *)MUIC_UP_Scrollgroup, MUIA_Group_Child, (ULONG)pages, TAG_DONE)), TAG_DONE),
                         MUIA_Group_Child, (ULONG)bottom, TAG_DONE);
    if (!root) return NULL;
    oWin = MUI_NewObject((char *)MUIC_Window, MUIA_Window_Title, (ULONG) "HappyCursor Preferences", MUIA_Window_ID, 0x48435052UL,
                         MUIA_Window_RootObject, (ULONG)root, TAG_DONE);
    if (!oWin) { MUI_DisposeObject(root); return NULL; }
    oApp = MUI_NewObject((char *)MUIC_Application, MUIA_Application_Title, (ULONG) "HappyCursorPrefs", MUIA_Application_Base, (ULONG) "HCPREFS",
                         MUIA_Application_Window, (ULONG)oWin, TAG_DONE);
    if (!oApp) { MUI_DisposeObject(oWin); return NULL; }

#define RET(o, attr, val, id) DoMethod(o, MUIM_Notify, attr, val, (ULONG)oApp, 2UL, MUIM_Application_ReturnID, (ULONG)(id))
    DoMethod(tabs, MUIM_Notify, UPA_Tabs_Active, MUIV_EveryTime, (ULONG)pages, 3UL, MUIM_Set, MUIA_Group_ActivePage, (ULONG)MUIV_TriggerValue);
    RET(oWin, MUIA_Window_CloseRequest, TRUE, ID_CANCEL);
    RET(oList, UPA_List_Active, MUIV_EveryTime, ID_STOP);
    RET(oAdjust, MUIA_Coloradjust_RGB, MUIV_EveryTime, ID_COLOR);
    RET(oPos, MUIA_Numeric_Value, MUIV_EveryTime, ID_POS);
    RET(oMode, UPA_Cycle_Active, MUIV_EveryTime, ID_MODE);
    RET(bAdd, MUIA_Pressed, FALSE, ID_ADD);
    RET(bRem, MUIA_Pressed, FALSE, ID_REMOVE);
    RET(bUp, MUIA_Pressed, FALSE, ID_UP);
    RET(bDown, MUIA_Pressed, FALSE, ID_DOWN);
    RET(bExAdd, MUIA_Pressed, FALSE, ID_EXADD);
    RET(bExRem, MUIA_Pressed, FALSE, ID_EXREMOVE);
    RET(oExName, MUIA_String_Acknowledge, MUIV_EveryTime, ID_EXADD);
    RET(bSave, MUIA_Pressed, FALSE, ID_SAVE);
    RET(bUse, MUIA_Pressed, FALSE, ID_USE);
    RET(bCancel, MUIA_Pressed, FALSE, ID_CANCEL);
    for (i = 0; i < HCP_NFAMILY; i++) RET(oPreset[i], UPA_Cycle_Active, MUIV_EveryTime, ID_PRESET + i);
    return oApp;
}

static int prefsMain(void)
{
    ULONG sigs = 0, id;
    int rc = RETURN_FAIL;
    if (!(MUIMasterBase = OpenLibrary((STRPTR)MUIMASTER_NAME, 19))) {
        PutStr((STRPTR) "HappyCursorPrefs: needs muimaster.library 19 or newer\n");
        return RETURN_FAIL;
    }
    rowHook.h_Entry = (__typeof__(rowHook.h_Entry))(void (*)(void))HookEntry;
    rowHook.h_SubEntry = (__typeof__(rowHook.h_SubEntry))(void (*)(void))rowFn;
    exHook.h_Entry = rowHook.h_Entry;
    exHook.h_SubEntry = (__typeof__(exHook.h_SubEntry))(void (*)(void))exFn;
    readPrefs();
    if (build()) {
        showGradient(0);   /* Built-in Rainbow shows its stops, ready to edit */
        showStop(0);
        showExclude(0);
        SetAttrs(oWin, MUIA_Window_Open, TRUE, TAG_DONE);
        if (!get1(oWin, MUIA_Window_Open)) PutStr((STRPTR) "HappyCursorPrefs: the window does not open (larger than the screen?)\n");
        else for (rc = RETURN_OK;;) {
            id = DoMethod(oApp, MUIM_Application_NewInput, (ULONG)&sigs);
            if (id == (ULONG)MUIV_Application_ReturnID_Quit || id == ID_CANCEL) break;
            if (id == ID_SAVE || id == ID_USE) { store(id == ID_SAVE); break; }
            if (id == ID_STOP) showStop((LONG)get1(oList, UPA_List_Active));
            else if (id >= ID_COLOR && id <= ID_DOWN) editStop(id);
            else if (id == ID_MODE) pickGradient((LONG)get1(oMode, UPA_Cycle_Active));
            else if (id == ID_EXADD || id == ID_EXREMOVE) editExclude(id);
            else if (id >= ID_PRESET && id < ID_PRESET + HCP_NFAMILY) applyPreset((LONG)(id - ID_PRESET), (LONG)get1(oPreset[id - ID_PRESET], UPA_Cycle_Active));
            swPoll();
            if (sigs) {
                /* copper swatches showing: look again 25 times a second instead of sleeping until the next input */
                if (swWatch) { Delay(2); sigs = SetSignal(0, sigs | SIGBREAKF_CTRL_C) & (sigs | SIGBREAKF_CTRL_C); }
                else sigs = Wait(sigs | SIGBREAKF_CTRL_C);
                if (sigs & SIGBREAKF_CTRL_C) break;
            }
        }
        swOff();   /* before the window goes */
        MUI_DisposeObject(oApp);
    } else PutStr((STRPTR) "HappyCursorPrefs: MUI cannot create the window (a class is missing or memory is low)\n");
    CloseLibrary(MUIMasterBase);
    return rc;
}

/* MUI wants 32000+ bytes of stack and a Shell gives 16384: run prefsMain on a stack of HC_STACK bytes when the process
 * stack is smaller. Both StackSwap calls sit in one asm block so no compiler code runs on the wrong stack (the same
 * technique as up-mcc demo/updemo.c). No memory: run on the stack we have. */
#define HC_STACK 40000UL
static struct StackSwapStruct swap;
static int swapRc;

static void runBody(void) { swapRc = prefsMain(); }

static void __attribute__((noinline)) runSwapped(void)
{
    __asm__ volatile("move.l %0,%%a0\n\t"
                     "move.l %1,%%a6\n\t"
                     "jsr -732(%%a6)\n\t"
                     "move.l %2,%%a1\n\t"
                     "jsr (%%a1)\n\t"
                     "move.l %0,%%a0\n\t"
                     "move.l %1,%%a6\n\t"
                     "jsr -732(%%a6)\n\t"
                     :
                     : "i"(&swap), "m"(SysBase), "i"(runBody)
                     : "d0", "d1", "a0", "a1", "a6", "cc", "memory");
}

int main(void)
{
    struct Task *me = FindTask(NULL);
    UBYTE *mem;
    if ((ULONG)me->tc_SPUpper - (ULONG)me->tc_SPLower >= HC_STACK) return prefsMain();
    if (!(mem = (UBYTE *)AllocMem(HC_STACK, MEMF_PUBLIC | MEMF_CLEAR))) return prefsMain();
    swap.stk_Lower = mem;
    swap.stk_Upper = (ULONG)(mem + HC_STACK);
    swap.stk_Pointer = (APTR)(mem + HC_STACK);
    runSwapped();
    FreeMem(mem, HC_STACK);
    return swapRc;
}
