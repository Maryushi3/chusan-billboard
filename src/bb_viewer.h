/* The billboard viewer: the LEDs as a grid of glowing tiles, like the cab's own billboard
 * (src/render.h draws the picture on the CPU, only when the LEDs change; it goes to the
 * screen as it is, without the CRT stages). Fades in when the game sends its first LEDs and
 * out when it goes away, like the other viewers.
 * Keys: 7 8 9 billboard / square / fill preset, 0 flat on / off (saved right away); in
 * -window the other render_key tuning keys (not saved: copy them from the title bar). */
#pragma once
#include "crt_gl.h"
#include "power.h"
#include "render.h"
#include "viewer.h"

struct bb_cfg {
    struct render_cfg rc; /* the look and the wiring (the command-line options) */
    int preset;           /* render_presets index, BB_CUSTOM = none matches */
    int flat;             /* flat gapless cells */
};
#define BB_CUSTOM 3

static const struct bb_cfg bb_defaults = {.rc = render_defaults, .preset = 0, .flat = 0};

/* the preset fields from the look */
static void bb_sync(struct bb_cfg *c)
{
    int p = render_match_preset(&c->rc);
    c->preset = p < 0 || p > 2 ? BB_CUSTOM : p;
    c->flat = c->rc.shape == RENDER_FLAT;
}

/* the look from the preset fields (after the ini or the menu) */
static void bb_loaded(void *cfg)
{
    struct bb_cfg *c = (struct bb_cfg *)cfg;
    if (c->preset < BB_CUSTOM && c->preset < RENDER_NPRESETS)
        render_set_preset(&c->rc, c->preset, c->flat);
    else if (c->flat != (c->rc.shape == RENDER_FLAT))
        c->rc.shape = c->flat ? RENDER_FLAT : RENDER_TILES;
    bb_sync(c);
}

/* ---- menu ---- */

static const char *const bb_m_preset[] = {"BILLBOARD", "SQUARE", "FILL", "CUSTOM"};

