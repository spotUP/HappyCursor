/* Happy Cursor -- a solid, blinking or hopping cursor for the stock console.device
 * (AmigaShell CON: windows), KS 3.1+ (V40), 68000, no startup code, no C library.
 *
 * One background process:
 *  - patches console.device BeginIO and CloseDevice (SetFunction);
 *  - hides the console's own cursor (CSI 0 SP p, only between escape sequences) and
 *    draws its own: the pixels under it are saved to a bitmap, the cell is drawn in one solid
 *    pen with the text under it in the background pen (inverse video), erase() blits the
 *    saved pixels back;
 *  - erases its cursor inside the BeginIO patch before every console write, so the
 *    console always draws on clean pixels and typed text or output is never touched, and
 *    draws it again right after the write, so key repeat never shows a frame without it;
 *  - one semaphore covers each console write, close and draw;
 *  - RAINBOW: the cursor gets one pen, a user copper list re-colours that pen on every
 *    scanline of the cursor's travel (cell plus hop height), one full spectrum top to
 *    bottom, and scrolls (native chipset screens only). A pen of our own: whole lines,
 *    24-bit on AGA. A pen the screen also uses: only at the cursor's columns (horizontal
 *    waits), 12-bit;
 *  - JUMP: the cursor hops up on a parabolic arc and squashes on landing, and does not
 *    blink; drawing above the cell is the same saved solid fill, erased before
 *    every console write;
 *  - the loop runs once per vertical blank and counts real frames (GfxBase->VBCounter).
 * entry() must stay the first function in the file.
 */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/filehandler.h>
#include <devices/console.h>
#include <devices/conunit.h>
#include <devices/timer.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <intuition/classes.h>
#include <intuition/sghooks.h>
#include <intuition/gadgetclass.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/copper.h>
#include <graphics/view.h>
#include <graphics/rastport.h>
#include <workbench/startup.h>
#include <rexx/storage.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include "include/happycursor.h"

#define PORTNAME HC_PORTNAME
const char verstr[] = "$VER: HappyCursor 1.4 (12.12.2026)";
#define MAXUNITS 32
enum { BLOCK = 1, LINE, UNDERLINE };
enum { BARS_SCROLL, BARS_JUMP };

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
struct GfxBase *GfxBase;
struct IntuitionBase *IntuitionBase;
struct Device *TimerBase;   /* only ReadEClock: the EDITORS guess times the app's fills (NULL: no guess) */

struct Cfg {
    WORD on, off;        /* ticks */
    WORD color;          /* PEN: -1 none, >= 0 palette index (planar screens take it first) */
    LONG rgb;            /* COLOR: -1 none, else 0xRRGGBB through ObtainBestPen (RTG screens take it first) */
    WORD style, width, rainbow, speed;
    WORD jump, height, hop;   /* hop: period in ticks */
    WORD lead;                /* lores pixels the rainbow wait sits left of the cursor */
    WORD bars;                /* RAINBOW bars: BARS_SCROLL ping-pong, BARS_JUMP ride with the hopping cursor */
    WORD still;               /* TYPING=STILL: no hop while typing or output arrives */
    WORD quiet;               /* QUIET: the running copy writes no warning to the shell either */
    WORD gadgets;             /* GADGETS=ON: our cursor in the active Intuition string gadget */
    WORD ngrad, ggen;         /* GRADIENT: stops (0 = built-in rainbow, -1 in a CLI run: not given); ggen counts changes */
    ULONG grad[GRADMAX];      /* (pos << 24) | 0xRRGGBB, grad.h */
    WORD api;                 /* API=ON: programs may place our cursor through the port (binary message or ARexx) */
    WORD xgen;                /* counts changes of excl */
    /* EXCLUDE: program names, comma-separated; first byte 1 in a CLI run: not given. Stays the last field: the
       port's ln_Pri is a BYTE and holds CFGEND(xgen), the size without excl; a copy that has xgen has excl.
       shortcut: no room for a field before excl under this scheme (127 bytes); editors sits after it and is told by the sign of ln_Pri (hcEdFits) */
    char excl[HC_EXCLMAX];
    WORD editors;             /* EDITORS=ON: guessed cursor in closed-source editors, default OFF; after excl, see hcEdFits */
};
struct HappyPort { struct MsgPort mp; struct Cfg cfg; };
#define CFGEND(f) ((LONG)((char *)&((struct Cfg *)0)->f - (char *)0) + (LONG)sizeof(((struct Cfg *)0)->f))   /* byte after field f */
/* fields after still only where the running copy's port has them (SW-8d, hcCfgFits); pri: its ln_Pri */
#define FITS(pri, f) hcCfgFits((pri) < 0 ? -(pri) : (pri), CFGEND(still), CFGEND(f))   /* ln_Pri < 0: a copy that has editors */

struct Rec {
    struct Unit *unit;
    UBYTE pstate, inter, hasParam;   /* escape parser: 0 idle, 1 after ESC, 2 in CSI */
    UBYTE appOn;                     /* the program wants a cursor */
    UBYTE conShown;                  /* the console's own cursor is visible */
    UBYTE drawn, rb;                 /* our cursor is on screen; drawn in the rainbow pen */
    UBYTE typed;                     /* TYPING=STILL: ticks left on the ground after the last write */
    WORD param, hold;
    WORD x0, y0, x1, y1, winW, winH, pen;
    LONG rgb;                        /* deep screen with COLOR: the cursor's 0xRRGGBB, drawn as it is; -1: pen's colour */
    WORD cy;                         /* top of the cursor's own cell: a hop lifts y0 above it */
    WORD sw, sh, sd;                 /* size of save, tmp and pix */
    struct BitMap *save, *tmp;       /* the pixels under our cursor, put back by erase(); tmp: one row for ReadPixelArray8 */
    UBYTE *pix;                      /* the cell as pens; its second half: the cell read back before erase (API) */
    struct Task *wt;                 /* console: the task of the last write (compared, never read) */
    UBYTE ex;                        /* console: a program of this window is in EXCLUDE; the console keeps its own cursor */
    UBYTE api;                       /* reported through the port (include/happycursor.h): unit is the window, no console */
    struct Window *win;              /* the cursor's window */
    WORD gx, gy, gw, gh, bg, fg;     /* its cell (window pixels) and the cell's background and text pens */
    struct MsgPort *owner;           /* API from ARexx: the script's reply port the record is bound to, else NULL */
    UBYTE live;                      /* drawn as code colours with no saved pixels (hcmsg.h, "Live cells") */
    UBYTE appCur, away;              /* live: drawn over the app's own complement cursor; that cursor left our cell */
    UBYTE own;                       /* this app was seen with a complement cursor of its own (live, or a pen cell) */
    UBYTE am;                        /* pen cell: the app's complement mask last seen (hcAppMask), 0: none yet */
    UBYTE cap, capOn;                /* pen cell: the app's cursor fills are swallowed (cap: their mask); capOn: that cursor is on at gx,gy, unseen */
    WORD bx0, by0, bx1, by1;         /* pen cell: the box saved and drawn, our rect and the API cell together */
    UBYTE off;                       /* live: the blink's off phase; the app's own cursor is masked, not uncovered */
    WORD ax, ay;                     /* the cell (gx, gy) it left */
    WORD ty;                         /* API CELL report: top of the app's text area; a hop clips there, not over the
                                        app's own lines above it (CED's status line, rig 32, 2026-12-02). 0: none */
    ULONG code[8], from[8];          /* HC_NCODE each; hcmsg.h carries code and must come after entry() */
};

typedef void (*BeginIOFn)(__reg("a1") struct IORequest *, __reg("a6") struct Device *);
typedef BPTR (*CloseFn)(__reg("a1") struct IORequest *, __reg("a6") struct Device *);

static const char usage[] =
    "HappyCursor RATE=<ms> ON=<ms> OFF=<ms> PEN=<n> COLOR=#RRGGBB|<n>|NONE\n"
    "  STYLE=BLOCK|LINE|UNDERLINE WIDTH=<px> RAINBOW NORAINBOW SPEED=<ticks>\n"
    "  JUMP NOJUMP HEIGHT=<px> HOP=<ms> LEAD=<px> BARS=SCROLL|JUMP TYPING=JUMP|STILL QUIET\n"
    "  GADGETS=ON|OFF GRADIENT=<pct>:RRGGBB,...|NONE API=ON|OFF EXCLUDE=<program>,...\n"
    "  EDITORS=ON|OFF\n"
    "  QUIT  (defaults from ENV:" HC_PREFSNAME ")\n";
static struct SignalSemaphore sem;
static struct Rec recs[MAXUNITS];
static BeginIOFn oldBeginIO;
static CloseFn oldClose;
static struct IOStdReq *bgreq;
static volatile LONG inPatch;
typedef void (*RectFillFn)(__reg("a1") struct RastPort *, __reg("d0") LONG, __reg("d1") LONG, __reg("d2") LONG,
                           __reg("d3") LONG, __reg("a6") struct Library *);
#define LVO_RECTFILL (-306)
static RectFillFn oldRectFill;
static struct Task *mainTask;        /* ours draws under sem itself */
static struct Layer *pendL;          /* a COMPLEMENT RectFill newRectFill could not follow at once (under Disable) */
static WORD pendX, pendY, pendW, pendH;
/* TYPING=STILL: 600 ms on the ground after a write (owner: one frame was shorter than the gap between keys) */
#define STILLHOLD 30
#include "lead.h"
#include "piccopper.h"   /* declarations only: code above entry() would become the entry */
static struct Cfg cfg = { 25, 25, -1, -1, BLOCK, 2, 0, 1, 0, 16, 40, LEAD, BARS_SCROLL, 1, 0, 1, 0, 0, { 0 }, 1 };
static UBYTE isChild;
static struct Device *libCon;         /* the device our own OpenDevice gave: CloseDevice needs it back */
/* rainbow state: one screen, one pen, one cursor at a time */
static struct Screen *rbScr;
static WORD rbOff, rbK;   /* bars offset in lines; BARS_SCROLL ping-pong phase 0..127 */
static WORD rbPen = -1, rbShift, rbCount, rbY0 = -1, rbY1, rbBc3, rbH, rbPad;   /* rbH: wait column, rbPad: extra moves for a wide cursor */
static UBYTE rbExcl;                /* rbPen is ours alone (ObtainPen); else it is the screen's own pen */
#define WHEEL 192
static short rbLinePos(short shift, short k, short n);
static ULONG hue(WORD p);
static UBYTE rbRtg;                 /* rbScr is RTG, deeper than 8 bits: no copper, fill() paints each row its colour */
/* the screen rbAcquire last refused (RTG, no free pen): its cells are drawn plain, and that is no move out of the
   rainbow. Before, the main loop erased such a cell every frame and the patches never drew it, so CygnusEd's own
   cursor showed after a typed character with EDITORS=ON RAINBOW on RTG (SW-9b-2a, rig 32, 2026-12-04) */
static struct Screen *rbNo;
static struct Screen *rbPic;   /* a Super Type picture shows here (pcpPicture): plain cursor, our rainbow entries out */
#define RBOFF(scr) (rbNo == (scr) || rbPic == (scr))   /* no rainbow on this screen */
#define RBWAIT(scr) (cfg.rainbow && rbScr != (scr) && !RBOFF(scr))   /* the patch leaves the draw to the main loop */
static LONG rbAcc;                  /* rbSteps: hop-scaled ticks toward the next step */
static WORD jt;                     /* JUMP phase, ticks into the hop */
static struct UCopList *rbList;     /* our own list: the screen's pen (mid-line restore), or no UCopShare slot */
static WORD rbSlot = -1;            /* our UCopShare slot (piccopper.c), -1 none */
#define RBHAVE (rbList || rbSlot >= 0)   /* a rainbow list is ours, either way */
static UBYTE rbOpen;                /* rbCopper may give sem up while the display is remade (the main loop's scroll step) */
static UBYTE noCop, rbStale;        /* in a patch: no first copper list (small caller stacks); a remake is owed */
static struct Screen *obScr;        /* COLOR: the pen ObtainBestPen gave on this screen */
static WORD obPen = -1;
static LONG obRgb;
static struct Screen *fbScr;        /* COLOR: the last screen and colour that fell back to the stock pen, warned once */
static LONG fbRgb = -1;
static UBYTE fbWarn;                /* userPen runs in the patch too: the main loop writes the warning */
static WORD fbPen = -1;             /* COLOR fallback: the nearest pen visible on the background, -1 = stock pen */
static ULONG fbPal[256];            /* the screen's pens for colVisible; static, the patch runs on small caller stacks */
static struct MsgPort sgOwner;      /* the owner of the string gadget's API record: never a real port */
static struct MsgPort guessOwner;   /* the owner of EDITORS' guessed record (SW-9b): never a real port */
/* EDITORS: the gate's one-cell fills of the active window since the main loop's last look (newRectFill) */
#define GUESSN 8
static ULONG guessT[GUESSN], guessTpm;   /* guessTpm: E-clock ticks per ms */
static struct timerequest guessTr;
static WORD guessX[GUESSN], guessY[GUESSN], guessW, guessH, guessN;
static struct { struct TextFont *font; WORD x0, y0, x1, y1; UBYTE c; } sg;   /* that gadget: font, box, the char under the cursor */

static void run(void);
static LONG romConsole(void);
static void scan(struct Rec *r, UBYTE *p, LONG len);
static void draw(struct Rec *r, int active);
static void obRelease(void);
static LONG parseColor(UBYTE *s, struct Cfg *c);
/* 68000: no 32-bit divide without a library, so count 20 ms steps */
/* entry() must be the first function: no startup code, so the hunk start is where DOS jumps (ms2t sat here, every run returned 1) */
static WORD ms2t(LONG *ms);
static UBYTE quiet;                 /* QUIET: this CLI run prints nothing */
static void say(const char *s);
static int hasQuiet(UBYTE *s);
static int hcCfgFits(LONG pri, LONG old, LONG end);
static LONG toCfg(LONG *a, struct Cfg *c);
static int merge(struct Cfg *t, struct Cfg *c, LONG pri);
static LONG readPrefs(struct Cfg *pc);
static struct RDArgs *readCli(LONG *a);
static void freeCli(struct RDArgs *rd);
static UBYTE pline[600];            /* ENV:HappyCursor.prefs */
#define NOTGIVEN { 0, 0, -2, -2, 0, 0, -1, 0, -1, -1, 0, 0x7fff, -1, -1, 0, -1, -1, 0, { 0 }, -1, 0, { 1 }, -1 }   /* 0 / -2 / -1 / 0x7fff / 1: not given */

LONG entry(void)
{
    struct Process *me;
    LONG rc = RETURN_OK;
    SysBase = *(struct ExecBase **)4;
    me = (struct Process *)FindTask(NULL);
    if (!(DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 39))) return RETURN_FAIL;
    if (!me->pr_CLI) {
        struct WBStartup *wb = NULL;
        if (!isChild) { WaitPort(&me->pr_MsgPort); wb = (struct WBStartup *)GetMsg(&me->pr_MsgPort); }
        if (!FindPort(PORTNAME)) { struct Cfg pc = NOTGIVEN; quiet = 1; readPrefs(&pc); merge(&cfg, &pc, (LONG)sizeof(cfg)); run(); }
        CloseLibrary((struct Library *)DOSBase);
        if (wb) { Forbid(); ReplyMsg((struct Message *)wb); }
        return 0;
    } else {
        LONG a[HC_NARGS] = { 0 };
        struct RDArgs *rd = readCli(a);
        struct Cfg c = NOTGIVEN, pc = NOTGIVEN;
        struct HappyPort *bp;
        UBYTE old = 0;   /* a word given to a running copy that predates it */
        quiet = rd ? a[18] != 0 : hasQuiet((UBYTE *)GetArgStr());   /* a bad line still honours QUIET */
        /* the prefs line only when this run starts the tool (owner 2026-12-02): a rerun changes the words typed, no more */
        if (!FindPort(PORTNAME) && readPrefs(&pc)) quiet = 1;
        if (!rd) { if (!quiet) { PrintFault(IoErr(), "HappyCursor"); PutStr(usage); } freeCli(NULL); CloseLibrary((struct Library *)DOSBase); return RETURN_FAIL; }
        rc = toCfg(a, &c);
        if (rc) { say("HappyCursor: bad PEN, COLOR, STYLE, BARS, TYPING, GADGETS, GRADIENT, API, EXCLUDE or EDITORS\n"); say(usage); freeCli(rd); CloseLibrary((struct Library *)DOSBase); return rc; }
        Forbid();
        bp = (struct HappyPort *)FindPort(PORTNAME);
        if (bp && a[9]) Signal(bp->mp.mp_SigTask, SIGBREAKF_CTRL_C);
        else {
            struct Cfg *t = bp ? &bp->cfg : &cfg;   /* update the running one, or the one we start */
            LONG pri = bp ? bp->mp.mp_Node.ln_Pri : (LONG)sizeof(*t);
            if (!bp) merge(t, &pc, pri);   /* the prefs line first; the CLI words go on top of it */
            old = (UBYTE)merge(t, &c, pri);
            if (FITS(pri, quiet)) t->quiet = (WORD)quiet;   /* each run says whether the running copy may warn */
        }
        Permit();
        if (old) { say("HappyCursor: the running copy is older and lacks an option given; QUIT it and run again\n"); rc = RETURN_WARN; }
        else if (bp) say(a[9] ? "HappyCursor: stopping\n" : "HappyCursor: running copy updated\n");
        else if (a[9]) { say("HappyCursor: not running\n"); rc = RETURN_WARN; }
        else if (!romConsole()) {
            say("HappyCursor: needs the stock ROM console.device; UP-Term console is active, use its own cursor settings.\n");
            rc = RETURN_WARN;
        }
        else {
            struct CommandLineInterface *cli = BADDR(me->pr_CLI);
            struct TagItem tags[] = {
                { NP_Seglist, 0 }, { NP_FreeSeglist, TRUE }, { NP_Name, (ULONG)PORTNAME },
                { NP_Priority, 0 }, { NP_Cli, FALSE }, { NP_Input, 0 }, { NP_Output, 0 },
                /* the default 4000 bytes do not hold RethinkDisplay (MrgCop) under rbCopper plus our frames */
                { NP_StackSize, 16384 },
                { NP_CloseInput, FALSE }, { NP_CloseOutput, FALSE }, { TAG_DONE, 0 } };
            tags[0].ti_Data = (ULONG)cli->cli_Module;
            isChild = 1;
            /* the child owns the seglist from here; the shell must not unload it */
            if (CreateNewProc(tags)) cli->cli_Module = 0;
            else { isChild = 0; say("HappyCursor: cannot start\n"); rc = RETURN_FAIL; }
        }
        freeCli(rd);
    }
    CloseLibrary((struct Library *)DOSBase);
    return rc;
}

