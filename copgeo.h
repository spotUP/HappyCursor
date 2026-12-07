/* where a user copper list must wait and what it must keep on a native screen: shared by the rainbow cursor
   (happycursor.c) and the prefs window's copper swatches (HappyCursorPrefs.c). The includer supplies GfxBase and the
   graphics headers. */
static WORD isAGA(void) { return (GfxBase->ChipRevBits0 & GFXF_AA_ALICE) != 0; }

/* the screen's own BPLCON3 (bank and LOCT bits cleared): from its display instructions,
   else the first BPLCON3 move in the running hardware list, else the system default */
static WORD bplcon3(struct ViewPort *vp)
{
    struct CopList *cl;
    struct cprlist *h = GfxBase->ActiView ? GfxBase->ActiView->LOFCprList : NULL;
    WORD i;
    for (cl = vp->DspIns; cl; cl = cl->Next)
        for (i = 0; i < cl->Count; i++)
            if (!(cl->CopIns[i].OpCode & 3) && (cl->CopIns[i].DESTADDR & 0x1fe) == 0x106)
                return cl->CopIns[i].DESTDATA & ~0xe200;
    if (h) for (i = 0; i < h->MaxCount; i++)
        if ((h->start[2 * i] & 0x1ff) == 0x106) return h->start[2 * i + 1] & ~0xe200;
    return 0x0c00;
}

/* the display window's left edge in low resolution beam pixels (DIWSTRT bits 7-0), from the screen's own
   intermediate copper list; 0x81 (the stock left edge) when the list has no DIWSTRT move.
   A copper WAIT's horizontal position is a beam position in colour clocks (2 low resolution pixels, 0..0xe2),
   not a screen pixel: the cursor's column x (low resolution, from the screen's left) is on the beam at
   (diwLeft + x) / 2. The blink9 LEAD sweep waited at x - LEAD colour clocks, which is in the left border for
   every LEAD, so the colour was set and put back before the display window opened and no rainbow showed at all */
static WORD diwLeft(struct ViewPort *vp)
{
    struct CopList *cl = vp->DspIns;
    struct CopIns *ci;
    WORD i;
    if (cl && (ci = cl->CopIns))
        for (i = 0; i < cl->Count; i++, ci++)
            if ((ci->OpCode & 3) == COPPER_MOVE && (ci->DESTADDR & 0x1fe) == 0x08e) return (WORD)(ci->DESTDATA & 0xff);
    return 0x81;
}
