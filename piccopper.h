/* piccopper.h -- the one writer of a ViewPort's UCopIns, shared through the "UCopShare" registry (plan 11.3, 11.8).
   Each program that wants copper colour (Super Type's picture follower and rainbow, later Happy Cursor) owns one
   fragment: a list of scanline entries. The merge of all fragments is the one user copper list on the ViewPort.
   The registry layout below is frozen at PCP_VERSION 6: another program carries its own copy of this code. A
   registry of another version (version 1 had no h, no lo; version 2 no per-slot SPRES; version 3 no PCP_REST;
   version 4 no src; version 5 no priority class) is left alone: pcpOpen refuses it. */
#ifndef PICCOPPER_H
#define PICCOPPER_H

#ifndef PCP_HOST
#include <exec/exec.h>
#include <exec/semaphores.h>
#include <graphics/view.h>
#endif

#define PCP_VERSION 6
#define PCP_SLOTS 4
#define PCP_PORT "UCopShare"
#define PCP_MARK 0x5543   /* MOVE to 0x1fe (no-op register) before the first entry: finds the list in the hardware one */
#define PCP_LO 0x8000     /* in PcpEnt.lo: lo & 0xfff holds the low 4 bits per gun (AGA 24-bit) */
#define PCP_REST 0x4000   /* PcpEnt.lo exactly this, h > 0: put back what the line has at h 0 (val ignored) */
#define PCP_SPRES 0x8000  /* in PcpSlot.spres: the client owns BPLCON3 SPRES (bits 7-6 of spres) on its lines */
#define PCP_PICTURE "SuperType picture"   /* the picture follower's process name (pcpPicture) */
#define PCP_MOVE 4        /* colour clocks one copper MOVE takes (8 low resolution pixels, 16 hires): a strip's width */
#define PCP_LINEMOVES (0xe2 / PCP_MOVE)   /* a line's MOVE budget: over it, the merge drops PCP_CLS_BAND entries there */
/* priority classes (PcpFrag.cls, PcpSlot.cls, pcpClass), version 6 (owner 2026-12-06, agreed with vtcon): on a
   shared register the higher class wins, then the fewest lines */
#define PCP_CLS_BAND 0      /* Patina bands, rainbows; any client that never calls pcpClass */
#define PCP_CLS_CONSOLE 1   /* vtcon ANSI rows */
#define PCP_CLS_PICTURE 2   /* Super Type's picture: wins inside its rectangle */
/* the beam position in low resolution pixels of screen column x; diw = the display window's left edge (DIWSTRT
   bits 7-0, pcpRes), res 0 lores, 1 hires, 2 super hires. A CWAIT's h is this / 2 with bit 0 ignored, so the
   copper grid (where a run of MOVEs can start) is where this is a multiple of 4 (Happy Cursor's copgeo.h diwLeft) */
#define PCP_BEAMX(diw, x, res) ((diw) + ((x) >> (res)))
/* low resolution pixels from a WAIT's position to the first pixel the MOVE after it colours: the WAIT wakes and the
   MOVE lands 2 colour clocks later. Chipset timing, the same on OCS/ECS/AGA and in every mode (Happy Cursor lead.h
   LEAD, measured on AGA; KS 1.3 rig 34 strips were 4 lores late without it) */
#define PCP_LEAD 4
/* the CWAIT h (colour clocks, on the copper grid) whose next MOVE colours from screen column x on: for the strips
   (follower fShow), whose first column picBlit snaps to beam x = 0 mod 4, so the colour starts exactly there */
#define PCP_WAITH(diw, x, res) ((UWORD)((PCP_BEAMX(diw, x, res) - PCP_LEAD) >> 1) & ~1)

