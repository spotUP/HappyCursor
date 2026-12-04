/* copied unchanged from spotUP/SuperType piccopper.c at commit bc0ae6e: the one registry writer, edit it there and copy it again */
/* piccopper.c -- fragments to one user copper list, shared through the "UCopShare" registry (plan 11.3, 11.8).
 *  - a client takes one of 4 slots (pcpOpen) and states its colour as entries (line, register, value) (pcpSet);
 *  - every change merges all fragments: per line and register the fragment with the fewest lines wins (a cursor
 *    beats a picture); a register goes back to the base on the line after the last entry that set it, so a
 *    fragment that leaves never leaves its colour behind;
 *  - the merged table is compared with the installed one: same = nothing stored; same keys = the values are
 *    written in place into the user CopIns and the hardware lists after PCP_MARK (as rbCopper's poke, so a
 *    foreign RethinkDisplay keeps them); else a new list, stored under Forbid only when the ViewPort still holds
 *    the registry's list (a foreign UCopIns is never overwritten: we yield), then one RethinkDisplay;
 *  - the last client out puts back the UCopIns found at the first install and frees the registry.
 * Slots are taken and given back under Forbid, so a client never waits on the semaphore of a registry that is
 * going away; fragments, lists and the table are touched only while holding the semaphore. No statics: Super
 * Type's command and its follower share this seglist and may be two clients.
 * shortcut: line-wide 12-bit entries only; the strip table (option D) and AGA 24-bit (LOCT) halves come with M6
 * if D is chosen, with coprep (probes/coprep.h) for the repeated strip rows.
 */
#ifdef PCP_HOST
typedef unsigned short UWORD; typedef short WORD; typedef int LONG; typedef unsigned int ULONG;
#else
#include <exec/exec.h>
#include <exec/semaphores.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/copper.h>
#include <graphics/view.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#endif
#include "piccopper.h"

WORD pcpGrab(const struct PcpSlot *s)
{
    WORD k;
    for (k = 0; k < PCP_SLOTS; k++) if (!s[k].owner) return k;
    return -1;
}

WORD pcpValid(const struct PcpEnt *e, LONG n)
{
    LONG i;
    if (n < 0 || (n && !e)) return 0;
    for (i = 0; i < n; i++) {
        if (e[i].line < 0 || e[i].reg < 0x180 || e[i].reg > 0x1be || (e[i].reg & 1)) return 0;
        if (i && (e[i].line < e[i - 1].line || (e[i].line == e[i - 1].line && e[i].reg <= e[i - 1].reg))) return 0;
    }
    return 1;
}

static WORD lines(const struct PcpFrag *f)
{
    LONG i;
    WORD n = 0;
    for (i = 0; i < f->n; i++) if (!i || f->e[i].line != f->e[i - 1].line) n++;
    return n;
}

#define PUT(L, R, V) do { if (o >= max) return -1; out[o].line = (L); out[o].reg = (R); out[o].val = (V); o++; } while (0)

/* the base on line L for every register in mask m: the stock colour (an entry on L would have won it already) */
#define BASE(L, m) do { WORD b_; for (b_ = 0; b_ < 32; b_++) if ((m) >> b_ & 1) PUT(L, 0x180 + 2 * b_, stock[b_]); } while (0)

LONG pcpMerge(const struct PcpFrag *f, WORD nf, const UWORD *stock, struct PcpEnt *out, LONG max)
{
    LONG i[PCP_SLOTS], o = 0;
    WORD nl[PCP_SLOTS], k, w, L, pl = 0;
    ULONG pm = 0, m;
    UWORD r;
    if (nf > PCP_SLOTS) return -1;
    for (k = 0; k < nf; k++) { i[k] = 0; nl[k] = lines(&f[k]); }
#define AT(k) (i[k] < f[k].n ? &f[k].e[i[k]] : (struct PcpEnt *)0)
    for (;;) {
        L = 0x7fff;
        for (k = 0; k < nf; k++) if (AT(k) && AT(k)->line < L) L = AT(k)->line;
        if (L == 0x7fff) break;
        if (pm && pl + 1 < L) { BASE(pl + 1, pm); pm = 0; }   /* a gap: the line after the last one gets the base */
        m = 0;
        for (;;) {   /* the registers on line L, lowest first; per register the fragment with the fewest lines */
            r = 0xffff; w = -1;
            for (k = 0; k < nf; k++) if (AT(k) && AT(k)->line == L && AT(k)->reg < r) r = AT(k)->reg;
            if (r == 0xffff) break;
            for (k = 0; k < nf; k++) if (AT(k) && AT(k)->line == L && AT(k)->reg == r && (w < 0 || nl[k] < nl[w])) w = k;
            PUT(L, r, AT(w)->val);
            m |= 1UL << ((r - 0x180) >> 1);
            for (k = 0; k < nf; k++) if (AT(k) && AT(k)->line == L && AT(k)->reg == r) i[k]++;
        }
        if (pm) BASE(L, pm & ~m);   /* pl + 1 == L: what the last line set and this one does not */
        pm = m; pl = L;
    }
    if (pm) BASE(pl + 1, pm);
#undef AT
    return o;
}

