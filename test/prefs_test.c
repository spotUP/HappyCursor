/* host test: the prefs line (hcprefs.h) writes back to the same settings, every word is in HC_TEMPLATE,
   and the gradient (grad.h) parses, formats and fills the rainbow table as a ring. run: make test */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define HC_HOST_TEST
typedef unsigned char UBYTE; typedef short WORD; typedef unsigned short UWORD;
typedef int LONG; typedef unsigned int ULONG;   /* 32 bits on the host, as on the Amiga */
struct Message { int unused; };
#include "../include/happycursor.h"
#include "../grad.h"
#include "../hcprefs.h"
#include "../hcpresets.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

/* is KEY a word of HC_TEMPLATE (as ReadArgs would match it)? */
static int inTemplate(const char *key, int keyed)
{
    char t[] = HC_TEMPLATE, *w, *sp;
    for (w = strtok_r(t, ",", &sp); w; w = strtok_r(NULL, ",", &sp)) {
        size_t n = strcspn(w, "/");
        if (n == strlen(key) && !strncmp(w, key, n)) return keyed ? strstr(w, "/K") != NULL : strstr(w, "/S") != NULL;
    }
    return 0;
}

/* a stand-in for ReadArgs over HC_TEMPLATE: KEY=value and switches into prefs, on top of what p holds
   (as readLine in HappyCursorPrefs.c) */
static void readOnto(const char *line, struct HcPrefs *p)
{
    char buf[HCP_LINEMAX], *w, *next;
    strcpy(buf, line);
    for (w = buf; *w; w = next) {   /* words end at a space outside quotes */
        char *v, *e = w;
        int quoted = 0;
        for (; *e && (quoted || *e != ' '); e++) if (*e == '"') quoted = !quoted;
        next = *e ? e + 1 : e;
        *e = 0;
        if (!*w) continue;
        v = strchr(w, '=');
        if (v) *v++ = 0;
        if (v && *v == '"') { v++; if (e > v && e[-1] == '"') e[-1] = 0; }
        CHECK(inTemplate(w, v != NULL), "word %s not in HC_TEMPLATE as %s", w, v ? "/K" : "/S");
        if (!v) {
            if (!strcmp(w, "RAINBOW")) p->rainbow = 1;
            else if (!strcmp(w, "JUMP")) p->jump = 1;
            else if (!strcmp(w, "NORAINBOW")) p->rainbow = 0;
            else if (!strcmp(w, "NOJUMP")) p->jump = 0;
            else if (!strcmp(w, "QUIET")) p->quiet = 1;
        } else if (!strcmp(w, "ON")) p->on = atoi(v);
        else if (!strcmp(w, "OFF")) p->off = atoi(v);
        else if (!strcmp(w, "STYLE")) p->style = v[0] == 'B' ? 1 : v[0] == 'L' ? 2 : 3;
        else if (!strcmp(w, "WIDTH")) p->width = atoi(v);
        else if (!strcmp(w, "PEN")) p->pen = atoi(v);
        else if (!strcmp(w, "COLOR")) p->rgb = strcmp(v, "NONE") ? (LONG)strtol(v + 1, NULL, 16) : -1, p->pen = strcmp(v, "NONE") ? p->pen : -1;
        else if (!strcmp(w, "SPEED")) p->speed = atoi(v);
        else if (!strcmp(w, "HEIGHT")) p->height = atoi(v);
        else if (!strcmp(w, "HOP")) p->hop = atoi(v);
        else if (!strcmp(w, "LEAD")) p->lead = atoi(v);
        else if (!strcmp(w, "BARS")) p->bars = v[0] == 'J';
        else if (!strcmp(w, "TYPING")) p->still = v[0] == 'S';
        else if (!strcmp(w, "GADGETS")) p->gadgets = !strcmp(v, "ON");
        else if (!strcmp(w, "EDITORS")) p->editors = !strcmp(v, "ON");
        else if (!strcmp(w, "API")) p->api = !strcmp(v, "ON");
        else if (!strcmp(w, "EXCLUDE")) { memset(p->excl, 0, sizeof p->excl); strcpy(p->excl, v); }
        else if (!strcmp(w, "GRADIENT")) { p->ngrad = gradParse((const UBYTE *)v, p->grad); CHECK(p->ngrad >= 0, "GRADIENT=%s refused", v); }
    }
}

static void readLine(const char *line, struct HcPrefs *p)
{
    memset(p, 0, sizeof *p); p->pen = p->rgb = p->editors = -1;
    readOnto(line, p);
}