/* code-carrying headers come after entry(): vbcc emits functions in source order and entry() must start the hunk
   (7bb5944 had rbWaitH at offset 0, so every CLI run returned garbage and nothing started) */
#undef WHEEL
#include "rbline.h"
#include "rbwait.h"
#include "rbstep.h"
#include "hcmsg.h"
#include "hk2.h"
typedef char RecHoldsCodes[HC_NCODE == 8 ? 1 : -1];
#include <stddef.h>
typedef char CfgPriIsByte[offsetof(struct Cfg, xgen) + sizeof(WORD) <= 127 ? 1 : -1];   /* ln_Pri holds -CFGEND(xgen) */
typedef char CfgExclAfterXgen[offsetof(struct Cfg, excl) == offsetof(struct Cfg, xgen) + sizeof(WORD) ? 1 : -1];
typedef char CfgEditorsAfterExcl[offsetof(struct Cfg, editors) >= offsetof(struct Cfg, excl) + HC_EXCLMAX ? 1 : -1];

static WORD onOff(UBYTE *s) { return (s[0] | 32) != 'o' ? -1 : (s[1] | 32) == 'n' ? 1 : (s[1] | 32) == 'f' ? 0 : -1; }
#include "grad.h"

/* COLOR=#RRGGBB | $RRGGBB | 0xRRGGBB | <pen> (same as PEN) | NONE (back to the default) */
static LONG parseColor(UBYTE *s, struct Cfg *c)
{
    LONG v = 0, n = 0;
    if ((s[0] | 32) == 'n') { c->color = c->rgb = -1; return 1; }
    if (s[0] == '#' || s[0] == '$') s++;
    else if (s[0] == '0' && (s[1] | 32) == 'x') s += 2;
    else { if (StrToLong(s, &v) <= 0 || v < 0 || v > 255) return 0; c->color = (WORD)v; return 1; }
    for (; *s; s++, n++) {
        UBYTE d = *s | 32;
        if (d >= '0' && d <= '9') d -= '0'; else if (d >= 'a' && d <= 'f') d -= 'a' - 10; else return 0;
        v = (v << 4) | d;
    }
    if (n != 6) return 0;
    c->rgb = v;
    return 1;
}

/* ReadArgs results (HC_TEMPLATE) to a Cfg of "given" words; returns RETURN_ERROR on a bad value */
static LONG toCfg(LONG *a, struct Cfg *c)
{
    LONG rc = RETURN_OK;
    if (a[0]) c->on = c->off = ms2t((LONG *)a[0]);
    if (a[1]) c->on = ms2t((LONG *)a[1]);
    if (a[2]) c->off = ms2t((LONG *)a[2]);
    if (a[3] && !parseColor((UBYTE *)a[3], c)) rc = RETURN_ERROR;
    if (a[17]) { LONG v = *(LONG *)a[17]; if (v < 0 || v > 255) rc = RETURN_ERROR; else c->color = (WORD)v; }
    /* a cursor colour is what RAINBOW overrides: asking for one turns RAINBOW off, unless RAINBOW is asked for too */
    if ((a[3] || a[17]) && c->rainbow < 0) c->rainbow = 0;
    if (a[4]) {
        UBYTE *s = (UBYTE *)a[4];
        c->style = (s[0] | 32) == 'b' ? BLOCK : (s[0] | 32) == 'l' ? LINE : (s[0] | 32) == 'u' ? UNDERLINE : -1;
        if (c->style < 0) rc = RETURN_ERROR;
    }
    if (a[5]) c->width = (WORD)*(LONG *)a[5];
    if (a[6]) c->rainbow = 1;
    if (a[7]) c->rainbow = 0;
    if (a[8]) c->speed = (WORD)*(LONG *)a[8];
    if (a[10]) c->jump = 1;
    if (a[11]) c->jump = 0;
    if (a[12]) c->height = (WORD)*(LONG *)a[12];
    if (a[13]) c->hop = ms2t((LONG *)a[13]) << 1;   /* owner 2026-11-30: hop and rainbow half as fast, so one hop takes 2x HOP */
    if (a[14]) c->lead = (WORD)*(LONG *)a[14];
    if (a[15]) {
        UBYTE *s = (UBYTE *)a[15];
        c->bars = (s[0] | 32) == 's' ? BARS_SCROLL : (s[0] | 32) == 'j' ? BARS_JUMP : -1;
        if (c->bars < 0) rc = RETURN_ERROR;
    }
    if (a[16]) {
        UBYTE *s = (UBYTE *)a[16];
        c->still = (s[0] | 32) == 's' ? 1 : (s[0] | 32) == 'j' ? 0 : -1;
        if (c->still < 0) rc = RETURN_ERROR;
    }
    if (a[19]) {
        if ((c->gadgets = onOff((UBYTE *)a[19])) < 0) rc = RETURN_ERROR;
    }
    if (a[20] && (c->ngrad = gradParse((UBYTE *)a[20], c->grad)) < 0) rc = RETURN_ERROR;
    if (a[21] && (c->api = onOff((UBYTE *)a[21])) < 0) rc = RETURN_ERROR;
    if (a[23] && (c->editors = onOff((UBYTE *)a[23])) < 0) rc = RETURN_ERROR;
    if (a[22]) {   /* EXCLUDE= with nothing after it clears the list */
        UBYTE *s = (UBYTE *)a[22];
        WORD i;
        for (i = 0; s[i] && i < HC_EXCLMAX - 1; i++) c->excl[i] = (char)s[i];
        c->excl[i] = 0;
        if (s[i] || s[0] == 1) { c->excl[0] = 1; rc = RETURN_ERROR; }   /* too long */
    }
    return rc;
}

/* the command line through HC_TEMPLATE; a bare EXCLUDE= goes in as EXCLUDE="" (hcBareExclude), which needs a
 * source buffer of our own */
static struct RDArgs *cliSrc;
static struct RDArgs *readCli(LONG *a)
{
    /* pline is free here: readPrefs fills it later, and ReadArgs copies its strings out of the source */
    LONG n = hcBareExclude((const char *)GetArgStr(), (char *)pline, sizeof pline);
    if (!n || !(cliSrc = AllocDosObject(DOS_RDARGS, NULL))) return ReadArgs(HC_TEMPLATE, a, NULL);
    cliSrc->RDA_Source.CS_Buffer = pline, cliSrc->RDA_Source.CS_Length = n, cliSrc->RDA_Flags |= RDAF_NOPROMPT;
    return ReadArgs(HC_TEMPLATE, a, cliSrc);
}

static void freeCli(struct RDArgs *rd)
{
    if (rd) FreeArgs(rd);
    if (cliSrc) FreeDosObject(DOS_RDARGS, cliSrc), cliSrc = NULL;
}

/* ENV:HappyCursor.prefs through HC_TEMPLATE into pc; a bad line is ignored whole; returns its QUIET */
static LONG readPrefs(struct Cfg *pc)
{
    LONG pa[HC_NARGS] = { 0 }, n, q = 0;
    struct RDArgs *pr;
    if ((n = GetVar(HC_PREFSNAME, pline, sizeof pline - 1, GVF_GLOBAL_ONLY)) <= 0 || !(pr = AllocDosObject(DOS_RDARGS, NULL))) return 0;
    pline[n] = '\n';
    pr->RDA_Source.CS_Buffer = pline, pr->RDA_Source.CS_Length = n + 1, pr->RDA_Flags |= RDAF_NOPROMPT;
    if (ReadArgs(HC_TEMPLATE, pa, pr)) {
        q = pa[18] != 0;
        if (toCfg(pa, pc)) { struct Cfg z = NOTGIVEN; *pc = z; n = 0; }
        FreeArgs(pr);
    } else n = 0;
    if (!n && !q && !quiet) say("HappyCursor: ENV:" HC_PREFSNAME " is not valid, ignored\n");
    FreeDosObject(DOS_RDARGS, pr);
    return q;
}

/* the words given in c into t (under Forbid when t is the running copy's, pri: its ln_Pri); returns 1 when a
   word was given that an older running copy has no field for */
static int merge(struct Cfg *t, struct Cfg *c, LONG pri)
{
    WORD i;
    int old = 0;
    if (c->on) t->on = c->on;
    if (c->off) t->off = c->off;
    if (c->color != -2 || c->rgb != -2) {   /* the colour words given now replace the whole colour setting */
        t->color = c->color == -2 ? -1 : c->color;
        t->rgb = c->rgb == -2 ? -1 : c->rgb;
    }
    if (c->style) t->style = c->style;
    if (c->width > 0) t->width = c->width;
    if (c->rainbow >= 0) t->rainbow = c->rainbow;
    if (c->speed > 0) t->speed = c->speed;
    if (c->jump >= 0) t->jump = c->jump;
    if (c->height >= 0) t->height = c->height;
    if (c->hop) t->hop = c->hop < 4 ? 4 : c->hop;
    if (c->lead != 0x7fff) t->lead = c->lead;
    if (c->bars >= 0) t->bars = c->bars;
    if (c->still >= 0) t->still = c->still;
    if (c->gadgets >= 0) { if (FITS(pri, gadgets)) t->gadgets = c->gadgets; else old = 1; }
    if (c->ngrad >= 0) {   /* the running copy rebuilds its table when ggen moves */
        if (!FITS(pri, grad)) old = 1;
        else {
            for (i = 0; i < c->ngrad; i++) t->grad[i] = c->grad[i];
            t->ngrad = c->ngrad, t->ggen++;
        }
    }
    if (c->editors >= 0) { if (hcEdFits(pri, sizeof(struct Cfg))) t->editors = c->editors; else old = 1; }
    if (c->api >= 0) { if (FITS(pri, xgen)) t->api = c->api; else old = 1; }
    if (c->excl[0] != 1) {   /* the running copy looks at its windows again when xgen moves */
        if (!FITS(pri, xgen)) old = 1;
        else { for (i = 0; (t->excl[i] = c->excl[i]) != 0; i++) ; t->xgen++; }
    }
    return old;
}

static struct Rec *find(struct Unit *u, int add)
{
    struct Rec *r, *fr = NULL;
    for (r = recs; r < recs + MAXUNITS; r++) {
        if (r->unit == u && !r->api) return r;
        if (!r->unit && !fr) fr = r;
    }
    if (!add || !fr) return NULL;
    fr->unit = u; fr->api = 0; fr->ex = 0; fr->wt = NULL; fr->owner = NULL; fr->pstate = 0; fr->appOn = 1; fr->conShown = 1; fr->drawn = 0; fr->hold = 0; fr->typed = 0;
    return fr;
}

/* the API record of window w, or the one ARexx script o is bound to (its first window); console fields stay idle */
static struct Rec *apiFind(struct Window *w, struct MsgPort *o, int add)
{
    struct Rec *r, *fr = NULL;
    for (r = recs; r < recs + MAXUNITS; r++) {
        if (r->unit && r->api && (o ? r->owner == o : !r->owner && r->win == w)) return r;
        if (!r->unit && !fr) fr = r;
    }
    if (!add || !fr) return NULL;
    fr->unit = (struct Unit *)w; fr->api = 1; fr->win = w; fr->owner = o;
    fr->pstate = 0; fr->appOn = 1; fr->conShown = 0; fr->drawn = 0; fr->hold = 0; fr->typed = 0;
    fr->own = 0; fr->away = 0; fr->off = 0; fr->ty = 0; fr->cap = 0; fr->capOn = 0;
    return fr;
}

/* cybergraphics.library (Picasso96 and CyberGraphX both provide it): only for screens deeper than 8 bits, where
   there are no pen numbers to read back. LVOs from cybergraphics.fd; the NDK has no CGX headers */
static struct Library *CyberGfxBase;
static UBYTE *liveBuf;   /* liveRect's tile, 64 x 32 RGB bytes; allocated with CyberGfxBase, so planar-only machines never hold it */
static ULONG cgxRead(__reg("a6") struct Library *b, __reg("a1") struct RastPort *rp, __reg("d0") UWORD x,
                     __reg("d1") UWORD y) = "\tjsr\t-108(a6)";
static LONG cgxWrite(__reg("a6") struct Library *b, __reg("a1") struct RastPort *rp, __reg("d0") UWORD x,
                     __reg("d1") UWORD y, __reg("d2") ULONG argb) = "\tjsr\t-114(a6)";
static ULONG penRgb(struct ColorMap *cm, LONG pen)
{
    ULONG c[3];
    GetRGB32(cm, (ULONG)pen, 1, c);
    return (c[0] >> 8 & 0xff0000) | (c[1] >> 16 & 0xff00) | c[2] >> 24;
}
#include "colnear.h"
static void cgxReadArr(__reg("a6") struct Library *b, __reg("a0") APTR dst, __reg("d0") UWORD dx, __reg("d1") UWORD dy,
                       __reg("d2") UWORD mod, __reg("a1") struct RastPort *rp, __reg("d3") UWORD x, __reg("d4") UWORD y,
                       __reg("d5") UWORD w, __reg("d6") UWORD h, __reg("d7") ULONG fmt) = "\tjsr\t-120(a6)";

/* A live cell (hcmsg.h): put the cursor's code colours on a window rectangle (enc 1), or take them off again (0).
   Rows above solidY are a hop's solid rows. The layer is locked so the app cannot draw between a pixel's read and
   its write. Returns the number of pixels changed. enc 1 leaves in liveComp how many pixels of the rectangle lie
   on the app's own complement cursor; enc 2 only counts those and returns the count; enc 3 puts the mask there
   (the blink's off phase) and takes the cursor off everywhere else; enc 4 is one frame of record r (hcLiveMode):
   the rectangle is the box to sweep, and liveComp counts only the reported cell */
static LONG liveComp;
static LONG liveRect(struct Rec *r, WORD x0, WORD y0, WORD x1, WORD y1, int enc, WORD solidY)
{
    UBYTE *buf = liveBuf;   /* one tile as RGB bytes (RECTFMT_RGB, 0); only used under sem */
    struct Window *w = r->win;
    struct RastPort rp = *w->RPort;   /* a copy: the app's pens and modes stay as they are */
    WORD tx, ty, tw, th, x, y;
    LONG n = 0;
    liveComp = 0;
    LockLayerRom(w->WLayer);
    for (ty = y0; ty <= y1; ty += 32)
        for (tx = x0; tx <= x1; tx += 64) {
            UBYTE *p = buf;
            tw = x1 - tx + 1 < 64 ? x1 - tx + 1 : 64; th = y1 - ty + 1 < 32 ? y1 - ty + 1 : 32;
            cgxReadArr(CyberGfxBase, buf, 0, 0, (UWORD)(tw * 3), &rp, (UWORD)tx, (UWORD)ty, (UWORD)tw, (UWORD)th, 0);
            for (y = 0; y < th; y++)
                for (x = 0; x < tw; x++, p += 3) {
                    ULONG v = (ULONG)p[0] << 16 | (ULONG)p[1] << 8 | p[2], t;
                    int e = enc, in = 1;
                    if (enc == 4) {   /* a frame: ours in r's rect, the mask in the rest of the cell, else the app's pixel */
                        e = hcLiveMode(tx + x, ty + y, r->x0, r->y0, r->x1, r->y1, r->gx, r->gy, r->gw, r->gh, r->off, r->own);
                        in = e & HC_INCELL; e &= ~HC_INCELL;
                    }
                    if (e) {
                        t = hcEncode(v, e == 3 ? 2 : ty + y < solidY, r->code, r->from);
                        if (in && (hcSame(t, r->code[1]) || hcSame(t, r->code[3]) || hcSame(t, r->code[5])
                            || hcSame(t, r->code[6]) || hcSame(t, r->code[7]))) liveComp++;
                        if (e == 2) continue;
                    }
                    else if (hcSame(v, r->from[0]) || hcSame(v, r->from[2])) continue;   /* plain text: the common case */
                    else hcDecode(v, r->code, r->from, &t);
                    if (t != v) { cgxWrite(CyberGfxBase, &rp, (UWORD)(tx + x), (UWORD)(ty + y), t); n++; }
                }
        }
    UnlockLayerRom(w->WLayer);
    return enc == 2 ? liveComp : n;
}

/* take our code colours off the cell, and off its whole row and column in the window: the app may have scrolled
   them away from the cell (CygnusEd scrolls with the cursor on the last line).
   shortcut: a scroll both ways between two frames leaves the cursor outside both; sweep the window then */
static void liveErase(struct Rec *r)
{
    struct Window *w = r->win;
    liveRect(r, r->x0, w->BorderTop, r->x1, w->Height - w->BorderBottom - 1, 0, 0);
    liveRect(r, w->BorderLeft, r->y0, w->Width - w->BorderRight - 1, r->y1, 0, 0);
    liveRect(r, r->gx, r->gy, r->gx + r->gw - 1, r->gy + r->gh - 1, 0, 0);   /* the mask in the cell ours left open */
}

