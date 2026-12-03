/* The towers viewer: the billboard LEDs as a field of towers in a dark blue void, in the
 * style of a certain 2000-era console boot screen (towers.h builds the scene, tw_gl.h draws
 * it). The screen stays black until the first LED frame that isn't all dark, then the boot
 * animation plays (towers rising out of the haze; with the CRT look the CRT powers on first,
 * else it fades in) and blends into the LEDs; when the game goes away it fades back to black.
 * Keys: 0 drift / static camera, 9 native / lowres, 8 the CRT look (saved right away). */
#pragma once
#include "../src/viewer.h"
#include "tw_gl.h"

/* ---- menu ---- */

#define TW_F(f) offsetof(struct tw_cfg, f)
static const char *const tw_cam_names[] = {"STATIC", "DRIFT"};
static const char *const tw_res_names[] = {"NATIVE", "LOW-RES"};
static const char *const tw_up_names[] = {"BLOCKY", "SMOOTH"};
static const char *const tw_lsize_names[] = {"FINE", "TV"};
static const char *const tw_rows_names[] = {"FIXED", "ONE PER LINE"};

static void tw_patch_square(void *cfg)
{
    struct tw_cfg *c = (struct tw_cfg *)cfg;
    c->patchy = c->patchx; /* square patches */
}

enum { TW_PAGE_MAIN, TW_PAGE_CRT, TW_PAGE_LOOK, TW_NPAGES };

