/* copied unchanged from spotUP/SuperType piccopper.h at commit bc0ae6e: the one registry writer, edit it there and copy it again */
/* piccopper.h -- the one writer of a ViewPort's UCopIns, shared through the "UCopShare" registry (plan 11.3, 11.8).
   Each program that wants copper colour (Super Type's picture follower and rainbow, later Happy Cursor) owns one
   fragment: a list of scanline entries. The merge of all fragments is the one user copper list on the ViewPort.
   The registry layout below is frozen at PCP_VERSION 1: another program carries its own copy of this code. */
#ifndef PICCOPPER_H
#define PICCOPPER_H

#define PCP_VERSION 1
#define PCP_SLOTS 4
#define PCP_PORT "UCopShare"
#define PCP_MARK 0x5543   /* MOVE to 0x1fe (no-op register) before the first entry: finds the list in the hardware one */

/* one entry: on scanline line (ViewPort lines as CWAIT takes them, the client halves them on LACE), colour register
   reg (0x180..0x1be) gets the 12-bit value val. The register goes back to the base on the next line unless an entry
   covers it there. */
struct PcpEnt { WORD line; UWORD reg; UWORD val; };

/* what merges see of a fragment; e sorted by line, then reg, no key twice */
struct PcpFrag { struct PcpEnt *e; LONG n; };

/* a registry slot: owner NULL = free; e (MEMF_PUBLIC, cap entries) is the registry's copy of the fragment */
struct PcpSlot { struct Task *owner; struct PcpEnt *e; LONG n, cap; };

enum { PCP_SAME, PCP_LIGHT, PCP_HEAVY, PCP_FAIL };

/* pure part, no Amiga calls (host test tests/pcptest.c) */
/* first free slot, -1 when all PCP_SLOTS are taken */
WORD pcpGrab(const struct PcpSlot *s);
/* 1 when e is sorted by (line, reg), no key twice, every reg a colour register */
WORD pcpValid(const struct PcpEnt *e, LONG n);
/* merge nf fragments into out (room for max): per (line, reg) the fragment with the fewest lines wins (equal: the
   lower index); a register an entry set and no entry sets on the next line gets stock[(reg - 0x180) / 2] there.
   Sorted by line. Returns the count, -1 when max is too small (2 * all entries is always enough). */
LONG pcpMerge(const struct PcpFrag *f, WORD nf, const UWORD *stock, struct PcpEnt *out, LONG max);
/* old table to new: PCP_SAME (no store), PCP_LIGHT (same keys, values to poke), PCP_HEAVY (new list) */
WORD pcpDiff(const struct PcpEnt *a, LONG an, const struct PcpEnt *b, LONG bn);

#ifndef PCP_HOST
/* the registry: a public port in MEMF_PUBLIC memory that belongs to no program. Slots are taken and given back
   under Forbid; everything else (fragments, list, tab) only while holding sem. */
struct UCopShare {
    struct MsgPort mp;              /* name PCP_PORT, PA_IGNORE, never gets messages */
    UWORD version;                  /* PCP_VERSION; a client with another version stays out */
    struct SignalSemaphore sem;
    struct ViewPort *vp;            /* the one ViewPort every client colours */
    struct UCopList *list;          /* the installed merged list, NULL when none */
    struct UCopList *old;           /* vp->UCopIns before the first install, put back by the last client out */
    ULONG count;                    /* raised on every install (new list) */
    struct PcpEnt *tab;             /* the merged table list was built from (MEMF_PUBLIC, tcap entries) */
    LONG tn, tcap;
    struct PcpSlot slot[PCP_SLOTS];
    char name[10];                  /* PCP_PORT, here so the port outlives the seglist of the program that made it */
};

/* the Amiga part. Call on a stack of 16384 bytes or more (RethinkDisplay, plan 5.5). */
/* a slot on vp: the registry is found or made; -1 when full, out of memory, another ViewPort or another version */
WORD pcpOpen(struct ViewPort *vp);
/* slot's fragment becomes e[0..n-1] (copied). Then the merge: PCP_SAME nothing stored, PCP_LIGHT values written in
   place (user list and hardware lists), PCP_HEAVY a new list and one RethinkDisplay, PCP_FAIL not installed
   (bad entries, no memory, or a foreign UCopIns on the ViewPort: we yield, never overwrite it) */
WORD pcpSet(WORD slot, const struct PcpEnt *e, LONG n);
/* the slot's colour leaves (the base comes back); the last client out puts back the old UCopIns and frees the
   registry */
void pcpClose(WORD slot);
#endif

#endif
