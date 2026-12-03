/* hcpresets.h -- the quick presets of HappyCursorPrefs (and test/prefs_test.c). Each preset is a piece of the prefs
 * line (the HappyCursor CLI words, HC_TEMPLATE), read by the same ReadArgs path as ENV:HappyCursor.prefs.
 * Family 0, the Quick Preset, is a whole look: it starts from the defaults. The other families change only their
 * own words on top of what the window shows. Entry 0 of every family ("Keep Current") changes nothing.
 * The slider ranges of the editor live here too, so the host test can check every preset fits its gadgets.
 * The Gradient page lists the Rainbow Colours family by name (hcGradCount, hcGradStops, hcGradFind): needs grad.h
 * and string.h first. */
#ifndef HCPRESETS_H
#define HCPRESETS_H

/* slider ranges in HappyCursorPrefs */
#define HCR_WIDTH 1, 16
#define HCR_TIME 20, 2000    /* ON, OFF */
#define HCR_SPEED 1, 16
#define HCR_LEAD 0, 40
#define HCR_HEIGHT 0, 64
#define HCR_HOP 80, 2000

/* built-in gradients (GRADIENT=pos:RRGGBB, a ring: the last stop blends back to the first) */
#define HCG_FIRE "GRADIENT=0:FF0000,33:FF8800,66:FFEE00"
#define HCG_OCEAN "GRADIENT=0:000088,33:0088FF,66:00FFEE"
#define HCG_FOREST "GRADIENT=0:005500,50:44DD44"
#define HCG_SUNSET "GRADIENT=0:FF0066,33:FF8800,66:8800FF"
#define HCG_NEON "GRADIENT=0:FF00FF,50:00FFFF"
#define HCG_AMBER "GRADIENT=0:FF7700,50:FFCC00"
#define HCG_GREY "GRADIENT=0:FFFFFF,50:333333"

struct HcPreset { const char *name, *line; };
#define HCP_KEEP { "Keep Current", 0 }
#define HCP_PRESETMAX 12   /* entries in one family, Keep Current included */

static const struct HcPreset hcLooks[] = {
    HCP_KEEP,
    { "Defaults", "" },
    { "Modern Line", "STYLE=LINE WIDTH=2 ON=600 OFF=400 COLOR=#FFFFFF" },
    { "Retro Underline", "STYLE=UNDERLINE WIDTH=3 ON=300 OFF=300 COLOR=#33FF33" },
    { "Happy Hopper", "JUMP HEIGHT=16 HOP=400 TYPING=STILL" },
    { "Rainbow Block", "RAINBOW SPEED=1 BARS=SCROLL GRADIENT=NONE" },
    { "Rainbow Hopper", "JUMP RAINBOW BARS=JUMP TYPING=STILL GRADIENT=NONE" },
    { "Fire Bar", "STYLE=LINE WIDTH=3 RAINBOW SPEED=2 " HCG_FIRE },
    { "Ocean Wave", "JUMP HEIGHT=8 HOP=800 RAINBOW SPEED=2 TYPING=STILL " HCG_OCEAN },
    { "Calm", "STYLE=UNDERLINE WIDTH=2 ON=800 OFF=800" },
    { "Party", "JUMP HEIGHT=32 HOP=240 RAINBOW BARS=JUMP " HCG_NEON },
    { 0, 0 } };

static const struct HcPreset hcShapes[] = {
    HCP_KEEP,
    { "Block", "STYLE=BLOCK" },
    { "Thin Line", "STYLE=LINE WIDTH=1" },
    { "Line", "STYLE=LINE WIDTH=2" },
    { "Thick Line", "STYLE=LINE WIDTH=4" },
    { "Underline", "STYLE=UNDERLINE WIDTH=2" },
    { "Thick Underline", "STYLE=UNDERLINE WIDTH=4" },
    { 0, 0 } };

static const struct HcPreset hcBlinks[] = {
    HCP_KEEP,
    { "Normal", "ON=500 OFF=500" },
    { "Fast", "ON=240 OFF=240" },
    { "Slow", "ON=800 OFF=800" },
    { "Mostly On", "ON=900 OFF=200" },
    { "Short Flash", "ON=100 OFF=600" },
    { "Almost Steady", "ON=2000 OFF=20" },
    { 0, 0 } };

