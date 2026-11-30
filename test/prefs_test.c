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
    char buf[400], *w;
    strcpy(buf, line);
    for (w = strtok(buf, " "); w; w = strtok(NULL, " ")) {
        char *v = strchr(w, '=');
        if (v) *v++ = 0;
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
        else if (!strcmp(w, "GRADIENT")) { p->ngrad = gradParse((const UBYTE *)v, p->grad); CHECK(p->ngrad >= 0, "GRADIENT=%s refused", v); }
    }
}

static void readLine(const char *line, struct HcPrefs *p)
{
    memset(p, 0, sizeof *p); p->pen = p->rgb = -1;
    readOnto(line, p);
}

static void roundTrip(const struct HcPrefs *in, const char *name)
{
    char line[300];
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
    char txt[GRADMAX * 10 + 1], line[300];
    WORD n, i;

    roundTrip(&p, "defaults");
    hcWrite(&p, line);
    CHECK(!strcmp(line, "ON=500 OFF=500 STYLE=BLOCK WIDTH=2 COLOR=NONE NORAINBOW SPEED=1 NOJUMP HEIGHT=16 HOP=400 LEAD=11 BARS=SCROLL TYPING=JUMP GRADIENT=NONE"),
          "defaults line: %s", line);
    p.on = 300, p.off = 700, p.pen = 3, p.rgb = 0x12AB0F, p.style = HCP_UNDERLINE, p.width = 4, p.rainbow = 1, p.speed = 3;
    p.jump = 1, p.height = 6, p.hop = 240, p.lead = -5, p.bars = 1, p.still = 1, p.quiet = 1;
    p.ngrad = 3, p.grad[0] = 0x00FF0000, p.grad[1] = (33UL << 24) | 0x00FF00, p.grad[2] = (100UL << 24) | 0x0000FF;
    roundTrip(&p, "everything set");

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
                           q.height = 20, q.hop = 300, q.still = 1, q.bars = 1, q.ngrad = 2, q.grad[0] = 0x0000FF, q.grad[1] = (50UL << 24) | 0xFFFFFF;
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

    printf(bad ? "[ERROR] %d prefs or gradient cases wrong\n" : "[OK] prefs line round trip, gradient table\n", bad);
    return bad != 0;
}