/* draw record r's rect (r->x0..y1) in its cell as one frame, in place: what an old rect ox0..oy1 of the same cell
   covered and the new one does not goes back to the app's pixels in the same pass. An erase first would uncover
   the app's own cursor until the redraw (white, every frame of a hop). sweep: the box's whole rows and columns in
   the window as well, as liveErase (a scroll). liveComp: the app's cursor seen in the cell */
static LONG liveFrame(struct Rec *r, WORD ox0, WORD oy0, WORD ox1, WORD oy1, int sweep)
{
    struct Window *w = r->win;
    LONG n;
    WORD x0 = r->gx, y0 = r->gy, x1 = r->gx + r->gw - 1, y1 = r->gy + r->gh - 1;
    if (r->x0 <= r->x1 && r->y0 <= r->y1) {
        if (r->x0 < x0) x0 = r->x0;
        if (r->y0 < y0) y0 = r->y0;
        if (r->x1 > x1) x1 = r->x1;
        if (r->y1 > y1) y1 = r->y1;
    }
    if (ox0 <= ox1 && oy0 <= oy1) {
        if (ox0 < x0) x0 = ox0;
        if (oy0 < y0) y0 = oy0;
        if (ox1 > x1) x1 = ox1;
        if (oy1 > y1) y1 = oy1;
    }
    if (!sweep) return liveRect(r, x0, y0, x1, y1, 4, r->cy);
    n = liveRect(r, x0, w->BorderTop, x1, w->Height - w->BorderBottom - 1, 4, r->cy);
    return n + liveRect(r, w->BorderLeft, y0, w->Width - w->BorderRight - 1, y1, 4, r->cy);   /* last: all of the cell */
}

static void dropSave(struct Rec *r)
{
    if (r->save) FreeBitMap(r->save);
    if (r->tmp) FreeBitMap(r->tmp);
    if (r->pix) FreeVec(r->pix);
    r->save = r->tmp = NULL; r->pix = NULL;
}

/* Save the pixels under the cursor, then draw the cell: every background pixel in the cursor's pen, every other
   (text) pixel in the background pen. Invariant: the cell shows exactly two pens, the cursor's and the
   background's. The old COMPLEMENT fill flipped every plane, so on a 3, 4 or 8 plane screen text came out
   pen ^ (n - 1), a third colour unlike the cursor or the text (owner, 2026-11-26: "distorted colors when drawing
   over text"); a plain solid fill hid the text. Pens are read and written with Read/WritePixelArray8, which
   work on planar and 8-bit RTG bitmaps alike. Returns 0 with nothing drawn when the bitmaps cannot be had.
   A hop lifts the cursor into the row above: there it is solid. Inverse video there turned that row's text into
   holes in the cursor, so the text looked drawn in front of it (owner, rig 21, 2026-11-27). */
static int fill(struct Rec *r)
{
    struct Window *w = r->win;
    struct RastPort rp = *w->RPort, srp, trp;   /* a copy: the console's pens and modes stay as they are */
    struct BitMap *sb = w->WScreen->RastPort.BitMap;
    WORD wd, ht, dep = (WORD)GetBitMapAttr(sb, BMA_DEPTH);
    WORD solid = r->cy - r->y0;   /* rows of the cell above the cursor's own row */
    /* shortcut: live cells need a deep screen; on a planar or 8-bit one an API cell is still saved and put back,
       and an app with its own complement cursor leaves ghosts there. Upgrade: code pens from ObtainBestPen */
    r->live = 0;
    if (r->api && dep > 8 && CyberGfxBase) {
        struct ColorMap *cm = w->WScreen->ViewPort.ColorMap;
        if (hcCodes(penRgb(cm, r->bg), penRgb(cm, r->fg), r->rgb >= 0 ? (ULONG)r->rgb : penRgb(cm, r->pen), r->code, r->from)) {
            r->live = 1;
            /* An app with its own cursor has none in the reported cell: the report is stale (the script polls,
               the app's cursor is already further on). Nothing is drawn until that cursor is there or the next
               report comes; drawing it was the other half of the tail */
            /* the cell, not ours: a hop or LINE leaves part of the app's cursor outside our rect */
            if (liveRect(r, r->gx, r->gy, r->gx + r->gw - 1, r->gy + r->gh - 1, 2, 0)) r->own = 1;
            else if (r->own) { r->away = 1; r->ax = r->gx; r->ay = r->gy; return 0; }
            liveFrame(r, 1, 0, 0, 0, 0);
            r->appCur = liveComp > 0;
            return 1;
        }
    }
    r->bx0 = r->x0; r->by0 = r->y0; r->bx1 = r->x1; r->by1 = r->y1;
    if (r->api && dep <= 8) {   /* a pen cell: the API cell is saved and drawn too, its rest masked (hcAppMask) */
        if (r->bx0 > r->bx1 || r->by0 > r->by1) { r->bx0 = r->gx; r->by0 = r->gy; r->bx1 = r->gx; r->by1 = r->gy; }
        if (r->gx < r->bx0) r->bx0 = r->gx;
        if (r->gy < r->by0) r->by0 = r->gy;
        if (r->gx + r->gw - 1 > r->bx1) r->bx1 = r->gx + r->gw - 1;
        if (r->gy + r->gh - 1 > r->by1) r->by1 = r->gy + r->gh - 1;
    }
    wd = r->bx1 - r->bx0 + 1; ht = r->by1 - r->by0 + 1;
    if (wd < 1 || ht < 1) return 0;   /* a hop clipped away: only a live or pen API cell keeps its mask */
    if (r->save && (r->sw < wd || r->sh < ht || r->sd != dep)) dropSave(r);
    if (!r->save) {
        WORD sw = wd < 32 ? 32 : (wd + 15) & ~15, sh = ht < 32 ? 32 : ht;
        r->save = AllocBitMap(sw, sh, dep, 0, sb);
        /* planar: the one-row temp of the pixel array calls; deeper: a full friend bitmap the cell is drawn in */
        r->tmp = dep > 8 ? AllocBitMap(sw, sh, dep, 0, sb) : AllocBitMap(sw, 1, dep, 0, NULL);
        r->pix = AllocVec((ULONG)sw * sh << 1, MEMF_ANY);
        if (!r->save || !r->tmp || !r->pix) { dropSave(r); return 0; }
        r->sw = sw; r->sh = sh; r->sd = dep;
    }
    InitRastPort(&srp); srp.BitMap = r->save;
    ClipBlit(&rp, r->bx0, r->by0, &srp, 0, 0, wd, ht, 0xc0);
    rp.Mask = 0xff; SetDrMd(&rp, JAM1);
    if (dep <= 8) {
        WORD bg = r->bg, txt = r->pen == bg ? r->fg : bg, st = (wd + 15) & ~15, x, y, gx;   /* rows padded to 16 */
        UBYTE m = 0, v, *p;
        InitRastPort(&trp); trp.BitMap = r->tmp;
        ReadPixelArray8(&srp, 0, 0, wd - 1, ht - 1, r->pix, &trp);
        gx = r->gx - r->bx0;
        if (r->api && !r->cap && (m = hcAppMask(r->pix + (LONG)(r->gy - r->by0) * st + gx, r->gw, r->gh, st, (UBYTE)bg, r->fg))) {
            r->own = 1; r->am = m;
            if (r->owner != &sgOwner) {
                /* an app's own complement cursor (CygnusEd): from here its cursor fills are swallowed (newRectFill),
                   so the saved cell is kept without that cursor and is right whatever the app toggles later */
                srp.Mask = m; SetDrMd(&srp, COMPLEMENT);
                RectFill(&srp, gx, r->gy - r->by0, gx + r->gw - 1, r->gy - r->by0 + r->gh - 1);
                r->cap = m; r->capOn = 1; r->am = 0;
            }
        }
        /* every pixel of the box: ours in our rect (none in the blink's off phase), the cell without the app's
           cursor (flipped back by m) in the rest of the cell, the screen's own pixel elsewhere */
        if (m)
            for (y = 0; y < r->gh; y++)
                for (x = 0, p = r->pix + (LONG)(r->gy - r->by0 + y) * st + gx; x < r->gw; x++, p++) *p ^= m;
        /* the cell's own background, not the reported one: a marked block or inverse text has none of bg in it */
        y = r->y0 - r->by0 + (solid > 0 ? solid : 0);
        if (r->x0 <= r->x1 && y <= r->y1 - r->by0) {
            v = hcCellBg(r->pix + (LONG)y * st + r->x0 - r->bx0, r->x1 - r->x0 + 1, r->y1 - r->by0 - y + 1, st, (UBYTE)bg);
            /* only where our pen shows on it: on inverse text the Shell's cursor pen has the cell's colour (often
               under another pen number), and the reported pen then gives the visible block, as before hcCellBg.
               The rainbow pen's colour is the copper's, not the ColorMap's: any other pen number will do */
            if (v != bg && v != r->pen && (r->rb || penRgb(w->WScreen->ViewPort.ColorMap, v) != penRgb(w->WScreen->ViewPort.ColorMap, r->pen))) txt = bg = v;
        }
        for (y = 0; y < ht; y++)
            for (x = 0, p = r->pix + (LONG)y * st; x < wd; x++, p++) {
                int e = hcLiveMode(r->bx0 + x, r->by0 + y, r->x0, r->y0, r->x1, r->y1, r->gx, r->gy, r->gw, r->gh, r->off, 0);
                v = *p;
                *p = (e & ~HC_INCELL) == 1 ? (v == bg || y < solid + r->y0 - r->by0 ? (UBYTE)r->pen : (UBYTE)txt) : v;
            }
        WritePixelArray8(&rp, r->bx0, r->by0, r->bx1, r->by1, r->pix, &trp);
    } else if (CyberGfxBase) {
        /* no pens to read back: a pixel nearer the background colour than the text colour is background. The cell
           is built in tmp (no layers there) and blitted in, so the window's clipping holds */
        struct ColorMap *cm = w->WScreen->ViewPort.ColorMap;
        WORD bg = r->bg, x, y;
        ULONG cbg = penRgb(cm, bg), cfg_ = penRgb(cm, r->fg), cur = r->rgb >= 0 ? (ULONG)r->rgb : penRgb(cm, r->pen),
              ctx = r->pen == bg ? cfg_ : cbg, v;
        /* RTG rainbow: each row in its line's wheel colour, the band's lines counted in screen rows as rbCopper's */
        WORD k0 = w->TopEdge + r->y0 - rbY0, n = rbY1 - rbY0 + 1;
        InitRastPort(&trp); trp.BitMap = r->tmp;
        for (y = 0; y < ht; y++) {
            if (r->rb && rbRtg && n > 0) cur = hue(rbLinePos(rbShift, (WORD)(rbOff + (k0 + y > 0 ? k0 + y : 0)), n));
            for (x = 0; x < wd; x++) {
                v = cgxRead(CyberGfxBase, &srp, (UWORD)x, (UWORD)y) & 0xffffff;
                cgxWrite(CyberGfxBase, &trp, (UWORD)x, (UWORD)y, y < solid || dist(v, cbg) <= dist(v, cfg_) ? cur : ctx);
            }
        }
        ClipBlit(&trp, 0, 0, &rp, r->x0, r->y0, wd, ht, 0xc0);
    } else {   /* shortcut: deep screen without cybergraphics.library: a solid cell that hides the text */
        SetAPen(&rp, r->pen);
        RectFill(&rp, r->x0, r->y0, r->x1, r->y1);
    }
    return 1;
}

/* the cell of drawn API record r still shows what fill() drew. shortcut: planar and 8-bit screens only; deeper
   ones answer yes unchecked */
static int intact(struct Rec *r)
{
    struct RastPort rp = *r->win->RPort, trp;
    WORD wd = r->bx1 - r->bx0 + 1, ht = r->by1 - r->by0 + 1;
    WORD x, y, st = (wd + 15) & ~15, flip = r->am != 0;
    UBYTE *now = r->pix + (LONG)r->sw * r->sh, *a = r->pix;
    if (r->live || r->sd > 8) return 1;   /* a live cell has no saved pixels (pix may be NULL): liveRect checks it */
    rp.Mask = 0xff;
    InitRastPort(&trp); trp.BitMap = r->tmp;
    ReadPixelArray8(&rp, r->bx0, r->by0, r->bx1, r->by1, now, &trp);
    /* 2: the app toggled its own complement cursor in the cell over ours (CygnusEd moving its cursor): what we drew,
       flipped by its mask in the cell, unchanged elsewhere. Else 0 left our pixels there, flipped: a white block */
    for (y = 0; flip && y < ht; y++)
        for (x = 0; x < wd; x++) {
            WORD in = r->bx0 + x >= r->gx && r->bx0 + x < r->gx + r->gw && r->by0 + y >= r->gy && r->by0 + y < r->gy + r->gh;
            if (now[(LONG)y * st + x] != (in ? a[(LONG)y * st + x] ^ r->am : a[(LONG)y * st + x])) { flip = 0; break; }
        }
    if (flip) {
        for (y = 0; y < ht; y++) for (x = 0; x < wd; x++) if (now[(LONG)y * st + x] != a[(LONG)y * st + x]) return 2;
    }
    /* only the cell's own columns: the padding of each 16-pixel row holds what lies right of the cell on screen
       here but the transformed save bitmap in pix, so comparing it failed every frame and the string gadget
       cursor was redrawn solid each frame, never blinking (AGA, rig 32, 2026-12-02) */
    for (y = 0; y < ht; y++, a += st, now += st) for (x = 0; x < wd; x++) if (now[x] != a[x]) return 0;
    return 1;
}

static void eraseSaved(struct Rec *r, struct Window *w);
static void erase(struct Rec *r)
{
    struct Window *w = r->win;
    /* a swallowed cell changes hands under the layer lock (newRectFill, from the app's task): drawn is read under
       it too, or the app's task found drawn 0 while our restore still waited and then wiped the app's new text */
    struct Layer *l = r->cap ? w->WLayer : NULL;
    if (l) LockLayerRom(l);
    if (r->drawn) {
        r->drawn = 0;
        /* shortcut: a resize redraws the window from the console's own task; then our pixels are gone */
        if (w->Width != r->winW || w->Height != r->winH) ;
        else if (r->live) liveErase(r);
        else {
            if (r->api) LockLayerRom(w->WLayer);   /* see draw(): the app's complement stays out of the check and restore */
            eraseSaved(r, w);
            if (r->api) UnlockLayerRom(w->WLayer);
        }
    }
    if (l) UnlockLayerRom(l);
}

/* stop swallowing an app's cursor fills (HC_HIDE, HC_GONE, quit, a new cell size): ours goes and the app's cursor,
   on all the while as far as the app knows, is drawn for real */
static void capLeave(struct Rec *r)
{
    struct Window *w = r->win;
    if (!r->cap) return;
    LockLayerRom(w->WLayer);
    erase(r);
    if (r->capOn) {
        struct RastPort rp = *w->RPort;
        rp.Mask = r->cap; SetDrMd(&rp, COMPLEMENT);
        RectFill(&rp, r->gx, r->gy, r->gx + r->gw - 1, r->gy + r->gh - 1);
    }
    r->cap = 0; r->capOn = 0;
    UnlockLayerRom(w->WLayer);
}

static void eraseSaved(struct Rec *r, struct Window *w)
{
    struct RastPort rp, srp, trp;
    int ok = 1;
    rp = *w->RPort; rp.Mask = 0xff;
    /* an API app may have drawn over our cell without HC_HIDE first (an ARexx client cannot wait for one): the
       saved pixels go back only while the cell still shows what fill() drew, else they would wipe the app's new ones */
    if (r->api && !(ok = intact(r))) return;
    InitRastPort(&srp); srp.BitMap = r->save;
    if (ok == 2) {   /* the app toggled its cursor over ours: the saved cell goes back toggled as well */
        WORD wd = r->bx1 - r->bx0 + 1, ht = r->by1 - r->by0 + 1, st = (wd + 15) & ~15, x, y;
        UBYTE *p = r->pix;
        InitRastPort(&trp); trp.BitMap = r->tmp;
        ReadPixelArray8(&srp, 0, 0, wd - 1, ht - 1, p, &trp);
        for (y = r->gy - r->by0; y < r->gy - r->by0 + r->gh; y++)
            for (x = r->gx - r->bx0; x < r->gx - r->bx0 + r->gw; x++) p[(LONG)y * st + x] ^= r->am;
        WritePixelArray8(&rp, r->bx0, r->by0, r->bx1, r->by1, p, &trp);
        return;
    }
    ClipBlit(&srp, 0, 0, &rp, r->bx0, r->by0, r->bx1 - r->bx0 + 1, r->by1 - r->by0 + 1, 0xc0);
}


static void rbRemove(void)
{
    struct UCopList *old = rbList;
    if (!rbScr) return;
    if (rbSlot >= 0) pcpClose(rbSlot);   /* our lines leave the merged list; the last client out puts the old UCopIns back */
    if (old) {
        Forbid(); rbScr->ViewPort.UCopIns = NULL; Permit();
        RethinkDisplay();
        FreeCopList(old->FirstCopList);
        FreeMem(old, sizeof(*old));
    }
    if (rbExcl) ReleasePen(rbScr->ViewPort.ColorMap, rbPen);
    rbScr = NULL; rbList = NULL; rbSlot = -1; rbPen = -1; rbY0 = -1; rbExcl = 0; rbRtg = 0;
}

/* An app's own complement cursor moves ours in the same call. CygnusEd 4.20 toggles its cursor with a COMPLEMENT
   RectFill of one cell, off at the old cell, then on at the new one (graphics probe, rig 32, 2026-12-02). Before,
   ours followed HappyCED.rexx's polled report 0 to 7 frames (1.7 on average) after the app's cursor had left the
   cell, and all that time the app's white cursor showed ("i see the white cursor leaking through when i move the
   cursor"). Under sem; the caller has just drawn */