static const struct HcPreset hcColours[] = {
    HCP_KEEP,
    { "Default", "COLOR=NONE" },
    { "White", "COLOR=#FFFFFF" },
    { "Orange", "COLOR=#FF8800" },
    { "Green", "COLOR=#33FF33" },
    { "Cyan", "COLOR=#00DDFF" },
    { "Red", "COLOR=#FF3333" },
    { "Amber", "COLOR=#FFBB00" },
    { 0, 0 } };

static const struct HcPreset hcHops[] = {
    HCP_KEEP,
    { "Off", "NOJUMP" },
    { "Gentle", "JUMP HEIGHT=6 HOP=600" },
    { "Normal", "JUMP HEIGHT=16 HOP=400" },
    { "High", "JUMP HEIGHT=32 HOP=500" },
    { "Quick", "JUMP HEIGHT=10 HOP=200" },
    { "Giant", "JUMP HEIGHT=48 HOP=700" },
    { 0, 0 } };

static const struct HcPreset hcTypings[] = {
    HCP_KEEP,
    { "Keep Hopping", "TYPING=JUMP" },
    { "Rest While Typing", "TYPING=STILL" },
    { 0, 0 } };

static const struct HcPreset hcBars[] = {
    HCP_KEEP,
    { "Off", "NORAINBOW" },
    { "Scroll", "RAINBOW BARS=SCROLL SPEED=1" },
    { "Scroll Slowly", "RAINBOW BARS=SCROLL SPEED=3" },
    { "Scroll Very Slowly", "RAINBOW BARS=SCROLL SPEED=8" },
    { "Ride the Hop", "RAINBOW BARS=JUMP JUMP" },
    { 0, 0 } };

static const struct HcPreset hcGradients[] = {
    HCP_KEEP,
    { "Built-in Rainbow", "RAINBOW GRADIENT=NONE" },
    { "Fire", "RAINBOW " HCG_FIRE },
    { "Ocean", "RAINBOW " HCG_OCEAN },
    { "Forest", "RAINBOW " HCG_FOREST },
    { "Sunset", "RAINBOW " HCG_SUNSET },
    { "Neon", "RAINBOW " HCG_NEON },
    { "Amber", "RAINBOW " HCG_AMBER },
    { "Grey", "RAINBOW " HCG_GREY },
    { 0, 0 } };

/* The Gradient page dropdown is this family without Keep Current, then Custom Gradient: list entry i is
   hcGradients[i + 1], entry 0 the Built-in Rainbow, entry hcGradCount() Custom Gradient. Every line here ends in its
   GRADIENT word. */
#define HCG_CUSTOM "Custom Gradient"
static WORD hcGradCount(void) { WORD n = 0; while (hcGradients[n + 1].name) n++; return n; }
/* the stops of list entry i into st (room for GRADMAX): their count, 0 for the Built-in Rainbow, -1 for a bad line */
static WORD hcGradStops(WORD i, ULONG *st)
{
    const char *s = strstr(hcGradients[i + 1].line, "GRADIENT=");
    return s ? gradParse((const UBYTE *)s + 9, st) : -1;
}
/* the list entry that shows these n stops: a named one when they are its stops, else Custom Gradient */
static WORD hcGradFind(const ULONG *st, WORD n)
{
    ULONG g[GRADMAX];
    WORD i, c = hcGradCount();
    for (i = 0; i < c; i++) if (hcGradStops(i, g) == n && !memcmp(g, st, (size_t)n * sizeof(ULONG))) return i;
    return c;
}

struct HcFamily { const char *label; const struct HcPreset *p; };
static const struct HcFamily hcFamilies[] = {
    { "Quick Preset", hcLooks },
    { "Shape", hcShapes },
    { "Blink", hcBlinks },
    { "Colour", hcColours },
    { "Hop", hcHops },
    { "Typing", hcTypings },
    { "Rainbow Bars", hcBars },
    { "Rainbow Colours", hcGradients } };
#define HCP_NFAMILY 8

#endif
