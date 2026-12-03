/* The sgb viewer: the billboard LEDs on a Game Boy screen inside a Super Game Boy border,
 * through the shared composite / CRT look (sgb.h builds the picture, sgb_gl.h draws it).
 * The border is border.png next to the exe (or -border FILE), 256 pixels wide or a whole
 * multiple; without one (or with -builtin) it's the built-in SEGA CHUNITHM parody. Likewise
 * intro.png (or -intro FILE): a boot animation, 256 x 224 pictures stacked top to bottom,
 * played when the screen turns on (together with the CRT power-on) if its last picture is the
 * border in use. Those two files
 * are never part of the exe or the repository. */
#pragma once
#include "../src/viewer.h"
#include "sgb_gl.h"

#define SGB_PATH 1024
struct sgb_vcfg {
    struct sgb_cfg c; /* first: the menu offsets are into it */
    char border[SGB_PATH], intro[SGB_PATH]; /* given on the command line (UTF-8), else "" */
};

static const struct sgb_vcfg sgb_vdefaults = {.c = sgb_defaults};

/* ---- menu ---- */

#define SGB_F(f) offsetof(struct sgb_cfg, f)
static const char *const sgb_m_colors[] = {"GREEN", "GBC", "GBC LCD"};
static const char *const sgb_m_aspect[] = {"SQUARE", "8:7"};
static const char *const sgb_m_res[] = {"NATIVE", "QUARTER", "SNES LINES"};
static const char *const sgb_m_lsize[] = {"FINE", "TV"};
static const char *const sgb_m_bg[] = {"LETTERBOX", "EXTEND"};
static const char *const sgb_m_border[] = {"FILE", "BUILT-IN"};

enum { SGB_PAGE_MAIN, SGB_PAGE_CRT, SGB_NPAGES };