/* one entry: on scanline line from beam position h, colour register reg (0x180..0x1be) gets the 12-bit value val.
   line: a screen row (ViewPort row as CWAIT takes it in a UCopList), never halved on LACE. Graphics puts the wait
   in both fields, so on LACE rows y (even) and y + 1 share one field line and the odd row's entries run straight
   after the even row's: at h 0 give the odd row its pair's entries (else the merge's base there wins); at h > 0
   give the even row only (a second wait at a passed column runs late and scrambles the colours). Happy Cursor's
   rules, rig tested on its own lists (happycursor.c rbCopper, HappyCursorPrefs.c swatches).
   h: CWAIT's horizontal beam position (colour clocks, 0..0xe2); 0 = the start of the line. A colour set at h > 0
   stays to the line end unless a later entry on that line sets the register (the client puts its own colour back).
   lo: 0, or PCP_LO | the low 4 bits per gun, or PCP_REST: a put-back the merge resolves to the register's colour at
   h 0 of this line (the winning h 0 entry of any fragment, else the base with its low nibbles), so a band that
   shares a pen with another fragment's line-wide colour gives that colour back, not stock. AGA 24-bit as a flag in the entry, not a 0x106 entry, so the poke
   path (values only) finds every write by register; the writer adds the BPLCON3 LOCT pair. Dropped on non-AGA.
   The register goes back to the base (12-bit) at h 0 of the next line unless an entry covers it there. */
struct PcpEnt { WORD line; UWORD h; UWORD reg; UWORD val; UWORD lo; };

/* what merges see of a fragment; e sorted by line, then h, then reg, no key twice; cls a PCP_CLS_ (0: band) */
struct PcpFrag { struct PcpEnt *e; LONG n; UWORD cls; };

/* a registry slot: owner NULL = free; e (MEMF_PUBLIC, cap entries) is the registry's copy of the fragment */
struct PcpSlot { struct Task *owner; struct PcpEnt *e; LONG n, cap; UWORD spres, cls; };

/* one copper instruction: op 0 CWAIT (a line, v h), 1 CMOVE (a register, v value) */
struct PcpCop { UWORD op, a, v; };

enum { PCP_SAME, PCP_LIGHT, PCP_HEAVY, PCP_FAIL, PCP_NOMEM, PCP_YIELD };   /* PCP_NOMEM: not installed for lack of memory; PCP_YIELD: another program's UCopIns is on the ViewPort, retry later */

/* pure part, no Amiga calls (host test tests/pcptest.c) */
/* first free slot, -1 when all PCP_SLOTS are taken */
WORD pcpGrab(const struct PcpSlot *s);
/* 1 when e is sorted by (line, h, reg), no key twice, every reg a colour register, h <= 0xe2, lo 0 or PCP_LO | 12 bits
   or PCP_REST with h > 0 */
WORD pcpValid(const struct PcpEnt *e, LONG n);
/* merge nf fragments into out (room for max): per (line, h, reg) the fragment of the highest class wins, then the
   one with the fewest lines (equal: the lower index); an entry at h > 0 wins only against the fragment whose colour
   the register holds there (its h 0 winner, or a later h > 0 winner), so a picture's pen run beats a console row's
   line-wide colour and a band inside the picture's span loses; a PCP_REST is dropped while a higher fragment's h > 0
   entry holds the register, else gives back the h 0 winner's colour (the class below, stock when none). A line whose entries
   (4 MOVEs each on AGA) pass PCP_LINEMOVES loses its PCP_CLS_BAND entries when another class has entries there. A
   register an entry set and no entry sets at h 0 of the next line gets stock[(reg - 0x180) / 2]
   there, with lo slo[...] (NULL: 0; the AGA low nibbles of a stock colour that is not a 12-bit one). aga 0: every lo
   becomes 0 (never written). A winning PCP_REST entry gets the register's h 0 colour on its line (never PCP_REST in
   out); a put-back run whose MOVEs would cover another fragment's later entries on that line moves to the h of
   the last of those, after them. Sorted by (line, h). Returns the count, -1 when max is too small (2 * all entries is
   always enough). src (NULL: none, else room for max): per out entry the fragment entry its value came from, NULL
   for the base (pcpFill). */