static void sgPoll(struct Window *act);
static LONG apiDo(const struct HappyCursorMsg *x, struct Window *w, struct MsgPort *o);

/* EDITORS (SW-9b): CygnusEd without HappyCED.rexx. Two cursor steps of the active window (same-ms fill pairs, D4)
   give it a guessed API record at the last step's cell; from there the record's own machinery takes over: a pen
   cell swallows the app's fills (newRectFill), a live cell follows them (follow). A report (HappyCED.rexx), a
   console or a string gadget in that window wins, and the guess goes */
static void guessPoll(struct Window *act)
{
    static struct Window *gw;
    static WORD hits;
    ULONG t[GUESSN];
    WORD x[GUESSN], y[GUESSN], n, w, h, cx, cy, i;
    struct Rec *r;
    struct HappyCursorMsg m;
    Disable();
    for (n = guessN, i = 0; i < n; i++) { t[i] = guessT[i]; x[i] = guessX[i]; y[i] = guessY[i]; }
    w = guessW; h = guessH; guessN = 0;
    Enable();
    if (act != gw) { gw = act; hits = 0; }
    if (!act || !n || !(n = (WORD)hcGuessPairs(t, x, y, n, guessTpm, &cx, &cy))) return;
    for (r = recs; r < recs + MAXUNITS; r++)
        if (r->unit && r->win == act && (!r->api || r->owner != &guessOwner)) break;
    if (r < recs + MAXUNITS) {
        if (apiFind(act, &guessOwner, 0)) { m.hm_Type = HC_GONE; apiDo(&m, act, &guessOwner); }
        return;
    }
    if ((hits += n) < 2) return;
    hits = 2;
    m.hm_Type = HC_SHOW; m.hm_X = cx; m.hm_Y = cy; m.hm_Width = w; m.hm_Height = h; m.hm_BgPen = m.hm_FgPen = -1;
    apiDo(&m, act, &guessOwner);
}

static void follow(struct Layer *l, WORD x, WORD y, WORD w, WORD h)
{
    struct Rec *r = apiFind(NULL, &sgOwner, 0);
    struct Window *act = IntuitionBase->ActiveWindow;
    WORD active;
    /* The active string gadget. On every key Intuition redraws the gadget's text into the window and then its
       cursor, a one-cell COMPLEMENT RectFill, last (graphics probe, RequestFile, rig 32 RTG, 2026-12-02); our cell
       is gone and its white block shows until our next frame ("white when i press an arrow"). Ours goes back
       here, in that same call, solid as after a key */
    if (r && act && r->win == act && act->WLayer == l && x >= sg.x0 && y >= sg.y0 && x + w - 1 <= sg.x1 && y + h - 1 <= sg.y1) {
        r->drawn = 0;   /* Intuition drew over the whole text: nothing of ours is left to put back */
        sgPoll(act);
        if ((r = apiFind(NULL, &sgOwner, 0)) && r->appOn) {
            r->hold = cfg.on; r->typed = STILLHOLD;
            if (!RBWAIT(act->WScreen)) { noCop = 1; draw(r, 1); noCop = 0; }
        }
        return;
    }
    for (r = recs; r < recs + MAXUNITS; r++)
        if (r->unit && r->api && r->live && r->own && r->appOn && r->owner != &sgOwner && r->win->WLayer == l) break;
    if (r == recs + MAXUNITS || w != r->gw || h != r->gh) return;
    active = r->win == IntuitionBase->ActiveWindow;
    if ((x != r->gx || y != r->gy) && liveRect(r, x, y, x + w - 1, y + h - 1, 2, 0)) {
        erase(r);   /* the app's cursor is on at a new cell: ours goes there, solid, as after a report */
        r->gx = x; r->gy = y; r->away = 0; r->off = 0; r->hold = cfg.on; r->typed = STILLHOLD;
    }
    /* our cell: the app's cursor went off under ours, and draw() takes ours away until that cursor is back */
    if (!active || !RBWAIT(r->win->WScreen)) { noCop = 1; draw(r, active); noCop = 0; }
}

/* A pen cell's saved pixels hold the screen as it would be without us. An app's COMPLEMENT RectFill over a drawn box
   (CygnusEd moving its cursor into the cell a hop reaches) flips the screen there: the same flip goes into the saved
   pixels and into what fill() drew, so erase() still puts back the screen without us. Before, intact() saw pixels it
   did not draw, erase() left ours on screen, flipped, and every later save held them: a ghost cell (SW-10c, AGA rig
   32, 2026-12-02). The caller holds the layer, as draw() and erase() do, so neither runs between the app's flip and
   ours */
static void compMirror(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1, struct Library *g)
{
    struct Rec *r;
    struct RastPort srp;
    WORD c[4], st, x, y;
    for (r = recs; r < recs + MAXUNITS; r++) {
        if (!r->unit || !r->api || r->live || !r->drawn || !r->save || !r->pix || r->sd > 8 || r->win->WLayer != rp->Layer) continue;
        if (!hcClip(x0, y0, x1, y1, r->bx0, r->by0, r->bx1, r->by1, c)) continue;
        InitRastPort(&srp); srp.BitMap = r->save; srp.Mask = rp->Mask; SetDrMd(&srp, COMPLEMENT);
        oldRectFill(&srp, c[0] - r->bx0, c[1] - r->by0, c[2] - r->bx0, c[3] - r->by0, g);
        st = (r->bx1 - r->bx0 + 16) & ~15;
        for (y = c[1] - r->by0; y <= c[3] - r->by0; y++)
            for (x = c[0] - r->bx0; x <= c[2] - r->bx0; x++) r->pix[(LONG)y * st + x] ^= rp->Mask & ((1 << r->sd) - 1);
    }
}

/* ---- SW-9c K2 (EDITORS=ON), patch side: an app's cursor drawn as a one-cell pen RectFill, straight into its window
   (MUI TextEditor) or into an offscreen bitmap then blitted to the window (MUI BetterString) (SW-9a, rig 32,
   2026-12-04). Decisions in hk2.h; sw9-design.md 3.1-3.3. The patches only record and swallow, with almost no
   stack (the CON handler has 656 B free); edPoll classifies once a frame ---- */
typedef void (*BltFn)(__reg("a0") struct BitMap *, __reg("d0") LONG, __reg("d1") LONG, __reg("a1") struct RastPort *,
                      __reg("d2") LONG, __reg("d3") LONG, __reg("d4") LONG, __reg("d5") LONG, __reg("d6") ULONG,
                      __reg("a6") struct Library *);
#define LVO_BLTBMRP (-606)
static BltFn oldBlt;
static struct MsgPort edOwner;      /* the owner of the guessed editor cursor's API record: never a real port */
/* written in the patches under Disable, taken by edPoll: candidates in the active window since the last frame,
   the last one (edCb: the bitmap it was blitted from, NULL drawn direct), a foreign draw over the shown cell */
static UBYTE edN, edCov;
static struct Layer *edCl;
static struct BitMap *edCb;
static WORD edCx, edCy, edCw, edCh;
static struct BitMap *edOb;         /* offscreen: the bitmap of the last candidate, and those since its last blit */
static UBYTE edOn;
static WORD edOx, edOy, edOw, edOh;
/* the confirmed cursor (edPoll, under sem): its window layer (NULL: none), learned bitmap, cell */
static struct Layer *edL;
static struct BitMap *edBm;
static WORD edX, edY, edW, edH;

/* the confirmed cursor at its new cell in the app's own graphics call, as follow() does. Under sem */
static void edNow(struct Layer *l, WORD x, WORD y, WORD w)
{
    struct Rec *r = apiFind(NULL, &edOwner, 0);
    WORD active;
    if (!r || !r->appOn || r->win->WLayer != l) return;
    if (r->drawn && !intact(r)) r->drawn = 0;   /* the app drew over ours: our save holds its old pixels */
    if (r->gx != x || r->gy != y || r->gw != w) { erase(r); r->gx = x; r->gy = y; r->gw = w; edX = x; edY = y; edW = w; }
    r->off = 0; r->hold = cfg.on; r->typed = STILLHOLD;
    active = r->win == IntuitionBase->ActiveWindow;
    if (!cfg.rainbow || !active || rbScr == r->win->WScreen) { noCop = 1; draw(r, active); noCop = 0; }
}

/* from newRectFill, outermost call only (ours draw with inPatch > 1). 1: swallowed (decision D1), the char the
   app draws next lands on a clean cell */
static int edRectFill(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1)
{
    struct Layer *l = rp->Layer;
    struct Window *act;
    WORD w = (WORD)(x1 - x0 + 1), h = (WORD)(y1 - y0 + 1);
    if (!cfg.editors || inPatch != 1 || !rp->Font || FindTask(NULL) == mainTask) return 0;
    /* erase test on window fills only: BetterString's offscreen RastPort pens are not the window's (rig 32, unverified cause) */
    if (!hk2Size(rp->DrawMode, rp->FgPen, l ? rp->BgPen : (UBYTE)~rp->FgPen, w, h, rp->Font->tf_XSize, rp->Font->tf_YSize)) {
        /* a foreign draw over our cell, or another cursor (Intuition's string gadget, a COMPLEMENT cell) in the
           window: the object left. BetterString does not redraw when a plain string gadget takes the input, so
           that cursor is the only sign (rig 32 RTG, SW-9c-fix 2026-12-04) */
        if (l && l == edL && ((rp->DrawMode & COMPLEMENT) ? w < 64 && h < 64 : hk2Hit(edX, edY, edW, edH, (WORD)x0, (WORD)y0, w, h))) edCov = 1;
        return 0;
    }
    if (l) {   /* direct: only into the active window */
        if (!(act = IntuitionBase->ActiveWindow) || l != act->WLayer) return 0;
        /* the same cell filled twice in a frame (TextEditor at a click) is one candidate. A repaint of the confirmed
           cell is none: TextEditor repaints it in the frame a click moves the input to BetterString, and with
           BetterString's first cursor that made two candidates, which reset the hits (SW-9d, rig 32 2026-12-05) */
        Disable();
        if (!(l == edL && !edBm && hk2Same((WORD)x0, (WORD)y0, w, h, edX, edY, edW, edH))) {
            if (edN < 255 && !(edN && edCl == l && !edCb && hk2Same((WORD)x0, (WORD)y0, w, h, edCx, edCy, edCw, edCh))) edN++;
            edCl = l; edCb = NULL; edCx = (WORD)x0; edCy = (WORD)y0; edCw = w; edCh = h;
        }
        Enable();
        if (l != edL || edBm || h != edH) return 0;
        if (AttemptSemaphore(&sem)) { edNow(l, (WORD)x0, (WORD)y0, w); ReleaseSemaphore(&sem); }
        return 1;
    }
    if (!rp->BitMap) return 0;
    Disable();
    if (edOb != rp->BitMap) { edOb = rp->BitMap; edOn = 0; }
    if (edOn < 255) edOn++;
    edOx = (WORD)x0; edOy = (WORD)y0; edOw = w; edOh = h;
    Enable();
    return rp->BitMap == edBm && edL && h == edH;   /* ours goes in at the blit (newBlt) */
}

/* the offscreen field reaches the window: exactly one candidate in it since its last blit maps to a window cell */
static void newBlt(__reg("a0") struct BitMap *src, __reg("d0") LONG sx, __reg("d1") LONG sy, __reg("a1") struct RastPort *rp,
                   __reg("d2") LONG dx, __reg("d3") LONG dy, __reg("d4") LONG bw, __reg("d5") LONG bh, __reg("d6") ULONG mt,
                   __reg("a6") struct Library *g)
{
    struct Window *act;
    WORD x, y;
    int k = 0;
    inPatch++;
    oldBlt(src, sx, sy, rp, dx, dy, bw, bh, mt, g);
    if (cfg.editors && inPatch == 1 && rp->Layer && (act = IntuitionBase->ActiveWindow) && rp->Layer == act->WLayer
        && FindTask(NULL) != mainTask) {
        Disable();
        if (src == edOb) {
            if (edOn == 1 && hk2Map(edOx, edOy, edOw, edOh, (WORD)sx, (WORD)sy, (WORD)dx, (WORD)dy, (WORD)bw, (WORD)bh, &x, &y)) {
                k = 1; if (edN < 255) edN++; edCl = rp->Layer; edCb = src; edCx = x; edCy = y; edCw = edOw; edCh = edOh;
            }
            edOn = 0;
        }
        if (!k && rp->Layer == edL && hk2Hit(edX, edY, edW, edH, (WORD)dx, (WORD)dy, (WORD)bw, (WORD)bh)) edCov = 1;
        Enable();
        if (k && rp->Layer == edL && src == edBm && edCh == edH && AttemptSemaphore(&sem)) { edNow(rp->Layer, x, y, edCw); ReleaseSemaphore(&sem); }
    }
    inPatch--;
}
/* ---- end SW-9c K2 patch side ---- */

static void newRectFill(__reg("a1") struct RastPort *rp, __reg("d0") LONG x0, __reg("d1") LONG y0, __reg("d2") LONG x1,
                        __reg("d3") LONG y1, __reg("a6") struct Library *g)
{
    struct Rec *r;
    inPatch++;
    if (edRectFill(rp, x0, y0, x1, y1)) { inPatch--; return; }   /* SW-9c K2 */
    /* A swallowed cursor. CygnusEd 4.20 brackets every draw with its cursor: off at the cell, its text or scroll,
       on at the new cell, all cell-sized COMPLEMENT fills (graphics probe, AGA rig 32, 2026-12-02). Mirroring those
       into a saved cell lost the race with the text drawn between them: the save went stale, erase() refused it,
       and our hop blocks and flipped cells stayed ("white cursor still visible when i move l/r and when i type
       some stuff is not cleared"). Now the app's fills never reach the screen: its "off" takes ours away before it
       draws, its "on" puts ours at the new cell in the same call, so its cursor is never seen and the polled
       report is not needed for a move. All under the layer lock, as draw() and erase() */
    if ((rp->DrawMode & COMPLEMENT) && rp->Layer && FindTask(NULL) != mainTask) {
        for (r = recs; r < recs + MAXUNITS; r++)
            if (r->unit && r->api && r->cap && r->appOn && r->win->WLayer == rp->Layer) break;
        if (r < recs + MAXUNITS) {
            int k;
            LockLayerRom(rp->Layer);
            k = r->cap ? hcSwallow(r->capOn, r->gx, r->gy, r->gw, r->gh, x0, y0, x1, y1) : 0;
            /* a guess has no report to fall back on: a fill elsewhere while the app's cursor is on is CygnusEd
               marking a cell, never its cursor (it always takes the cursor off first); it stays on screen */
            if (k == 2 && r->capOn && r->owner == &guessOwner) k = 0;
            if (k) {
                erase(r);
                r->capOn = k == 2;
                if (k == 2) {
                    r->gx = (WORD)x0; r->gy = (WORD)y0; r->off = 0; r->hold = cfg.on; r->typed = STILLHOLD;
                    /* no wait under the app's layer lock: without sem the main loop draws ours at its next frame */
                    if (AttemptSemaphore(&sem)) {
                        WORD active = r->win == IntuitionBase->ActiveWindow;
                        if (!active || !RBWAIT(r->win->WScreen)) { noCop = 1; draw(r, active); noCop = 0; }
                        ReleaseSemaphore(&sem);
                    }
                }
            }
            UnlockLayerRom(rp->Layer);
            if (k) { inPatch--; return; }
        }
    }
    for (r = recs; r < recs + MAXUNITS; r++)   /* a quick look first: the layer is locked only for a drawn pen cell */
        if ((rp->DrawMode & COMPLEMENT) && rp->Layer && r->unit && r->api && !r->live && r->drawn && r->win->WLayer == rp->Layer) break;
    if (r < recs + MAXUNITS && FindTask(NULL) != mainTask) {
        LockLayerRom(rp->Layer);
        oldRectFill(rp, x0, y0, x1, y1, g);
        compMirror(rp, x0, y0, x1, y1, g);
        UnlockLayerRom(rp->Layer);
    } else oldRectFill(rp, x0, y0, x1, y1, g);
    if ((rp->DrawMode & COMPLEMENT) && rp->Layer && x1 - x0 < 64 && y1 - y0 < 64 && FindTask(NULL) != mainTask) {
        /* the app may hold its layer, which our main loop could be waiting for under sem: no wait here; the main
           loop takes the call over at its next frame.
           shortcut: one call kept; a second before that frame replaces it (the latest is the app's new cell) */
        if (AttemptSemaphore(&sem)) { follow(rp->Layer, x0, y0, x1 - x0 + 1, y1 - y0 + 1); ReleaseSemaphore(&sem); }
        else { Disable(); pendX = x0; pendY = y0; pendW = x1 - x0 + 1; pendH = y1 - y0 + 1; pendL = rp->Layer; Enable(); }
        /* EDITORS: the app's own cursor, maybe. The CON handler has 656 bytes of stack here: no arrays, one call;
           the main loop sorts pairs from marked cells (hcGuessPairs) */
        if (cfg.editors && TimerBase && IntuitionBase->ActiveWindow && rp->Layer == IntuitionBase->ActiveWindow->WLayer
            && hcGuessGate(x1 - x0 + 1, y1 - y0 + 1, rp->TxWidth, rp->TxHeight)) {
            struct EClockVal ev;
            ReadEClock(&ev);
            Disable();
            if (guessN < GUESSN) { guessT[guessN] = ev.ev_lo; guessX[guessN] = x0; guessY[guessN] = y0; guessW = x1 - x0 + 1; guessH = y1 - y0 + 1; guessN++; }
            Enable();
        }
    }
    inPatch--;
}