static const struct menu_item sgb_menu_main[] = {
    {MENU_ENUM, "COLOURS", "color", SGB_F(color), 0, 2, 1, sgb_m_colors, 0, NULL},
    {MENU_ENUM, "AUTO EXPOSURE", "auto", SGB_F(autoexp), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_FLOAT, "BRIGHTNESS", "gain", SGB_F(grid.gain), 2, 20, 1, NULL, 0, NULL},
    {MENU_ENUM, "PIXEL ASPECT", "par", SGB_F(par), 0, 1, 1, sgb_m_aspect, 0, NULL},
    {MENU_ENUM, "BORDER", "builtin", SGB_F(builtin), 0, 1, 1, sgb_m_border, 0, NULL},
    {MENU_ENUM, "BACKGROUND", "bg", SGB_F(bg), 0, 1, 1, sgb_m_bg, 0, NULL},
    {MENU_ENUM, "CRT LOOK", "crt", SGB_F(crt), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_ENUM, "RESOLUTION", "res", SGB_F(res), 0, 2, 1, sgb_m_res, 0, NULL},
    {MENU_SUB, "CRT AND COMPOSITE", NULL, 0, 0, 0, 0, NULL, SGB_PAGE_CRT, NULL},
    {MENU_ENUM, "BOOT ANIMATION", "boot", SGB_F(boot), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_RESET, "RESET TO DEFAULTS", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_CLOSE, "CLOSE", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_item sgb_menu_crt[] = {
    {MENU_ENUM, "SCANLINES", "scan", SGB_F(scan), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "LINE SIZE", "lsize", SGB_F(lsize), 0, 1, 1, sgb_m_lsize, 0, NULL},
    {MENU_ENUM, "COLOUR BLEED", "bleed", SGB_F(bleed), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "RINGING", "ring", SGB_F(ring), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "DOT CRAWL", "crawl", SGB_F(crawl), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "NOISE", "noise", SGB_F(noise), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "PERSISTENCE", "persist", SGB_F(persist), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "HALATION", "halo", SGB_F(halo), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "CONVERGENCE", "conv", SGB_F(conv), 0, 3, 1, menu_level, 0, NULL},
    {MENU_ENUM, "INTERLACE", "interlace", SGB_F(interlace), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_FLOAT, "BLOOM", "bloom", SGB_F(bloom), 0, 1.5f, 0.1f, NULL, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_page sgb_pages[SGB_NPAGES] = {{"SUPER GAME BOY", sgb_menu_main},
                                                       {"CRT AND COMPOSITE", sgb_menu_crt}};

/* Settings only (keeps the LED wiring and the picture files). */
static void sgb_vreset(void *cfg)
{
    struct sgb_cfg *c = &((struct sgb_vcfg *)cfg)->c, d = sgb_defaults;
    d.grid = c->grid;
    d.grid.gain = sgb_defaults.grid.gain;
    *c = d;
}

static const char sgb_help[] =
    "SUPER GAME BOY (-viewer sgb): the LEDs on a Game Boy screen inside a Super\n"
    "Game Boy border, through a CRT. The border is border.png next to the exe if\n"
    "it's there (256 pixels wide, or 512, 768, 1024, ...), else the built-in SEGA\n"
    "CHUNITHM one. intro.png next to it is a boot animation (256x224 pictures\n"
    "stacked top to bottom), played if it ends on that border.\n"
    "  -color X\tgreen, gbc (default) or lcd (GBC screen colours)\n"
    "  -noauto\tno auto exposure (default: dim scenes are lifted, up to 4x)\n"
    "  -gain F\tbrightness (default 10)\n"
    "  -par\t8:7 SNES pixel aspect (default: square pixels)\n"
    "  -letterbox\tblack around the picture (default: -extend, the border's\n"
    "\t\touter colour fills the screen)\n"
    "  -noboot\tskip the boot animation\n"
    "  -nocrt\tplain sharp pixels (default: CRT look)\n"
    "  -res X\twhere the CRT runs: native, quarter (half width and height)\n"
    "\t\tor lines (default: the SNES's 224 lines, one scanline each)\n"
    "  -scan N  -bleed N  -ring N  -crawl N  -noise N  -persist N  -halo N\n"
    "  -conv N\tCRT and composite effects, 0 = off .. 3 = high\n"
    "  -interlace N  -lsize N (0 fine, 1 TV)  -bloom F\n"
    "  -builtin\tthe built-in border even if there's a border.png\n"
    "  -border FILE\tanother border picture\n"
    "  -intro FILE\tanother boot animation\n";

/* ---- the viewer ---- */

struct sgb_view {
    struct sgb s;
    struct sgl sl;
    float dt;
};

static int sgb_vparse(void *cfg, const char *a, const char *v)
{
    struct sgb_vcfg *c = (struct sgb_vcfg *)cfg;
    char *path = !strcmp(a, "-border") ? c->border : !strcmp(a, "-intro") ? c->intro : NULL;
    if (!path)
        return sgb_parse_opt(&c->c, a, v);
    if (!v || !v[0] || strlen(v) >= SGB_PATH)
        return -1;
    snprintf(path, SGB_PATH, "%s", v);
    return 2;
}

static const char *sgb_vcheck(const void *cfg)
{
    return sgb_grid_ok(&((const struct sgb_vcfg *)cfg)->c.grid)
               ? NULL
               : "grid doesn't fit the board LED counts (board 0: 53, board 1: 63)";
}

/* given: named on the command line (then a missing file is reported too, else it's just
 * optional) */
static void sgb_vload(struct sgb *s, const struct vw_svc *svc, const char *given, const char *name, int boot)
{
    char path[SGB_PATH + 64], msg[SGB_PATH + 300];
    const char *what = boot ? "Boot animation" : "Border picture";
    if (given[0])
        snprintf(path, sizeof path, "%s", given);
    else if (svc->dir)
        snprintf(path, sizeof path, "%s%s", svc->dir, name);
    else
        return;
    if (!svc->exists(path)) {
        if (given[0]) {
            snprintf(msg, sizeof msg, "%s: can't find\n%s", what, path);
            svc->warn(msg);
        }
        return;
    }
    int w, h;
    const char *err;
    uint32_t *px = svc->read_picture(path, &w, &h, &err);
    if (px) {
        err = boot ? sgb_set_boot(s, px, w, h) : sgb_set_border(s, px, w, h);
        free(px);
    }
    if (err) {
        snprintf(msg, sizeof msg, "%s %s:\n%s", what, path, err);
        svc->warn(msg);
    }
}

static void *sgb_vinit(const void *cfg, const struct vw_svc *svc)
{
    const struct sgb_vcfg *c = (const struct sgb_vcfg *)cfg;
    struct sgb_view *v = (struct sgb_view *)calloc(1, sizeof *v);
    if (!v)
        return NULL;
    sgb_init(&v->s, &c->c);
    sgb_vload(&v->s, svc, c->border, "border.png", 0);
    sgb_vload(&v->s, svc, c->intro, "intro.png", 1);
    return v;
}

static int sgb_vgl_init(void *st, struct crt *g) { return sgl_init(&((struct sgb_view *)st)->sl, g); }

static void sgb_vconfig(void *st, const void *cfg) { sgb_config(&((struct sgb_view *)st)->s, &((const struct sgb_vcfg *)cfg)->c); }

static int sgb_vkey(void *st, void *cfg, int ch)
{
    (void)st, (void)cfg, (void)ch;
    return 0;
}

static void sgb_vpower_off(void *st)
{
    struct power *p = &((struct sgb_view *)st)->s.pw;
    p->off = 1;
    p->fade = 0;
}

static int sgb_vupdate(void *st, const struct vw_in *in)
{
    struct sgb_view *v = (struct sgb_view *)st;
    unsigned starts = v->s.pw.starts;
    power_tick(&v->s.pw, in->live, in->dt);
    if (v->s.pw.starts != starts)
        v->s.boot_t = 0; /* turned on: the boot animation plays */
    sgb_update(&v->s, in->b0, in->b1, in->dt);
    v->dt = in->dt;
    return v->s.pw.off ? VW_IDLE | VW_OFF : 0;
}

static int sgb_vrender(void *st, struct crt *g, int W, int H, unsigned target)
{
    struct sgb_view *v = (struct sgb_view *)st;
    return sgl_render(&v->sl, g, &v->s, v->dt, W, H, target);
}

static void sgb_vfree(void *st, struct crt *g)
{
    struct sgb_view *v = (struct sgb_view *)st;
    if (g)
        sgl_free(&v->sl, g);
    free(v->s.boot);
    free(v);
}

static const struct viewer vw_sgb = {
    .name = "sgb", .title = "SUPER GAME BOY", .help = sgb_help, .win_w = 1024, .win_h = 896,
    .cfg_size = sizeof(struct sgb_vcfg), .defaults = &sgb_vdefaults, .grid_off = offsetof(struct sgb_vcfg, c.grid),
    .parse_opt = sgb_vparse, .check = sgb_vcheck, .pages = sgb_pages, .npages = SGB_NPAGES, .reset = sgb_vreset,
    .init = sgb_vinit, .gl_init = sgb_vgl_init, .config = sgb_vconfig, .key = sgb_vkey, .power_off = sgb_vpower_off,
    .update = sgb_vupdate, .render = sgb_vrender, .describe = NULL, .free = sgb_vfree,
};