LONG pcpMerge(const struct PcpFrag *f, WORD nf, const UWORD *stock, const UWORD *slo, WORD aga, struct PcpEnt *out,
              LONG max, const struct PcpEnt **src);
/* pcpMerge's values again, from the fragments as they are now, into its table t (tn entries) with its src: equal to
   a new merge while every fragment keeps its (line, h, reg, PCP_REST) places (pcpSame), so an entry the merge
   dropped stays dropped */
void pcpFill(struct PcpEnt *t, const struct PcpEnt *const *src, LONG tn, const UWORD *stock, const UWORD *slo, WORD aga);
/* 1 when a and b (n entries each) have the same line, h, reg and PCP_REST at every index */
WORD pcpSame(const struct PcpEnt *a, const struct PcpEnt *b, LONG n);
/* 1 when build gives entry i of table t its own CWAIT: a new line, or an h that is neither the last entry's nor the
   colour clock the copper reaches by itself after the MOVEs before it (strips: one WAIT, then back-to-back MOVEs).
   *at: the caller's running beam position, set here from entry 0 on (counts PCP_MARK and the LOCT pair) */
WORD pcpWait(const struct PcpEnt *t, LONG i, UWORD *at);
/* build's instructions for entry i of t into c (at most 7), returns their count. b: the BPLCON3 of the LOCT pairs;
   on lines m0..m1 (m0 > m1: none) bm instead, and the first entry past m1 puts b back first (pcpRange) */
WORD pcpIns(const struct PcpEnt *t, LONG i, UWORD b, UWORD bm, WORD m0, WORD m1, UWORD *at, struct PcpCop *c);
/* the SPRES client: the first taken slot with spres and entries gives its lines m0..m1 and bm, b with its SPRES;
   0 (m0 > m1, bm = b) when none */
WORD pcpRange(const struct PcpSlot *s, UWORD b, UWORD *bm, WORD *m0, WORD *m1);
/* the copper instructions build makes from t with no SPRES client (WAITs, PCP_MARK, MOVEs, LOCT pairs, the end) */
LONG pcpCount(const struct PcpEnt *t, LONG tn);
/* pcpSet's colour-only check: 1 when e has a's (line, h, reg, PCP_REST) at every index and every other lo is 0 or
   PCP_LO | 12 bits (then pcpSame(a, e, n) and pcpValid(e, n), a being valid); 0 otherwise (check with pcpValid) */
WORD pcpKeep(const struct PcpEnt *a, const struct PcpEnt *e, LONG n);
/* commit's fast path in one walk: t gets a's keys and pcpFill's values (tn entries, src as pcpFill); returns
   pcpDiff(a, tn, t, tn) */
WORD pcpRefill(const struct PcpEnt *a, struct PcpEnt *t, const struct PcpEnt *const *src, LONG tn, const UWORD *stock,
               const UWORD *slo, WORD aga);
/* old table to new: PCP_SAME (no store), PCP_LIGHT (same keys, values to poke), PCP_HEAVY (new list) */
WORD pcpDiff(const struct PcpEnt *a, LONG an, const struct PcpEnt *b, LONG bn);
/* commit's test of the ViewPort's UCopIns before a store: 1 when it is the registry's list or NULL (another
   program removed its list: ours again), 0 for a foreign list (yield) */
WORD pcpOurs(const void *ucop, const void *list);
/* pcpOpen's test of a found registry (its version and ViewPort): a free slot, -1 when it is not ours to join */
WORD pcpJoin(UWORD version, const void *svp, const void *vp, const struct PcpSlot *s);

#ifndef PCP_HOST
/* the registry: a public port in MEMF_PUBLIC memory that belongs to no program. Slots are taken and given back
   under Forbid; everything else (fragments, list, tab) only while holding sem. */