static int conEx(struct Rec *r);
static void newBeginIO(__reg("a1") struct IORequest *io, __reg("a6") struct Device *dev)
{
    struct IOStdReq *s = (struct IOStdReq *)io;
    struct Rec *r;
    inPatch++;
    if (io->io_Command == CMD_WRITE && io->io_Unit && io->io_Unit != (struct Unit *)-1
        && ((struct ConUnit *)io->io_Unit)->cu_Window) {
        ObtainSemaphore(&sem);
        if (s != bgreq) {
            if ((r = find(io->io_Unit, 1))) {
                struct Task *me = FindTask(NULL);
                /* a console's first write: EXCLUDE is asked now, or ours showed until the next sweep (8 frames) */
                if (!r->wt) { r->wt = me; r->ex = (UBYTE)conEx(r); }
                r->wt = me; erase(r); scan(r, (UBYTE *)s->io_Data, (LONG)s->io_Length); r->hold = cfg.on; r->typed = STILLHOLD; if (cfg.still) jt = 0;   /* STILL: next hop starts from the ground */
            }
        }
        oldBeginIO(io, dev);
        if (s != bgreq && (r = find(io->io_Unit, 0)) && r->appOn && !r->ex) {
            struct Window *w = ((struct ConUnit *)r->unit)->cu_Window;
            WORD active = w == IntuitionBase->ActiveWindow;
            /* the write turned the console's own cursor on: hide it now, not a frame later (quick write, no reply) */
            if (r->conShown && !r->pstate) {
                struct IOStdReq q = *s;
                q.io_Command = CMD_WRITE; q.io_Flags = IOF_QUICK; q.io_Data = "\x9b" "0 p"; q.io_Length = 4;
                oldBeginIO((struct IORequest *)&q, dev);
                r->conShown = 0;
            }
            /* Draw again now: before, the cursor stayed erased until the next frame, so held keys and key repeat
               (backspace too) showed it missing on every write and it flickered. A first rainbow on a new screen
               needs RethinkDisplay: the main loop does that */
            if (!r->conShown && (!active || !RBWAIT(w->WScreen))) { noCop = 1; draw(r, active); noCop = 0; }
        }
        ReleaseSemaphore(&sem);
    } else
        oldBeginIO(io, dev);
    inPatch--;
}

/* forget a record whose window is still open (w: its window, NULL for a console without one) */
static void drop(struct Rec *r, struct Window *w)
{
    if (r->rb) rbRemove();   /* the screen may close next: our copper list must go first */
    if (w && w->WScreen == obScr) obRelease();   /* and our pen */
    dropSave(r);
    r->unit = NULL; r->api = 0;
}

static BPTR newClose(__reg("a1") struct IORequest *io, __reg("a6") struct Device *dev)
{
    BPTR seg;
    struct Rec *r;
    inPatch++;
    ObtainSemaphore(&sem);
    if ((r = find(io->io_Unit, 0))) drop(r, ((struct ConUnit *)r->unit)->cu_Window);
    seg = oldClose(io, dev);
    ReleaseSemaphore(&sem);
    inPatch--;
    return seg;
}

/* the escape parser, only as far as cursor visibility needs it */
static void scan(struct Rec *r, UBYTE *p, LONG len)
{
    for (; len < 0 ? *p != 0 : len > 0; p++, len--) {
        UBYTE c = *p;
        if (c == 0x1b) { r->pstate = 1; continue; }
        if (c == 0x9b) goto csi;
        if (r->pstate == 1) {
            if (c == '[') goto csi;
            if (c == 'c') r->appOn = r->conShown = 1;   /* RIS: cursor back on */
            r->pstate = 0;
        } else if (r->pstate == 2) {
            if (c >= '0' && c <= '9') { r->param = r->param * 10 + (c - '0'); r->hasParam = 1; }
            else if (c >= 0x20 && c <= 0x2f) r->inter = c;
            else if (c >= 0x40 && c <= 0x7e) {
                if (c == 'p' && r->inter == ' ') r->appOn = r->conShown = (!r->hasParam || r->param != 0);
                r->pstate = 0;
            } else if (c != ';' && c != '?' && c != '>') r->pstate = 0;
        }
        continue;
csi:
        r->pstate = 2; r->inter = 0; r->param = 0; r->hasParam = 0;
    }
}

static void conWrite(struct Rec *r, char *s, LONG n);
/* COLOR found no close pen: say so in the shell, from the main loop (conWrite needs our own task, not the caller's) */
static void colorWarn(struct Rec *r)
{
    static const char hex[] = "0123456789ABCDEF";
    char m[120], *p = m, *q = "HappyCursor: COLOR #";
    UBYTE *t = fbScr && fbScr->Title ? fbScr->Title : (UBYTE *)"this screen";
    WORD i;
    while (*q) *p++ = *q++;
    for (i = 20; i >= 0; i -= 4) *p++ = hex[(fbRgb >> i) & 15];
    for (q = " has no close pen on "; *q; ) *p++ = *q++;
    for (i = 0; t[i] && i < 40; i++) *p++ = t[i];
    if (fbPen < 0) for (q = ", using the stock cursor pen\n"; *q; ) *p++ = *q++;
    else {
        for (q = ", using pen "; *q; ) *p++ = *q++;
        /* digits by subtraction: a 68000 build links no __divs/__divu */
        WORD n = fbPen, h = 0, d = 0;
        while (n >= 100) { n -= 100; h++; }
        while (n >= 10) { n -= 10; d++; }
        if (h) *p++ = '0' + h;
        if (h || d) *p++ = '0' + d;
        *p++ = '0' + n; *p++ = '\n';
    }
    conWrite(r, m, p - m);
}

static void obRelease(void)
{
    if (obScr && obPen >= 0) ReleasePen(obScr->ViewPort.ColorMap, obPen);
    obScr = NULL; obPen = -1;
}

/* the cursor's pen without RAINBOW. A planar screen takes PEN, an RTG screen COLOR; either one alone serves both.
   COLOR goes through ObtainBestPen: a free pen set to exactly that colour, else a shared pen close to it, else
   (none passes colNear in colnear.h) on a planar screen the pen nearest it that stands out from the background
   (colVisible), else the stock pen below, with one warning per screen and colour. No pen's
   colour is ever changed, so no other UI in that pen is repainted. Neither given: the stock cursor's own pen,
   the background with every plane flipped */
static WORD userPen(struct Screen *scr, WORD bg)
{
    WORD dep = scr->RastPort.BitMap->Depth, n = 1 << (dep > 8 ? 8 : dep);
    WORD rtg = !(GetBitMapAttr(scr->RastPort.BitMap, BMA_FLAGS) & BMF_STANDARD);
    if (cfg.color >= 0 && (!rtg || cfg.rgb < 0)) return cfg.color & (n - 1);
    /* deeper than 8 bits fill() writes RGB, so draw() hands it COLOR itself (Rec.rgb): no pen to take. A true-colour
       uaegfx Workbench's ColorMap has no free pen and none near most colours, so the pen route always fell back to
       the stock cursor (rig 41 RTG, row 916, 2026-12-07) */
    if (cfg.rgb >= 0 && GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) <= 8) {
        if (obScr != scr || obRgb != cfg.rgb) {
            /* default (IMAGE) precision: a free pen is taken and set exactly before a far shared one. Whatever comes
               back is judged by colNear, not by the ROM's tolerance (PRECISION_GUI + FailIfBad gave lime for orange
               on a full 16-pen Workbench); a far pen is released and the fallback below used. -1 is cached in obPen
               like a good pen, so it is not retried every frame */
            struct TagItem tags[] = { { TAG_DONE, 0 } };
            obRelease();
            obPen = (WORD)ObtainBestPenA(scr->ViewPort.ColorMap, ((cfg.rgb >> 16) & 255) * 0x01010101UL,
                                         ((cfg.rgb >> 8) & 255) * 0x01010101UL, (cfg.rgb & 255) * 0x01010101UL, tags);
            if (obPen >= 0 && !colNear((ULONG)cfg.rgb, penRgb(scr->ViewPort.ColorMap, obPen))) {
                ReleasePen(scr->ViewPort.ColorMap, obPen); obPen = -1;
            }
            obScr = scr; obRgb = cfg.rgb; fbPen = -1;
            if (obPen < 0 && !rtg) {
                WORD i;
                for (i = 0; i < n; i++) fbPal[i] = penRgb(scr->ViewPort.ColorMap, i);
                fbPen = (WORD)colVisible((ULONG)cfg.rgb, fbPal[bg & (n - 1)], fbPal, n);
            }
            if (obPen < 0 && (fbScr != scr || fbRgb != cfg.rgb)) { fbScr = scr; fbRgb = cfg.rgb; fbWarn = 1; }
        }
        if (obPen >= 0) return obPen;
        if (fbPen >= 0) return fbPen;
    }
    return (n - 1) ^ bg;
}

/* the colour wheel: WHEEL positions (rbline.h), 0xRRGGBB, 8 bits per gun */
static ULONG rbTab[GRADLEN];   /* GRADIENT: the rainbow as built from the stops */
static WORD rbGrad;            /* rbTab is in use */
static ULONG hue(WORD p)
{
    UWORD f, v, u, r, g, b;
    while (p >= WHEEL) p -= WHEEL;
    if (rbGrad) return rbTab[p];
    f = p & 31; v = f * 8 + (f >> 2); u = 255 - v;   /* 0..255 exactly */
    switch (p >> 5) {
    case 0: r = 255; g = v; b = 0; break;
    case 1: r = u; g = 255; b = 0; break;
    case 2: r = 0; g = 255; b = v; break;
    case 3: r = 0; g = u; b = 255; break;
    case 4: r = v; g = 0; b = 255; break;
    default: r = 255; g = 0; b = u; break;
    }
    return ((ULONG)r << 16) | ((ULONG)g << 8) | b;
}

#include "copgeo.h"

/* a rainbow pen on this native screen, or -1 (RTG of 8 bits or without cybergraphics.library, deeper than 5
   planes with no free pen). An RTG screen deeper than 8 bits with cybergraphics.library takes the plain cursor
   pen (userPen) and rbRtg: there is no copper, fill() paints the cursor's rows in the wheel's colours.
   8-bit RTG stays plain: ObtainBestPen bands would hold up to a band's height of shared pens for a coarse look.
   A free pen is taken for us alone. With none free (a stock 4-colour Workbench has none) the cursor keeps the
   pen a full complement of the cell background gives, and the copper list puts that pen's colour back below
   the cursor's columns on the same line (rbCopper), so the backdrop in that pen keeps its colour */
static WORD rbAcquire(struct Screen *scr, WORD bg)
{
    WORD p, n = 1 << scr->RastPort.BitMap->Depth;
    if (rbScr == scr && rbExcl) return rbPen;
    if (rbScr == scr && rbRtg) return userPen(scr, bg);
    if (rbScr != scr) {
        rbRemove();
        if (!(GetBitMapAttr(scr->RastPort.BitMap, BMA_FLAGS) & BMF_STANDARD)) {   /* RTG */
            if (GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) <= 8 || !CyberGfxBase) { rbNo = scr; return -1; }
            rbNo = NULL; rbScr = scr; rbRtg = 1;
            return userPen(scr, bg);
        }
        /* pens 1-31: plain COLORxx registers, no AGA bank switch. From 31 down the first pen taken was
           beyond a 16-colour screen and no rainbow ever showed (rig 16, 2026-11-26) */
        for (p = (n > 32 ? 32 : n) - 1; p >= 1; p--)
            if (ObtainPen(scr->ViewPort.ColorMap, p, 0, 0, 0, PEN_EXCLUSIVE) == p) break;
        if (p < 1 && n > 32) { rbNo = scr; return -1; }
        rbNo = NULL; rbScr = scr; rbExcl = p >= 1; rbPen = p;
        rbBc3 = isAGA() ? bplcon3(&scr->ViewPort) : 0;
    }
    if (!rbExcl && rbPen != ((n - 1) ^ bg)) { rbPen = (n - 1) ^ bg; rbY0 = -1; }   /* new pen: new list */
    return rbPen;
}

/* rebuild the copper list for screen lines y0..y1, one full colour wheel top to bottom.
   Our own pen: CWAIT the line, CMOVE the colour; AGA 24 bits (high nibbles with LOCT=0, low with LOCT=1, the
   screen's other BPLCON3 bits kept, restored after the last line).
   The screen's pen: CWAIT the line at the cursor's column, CMOVE the colour, CMOVE the screen's colour back.
   A copper move takes 8 lores pixels and a wait lands on a 4 lores pixel grid, so each colour move is on for 16
   hires pixels, 12 bits: the 24-bit pair would land after the cursor. One move only covers an 8 pixel cursor at
   a single grid position: LEAD 12 began 1 pixel left of the right spot and LEAD 0 began 1 grid step right of
   it, so no rainbow showed at any swept LEAD (rig 21, 2026-11-26). rbPad is therefore 1 move more than the
   cursor's width needs: the colour is on for 32 hires pixels and any grid position within 8 pixels fits.
   AGA then puts the screen colour's low nibbles back (LOCT=1), 3 moves = 48 hires pixels later.
   The wait rounds up (rbWaitH), so no pixel left of the cursor changes colour.
   shortcut: other pixels in that pen up to 2 cells right of the cursor are rainbow, and up to 6 cells further
   right show the 12-bit screen colour; a wait on the hires grid would need a copper per-pixel trick, not worth it. */
#define RBMAX 512   /* entries of one shared fragment: a cursor band plus its hop height, 2 per row on the screen's pen */
static struct PcpEnt rbEnt[RBMAX];
static void rbCopper(WORD y0, WORD y1)
{
    struct UCopList *ucl, *old = rbList;
    struct ViewPort *vp = &rbScr->ViewPort;
    WORD y, i, n = y1 - y0 + 1, p = rbShift, acc = 0, lace = (vp->Modes & LACE) ? 1 : 0, aga = isAGA();
    UWORD *reg = (UWORD *)(0xdff180 + 2 * rbPen), *bc3 = (UWORD *)0xdff106, sHi = 0, sLo = 0;
    for (i = 0; i < rbOff; i++) for (acc += WHEEL; acc >= n; acc -= n) p++;   /* start rbOff lines into the wheel */
    if (!rbExcl) {
        ULONG t[3];
        GetRGB32(vp->ColorMap, rbPen, 1, t);
        sHi = (UWORD)(((t[0] >> 20) & 0xf00) | ((t[1] >> 24) & 0xf0) | (t[2] >> 28));
        sLo = (UWORD)(((t[0] >> 16) & 0xf00) | ((t[1] >> 20) & 0xf0) | ((t[2] >> 24) & 0xf));
    }
    /* the shared list (UCopShare, piccopper.c), so a Super Type picture or rainbow on this screen keeps its colours.
       Our own pen: one line-wide entry per row (h 0), AGA low nibbles as lo. The screen's pen: per field line an
       entry at the cursor's column and our own put-back rbPad + 1 moves later (4 colour clocks each, the own list's
       move timing), 12-bit as the own list (a LOCT pair there would land after the cursor). The put-back is
       PCP_REST: the merge writes the line's h 0 colour there (Super Type's rainbow on this pen, else the 24-bit
       stock), not stock over another client's colour (G6).
       A scroll step or hop changes values only: pcpSet pokes them in place (PCP_LIGHT), no RethinkDisplay per step.
       No slot (full, another ViewPort or version): our own list as before */
    if (!rbList && (rbSlot >= 0 || (rbSlot = pcpOpen(vp)) >= 0)) {
        UWORD hi = 0, lo = 0, r = (UWORD)(0x180 + 2 * rbPen), pb = (UWORD)(rbH + 4 * (rbPad + 1));
        WORD k = 0;
#define RBENT(L, H, V, O) do { if (k < RBMAX) { rbEnt[k].line = (L); rbEnt[k].h = (H); rbEnt[k].reg = r; \
    rbEnt[k].val = (V); rbEnt[k].lo = (O); k++; } } while (0)
        for (y = y0; y <= y1; y++) {
            ULONG c = hue(p);
            for (acc += WHEEL; acc >= n; acc -= n) p++;
            /* interlace: rows y and y + 1 share a field line and carry one colour (the odd row too: the merge would
               put the base there); an odd first row also covers the even row above, as y & ~lace below */
            if (!lace || !(y & 1) || y == y0) {
                hi = (UWORD)(((c >> 12) & 0xf00) | ((c >> 8) & 0xf0) | ((c >> 4) & 0xf));
                lo = aga ? (UWORD)(PCP_LO | ((c >> 8) & 0xf00) | ((c >> 4) & 0xf0) | (c & 0xf)) : 0;
            }
            if (!rbExcl) {   /* at h > 0 the even row only: a second wait at a passed column runs late */
                if ((lace && (y & 1) && y != y0) || rbH > 0xe2) continue;
                RBENT(y & ~lace, rbH, hi, 0);
                if (pb <= 0xe2) RBENT(y & ~lace, pb, 0, PCP_REST);   /* else the base, next line */
                continue;
            }
            if (y == y0 && lace && (y & 1)) RBENT(y - 1, 0, hi, lo);
            RBENT(y, 0, hi, lo);
        }