static const struct menu_item tw_menu_main[] = {
    {MENU_ENUM, "CAMERA", "drift", TW_F(drift), 0, 1, 1, tw_cam_names, 0, NULL},
    {MENU_ENUM, "RESOLUTION", "lowres", TW_F(lowres), 0, 1, 1, tw_res_names, 0, NULL},
    {MENU_ENUM, "UPSCALE", "smooth", TW_F(smooth), 0, 1, 1, tw_up_names, 0, NULL},
    {MENU_ENUM, "CRT LOOK", "crt", TW_F(crt), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_SUB, "CRT AND COMPOSITE", NULL, 0, 0, 0, 0, NULL, TW_PAGE_CRT, NULL},
    {MENU_SUB, "TOWERS AND LIGHTS", NULL, 0, 0, 0, 0, NULL, TW_PAGE_LOOK, NULL},
    {MENU_RESET, "RESET TO DEFAULTS", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_CLOSE, "CLOSE", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_item tw_menu_crt[] = {
    {MENU_ENUM, "SCANLINES", "scan", TW_F(scan), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "LINE SIZE", "lsize", TW_F(lsize), 0, 1, 1, tw_lsize_names, 0, NULL},
    {MENU_ENUM, "LOW-RES ROWS", "rowmatch", TW_F(rowmatch), 0, 1, 1, tw_rows_names, 0, NULL},
    {MENU_ENUM, "COLOUR BLEED", "bleed", TW_F(bleed), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "RINGING", "ring", TW_F(ring), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "DOT CRAWL", "crawl", TW_F(crawl), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "NOISE", "noise", TW_F(noise), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "PERSISTENCE", "persist", TW_F(persist), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "HALATION", "halo", TW_F(halo), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "CONVERGENCE", "conv", TW_F(conv), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "INTERLACE", "interlace", TW_F(interlace), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_item tw_menu_look[] = {
    {MENU_FLOAT, "BRIGHTNESS", "gain", TW_F(grid.gain), 2, 20, 1, NULL, 0, NULL},
    {MENU_FLOAT, "BLOOM", "bloom", TW_F(bloom), 0, 1.5f, 0.1f, NULL, 0, NULL},
    {MENU_INT, "FLOATING LIGHTS", "orbs", TW_F(orbs), 0, 20, 1, NULL, 0, NULL},
    {MENU_INT, "TOWERS PER LED", "patch", TW_F(patchx), 1, 4, 1, NULL, 0, tw_patch_square},
    {MENU_FLOAT, "HEIGHT VARIATION", "jitter", TW_F(jitter), 0, 6, 0.5f, NULL, 0, NULL},
    {MENU_FLOAT, "RADIATE REACH", "reach", TW_F(reach), 1, 15, 1, NULL, 0, NULL},
    {MENU_FLOAT, "RADIATE DELAY", "delay", TW_F(delay), 0, 0.1f, 0.01f, NULL, 0, NULL},
    {MENU_FLOAT, "DISPLAY SIZE", "dsize", TW_F(dsize), 0.4f, 1, 0.04f, NULL, 0, NULL},
    {MENU_FLOAT, "BOOT LENGTH", "boot", TW_F(bootlen), 0, 10, 0.5f, NULL, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_page tw_pages[TW_NPAGES] = {
    {"TOWERS", tw_menu_main}, {"CRT AND COMPOSITE", tw_menu_crt}, {"TOWERS AND LIGHTS", tw_menu_look}};

/* Settings only (keeps the LED wiring and the mode). */
static void tw_vreset(void *cfg)
{
    struct tw_cfg *c = (struct tw_cfg *)cfg, d = tw_defaults;
    d.grid = c->grid;
    d.grid.gain = tw_defaults.grid.gain;
    d.mode = c->mode;
    *c = d;
}

static const char tw_help[] =
    "TOWERS (-viewer towers): the LEDs as a field of towers. The boot animation\n"
    "plays when the game sends its first LEDs, then the LEDs take over.\n"
    "  -static\tstraight-down camera (default: slow drift)\n"
    "  -native\trender at the screen's resolution (default: PS2-like lowres,\n"
    "\t\t-lines N rows (default 448) scaled up)\n"
    "  -blocky\tlowres: sharp pixels instead of smooth scaling\n"
    "  -boot S\tseconds of boot animation before the LEDs (default 4)\n"
    "  -nocrt\tno scanlines / CRT look (default on)\n"
    "  -scan N  -bleed N  -ring N  -crawl N  -noise N  -persist N  -halo N\n"
    "  -conv N\tCRT and composite effects, 0 = off .. 3 = high\n"
    "  -interlace N  -lsize N (0 fine, 1 TV)  -rowmatch 1 (lowres: a row per line)\n"
    "  -patch N\ttowers per LED, N x N (default 2)\n"
    "  -jitter F\ttower height variation (default 3)\n"
    "  -gain F\tbrightness (default 10)\n"
    "  -bloom F  -orbs N  -dsize F  -reach F  -delay F  -zoom F\n"
    "  -nofiller\tonly the display, no towers around it\n"
    "KEYS: 0 drift / static, 9 lowres / native, 8 CRT look on / off\n";

/* ---- the viewer ---- */

struct tw_view {
    struct tw r;
    struct twgl tg;
    float t;
    float on_t; /* seconds since the screen turned on (CRT power-on) */
};

static int tw_vparse(void *cfg, const char *a, const char *v) { return tw_parse_opt((struct tw_cfg *)cfg, a, v); }

static const char *tw_vcheck(const void *cfg)
{
    const struct render_cfg *g = &((const struct tw_cfg *)cfg)->grid;
    if (g->rows < 1 || g->lcols < 0 || g->rcols < 0 || g->rows * g->lcols > 53 || g->rows * g->rcols > 63 ||
        g->lcols + g->rcols < 1 || g->rows > TW_MAXR || g->lcols + g->rcols > TW_MAXC)
        return "grid doesn't fit the board LED counts (board 0: 53, board 1: 63)";
    return NULL;
}

static void *tw_vinit(const void *cfg, const struct vw_svc *svc)
{
    (void)svc;
    struct tw_view *s = (struct tw_view *)calloc(1, sizeof *s);
    if (s) {
        tw_init(&s->r, (const struct tw_cfg *)cfg);
        s->on_t = 1e3f; /* long on */
    }
    return s;
}

static int tw_vgl_init(void *st, struct crt *g)
{
    struct tw_view *s = (struct tw_view *)st;
    return twgl_init(&s->tg, g, &s->r);
}

static void tw_vconfig(void *st, const void *cfg) { ((struct tw_view *)st)->r.c = *(const struct tw_cfg *)cfg; }

static int tw_vkey(void *st, void *cfg, int ch)
{
    (void)st;
    struct tw_cfg *c = (struct tw_cfg *)cfg;
    switch (ch) {
    case '0': c->drift = !c->drift; break;
    case '9': c->lowres = !c->lowres; break;
    case '8': c->crt = !c->crt; break;
    default: return 0;
    }
    return VW_CHANGED | VW_SAVE;
}

static void tw_vpower_off(void *st) { tw_start_black(&((struct tw_view *)st)->r); }

static int tw_vupdate(void *st, const struct vw_in *in)
{
    struct tw_view *s = (struct tw_view *)st;
    int was_black = s->r.phase == TW_BLACK;
    tw_update(&s->r, in->b0, in->b1, in->dt);
    tw_tick(&s->r, in->live, in->live, in->dt);
    if (was_black && s->r.phase != TW_BLACK) { /* turned on */
        s->on_t = 0;
        if (s->r.c.crt)
            s->r.fade = 1; /* the CRT power-on instead of the fade in */
    } else
        s->on_t += in->dt;
    if (s->r.c.crt && s->on_t < CRT_POWER_LEN) { /* the boot waits for the CRT power-on */
        s->r.rise = 0;
        s->r.since = 0;
    }
    s->t = in->t;
    return s->r.phase == TW_BLACK ? VW_IDLE | VW_OFF : 0;
}

static int tw_vrender(void *st, struct crt *g, int W, int H, unsigned target)
{
    struct tw_view *s = (struct tw_view *)st;
    return twgl_render(&s->tg, g, &s->r, s->t, s->on_t, W, H, target);
}

static void tw_vdescribe(void *st, char *buf, size_t n)
{
    (void)st;
    snprintf(buf, n, "(0 drift/static, 9 native/lowres, 8 CRT, Esc quit)");
}

static void tw_vfree(void *st, struct crt *g)
{
    struct tw_view *s = (struct tw_view *)st;
    if (g)
        twgl_free(&s->tg, g);
    free(s);
}

static const struct viewer vw_towers = {
    .name = "towers", .title = "TOWERS", .help = tw_help, .win_w = 960, .win_h = 540,
    .cfg_size = sizeof(struct tw_cfg), .defaults = &tw_defaults, .grid_off = offsetof(struct tw_cfg, grid),
    .parse_opt = tw_vparse, .check = tw_vcheck, .pages = tw_pages, .npages = TW_NPAGES, .reset = tw_vreset,
    .init = tw_vinit, .gl_init = tw_vgl_init, .config = tw_vconfig, .key = tw_vkey, .power_off = tw_vpower_off,
    .update = tw_vupdate, .render = tw_vrender, .describe = tw_vdescribe, .free = tw_vfree,
};