static void roundTrip(const struct HcPrefs *in, const char *name)
{
    char line[HCP_LINEMAX];
    struct HcPrefs out, want = *in;
    int i;
    for (i = want.ngrad > 0 ? want.ngrad : 0; i < GRADMAX; i++) want.grad[i] = 0; /* stops past ngrad are never written */
    in = &want;
    hcWrite(in, line);
    readLine(line, &out);
    CHECK(!memcmp(in, &out, sizeof out), "%s: line \"%s\" reads back different", name, line);
}

int main(void)
{
    struct HcPrefs p = hcDefaults;
    ULONG st[GRADMAX], tab[GRADLEN];
    char txt[GRADMAX * 10 + 1], line[HCP_LINEMAX];
    WORD n, i;

    roundTrip(&p, "defaults");
    hcWrite(&p, line);
    /* = happycursor.c: static struct Cfg cfg, in the units of the line (ON/OFF 25 ticks, HOP 40 half ticks of 20 ms) */
    CHECK(!strcmp(line, "ON=500 OFF=500 STYLE=BLOCK WIDTH=2 COLOR=NONE NORAINBOW SPEED=1 NOJUMP HEIGHT=16 HOP=400 LEAD=4 BARS=SCROLL TYPING=STILL"
                        " GADGETS=ON API=ON EXCLUDE=\"\" GRADIENT=NONE"),
          "defaults line: %s", line);
    {   /* every word of the template is written by hcWrite or is one the prefs line never needs */
        static const char *const never[] = { "RATE", "RAINBOW", "JUMP", "QUIT", "PEN", "QUIET", "EDITORS", NULL };   /* EDITORS: written only when the line had it (editors >= 0);  RATE is ON and OFF in one; the switches are written as NORAINBOW, NOJUMP or not at all */
        char t[] = HC_TEMPLATE, *w, *sp;
        for (w = strtok_r(t, ",", &sp); w; w = strtok_r(NULL, ",", &sp)) {
            char key[32];
            int k, skip = 0;
            size_t len = strcspn(w, "/");
            memcpy(key, w, len), key[len] = 0;
            for (k = 0; never[k]; k++) if (!strcmp(never[k], key)) skip = 1;
            if (!skip) { char *at = strstr(line, key); CHECK(at && (at == line || at[-1] == ' '), "template word %s is not in the defaults line", key); }
        }
    }
    p.on = 300, p.off = 700, p.pen = 3, p.rgb = 0x12AB0F, p.style = HCP_UNDERLINE, p.width = 4, p.rainbow = 1, p.speed = 3;
    p.jump = 1, p.height = 6, p.hop = 240, p.lead = -5, p.bars = 1, p.still = 0, p.quiet = 1;
    p.gadgets = 0, p.api = 0, strcpy(p.excl, "Shell Process,ed,More");   /* a name with a space: the line quotes the list */
    p.ngrad = 3, p.grad[0] = 0x00FF0000, p.grad[1] = (33UL << 24) | 0x00FF00, p.grad[2] = (100UL << 24) | 0x0000FF;
    p.editors = 1, roundTrip(&p, "everything set");
    p.editors = 0, roundTrip(&p, "editors off");
    p.editors = 1;
    hcWrite(&p, line);
    CHECK(strstr(line, " TYPING=JUMP QUIET GADGETS=OFF API=OFF EDITORS=ON EXCLUDE=\"Shell Process,ed,More\" GRADIENT=") != NULL, "everything line: %s", line);
    {   /* the longest line fits the buffers (HCP_LINEMAX here, pline in happycursor.c) */
        struct HcPrefs big = p;
        WORD k;
        big.on = big.off = 10000, big.pen = 255, big.hop = 10000, big.lead = -100, big.ngrad = GRADMAX;
        for (k = 0; k < GRADMAX; k++) big.grad[k] = ((ULONG)(100 - k) << 24) | 0xFFFFFF;
        memset(big.excl, 'x', HC_EXCLMAX - 1), big.excl[HC_EXCLMAX - 1] = 0;
        CHECK(hcWrite(&big, line) < 560, "longest line is %d characters", (int)strlen(line));
    }
    {   /* the EXCLUDE list as the Programs page edits it */
        char l[HC_EXCLMAX] = "", name[HC_EXCLMAX], longName[HC_EXCLMAX + 4];
        CHECK(hcExCount(l) == 0, "empty list counts %d", hcExCount(l));
        CHECK(hcExAdd(l, " Shell Process ") && hcExAdd(l, "ed") && hcExAdd(l, "More") && !strcmp(l, "Shell Process,ed,More"), "add: %s", l);
        CHECK(!hcExAdd(l, "") && !hcExAdd(l, "  ") && !hcExAdd(l, "a,b") && !hcExAdd(l, "a\"b") && !strcmp(l, "Shell Process,ed,More"), "bad name taken: %s", l);
        memset(longName, 'y', sizeof longName - 1), longName[sizeof longName - 1] = 0;
        CHECK(!hcExAdd(l, longName), "name past the list size taken");
        hcExGet(l, 1, name);
        CHECK(hcExCount(l) == 3 && !strcmp(name, "ed"), "count %d, name 1 %s", hcExCount(l), name);
        hcExRemove(l, 1); CHECK(!strcmp(l, "Shell Process,More"), "remove middle: %s", l);
        hcExRemove(l, 1); CHECK(!strcmp(l, "Shell Process"), "remove last: %s", l);
        hcExRemove(l, 0); CHECK(!l[0] && hcExCount(l) == 0, "remove only: %s", l);
    }

    /* gradient text */
    CHECK(gradParse((const UBYTE *)"NONE", st) == 0, "NONE");
    CHECK(gradParse((const UBYTE *)"50:00ff00,0:#FF0000", st) == 2 && st[0] == 0xFF0000 && st[1] == ((50UL << 24) | 0xFF00), "sorted parse");
    gradFormat(st, 2, txt);
    CHECK(!strcmp(txt, "0:FF0000,50:00FF00"), "format: %s", txt);
    CHECK(gradParse((const UBYTE *)"101:FF0000", st) < 0, "pos over 100 taken");
    CHECK(gradParse((const UBYTE *)"5:FF00", st) < 0, "short colour taken");
    CHECK(gradParse((const UBYTE *)"5:FF0000,5:00FF00", st) < 0, "two stops at one place taken");
    CHECK(gradParse((const UBYTE *)"5:FF0000,", st) < 0, "trailing comma taken");
    CHECK(gradParse((const UBYTE *)"0:000000,1:0,2:0,3:0,4:0,5:0,6:0,7:0,8:0,9:0,10:0,11:0,12:0,13:0,14:0,15:0,16:0", st) < 0, "17 stops taken");

    /* table: red at 0, green at 50 %: exact stops, straight blend, and the ring back to red */
    n = gradParse((const UBYTE *)"0:FF0000,50:00FF00", st);
    gradTable(st, n, tab);
    CHECK(tab[0] == 0xFF0000 && tab[96] == 0x00FF00, "stop colours %06X %06X", tab[0], tab[96]);
    for (i = 0; i < GRADLEN; i++) {   /* the rising gun is 255 * j / 96, the falling one 255 minus that, rounded down */
        ULONG j = i < 96 ? i : i - 96, up = 255 * j / 96, r = tab[i] >> 16, g = (tab[i] >> 8) & 255;
        CHECK(i < 96 ? g == up && r == 255 - up : r == up && g == 255 - up, "blend %d: %06X", i, tab[i]);
        CHECK((tab[i] & 255) == 0, "blue leaks at %d", i);
    }
    n = gradParse((const UBYTE *)"40:123456", st);
    gradTable(st, n, tab);
    for (i = 0; i < GRADLEN; i++) CHECK(tab[i] == 0x123456, "one stop not solid at %d", i);
    CHECK(gradIndex(100) == GRADLEN - 1 && gradIndex(50) == 96 && gradIndex(1) == 1, "index");

    /* presets: every line reads with the template words, fits the sliders, changes something, and round-trips */
    {
        static const LONG rg[][2] = { { HCR_WIDTH }, { HCR_TIME }, { HCR_SPEED }, { HCR_LEAD }, { HCR_HEIGHT }, { HCR_HOP } };
        int f, k, count = 0;
        for (f = 0; f < HCP_NFAMILY; f++) {
            const struct HcPreset *e = hcFamilies[f].p;
            CHECK(e[0].name && !strcmp(e[0].name, "Keep Current") && !e[0].line, "%s: entry 0 not Keep Current", hcFamilies[f].label);
            for (k = 1; e[k].name; k++) {
                struct HcPrefs q = hcDefaults, d = hcDefaults;
                char name[80];
                CHECK(k < HCP_PRESETMAX, "%s: more than %d presets", hcFamilies[f].label, HCP_PRESETMAX - 1);
                CHECK(e[k].line != NULL && strlen(e[k].name) <= 20, "%s / %s: no line or name too long", hcFamilies[f].label, e[k].name);
                if (!e[k].line) continue;
                if (f > 0) q.style = HCP_UNDERLINE, q.width = 7, q.on = q.off = 1000, q.rgb = 0x123456, q.rainbow = 1, q.speed = 5, q.jump = 1,
                           q.height = 20, q.hop = 300, q.still = 0, q.bars = 1, q.ngrad = 2, q.grad[0] = 0x0000FF, q.grad[1] = (50UL << 24) | 0xFFFFFF;
                {   /* a part preset must change the defaults or a window set otherwise */
                    struct HcPrefs before = q;
                    readOnto(e[k].line, &q);
                    readOnto(e[k].line, &d);
                    CHECK(f == 0 || memcmp(&before, &q, sizeof q) || memcmp(&hcDefaults, &d, sizeof d), "%s / %s changes nothing", hcFamilies[f].label, e[k].name);
                    if (f > 0) roundTrip(&d, e[k].name);
                }
                CHECK(q.width >= rg[0][0] && q.width <= rg[0][1] && q.on >= rg[1][0] && q.on <= rg[1][1] && q.off >= rg[1][0] && q.off <= rg[1][1]
                      && q.speed >= rg[2][0] && q.speed <= rg[2][1] && q.lead >= rg[3][0] && q.lead <= rg[3][1]
                      && q.height >= rg[4][0] && q.height <= rg[4][1] && q.hop >= rg[5][0] && q.hop <= rg[5][1],
                      "%s / %s: a value is outside its slider", hcFamilies[f].label, e[k].name);
                snprintf(name, sizeof name, "preset %s / %s", hcFamilies[f].label, e[k].name);
                roundTrip(&q, name);
                count++;
            }
        }
        printf("[INFO] %d presets in %d families\n", count, HCP_NFAMILY);
    }

    /* the Gradient page dropdown (hcGradCount, hcGradStops, hcGradFind): every named gradient parses, is found again
       by its stops, and is written and read back as the GRADIENT of its preset line */
    {
        WORD c = hcGradCount(), k;
        ULONG back[GRADMAX];
        CHECK(c + 1 <= HCP_PRESETMAX && c >= 2 && !strcmp(hcGradients[1].name, "Built-in Rainbow") && hcFamilies[HCP_NFAMILY - 1].p == hcGradients,
              "gradient list: %d names", c);
        for (k = 0; k < c; k++) {
            const char *nm = hcGradients[k + 1].name, *ln = hcGradients[k + 1].line, *g = strstr(ln, "GRADIENT=");
            struct HcPrefs q = hcDefaults;
            memset(st, 0, sizeof st);
            n = hcGradStops(k, st);
            CHECK(g && !strchr(g, ' '), "%s: GRADIENT is not the last word of its line", nm);
            CHECK(k ? n > 0 : n == 0, "%s: %d stops", nm, n);
            if (n < 0 || !g) continue;
            CHECK(hcGradFind(st, n) == k, "%s: its stops select entry %d, not %d", nm, hcGradFind(st, n), k);
            q.rainbow = 1, q.ngrad = n, memcpy(q.grad, st, sizeof st);
            roundTrip(&q, nm);
            hcWrite(&q, line);
            CHECK(strlen(line) >= strlen(g) && !strcmp(line + strlen(line) - strlen(g), g), "%s: written as \"%s\", not %s", nm, line, g);
            if (n > 0) { gradFormat(st, n, txt); CHECK(gradParse((const UBYTE *)txt, back) == n && !memcmp(back, st, n * sizeof(ULONG)), "%s: %s parses back different", nm, txt); }
            if (n > 0) { st[0] ^= 1; CHECK(hcGradFind(st, n) == c, "%s with one colour changed is not Custom Gradient", nm); }
        }
        st[0] = 0x123456;
        CHECK(hcGradFind(st, 1) == c && hcGradFind(st, 0) == 0, "one odd stop is not Custom Gradient, or no stops not Built-in Rainbow");
        printf("[INFO] %d named gradients in the Gradient page list, then %s\n", c, HCG_CUSTOM);
    }

    /* COLOR as HappyCursor takes it: #, $ or 0x is a colour, a bare number a pen */
    CHECK(hcHexColor("0xFF8000") == 0xFF8000 && hcHexColor("0Xff8000") == 0xFF8000 && hcHexColor("#00ff00") == 0xFF00 && hcHexColor("$000001") == 1 && hcHexColor("FF8000") == 0xFF8000, "hex colour");
    CHECK(hcHexColor("0x12345") < 0 && hcHexColor("0x1234567") < 0 && hcHexColor("#12345G") < 0 && hcHexColor("") < 0, "bad hex colour taken");
    { const char *a = "0x112233", *b = "0", *c = "12"; CHECK(hcHexSkip(a) == a + 2 && hcHexSkip(b) == b && hcHexSkip(c) == c, "hex prefix"); }
    printf(bad ? "[ERROR] %d prefs or gradient cases wrong\n" : "[OK] prefs line round trip, gradient table\n", bad);
    return bad != 0;
}