#undef RBENT
        rbY0 = y0; rbY1 = y1;
        if (rbOpen) ReleaseSemaphore(&sem);   /* a new list sleeps in RethinkDisplay: as below */
        pcpSet(rbSlot, rbEnt, k);   /* PCP_FAIL (a foreign UCopIns) or PCP_NOMEM: not installed, the next step tries again */
        if (rbOpen) while (!AttemptSemaphore(&sem)) WaitTOF();
        return;
    }
    if (!old) {
        /* no slot, but a registry on this ViewPort (full) or of another version (its layout past version unknown)
           owns UCopIns: our own list over it would hide every client's colour. Yield as on PCP_FAIL; rbY0 stays
           -1, so the next draw tries pcpOpen again. The own list is only for a ViewPort without a registry */
        struct UCopShare *s;
        WORD yield;
        Forbid();
        yield = (s = (struct UCopShare *)FindPort(PCP_PORT)) && (s->version != PCP_VERSION || s->vp == vp);
        Permit();
        if (yield) return;
    }
    if (!(ucl = AllocMem(sizeof(*ucl), MEMF_PUBLIC | MEMF_CLEAR))) return;
    UCopperListInit(ucl, (6 + rbPad) * n + 4);
    for (y = y0; y <= y1; y++) {
        ULONG c = hue(p);
        UWORD hi = (UWORD)(((c >> 12) & 0xf00) | ((c >> 8) & 0xf0) | ((c >> 4) & 0xf));
        for (acc += WHEEL; acc >= n; acc -= n) p++;   /* p = shift + WHEEL (y - y0) / n, no divide */
        /* interlace: a wait line is a screen row and graphics puts it in both fields, so one set of waits per
           field line (rows y and y + 1); y >> 1 put the rainbow at half the cursor's height, off the cursor */
        if (lace && (y & 1) && y != y0) continue;
        if (!rbExcl) {
            CWAIT(ucl, y & ~lace, rbH);
            for (i = 0; i <= rbPad; i++) CMOVE(ucl, *reg, hi);
            CMOVE(ucl, *reg, sHi);
            if (aga) {
                CMOVE(ucl, *bc3, rbBc3 | 0x200);
                CMOVE(ucl, *reg, sLo);
                CMOVE(ucl, *bc3, rbBc3);
            }
            continue;
        }
        CWAIT(ucl, y & ~lace, 0);
        if (aga) {
            UWORD lo = (UWORD)(((c >> 8) & 0xf00) | ((c >> 4) & 0xf0) | (c & 0xf));
            CMOVE(ucl, *bc3, rbBc3);
            CMOVE(ucl, *reg, hi);
            CMOVE(ucl, *bc3, rbBc3 | 0x200);
            CMOVE(ucl, *reg, lo);
        } else
            CMOVE(ucl, *reg, hi);
    }
    if (aga) CMOVE(ucl, *bc3, rbBc3);
    CEND(ucl);
    Forbid(); vp->UCopIns = ucl; Permit();
    rbList = ucl; rbY0 = y0; rbY1 = y1;
    /* RethinkDisplay sleeps until the next frame. The scroll step runs it on every tick, so sem was held, asleep,
       about half of all time: an app's cursor fill (CygnusEd's "on", a string gadget's) then found sem taken, ours
       stayed erased until the next tick and was gone for 1 to 2 frames on most keys ("it flickers one frame every
       time i press a key", owner, AGA rig 32, 2026-12-02; per-frame bitmap samples: gone 2 to 3 frames on 4 of 4
       keys before, none on 3 of 4 after), and a console write waited out the sleep. No record is in use at the
       scroll step: sem is free while the display is remade */
    if (rbOpen) ReleaseSemaphore(&sem);
    RethinkDisplay();
    if (rbOpen) while (!AttemptSemaphore(&sem)) WaitTOF();   /* never queued for sem: see run() */
    if (old) { FreeCopList(old->FirstCopList); FreeMem(old, sizeof(*old)); }
}

/* JUMP: the lift (pixels up) and squash (pixels taken off the top) at hop phase jt.
   The first 3/4 of a hop is in the air, 4h*s*(1-s) with s in 16 steps; the next 1/8 squashes. */
static void hopShape(WORD *lift, WORD *squash)
{
    WORD air = cfg.hop - (cfg.hop >> 2), u = jt, k = 0, n;
    *lift = *squash = 0;
    if (u < air) {
        for (n = u << 4; n >= air; n -= air) k++;   /* k = 16 u / air, no divide on a 68000 */
        *lift = (cfg.height * k * (16 - k)) >> 6;
    } else if (u < air + (cfg.hop >> 3) + 1) *squash = 1;
}

/* Intuition draws its own cursor in the active string gadget and has no switch for it: paint the character under
   it the way Intuition draws an uncovered one, so fill() saves (and erase() puts back) the clean cell */
static void sgClean(struct Rec *r)
{
    struct RastPort rp = *r->win->RPort;
    SetFont(&rp, sg.font);
    SetSoftStyle(&rp, 0, 0xff);
    rp.Mask = 0xff;
    SetABPenDrMd(&rp, r->bg, r->bg, JAM2);
    RectFill(&rp, r->gx, r->gy, r->gx + r->gw - 1, r->gy + r->gh - 1);   /* the end cell is wider than its space */
    SetAPen(&rp, r->fg);
    Move(&rp, r->gx, r->gy + sg.font->tf_Baseline);
    Text(&rp, (STRPTR)&sg.c, 1);
}

/* draw the cursor where it belongs now; a drawn cursor whose shape changed is erased first */
static void draw(struct Rec *r, int active)
{
    struct Window *w;
    WORD x, y, wd = cfg.width, pen, x0, y0, x1, y1, lift = 0, sq = 0, rb = 0, lx0, ly0, lx1, ly1;
    LONG rgb = -1;
    if (!r->api) {   /* a console: its cell from the ConUnit now; an API record holds the cell last reported */
        struct ConUnit *cu = (struct ConUnit *)r->unit;
        /* cu_XCP/cu_YCP give the stock cursor's cell on the ROM console (rigtest 'block matches stock cursor').
           cu_XCCP/cu_YCCP read 0,0 on UP-Term's console.device with its cursor hidden; not measured on the ROM's */
        r->win = cu->cu_Window; r->gw = cu->cu_XRSize; r->gh = cu->cu_YRSize; r->bg = cu->cu_BgPen; r->fg = cu->cu_FgPen;
        r->gx = cu->cu_XROrigin + cu->cu_XCP * cu->cu_XRSize; r->gy = cu->cu_YROrigin + cu->cu_YCP * cu->cu_YRSize;
    }
    w = r->win; x = r->gx; y = r->gy;
    if (r->owner == &sgOwner) { lx0 = sg.x0; ly0 = sg.y0; lx1 = sg.x1; ly1 = sg.y1; }   /* a hop stays inside the gadget, off its bevel */
    else { lx0 = w->BorderLeft; ly0 = r->ty > w->BorderTop ? r->ty : w->BorderTop; lx1 = w->Width - w->BorderRight - 1; ly1 = w->Height - w->BorderBottom - 1; }
    x0 = x; y0 = y; x1 = x + r->gw - 1; y1 = y + r->gh - 1;
    if (cfg.style == LINE && wd < r->gw) x1 = x + wd - 1;
    if (cfg.style == UNDERLINE && wd < r->gh) y0 = y1 - wd + 1;
    if (cfg.jump && active && (!cfg.still || !r->typed)) hopShape(&lift, &sq);   /* TYPING=STILL: on the ground until STILLHOLD ticks after the last write */
    if (cfg.rainbow && active && rbPic != w->WScreen && (pen = rbAcquire(w->WScreen, r->bg)) >= 0) {
        /* the band is the cursor's whole travel; its bars scroll up and down in it (BARS=SCROLL) or ride with the hop (BARS=JUMP) */
        struct ViewPort *vp = &w->WScreen->ViewPort;
        WORD hs = (vp->Modes & SUPERHIRES) ? 2 : (vp->Modes & HIRES) ? 1 : 0;
        WORD by0 = y0 - (cfg.jump ? cfg.height : 0), by1 = y1, h = rbWaitH(diwLeft(vp), w->LeftEdge + x0, hs, cfg.lead);
        WORD pad = 1 + ((((x1 - x0 + 1) >> hs) + 3) >> 3);   /* 1 spare move: see rbCopper */
        WORD off = cfg.bars == BARS_JUMP ? lift : rbOff;   /* BARS=JUMP: the bars ride up with the cursor */
        if (by0 < ly0) by0 = ly0;
        if (by1 > ly1) by1 = ly1;
        by0 += w->TopEdge; by1 += w->TopEdge;
        if (by0 < 0) by0 = 0;
        rb = 1;
        if (rbRtg) { rbY0 = by0; rbY1 = by1; rbOff = off; }   /* no copper: fill() paints the rows in this band */
        else if (by0 <= by1 && (by0 != rbY0 || by1 != rbY1 || h != rbH || pad != rbPad || off != rbOff)) {
            /* A list that exists is never remade here: the cell's values are kept and the main loop remakes it
               at the end of its tick, with sem free (rbOpen). Remade here, under sem, the display's remake slept
               a frame on every move, an app's next cursor fill found sem taken and ours was gone for 2 frames
               ("i can still make it flicker by smashing two alternating buttons", owner, AGA rig 32, 2026-12-02).
               The cursor shows meanwhile. The first list is made here, by the main task only (small caller
               stacks in the patches) */
            if (RBHAVE) { rbH = h; rbPad = pad; rbOff = off; rbY0 = by0; rbY1 = by1; rbStale = 1; }
            else if (noCop) rbStale = 1;
            else { rbH = h; rbPad = pad; rbOff = off; rbCopper(by0, by1); }
        }
    } else {
        pen = userPen(w->WScreen, r->bg);
        if (cfg.rgb >= 0 && GetBitMapAttr(w->WScreen->RastPort.BitMap, BMA_DEPTH) > 8) rgb = cfg.rgb;
    }
    if (sq) {   /* landing: flatter and wider */
        if (y1 - y0 >= 3) y0 += (y1 - y0 + 1) >> 2;
        x0--; x1++;
    }
    y0 -= lift; y1 -= lift;
    if (x0 < lx0) x0 = lx0;
    if (y0 < ly0) y0 = ly0;
    if (x1 > lx1) x1 = lx1;
    if (y1 > ly1) y1 = ly1;
    /* clipped away whole (a hop above the window's or gadget's top): erased, but a live cell over an app's own
       cursor keeps its mask, or that cursor would show */
    if (r->off && !r->live) x1 = x0 - 1;   /* a pen cell's blink off phase: the mask alone (fill) */
    if ((x0 > x1 || y0 > y1) && !(r->api && r->own)) { erase(r); return; }
    if (r->drawn && r->live && r->cy == y && r->pen == pen && r->rgb == rgb && r->rb == rb) {
        /* a live cell in the same cell and colours: every frame is drawn in place, whatever the mode moved (a hop,
           a squash), and checked: where the app drew (its own cursor, text, a scroll) the cursor is put back, and
           what a scroll carried off is taken away. A still frame sweeps the window's rows and columns only when the
           app drew; a moving one every frame, as the erase before it did */
        WORD ox0 = r->x0, oy0 = r->y0, ox1 = r->x1, oy1 = r->y1;
        int same = ox0 == x0 && oy0 == y0 && ox1 == x1 && oy1 == y1;
        r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1;
        if (liveFrame(r, ox0, oy0, ox1, oy1, !same) && same) liveFrame(r, ox0, oy0, ox1, oy1, 1);
        /* The app's own cursor was under ours and has left the cell: ours goes too, until the cell's next
           report or the app's cursor is back. A script reports a move some frames late (HappyCED.rexx polls);
           staying drawn meanwhile showed as a tail chasing the app's cursor (owner, rig 32, 2026-12-02) */
        if (r->appCur && !liveComp) { liveErase(r); r->drawn = 0; r->away = 1; r->ax = r->gx; r->ay = r->gy; }
        return;
    }
    /* RTG rainbow: a scroll step (rbStale) repaints the cell, the colours are in its pixels */
    if (r->drawn && r->x0 == x0 && r->y0 == y0 && r->x1 == x1 && r->y1 == y1 && r->pen == pen && r->rgb == rgb && r->rb == rb
        && !(rb && rbRtg && rbStale)) return;
    if (r->away) {
        if (r->ax == r->gx && r->ay == r->gy && !liveRect(r, x, y, x + r->gw - 1, y + r->gh - 1, 2, 0)) return;
        r->away = 0;
    }
    /* an API cell's app draws its own cursor from its own task: the layer lock keeps its complement out of the
       read, change, write of erase and fill. Without it a toggle between them was lost: a block left behind */
    if (r->api) LockLayerRom(w->WLayer);
    /* a swallowed cell: the app's task turned its cursor off (it is drawing: nothing of ours until its "on") or
       moved it since the cell was read above */
    if (r->cap && (!r->capOn || r->gx != x || r->gy != y)) {
        if (!r->capOn) erase(r);
        UnlockLayerRom(w->WLayer);
        return;
    }
    erase(r);
    r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1; r->pen = pen; r->rgb = rgb; r->rb = rb; r->cy = y;
    r->winW = w->Width; r->winH = w->Height;
    if (r->owner == &sgOwner) sgClean(r);
    r->drawn = (UBYTE)fill(r);
    if (r->api) UnlockLayerRom(w->WLayer);
}

static void conWrite(struct Rec *r, char *s, LONG n)
{
    bgreq->io_Unit = r->unit; bgreq->io_Command = CMD_WRITE;
    bgreq->io_Data = s; bgreq->io_Length = n;
    DoIO((struct IORequest *)bgreq);
}

/* the address in a JMP vector of the library jump table */
static APTR vec(struct Device *d, LONG off) { return *(APTR *)((UBYTE *)d + off + 2); }

/* consoles that were open before the patch went in: without this a shell got no cursor of ours until its
   next write (rigtest 1/14, 2026-11-26). Every process names its console handler; ACTION_DISK_INFO answers
   with the handler's console IORequest in id_InUse; ACTION_UNDISK_INFO lets the window close again.
   Asked: processes named CON or RAW, and the KingCON devices of the DOS list by name (KCON: was missed, SW-4b).
   shortcut: another console handler (ViNCEd...) gets no cursor until its next write; an AUTO console that never
   opened may open (KingCON's too); add its handler file name to hcKingCon's test if seen */
/* Returns the device to patch. A second device with the name console.device can exist: on rig 16 OpenDevice
   gave 1010C2C8 and the Shell window used 1000C970, so the patch on our own open saw no write at all
   (2026-11-26). The device that a real console window uses is the one that counts; ours is the fallback. */
static struct Device *learn(struct Device *con, WORD record)
{
    struct Device *real = NULL;
    struct MsgPort *ports[MAXUNITS];
    struct List *lists[2];
    struct InfoData *id = AllocMem(sizeof(*id), MEMF_PUBLIC | MEMF_CLEAR);   /* AllocMem: aligned for the BPTR */
    struct Node *n;
    WORD cnt = 0, i, k, nk = 0;
    char kc[4][32];
    struct DosList *dl;
    if (!id) return con;
    dl = LockDosList(LDF_DEVICES | LDF_READ);   /* before Forbid: it may wait on the DOS list's semaphore */
    while (nk < 4 && (dl = NextDosEntry(dl, LDF_DEVICES))) {
        UBYTE *h = BADDR(((struct DeviceNode *)dl)->dn_Handler), *nm = BADDR(dl->dol_Name);
        if (h && nm && nm[0] && nm[0] < 32 && hcKingCon(h + 1, h[0])) {
            CopyMem(nm + 1, kc[nk], nm[0]); kc[nk++][nm[0]] = 0;
        }
    }
    UnLockDosList(LDF_DEVICES | LDF_READ);
    lists[0] = &SysBase->TaskReady; lists[1] = &SysBase->TaskWait;
    /* Only live console handlers are asked (hcConName): the port of a process by that name, taken from the task lists, not
       from pr_ConsoleTask. A PTY or vsh handler never answered ACTION_DISK_INFO and the DoPkt waited for ever
       (rig 21, 2026-11-27: three RAM:HappyCursor runs stuck before CreateNewProc, shell never back to its prompt);
       a stale pr_ConsoleTask would get a packet put into freed memory. */
    Forbid();
    for (k = 0; k < 2; k++)
        for (n = lists[k]->lh_Head; n->ln_Succ; n = n->ln_Succ) {
            UBYTE *nm = (UBYTE *)n->ln_Name;
            if (n->ln_Type == NT_PROCESS && nm && hcConName((char *)nm, kc, nk) && cnt < MAXUNITS)
                ports[cnt++] = &((struct Process *)n)->pr_MsgPort;
        }
    Permit();
    for (i = 0; i < cnt; i++) {
        struct IOStdReq *io;
        id->id_InUse = 0;
        if (!DoPkt(ports[i], ACTION_DISK_INFO, MKBADDR(id), 0, 0, 0, 0)) continue;
        io = (struct IOStdReq *)id->id_InUse;
        /* another handler type answers with its own data here: only a real console.device request counts */
        if (io && !((ULONG)io & 1) && TypeOfMem(io) && io->io_Device && TypeOfMem(io->io_Device) && io->io_Unit
            && io->io_Unit != (struct Unit *)-1 && ((struct ConUnit *)io->io_Unit)->cu_Window) {
            UBYTE *a = io->io_Device->dd_Library.lib_Node.ln_Name, *b = con->dd_Library.lib_Node.ln_Name;
            while (a && *a && *a == *b) a++, b++;
            if (a && *a == *b && (!real || real == io->io_Device)) {
                real = io->io_Device;
                if (record) {
                    ObtainSemaphore(&sem);
                    find(io->io_Unit, 1);
                    ReleaseSemaphore(&sem);
                }
            }
        }
        DoPkt(ports[i], ACTION_UNDISK_INFO, 0, 0, 0, 0, 0);
    }
    FreeMem(id, sizeof(*id));
    return real ? real : con;
}

/* The ROM's console.device lives in Kickstart: its name string is in no MemHeader (a MAPROM copy keeps that out of
   the list too). UP-Term's console.device is in RAM, and on it this tool draws at cell 0,0 in the wrong colour
   (rig 16, 2026-11-26), so the tool patches only the ROM one.
   shortcut: a newer console.device loaded into RAM with LoadModule is refused as well; allow it by version if asked
   shortcut: UP-Term's CON: handler over the ROM device (UPConsole CON ON, DEVICE OFF) is not seen; test the
   handler of the window's console task if that mix must be refused too */