WORD pcpDiff(const struct PcpEnt *a, LONG an, const struct PcpEnt *b, LONG bn)
{
    LONG i;
    WORD d = PCP_SAME;
    if (an != bn) return PCP_HEAVY;
    for (i = 0; i < an; i++) {
        if (a[i].line != b[i].line || a[i].reg != b[i].reg) return PCP_HEAVY;
        if (a[i].val != b[i].val) d = PCP_LIGHT;
    }
    return d;
}

#ifndef PCP_HOST
static struct UCopShare *share(void)
{
    struct UCopShare *s;
    Forbid(); s = (struct UCopShare *)FindPort(PCP_PORT); Permit();
    return s;
}

static void freeList(struct UCopList *u)
{
    if (u) { FreeCopList(u->FirstCopList); FreeMem(u, sizeof(*u)); }
}

/* the list from the table: a WAIT per line, PCP_MARK before the first entry, a MOVE per entry (rbCopper's
   CWAIT/CMOVE; about 1000 entries for option B) */
static struct UCopList *build(const struct PcpEnt *t, LONG tn)
{
    struct UCopList *u;
    LONG i;
    if (!(u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    if (!UCopperListInit(u, 2 * tn + 3)) { FreeMem(u, sizeof(*u)); return NULL; }
    for (i = 0; i < tn; i++) {
        if (!i || t[i].line != t[i - 1].line) CWAIT(u, t[i].line, 0);
        if (!i) CMOVE(u, *(UWORD *)(0xdff000 + 0x1fe), PCP_MARK);
        CMOVE(u, *(UWORD *)(0xdff000 + t[i].reg), t[i].val);
    }
    CEND(u);
    return u;
}

/* the hardware list words from the mark on, NULL when the mark is not there (rbMark) */
static UWORD *mark(struct cprlist *h, WORD *n)
{
    UWORD *w;
    WORD i;
    if (!h) return NULL;
    for (i = 0, w = h->start; i < h->MaxCount && w[0] != 0xffff; i++, w += 2)
        if (!(w[0] & 1) && (w[0] & 0x1fe) == 0x1fe && w[1] == PCP_MARK) { *n = h->MaxCount - i; return w; }
    return NULL;
}

/* the new values into the installed list: the user CopIns (a foreign RethinkDisplay keeps them) and the hardware
   lists from the mark on (as rbCopper's emit()). 0 when anything does not match: the caller builds anew. */
static WORD poke(struct UCopShare *s, const struct PcpEnt *t, LONG tn)
{
    struct View *av = GfxBase->ActiView;
    struct CopList *cl;
    struct CopIns *ci;
    UWORD *hw[2];
    WORD hn[2], l, ok, lace = (s->vp->Modes & LACE) != 0;
    LONG i, cn;
    if (!s->list || !av) return 0;
    Forbid();
    hw[0] = mark(av->LOFCprList, &hn[0]);
    hw[1] = lace ? mark(av->SHFCprList, &hn[1]) : NULL;
    ok = s->vp->UCopIns == s->list && hw[0] && (!lace || hw[1]);
    cl = s->list->FirstCopList; ci = cl->CopIns; cn = cl->Count;
    for (i = 0; ok && i < tn; i++) {
        while (cn > 0 && ((ci->OpCode & 3) != COPPER_MOVE || (ci->DESTADDR & 0x1fe) == 0x1fe)) { ci++; cn--; }
        if (cn <= 0 || (ci->DESTADDR & 0x1fe) != t[i].reg) { ok = 0; break; }
        ci->DESTDATA = t[i].val; ci++; cn--;
        for (l = 0; l < 2; l++) if (hw[l]) {
            while (hn[l] > 0 && ((hw[l][0] & 1) || (hw[l][0] & 0x1fe) != t[i].reg)) { hw[l] += 2; hn[l]--; }
            if (hn[l] <= 0) { ok = 0; break; }
            hw[l][1] = t[i].val; hw[l] += 2; hn[l]--;
        }
    }
    Permit();
    return ok;
}

/* merge every slot, compare, then nothing, a poke, or a new list and one RethinkDisplay. Holds s->sem. */
static WORD commit(struct UCopShare *s)
{
    struct PcpFrag f[PCP_SLOTS];
    UWORD stock[32];
    struct PcpEnt *t = NULL;
    struct UCopList *u = NULL, *was;
    LONG tn, max = 0;
    ULONG c;
    WORD k, nf = 0, d;
    for (k = 0; k < PCP_SLOTS; k++)
        if (s->slot[k].owner && s->slot[k].n) { f[nf].e = s->slot[k].e; f[nf].n = s->slot[k].n; max += 2 * f[nf].n; nf++; }
    for (k = 0; k < 32; k++) { c = GetRGB4(s->vp->ColorMap, k); stock[k] = c > 0xfff ? 0 : (UWORD)c; }
    if (max && !(t = AllocMem(max * sizeof(*t), MEMF_PUBLIC))) return PCP_FAIL;
    tn = pcpMerge(f, nf, stock, t, max);   /* 2 * entries is always room */
    d = pcpDiff(s->tab, s->tn, t, tn);
    if (d == PCP_LIGHT && !poke(s, t, tn)) d = PCP_HEAVY;
    if (d == PCP_HEAVY) {
        if (tn && !(u = build(t, tn))) d = PCP_FAIL;
        else {
            Forbid();
            if (s->vp->UCopIns != s->list) d = PCP_FAIL;   /* a foreign list: yield, never overwrite it */
            else {
                if (!s->list) s->old = s->vp->UCopIns;
                s->vp->UCopIns = u ? u : s->old;
            }
            Permit();
        }
        if (d == PCP_FAIL) { freeList(u); if (t) FreeMem(t, max * sizeof(*t)); return d; }
        RethinkDisplay();
        was = s->list; s->list = u; s->count++;
        freeList(was);
    }
    if (d == PCP_SAME) { if (t) FreeMem(t, max * sizeof(*t)); return d; }
    if (s->tab) FreeMem(s->tab, s->tcap * sizeof(*t));
    s->tab = t; s->tn = tn; s->tcap = max;
    return d;
}

WORD pcpOpen(struct ViewPort *vp)
{
    struct UCopShare *s;
    WORD k = -1, i;
    Forbid();
    if (!(s = (struct UCopShare *)FindPort(PCP_PORT)) && (s = AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR))) {
        for (i = 0; PCP_PORT[i]; i++) s->name[i] = PCP_PORT[i];
        s->mp.mp_Node.ln_Name = s->name;
        s->mp.mp_Node.ln_Type = NT_MSGPORT;
        s->mp.mp_Flags = PA_IGNORE;
        s->mp.mp_MsgList.lh_Head = (struct Node *)&s->mp.mp_MsgList.lh_Tail;   /* NewList is amiga.lib */
        s->mp.mp_MsgList.lh_TailPred = (struct Node *)&s->mp.mp_MsgList.lh_Head;
        s->version = PCP_VERSION;
        s->vp = vp;
        InitSemaphore(&s->sem);
        AddPort(&s->mp);
    }
    if (s && s->version == PCP_VERSION && s->vp == vp && (k = pcpGrab(s->slot)) >= 0) s->slot[k].owner = FindTask(NULL);
    Permit();
    return k;
}

WORD pcpSet(WORD k, const struct PcpEnt *e, LONG n)
{
    struct UCopShare *s = share();
    struct PcpSlot *sl;
    struct PcpEnt *ne;
    LONG i;
    WORD d;
    if (!s || k < 0 || k >= PCP_SLOTS || !s->slot[k].owner || !pcpValid(e, n)) return PCP_FAIL;
    ObtainSemaphore(&s->sem);
    sl = &s->slot[k];
    if (n > sl->cap) {
        if (!(ne = AllocMem(n * sizeof(*ne), MEMF_PUBLIC))) { ReleaseSemaphore(&s->sem); return PCP_FAIL; }
        if (sl->e) FreeMem(sl->e, sl->cap * sizeof(*ne));
        sl->e = ne; sl->cap = n;
    }
    for (i = 0; i < n; i++) sl->e[i] = e[i];
    sl->n = n;
    d = commit(s);
    ReleaseSemaphore(&s->sem);
    return d;
}

void pcpClose(WORD k)
{
    struct UCopShare *s = share();
    struct PcpSlot *sl;
    WORD last, j, back = 0;
    if (!s || k < 0 || k >= PCP_SLOTS || !s->slot[k].owner) return;
    ObtainSemaphore(&s->sem);
    sl = &s->slot[k];
    if (sl->e) FreeMem(sl->e, sl->cap * sizeof(*sl->e));
    sl->e = NULL; sl->n = sl->cap = 0;
    Forbid();
    sl->owner = NULL;
    for (last = 1, j = 0; j < PCP_SLOTS; j++) if (s->slot[j].owner) last = 0;
    if (last) {
        RemPort(&s->mp);
        if (s->list && s->vp->UCopIns == s->list) { s->vp->UCopIns = s->old; back = 1; }
    }
    Permit();
    if (!last) { commit(s); ReleaseSemaphore(&s->sem); return; }   /* the base comes back where this one was */
    ReleaseSemaphore(&s->sem);   /* no slot left, so nobody waits on it */
    if (back) RethinkDisplay();
    freeList(s->list);
    if (s->tab) FreeMem(s->tab, s->tcap * sizeof(*s->tab));
    FreeMem(s, sizeof(*s));
}
#endif