struct UCopShare {
    struct MsgPort mp;              /* name PCP_PORT, PA_IGNORE, never gets messages */
    UWORD version;                  /* PCP_VERSION; a client with another version stays out */
    struct SignalSemaphore sem;
    struct ViewPort *vp;            /* the one ViewPort every client colours; NULL once a client dropped it */
    struct UCopList *list;          /* the installed merged list, NULL when none */
    struct UCopList *old;           /* vp->UCopIns before the first install, put back by the last client out */
    ULONG count;                    /* raised on every install (new list) */
    struct PcpEnt *tab;             /* the merged table list was built from (MEMF_PUBLIC, tcap entries) */
    LONG tn, tcap;
    const struct PcpEnt **src;      /* per tab entry the slot entry (slot e) its value came from, NULL the base; tcap
                                       room; NULL when the slots moved since the merge (pcpSet's fast path, pcpFill) */
    WORD m0, m1;                    /* the SPRES client's lines and bits (pcpRange with b 0) list was built with */
    UWORD bm;
    struct PcpSlot slot[PCP_SLOTS];
    char name[10];                  /* PCP_PORT, here so the port outlives the seglist of the program that made it */
};

/* the display window's left edge (DIWSTRT bits 7-0, 0x81 when the screen's list has none) to *diw, and the
   resolution of vp (0 lores, 1 hires, 2 super hires) for PCP_BEAMX: one source for the snap and the strips */
WORD pcpRes(struct ViewPort *vp, WORD *diw);
/* the Amiga part. Call on a stack of 16384 bytes or more (RethinkDisplay, plan 5.5). */
/* a slot on vp: the registry is found or made; -1 when full, out of memory, another ViewPort or another version */
WORD pcpOpen(struct ViewPort *vp);
/* slot's fragment becomes e[0..n-1] (copied). Then the merge: PCP_SAME nothing stored, PCP_LIGHT values written in
   place (user list and hardware lists), PCP_HEAVY a new list and one RethinkDisplay, PCP_NOMEM not installed
   for lack of memory, PCP_FAIL not installed (bad entries, the screen dropped), PCP_YIELD not installed (a foreign
   UCopIns on the ViewPort: we yield, never overwrite it; the fragment is kept and a NULL UCopIns, another program's
   list removed, is taken back by the next pcpSet: a wait, not a refusal) */
WORD pcpSet(WORD slot, const struct PcpEnt *e, LONG n);
/* 1 when the merged list is no longer on the ViewPort (another program put its own there, or removed ours) */
WORD pcpLost(void);
/* 1 when a Super Type picture shows on vp: a slot of the registry there, owned by the process PCP_PICTURE, has
   entries. Happy Cursor drops its rainbow while it does (owner 2026-12-06: rainbow over a picture is post-1.0) */
WORD pcpPicture(struct ViewPort *vp);
/* the slot's colour leaves (the base comes back); the last client out puts back the old UCopIns and frees the
   registry */
void pcpClose(WORD slot);
/* the slot owns BPLCON3 SPRES on its own lines: spres 0 none, else PCP_SPRES | the bits (0x40 lores, 0x80 hires,
   0xc0 super hires sprite pixels). Written into every LOCT pair build emits there (AGA: entries with lo), the
   screen's back on the line after; poke never writes BPLCON3. Takes effect at the next pcpSet. */
void pcpSpres(WORD slot, UWORD spres);
/* the slot's priority class (PCP_CLS_, default PCP_CLS_BAND); takes effect at the next pcpSet, which merges anew */
void pcpClass(WORD slot, UWORD cls);
/* as pcpClose once the screen is closed: the ViewPort and the list (freed by CloseScreen) are not touched. Every
   other client on that screen must drop too; until then their pcpSet returns PCP_FAIL. */
void pcpDrop(WORD slot);
#endif

#endif