static const struct menu_item bb_menu_main[] = {
    {MENU_ENUM, "PRESET", "preset", offsetof(struct bb_cfg, preset), 0, 2, 1, bb_m_preset, 0, NULL},
    {MENU_ENUM, "FLAT", "flat", offsetof(struct bb_cfg, flat), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_CLOSE, "CLOSE", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_page bb_pages[] = {{"BILLBOARD", bb_menu_main}};

static void bb_reset(void *cfg)
{
    struct bb_cfg *c = (struct bb_cfg *)cfg;
    c->preset = 0;
    c->flat = 0;
    bb_loaded(c);
}

static const char bb_help[] =
    "BILLBOARD (-viewer billboard): the LEDs as tiles, like the cab's billboard.\n"
    "  -preset NAME\tbillboard (default), square, fill,\n"
    "\t\tbillboard-flat, square-flat, fill-flat\n"
    "  -gain F\tbrightness (default 10)\n"
    "  -aspect W:H\tpanel shape, e.g. 9:16, 1:1, fill\n"
    "  -glow F  -tsize F  -taspect W:H  -round F\tfine-tune the preset\n"
    "  -dots / -squares (-dot F)  -raw\n"
    "KEYS: 7 8 9 billboard / square / fill preset, 0 flat on / off\n"
    "In -window: a aspect, + - gain, g glow, s shape, [ ] tile size, , . tile\n"
    "narrower / wider, \\ tile aspect = cell, o rounding, d dot size, r raw\n";

/* ---- the viewer ---- */

struct bb_view {
    struct renderer r;
    struct power pw;
    uint8_t last[2][63 * 3]; /* LEDs last drawn */
    int dirty;               /* something to draw */
    int shown_off;           /* the screen shows black */
    uint32_t *px;            /* the picture, r.w x r.h */
    GLuint tex;
    int tw, th;              /* texture size */
};

static int bb_parse(void *cfg, const char *a, const char *v)
{
    struct bb_cfg *c = (struct bb_cfg *)cfg;
    int used = render_parse_opt(&c->rc, a, v);
    if (used > 0)
        bb_sync(c);
    return used;
}

static const char *bb_check(const void *cfg)
{
    const struct render_cfg *g = &((const struct bb_cfg *)cfg)->rc;
    if (g->rows < 1 || g->lcols < 0 || g->rcols < 0 || g->lcols + g->rcols < 1 || g->rows * g->lcols > 53 ||
        g->rows * g->rcols > 63)
        return "grid doesn't fit the board LED counts (board 0: 53, board 1: 63)";
    return NULL;
}

static void *bb_init(const void *cfg, const struct vw_svc *svc)
{
    (void)svc;
    struct bb_view *v = (struct bb_view *)calloc(1, sizeof *v);
    if (!v)
        return NULL;
    render_init(&v->r, &((const struct bb_cfg *)cfg)->rc);
    power_init(&v->pw);
    v->dirty = 1;
    return v;
}

static int bb_gl_init(void *st, struct crt *g)
{
    (void)g;
    struct bb_view *v = (struct bb_view *)st;
    glGenTextures(1, &v->tex);
    glBindTexture(GL_TEXTURE_2D, v->tex);
    crt_filter(GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static void bb_config(void *st, const void *cfg)
{
    struct bb_view *v = (struct bb_view *)st;
    if (v->r.w > 0)
        render_reconfig(&v->r, &((const struct bb_cfg *)cfg)->rc);
    else
        v->r.c = ((const struct bb_cfg *)cfg)->rc;
    v->dirty = 1;
}

static int bb_key(void *st, void *cfg, int ch)
{
    struct bb_view *v = (struct bb_view *)st;
    struct bb_cfg *c = (struct bb_cfg *)cfg;
    if (!render_key(&c->rc, ch, render_cell_aspect(&v->r)))
        return 0;
    bb_sync(c);
    return VW_CHANGED | (ch >= '7' && ch <= '9') * VW_SAVE | (ch == '0') * VW_SAVE;
}

static void bb_power_off(void *st)
{
    struct bb_view *v = (struct bb_view *)st;
    v->pw.off = 1;
    v->pw.fade = 0;
}

static float bb_fade(const struct bb_view *v)
{
    if (v->pw.off)
        return 0;
    float f = (v->pw.on_t < 1 ? v->pw.on_t : 1) * v->pw.fade; /* ~1 s in, 1.5 s out */
    return f * f * (3 - 2 * f);
}

static int bb_update(void *st, const struct vw_in *in)
{
    struct bb_view *v = (struct bb_view *)st;
    power_tick(&v->pw, in->live, in->dt);
    if (memcmp(v->last[0], in->b0, sizeof v->last[0]) || memcmp(v->last[1], in->b1, sizeof v->last[1])) {
        memcpy(v->last[0], in->b0, sizeof v->last[0]);
        memcpy(v->last[1], in->b1, sizeof v->last[1]);
        v->dirty = 1;
    }
    if (v->pw.off)
        return VW_IDLE | VW_OFF | (v->shown_off ? VW_NOSWAP : 0);
    int steady = v->pw.on_t >= 1 && v->pw.fade >= 1;
    if (!steady)
        return 0;
    return VW_IDLE | (v->dirty || v->shown_off ? 0 : VW_NOSWAP);
}

static int bb_render(void *st, struct crt *g, int W, int H, unsigned target)
{
    struct bb_view *v = (struct bb_view *)st;
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    crt_begin(g);
    if (v->pw.off) {
        crt_black(g, target, W, H);
        v->shown_off = 1;
        return 1;
    }
    v->shown_off = 0;
    glBindTexture(GL_TEXTURE_2D, v->tex);
    if (v->r.w != W || v->r.h != H || !v->px) {
        free(v->px);
        v->px = (uint32_t *)calloc((size_t)W * H, 4);
        if (!v->px || !render_resize(&v->r, W, H)) {
            snprintf(g->err, sizeof g->err, "out of memory");
            return 0;
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, CRT_BGRA, GL_UNSIGNED_BYTE, NULL);
        v->tw = W;
        v->th = H;
    }
    int full = v->r.need_full;
    if (render_frame(&v->r, v->last[0], v->last[1], v->px)) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        if (full)
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, CRT_BGRA, GL_UNSIGNED_BYTE, v->px);
        else if (v->r.aw > 0 && v->r.ah > 0) {
            glPixelStorei(CRT_UNPACK_ROW_LENGTH, W);
            glTexSubImage2D(GL_TEXTURE_2D, 0, v->r.ax, v->r.ay, v->r.aw, v->r.ah, CRT_BGRA, GL_UNSIGNED_BYTE,
                            v->px + (size_t)v->r.ay * W + v->r.ax);
            glPixelStorei(CRT_UNPACK_ROW_LENGTH, 0);
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    v->dirty = 0;
    crt_blit(g, v->tex, target, W, H, bb_fade(v));
    return 1;
}

static void bb_describe(void *st, char *buf, size_t n)
{
    struct bb_view *v = (struct bb_view *)st;
    render_describe(&v->r.c, buf, n);
}

static void bb_free(void *st, struct crt *g)
{
    struct bb_view *v = (struct bb_view *)st;
    if (g && v->tex)
        glDeleteTextures(1, &v->tex);
    render_free(&v->r);
    free(v->px);
    free(v);
}

static const struct viewer vw_billboard = {
    .name = "billboard", .title = "BILLBOARD", .help = bb_help, .win_w = 880, .win_h = 400,
    .cfg_size = sizeof(struct bb_cfg), .defaults = &bb_defaults, .grid_off = offsetof(struct bb_cfg, rc),
    .parse_opt = bb_parse, .check = bb_check, .pages = bb_pages, .npages = 1, .reset = bb_reset,
    .loaded = bb_loaded, .init = bb_init, .gl_init = bb_gl_init, .config = bb_config, .key = bb_key,
    .power_off = bb_power_off, .update = bb_update, .render = bb_render, .describe = bb_describe, .free = bb_free,
};