static LONG romConsole(void)
{
    struct MsgPort *mp = CreateMsgPort();
    struct IOStdReq *io = mp ? (struct IOStdReq *)CreateIORequest(mp, sizeof(struct IOStdReq)) : NULL;
    LONG rom = 1;   /* cannot tell: let run() try, as before */
    if (io && !OpenDevice("console.device", (ULONG)-1, (struct IORequest *)io, 0)) {
        /* the listed device first: UP-Term's CON: handler answers DISK_INFO with a ROM unit on its window (cursor
           off, the handler draws), so learn() alone called a UP-Term console the ROM's (rig 17, 2026-11-26) */
        rom = !TypeOfMem(io->io_Device->dd_Library.lib_Node.ln_Name)
              && !TypeOfMem(learn(io->io_Device, 0)->dd_Library.lib_Node.ln_Name);
        CloseDevice((struct IORequest *)io);
    }
    if (io) DeleteIORequest((struct IORequest *)io);
    if (mp) DeleteMsgPort(mp);
    return rom;
}

/* w (if not NULL) is an open window, s (if not NULL) an open screen: the API's pointers come from other tasks.
   shortcut: a window that closes between this check and our draw in the same frame is not covered (no lock is
   held across the draw); an app that sends HC_GONE before CloseWindow never meets it */
static int alive(struct Window *w, struct Screen *s)
{
    struct Screen *sc;
    struct Window *x;
    int ok = 0;
    ULONG lk = LockIBase(0);
    for (sc = IntuitionBase->FirstScreen; sc && !ok; sc = sc->NextScreen) {
        if (sc == s) ok = 1;
        if (w) for (x = sc->FirstWindow; x; x = x->NextWindow) if (x == w) { ok = 1; break; }
    }
    UnlockIBase(lk);
    return ok;
}

/* API records whose window closed without HC_GONE: their pixels went with the window, so nothing is erased */
static void apiPrune(void)
{
    struct Rec *r;
    for (r = recs; r < recs + MAXUNITS; r++) {
        if (!r->unit || !r->api || alive(r->win, NULL)) continue;
        if (r->rb) {
            if (alive(NULL, rbScr)) rbRemove();
            else {   /* CloseScreen freed them; pcpDrop frees the slot without touching the ViewPort or list */
                if (rbSlot >= 0) pcpDrop(rbSlot);
                rbScr = NULL; rbList = NULL; rbSlot = -1; rbPen = -1; rbY0 = -1; rbExcl = 0; rbRtg = 0;
            }
        }
        if (obScr && !alive(NULL, obScr)) { obScr = NULL; obPen = -1; }
        if (fbScr && !alive(NULL, fbScr)) { fbScr = NULL; fbWarn = 0; }   /* gone before the warning: no title to name */
        r->drawn = 0; r->cap = 0; r->capOn = 0;
        dropSave(r);
        r->unit = NULL; r->api = 0;
    }
}

/* EXCLUDE: is task t named in the list, by its task name or, a CLI process, by the command it runs? (under Forbid) */
static int taskEx(struct Task *t)
{
    struct CommandLineInterface *cli;
    UBYTE *s;
    if (!t) return 0;
    if (hcExcluded(cfg.excl, (const char *)t->tc_Node.ln_Name, -1)) return 1;
    if (t->tc_Node.ln_Type != NT_PROCESS || !(cli = BADDR(((struct Process *)t)->pr_CLI)) || !cli->cli_Module
        || !(s = BADDR(cli->cli_CommandName))) return 0;   /* no module: back at the prompt, the name is the last command's */
    return hcExcluded(cfg.excl, (const char *)s + 1, s[0]);
}

/* EXCLUDE: the program a window belongs to is the task its IDCMP port signals */
static int winEx(struct Window *w)
{
    int e = 0;
    if (!cfg.excl[0]) return 0;
    Forbid();
    if (w->UserPort && (w->UserPort->mp_Flags & PF_ACTION) == PA_SIGNAL) e = taskEx((struct Task *)w->UserPort->mp_SigTask);
    Permit();
    return e;
}

/* EXCLUDE for a console: the window's own task, the task that writes to it, or a CLI process that writes to it
   or has the writing handler as its console (a Shell, and the command it runs) */
static int conEx(struct Rec *r)
{
    struct Window *w = ((struct ConUnit *)r->unit)->cu_Window;
    struct Process *p;
    LONG i, n;
    int e = 0;
    if (!cfg.excl[0]) return 0;
    if (w && winEx(w)) return 1;
    Forbid();
    for (n = MaxCli(), i = 1; i <= n && !e; i++)
        if ((p = FindCliProc(i)) && ((struct Task *)p == r->wt
            || (p->pr_ConsoleTask && r->wt && ((struct MsgPort *)p->pr_ConsoleTask)->mp_SigTask == r->wt)))
            e = taskEx((struct Task *)p);
    Permit();
    return e;
}

/* one HC_SHOW / HC_HIDE / HC_GONE on window w (checked open). SHOW only stores the cell: the frame loop right
   after draws it, as for a console. HIDE erases now, so the app may draw once the reply is back */
static LONG apiDo(const struct HappyCursorMsg *x, struct Window *w, struct MsgPort *o)
{
    /* API=OFF or an excluded program: its record goes, the client hears HCERR_OFF (string gadgets: sgPoll asks) */
    int off = x->hm_Type == HC_SHOW && o != &sgOwner && o != &edOwner && (winEx(w) || (o == &guessOwner ? !cfg.editors : !cfg.api));
    struct Rec *r = apiFind(w, o, x->hm_Type == HC_SHOW && !off);
    WORD bg, fg;
    if (off) {
        if (r) { erase(r); capLeave(r); drop(r, w); }
        return HCERR_OFF;
    }
    if (x->hm_Type == HC_SHOW) {
        LONG e = hcCheckCell(x->hm_X, x->hm_Y, x->hm_Width, x->hm_Height, w->Width, w->Height);
        if (e) return e;
        if (x->hm_BgPen < -1 || x->hm_BgPen > 255 || x->hm_FgPen < -1 || x->hm_FgPen > 255) return HCERR_SIZE;
        if (!r) return HCERR_FULL;
        bg = x->hm_BgPen < 0 ? (WORD)w->RPort->BgPen : x->hm_BgPen;
        fg = x->hm_FgPen < 0 ? (WORD)w->RPort->FgPen : x->hm_FgPen;
        /* a report of a cell without the app's own cursor while ours lies on it is stale: the script read the
           position before the app moved on, and follow() has moved ours since. A K2 report (edOwner) comes from the
           app's own draw this frame, so it is never stale */
        if (o != &edOwner && r->drawn && r->live && r->appCur && r->gw == x->hm_Width && r->gh == x->hm_Height && r->bg == bg && r->fg == fg
            && (r->gx != x->hm_X || r->gy != x->hm_Y)
            && !liveRect(r, x->hm_X, x->hm_Y, x->hm_X + x->hm_Width - 1, x->hm_Y + x->hm_Height - 1, 2, 0)) return HCERR_OK;
        if (r->cap) {
            /* a swallowed cursor: the app's own fills place ours; the polled position is older than they are */
            /* a K2 report of a new cell is the app's cursor drawn by a blit (TextEditor line redraw), not a fill */
            if (r->gw == x->hm_Width && r->gh == x->hm_Height && r->bg == bg && r->fg == fg
                && (o != &edOwner || (r->gx == x->hm_X && r->gy == x->hm_Y))) { r->appOn = 1; return HCERR_OK; }
            capLeave(r);
        }
        if (r->drawn && (r->gx != x->hm_X || r->gy != x->hm_Y || r->gw != x->hm_Width || r->gh != x->hm_Height
                         || r->bg != bg || r->fg != fg)) erase(r);
        /* moved: shown solid, as after a keypress. sgPoll reports every frame: for it only a new cell counts, or its
           blink-off phase lasted one frame (the gadget cursor never blinked, rig 32, 2026-12-02) */
        if (!r->drawn && (o != &sgOwner || r->gx != x->hm_X || r->gy != x->hm_Y)) { r->hold = cfg.on; r->typed = STILLHOLD; }
        r->gx = x->hm_X; r->gy = x->hm_Y; r->gw = x->hm_Width; r->gh = x->hm_Height; r->bg = bg; r->fg = fg;
        r->appOn = 1;
    } else if (r && (x->hm_Type != HC_HIDE || hcHideMine(x, r->gx, r->gy, r->gw, r->gh))) {
        erase(r);
        capLeave(r);
        if (x->hm_Type == HC_HIDE) r->appOn = 0;
        else drop(r, w);
    }
    return HCERR_OK;
}

/* API or EXCLUDE may have changed, or a Shell runs another command: consoles get their flag, API records of a
   program now refused go (the window is open: apiPrune ran). EDITORS guesses go on EDITORS or EXCLUDE, never API */
static void exSweep(void)
{
    struct Rec *r;
    struct HappyCursorMsg m;
    m.hm_Type = HC_GONE;
    for (r = recs; r < recs + MAXUNITS; r++) {
        if (!r->unit) continue;
        if (!r->api) r->ex = (UBYTE)conEx(r);
        else if (r->owner == &guessOwner || r->owner == &edOwner ? !cfg.editors || winEx(r->win) : r->owner != &sgOwner && (!cfg.api || winEx(r->win)))
            apiDo(&m, r->win, r->owner);
    }
}

/* a message on our port: our binary HappyCursorMsg, an ARexx command, or anything else (replied untouched).
   An ARexx script is bound to its reply port's record: the first window it names stays its window */
static void apiMsg(struct Message *mn)
{
    struct HappyCursorMsg *m = (struct HappyCursorMsg *)mn, x;
    struct RexxMsg *rx = (struct RexxMsg *)mn;
    struct Window *w;
    struct Rec *b;
    LONG e;
    if (mn->mn_Length >= sizeof(*m) && m->hm_Magic == HC_MAGIC) {
        if (!(e = hcCheckHead(m))) e = alive(m->hm_Window, NULL) ? apiDo(m, m->hm_Window, NULL) : HCERR_WINDOW;
        m->hm_Result = e;
    } else if (hcIsRexx(mn->mn_Node.ln_Name) && (rx->rm_Action & RXCODEMASK) == RXCOMM) {
        if (!(e = hcParseRexx((const char *)rx->rm_Args[0], &x))) {
            b = apiFind(NULL, mn->mn_ReplyPort, 0);
            w = b ? b->win : x.hm_Window == HC_ACTIVE ? IntuitionBase->ActiveWindow : x.hm_Window;
            if (!w || !alive(w, NULL)) e = HCERR_WINDOW;
            else {
                WORD ty = 0;
                if (x.hm_Type == HCX_CELL) {   /* character cell of the RastPort's font, from the inner top left */
                    WORD cw = (WORD)w->RPort->TxWidth, ch = (WORD)w->RPort->TxHeight;
                    x.hm_X = w->BorderLeft + x.hm_Width + x.hm_X * cw; x.hm_Y = w->BorderTop + x.hm_Height + x.hm_Y * ch;
                    ty = w->BorderTop + x.hm_Height;   /* before hm_Height becomes the cell height */
                    x.hm_Width = cw; x.hm_Height = ch; x.hm_Type = HC_SHOW;
                }
                e = apiDo(&x, w, mn->mn_ReplyPort);
                if (!e && x.hm_Type == HC_SHOW && (b = apiFind(w, mn->mn_ReplyPort, 0))) b->ty = ty;
            }
        }
        rx->rm_Result1 = e ? 10 : 0; rx->rm_Result2 = 0;
    }
    if (mn->mn_ReplyPort) ReplyMsg(mn);
}

/* g is the active (GFLG_SELECTED) string gadget: 1 old style (StringInfo, GadTools STRING_KIND / INTEGER_KIND,
   requesters), 2 BOOPSI strgclass or a subclass (ReAction string.gadget). UNVERIFIED that the ROM sets
   GFLG_SELECTED on the active one: SW-8a probe */
static int sgIs(struct Gadget *g)
{
    struct IClass *c;
    const UBYTE *a, *b;
    if (!(g->Flags & GFLG_SELECTED)) return 0;
    if ((g->GadgetType & GTYP_GTYPEMASK) == GTYP_STRGADGET) return 1;
    if ((g->GadgetType & GTYP_GTYPEMASK) != GTYP_CUSTOMGADGET) return 0;
    for (c = OCLASS(g); c; c = c->cl_Super) {
        for (a = c->cl_ID, b = (const UBYTE *)"strgclass"; a && *a && *a == *b; a++, b++) ;
        if (a && !*a && !*b) return 2;
    }
    return 0;
}

/* once a frame: our cursor goes to the active window's active string gadget through the API path (apiDo, owner
   sgOwner), as if the app had reported it; HC_GONE when there is none. A window whose app shows its own cursor
   (HC_SHOW, e.g. DOpus) wins: the gadget record yields. After HC_HIDE the app shows none and the gadget gets
   ours (DOpus keeps its record hidden after the lister inline edit; its path field got no cell, rig 32, SW-7b). Intuition's redraw on a key is followed at once from the
   RectFill patch (follow()); this poll finds the gadget, and covers when that call could not take the semaphore */
static void sgPoll(struct Window *act)
{
    struct HappyCursorMsg m;
    struct Rec *r = apiFind(NULL, &sgOwner, 0);
    struct Gadget *g = NULL, *x;
    struct Requester *rq;
    struct StringInfo *si = NULL;
    struct TextFont *font = NULL;
    struct RastPort trp;
    UBYTE *buf = NULL;
    WORD l = 0, t = 0, bw = 0, bh = 0, pw, ph, kind = 0, just = HCJ_LEFT, fg = -1, bg = -1, c[4];
    LONG pos = 0, disp = 0, n = 0;
    ULONG lk, v;
    struct Rec *app = act ? apiFind(act, NULL, 0) : NULL;
    if (cfg.gadgets && act && !winEx(act) && !(act->Flags & WFLG_GIMMEZEROZERO) && !(app && app->appOn)) {
        /* shortcut: GIMMEZEROZERO windows (gadgets in the outer layer, RPort in the inner) are left out until tested */
        lk = LockIBase(0);
        pw = act->Width; ph = act->Height;
        for (x = act->FirstGadget; x && !kind; x = x->NextGadget) { kind = (WORD)sgIs(x); if (kind) g = x; }
        for (rq = act->FirstRequest; rq && !kind; rq = rq->OlderRequest)
            for (x = rq->ReqGadget; x && !kind; x = x->NextGadget)
                { kind = (WORD)sgIs(x); if (kind) { g = x; l = rq->LeftEdge; t = rq->TopEdge; pw = rq->Width; ph = rq->Height; } }
        if (g) {   /* the box in window pixels; REL* as Intuition resolves them against the container */
            l += g->LeftEdge + (g->Flags & GFLG_RELRIGHT ? pw - 1 : 0);
            t += g->TopEdge + (g->Flags & GFLG_RELBOTTOM ? ph - 1 : 0);
            bw = g->Width + (g->Flags & GFLG_RELWIDTH ? pw : 0);
            bh = g->Height + (g->Flags & GFLG_RELHEIGHT ? ph : 0);
            /* strgclass keeps a StringInfo in SpecialInfo too: its positions where OM_GET does not answer */
            if ((si = (struct StringInfo *)g->SpecialInfo) != NULL) { pos = si->BufferPos; disp = si->DispPos; }
            if (kind == 1 && si) {
                buf = si->Buffer; n = si->NumChars;
                just = g->Activation & GACT_STRINGCENTER ? HCJ_CENTER : g->Activation & GACT_STRINGRIGHT ? HCJ_RIGHT : HCJ_LEFT;
            }
            /* strgclass always edits through a StringExtend: its STRINGA_Font and pens. Without it our cell sat in the
               window font beside Intuition's cursor in the DOpus path field (8x8 at x 80, Intuition's 6x11 at x 54, SW-7c).
               Pens only when they differ: an unset pair would paint the clean cell's text invisible */
            if (si && si->Extension && (kind == 2 || (g->Flags & GFLG_STRINGEXTEND) || (g->Activation & GACT_STRINGEXTEND))) {
                font = si->Extension->Font;
                if (kind == 1 || si->Extension->ActivePens[0] != si->Extension->ActivePens[1]) {
                    fg = si->Extension->ActivePens[0]; bg = si->Extension->ActivePens[1];
                }
            }
        }
        UnlockIBase(lk);
        /* the object's own answers, outside the lock: OM_GET runs the class dispatcher.
           shortcut: the window may close between the unlock and here, as for every API record */
        if (kind == 2 && GetAttr(STRINGA_TextVal, g, &v) && (buf = (UBYTE *)v)) {
            /* dopusstrgclass (DOpus 5 path field) left v as it was (the text pointer), so pos > n: no cell (SW-7b) */
            if (GetAttr(STRINGA_BufferPos, g, &v)) pos = (LONG)v;
            if (GetAttr(STRINGA_DispPos, g, &v)) disp = (LONG)v;
            if (GetAttr(STRINGA_Justification, g, &v))
                just = v & GACT_STRINGCENTER ? HCJ_CENTER : v & GACT_STRINGRIGHT ? HCJ_RIGHT : HCJ_LEFT;
            for (n = 0; buf[n]; n++) ;
        }
    }
    if (buf && pos >= 0 && disp >= 0 && disp <= pos && pos <= n) {
        /* UNVERIFIED (SW-8a): without a StringExtend Intuition draws in the window RastPort's font and the screen's
           text pens, text centred vertically in the box */
        if (!font) font = act->RPort->Font;
        if (fg < 0) {
            struct DrawInfo *dri = GetScreenDrawInfo(act->WScreen);
            if (dri) { fg = dri->dri_Pens[TEXTPEN]; bg = dri->dri_Pens[BACKGROUNDPEN]; FreeScreenDrawInfo(act->WScreen, dri); }
        }
        trp = *act->RPort;
        SetFont(&trp, font);
        SetSoftStyle(&trp, 0, 0xff);
        sg.c = pos < n ? buf[pos] : ' ';
        /* TextLength counts pixels of this font: proportional fonts and any pixel aspect come out right.
           At most 255 characters: a box never shows more, and the WORD widths cannot overflow */
        if (hcSgCell(l, t, bw, bh, just, (WORD)TextLength(&trp, buf + disp, n - disp > 255 ? 255 : n - disp),
                     (WORD)TextLength(&trp, buf + disp, pos - disp > 255 ? 255 : pos - disp),
                     /* past the text Intuition's complement block is the font's nominal width, not a space's:
                        a space-wide cell left its right half showing (rig 32, proportional font, 2026-12-02) */
                     pos < n ? (WORD)TextLength(&trp, &sg.c, 1) : (WORD)font->tf_XSize, (WORD)font->tf_YSize, c)) {
            if (r && r->win != act) { m.hm_Type = HC_GONE; apiDo(&m, r->win, &sgOwner); r = NULL; }
            if (r && r->drawn && (sg.font != font || sg.x0 != l || sg.y0 != t) && r->owner) erase(r);   /* another gadget, same window */
            if (r && r->drawn && !intact(r)) r->drawn = 0;   /* Intuition redrew the text (and its cursor): clean and draw again */
            sg.font = font; sg.x0 = l; sg.y0 = t; sg.x1 = l + bw - 1; sg.y1 = t + bh - 1;
            m.hm_Type = HC_SHOW; m.hm_X = c[0]; m.hm_Y = c[1]; m.hm_Width = c[2]; m.hm_Height = c[3];
            m.hm_BgPen = bg; m.hm_FgPen = fg;
            apiDo(&m, act, &sgOwner);
            return;
        }
    }
    if (r) { m.hm_Type = HC_GONE; apiDo(&m, r->win, &sgOwner); }
}

/* ---- SW-9c K2, main loop side: once a frame under sem, the frame's candidates become the active window's guessed
   cursor (hk2Frame), through the API path with owner edOwner as sgPoll does. A console, an app that reports its own
   cell, the string gadget path and EXCLUDE win ---- */
static struct Hk2Cls edCls;
static void edPoll(struct Window *act, ULONG now)
{
    struct HappyCursorMsg m;
    struct Rec *r = apiFind(NULL, &edOwner, 0), *x;
    struct Layer *cl;
    struct BitMap *cb;
    WORD cx, cy, cw, ch;
    int n, cov, a;
    Disable(); n = edN; cov = edCov; cl = edCl; cb = edCb; cx = edCx; cy = edCy; cw = edCw; ch = edCh; edN = 0; edCov = 0; Enable();
    if (act && (!cfg.editors || winEx(act) || (act->Flags & WFLG_GIMMEZEROZERO) || ((x = apiFind(act, NULL, 0)) && x->appOn)
                || ((x = apiFind(NULL, &sgOwner, 0)) && x->win == act))) act = NULL;
    for (x = recs; act && x < recs + MAXUNITS; x++)
        if (x->unit && !x->api && ((struct ConUnit *)x->unit)->cu_Window == act) act = NULL;   /* a console draws its own */
    if (r && r->win != act) { m.hm_Type = HC_GONE; apiDo(&m, r->win, &edOwner); r = NULL; }
    if (!act) { edL = NULL; edCls.hits = 0; return; }
    if (cl != act->WLayer) n = 0;
    if (r && r->drawn && !intact(r)) r->drawn = 0;   /* the app redrew the cell: erase() must not paint our old save back */
    a = hk2Frame(&edCls, n, ch, cov, now);
    if (a == HK2_SHOW) {
        m.hm_Type = HC_SHOW; m.hm_X = cx; m.hm_Y = cy; m.hm_Width = cw; m.hm_Height = ch; m.hm_BgPen = -1; m.hm_FgPen = -1;
        if (apiDo(&m, act, &edOwner) == HCERR_OK) { edX = cx; edY = cy; edW = cw; edH = ch; edBm = cb; edL = act->WLayer; }
    } else if (a == HK2_HIDE) {
        edL = NULL;   /* the app's cursor is drawn for real again until the next confirmed hit */
        if (r) { m.hm_Type = HC_HIDE; apiDo(&m, act, &edOwner); }
    }
}
/* ---- end SW-9c K2 main loop side ---- */

static void run(void)
{
    struct MsgPort *rp;
    struct HappyPort *bp;
    struct Device *con;
    struct Rec *r;
    struct Unit *libUnit;
    WORD t = 0, warned = 0, d, n, lead = cfg.lead, ggen = 0, xgen = 0, xt = 0;
    ULONG vb;

    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    CyberGfxBase = OpenLibrary("cybergraphics.library", 40);   /* optional: only screens deeper than 8 bits use it */
    if (CyberGfxBase && !(liveBuf = AllocVec(64 * 32 * 3, MEMF_ANY))) CloseLibrary(CyberGfxBase), CyberGfxBase = NULL;
    rp = CreateMsgPort();
    bgreq = rp ? (struct IOStdReq *)CreateIORequest(rp, sizeof(struct IOStdReq)) : NULL;
    bp = AllocMem(sizeof(*bp), MEMF_PUBLIC | MEMF_CLEAR);
    if (!GfxBase || !IntuitionBase || !bgreq || !bp
        || OpenDevice("console.device", (ULONG)-1, (struct IORequest *)bgreq, 0)) goto out;
    con = libCon = bgreq->io_Device;
    libUnit = bgreq->io_Unit;

    InitSemaphore(&sem);
    if (!OpenDevice(TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&guessTr, 0)) {
        struct EClockVal ev;
        TimerBase = guessTr.tr_node.io_Device;
        guessTpm = ReadEClock(&ev) >> 10;   /* about a ms: no 32-bit divide on a 68000 without the runtime */
    }
    bp->mp.mp_Node.ln_Name = PORTNAME;
    bp->mp.mp_Node.ln_Type = NT_MSGPORT;
    bp->mp.mp_Node.ln_Pri = (BYTE)-CFGEND(xgen);   /* a rerun writes only the fields we have (hcCfgFits); excl: see struct Cfg */
    bp->mp.mp_Flags = PA_IGNORE;
    bp->mp.mp_SigTask = FindTask(NULL);
    bp->mp.mp_MsgList.lh_Head = (struct Node *)&bp->mp.mp_MsgList.lh_Tail;
    bp->mp.mp_MsgList.lh_TailPred = (struct Node *)&bp->mp.mp_MsgList.lh_Head;
    bp->cfg = cfg;

    con = learn(con, 1);
    if (TypeOfMem(libCon->dd_Library.lib_Node.ln_Name) || TypeOfMem(con->dd_Library.lib_Node.ln_Name)) { CloseDevice((struct IORequest *)bgreq); goto out; }   /* see romConsole */
    bgreq->io_Device = con;   /* our writes go to the device the windows use */
    Forbid();
    oldBeginIO = (BeginIOFn)SetFunction((struct Library *)con, DEV_BEGINIO, (APTR)newBeginIO);
    oldClose = (CloseFn)SetFunction((struct Library *)con, LIB_CLOSE, (APTR)newClose);
    mainTask = FindTask(NULL);
    oldRectFill = (RectFillFn)SetFunction((struct Library *)GfxBase, LVO_RECTFILL, (APTR)newRectFill);
    oldBlt = (BltFn)SetFunction((struct Library *)GfxBase, LVO_BLTBMRP, (APTR)newBlt);   /* SW-9c K2 */
    AddPort(&bp->mp);
    Permit();

    vb = GfxBase->VBCounter;
    while (!(SetSignal(0, 0) & SIGBREAKF_CTRL_C)) {
        struct Window *act;
        WORD phaseOn, step = 0;
        /* one step per frame; d = frames really gone, so the times hold when a step runs long
           (Delay(2) plus the work made 5 s of ticks take over 6.5 s) */
        WaitTOF();
        d = (WORD)(GfxBase->VBCounter - vb); vb += d;
        if (d < 1) d = 1; else if (d > 10) d = 10;
        /* The main task never queues for sem. exec hands a released semaphore to its first waiter at once, and an
           app at our own priority (CygnusEd started from a priority 1 shell) runs on, not preempted: we owned sem
           asleep, the app's next cursor "on" found it taken (newRectFill) and the cell stayed empty until we ran,
           up to a frame later, with the beam crossing it (event log with beam lines, AGA rig 32, 2026-12-03: 2
           such misses in 5 bursts of 40 keys). Taken only when free, sem is never owned by a task that does not
           run; a patch holds it for a few raster lines, so the retry a frame later costs one hop step at most */
        while (!AttemptSemaphore(&sem)) WaitTOF();
        Forbid(); cfg = bp->cfg; Permit();   /* a second run may have changed it */
        if (cfg.lead != lead || cfg.ggen != ggen) {   /* a new LEAD or GRADIENT only reaches the copper list through draw(): redraw now */
            lead = cfg.lead;
            if (cfg.ggen != ggen) { ggen = cfg.ggen; rbGrad = cfg.ngrad; if (rbGrad) gradTable(cfg.grad, cfg.ngrad, rbTab); }
            for (r = recs; r < recs + MAXUNITS; r++) if (r->unit) erase(r);
        }
        t += d;
        if (t >= cfg.on + cfg.off) t = 0;
        phaseOn = t < cfg.on;
        if ((jt += d) >= cfg.hop) jt = 0;
        act = IntuitionBase->ActiveWindow;
        apiPrune();
        { struct Message *mn; while ((mn = GetMsg(&bp->mp))) apiMsg(mn); }
        if (cfg.xgen != xgen || (xt += d) >= 8) { xgen = cfg.xgen; xt = 0; exSweep(); }   /* a command's name is seen within 8 frames */
        if (pendL) {
            struct Layer *l; WORD px, py, pw, ph;
            Disable(); l = pendL; px = pendX; py = pendY; pw = pendW; ph = pendH; pendL = NULL; Enable();
            follow(l, px, py, pw, ph);
        }
        sgPoll(act);
        guessPoll(act);
        edPoll(act, vb);   /* SW-9c K2 */
        /* the rainbow yields to a Super Type picture on the active screen (owner 2026-12-06; rainbow over a picture
           is post-1.0): our entries leave the share, the cursor draws plain; it comes back when the picture ends */
        rbPic = cfg.rainbow && act && pcpPicture(&act->WScreen->ViewPort) ? act->WScreen : NULL;
        if (!cfg.rainbow || (rbPic && rbScr == rbPic)) rbRemove();
        else if ((RBHAVE || rbRtg) && (n = rbSteps(&rbAcc, &rbCount, d, cfg.hop, cfg.speed))) {   /* scroll the rainbow, at HOP's pace */
            step = 1;
            if (rbRtg) rbStale = 1;   /* no list to remake: the cursors below repaint their cells */
            if (cfg.bars == BARS_JUMP) { for (rbShift += n << 2; rbShift >= WHEEL; rbShift -= WHEEL) ; }   /* a full turn in 48 steps */
            else {   /* ping-pong over the band's height, cosine eased, 128 steps up and down */
                static const UBYTE ease[65] = { 0, 0, 1, 1, 2, 4, 6, 7, 10, 12, 15, 18, 22, 25, 29, 33, 37, 42, 47, 52,
                    57, 62, 68, 73, 79, 85, 91, 97, 103, 109, 115, 122, 128, 134, 141, 147, 153, 159, 165, 171, 177, 183,
                    188, 194, 199, 204, 209, 214, 219, 223, 227, 231, 234, 238, 241, 244, 246, 249, 250, 252, 254, 255,
                    255, 255, 255 };   /* 256 (1 - cos(pi k / 64)) / 2, the top two clipped to fit a byte */
                rbK = (rbK + n) & 127;
                rbOff = (WORD)(((rbK < 64 ? ease[rbK] : ease[128 - rbK]) * (rbY1 - rbY0 + 1)) >> 8);
            }
        }
        for (r = recs; r < recs + MAXUNITS; r++) {
            WORD active, want;
            struct Window *rw;
            if (!r->unit) continue;
            if (r->ex) {   /* EXCLUDE: ours goes, the console's own cursor comes back (as at quit) */
                erase(r);
                if (r->appOn && !r->conShown && !r->pstate) { conWrite(r, "\x9b p", 3); r->conShown = 1; }
                continue;
            }
            if (!r->api && r->appOn && r->conShown && !r->pstate) { conWrite(r, "\x9b" "0 p", 4); r->conShown = 0; }
            rw = r->api ? r->win : ((struct ConUnit *)r->unit)->cu_Window;
            active = rw == act;
            want = r->appOn && !r->conShown && (!active || r->hold > 0 || phaseOn || cfg.jump);   /* a hop is motion enough: no blink */
            /* an app that keeps its own cursor (CygnusEd) would show it in our off phase: there the cell stays
               drawn, as the mask */
            r->off = !want && r->api && r->own && r->appOn;
            if (r->hold > 0) r->hold -= d;
            if (r->drawn && r->rb != (active && cfg.rainbow && !RBOFF(rw->WScreen))) erase(r);   /* moved in or out of rainbow */
            if ((want || r->off) && (!r->drawn || cfg.jump || rbStale || r->live || r->own)) {   /* a jumping cursor is redrawn when its shape moves */
                draw(r, active);
                if (fbWarn && !r->api) { fbWarn = 0; if (!cfg.quiet) colorWarn(r); }
                if (cfg.rainbow && active && !r->rb && rbPic != rw->WScreen && !warned && !r->api && !cfg.quiet) {
                    warned = 1;   /* RTG or no free pen: plain blink; tell the shell once */
                    conWrite(r, "HappyCursor: RAINBOW needs a chipset screen or RTG deeper than 8 bits, plain blink\n", -1);
                }
            } else if (!want && r->drawn) erase(r);
            r->typed = r->typed > d ? r->typed - d : 0;
        }
        /* last, after the cursors are drawn: the one place a list is remade (a scroll step, a moved cell) */
        if (rbStale) step = 1;
        rbStale = 0;   /* before the remake: a patch may ask again while sem is free */
        if (step && RBHAVE && rbY0 >= 0) { rbOpen = 1; rbCopper(rbY0, rbY1); rbOpen = 0; }
        ReleaseSemaphore(&sem);
    }

    /* quit: erase ours, give every console its own cursor back, drop the copper list, unpatch */
    ObtainSemaphore(&sem);
    for (r = recs; r < recs + MAXUNITS; r++)
        if (r->unit) {
            if (!r->api || alive(r->win, NULL)) { erase(r); if (r->api) capLeave(r); }
            dropSave(r);
            if (!r->api && r->appOn && !r->conShown && !r->pstate) { conWrite(r, "\x9b p", 3); r->conShown = 1; }
        }
    rbRemove();
    obRelease();
    edL = NULL;   /* SW-9c K2: no more swallowing, ours is gone */
    ReleaseSemaphore(&sem);
    for (;;) {
        Forbid();
        if (vec(con, DEV_BEGINIO) == (APTR)newBeginIO && vec(con, LIB_CLOSE) == (APTR)newClose
            && vec((struct Device *)GfxBase, LVO_RECTFILL) == (APTR)newRectFill
            && vec((struct Device *)GfxBase, LVO_BLTBMRP) == (APTR)newBlt) {
            SetFunction((struct Library *)con, DEV_BEGINIO, (APTR)oldBeginIO);
            SetFunction((struct Library *)con, LIB_CLOSE, (APTR)oldClose);
            SetFunction((struct Library *)GfxBase, LVO_RECTFILL, (APTR)oldRectFill);
            SetFunction((struct Library *)GfxBase, LVO_BLTBMRP, (APTR)oldBlt);
            break;
        }
        Permit();
        Delay(250);  /* someone patched on top of us: removing ours would cut theirs; retry in 5 s */
    }
    RemPort(&bp->mp);
    { struct Message *mn; while ((mn = GetMsg(&bp->mp))) ReplyMsg(mn); }   /* late senders get their message back */
    Permit();
    /* shortcut: a task preempted on the very first or last instruction of a patch is not
       counted; the 1 s pause covers that in practice */
    while (inPatch) Delay(5);
    Delay(50);
    bgreq->io_Unit = libUnit;
    (bgreq->io_Device = libCon, CloseDevice((struct IORequest *)bgreq));
out:
    if (TimerBase) { CloseDevice((struct IORequest *)&guessTr); TimerBase = NULL; }
    if (bp) FreeMem(bp, sizeof(*bp));
    if (bgreq) DeleteIORequest((struct IORequest *)bgreq);
    if (rp) DeleteMsgPort(rp);
    if (CyberGfxBase) CloseLibrary(CyberGfxBase), FreeVec(liveBuf);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
}

static WORD ms2t(LONG *ms) { WORD t = 0; LONG m = *ms; for (; m >= 20; m -= 20) t++; return t < 1 ? 1 : t; }
static void say(const char *s) { if (!quiet) PutStr((STRPTR)s); }
/* QUIET in a line ReadArgs refused: a whole word, any case */
static int hasQuiet(UBYTE *s)
{
    static const char w[] = "quiet";
    UBYTE prev = ' ';
    int i;
    if (!s) return 0;
    for (; *s; prev = *s++) {
        if (prev > ' ') continue;
        for (i = 0; w[i] && (s[i] | 32) == w[i]; i++) ;
        if (!w[i] && s[i] <= ' ') return 1;
    }
    return 0;
}
