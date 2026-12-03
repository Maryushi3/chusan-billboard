/* sgb.h - the billboard LEDs on a Game Boy screen inside a Super Game Boy border: the CPU
 * part. Builds the 256x224 SNES picture: a border (a picture file the user supplies, else
 * the built-in SEGA CHUNITHM parody, border_chuni.h) with the 160x144 Game Boy screen at
 * 48,40, showing the 11 x 10 LED grid as 12 x 12 tiles on a 14-pixel pitch.
 *
 * Colour modes:
 *   GREEN    4 shades of a green palette, by how light each LED's colour looks, with 4x4
 *            ordered dithering for the in-between levels
 *   GBC      each LED's colour in 15 bits, like a Game Boy Color
 *   GBC LCD  the same through the washed-out colour response of the GBC's screen
 * Auto exposure lifts dim scenes: the brightest LED is pushed towards full, at most 4x.
 * An optional boot animation (a strip of 256x224 pictures the user supplies) plays first,
 * if its last picture is the border in use.
 *
 * Plain C, no OS dependencies: the same code runs in sgb.exe and the host tool sgb_rec.
 * The OpenGL CRT / composite stages are in sgb_gl.h. */
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/render.h" /* render_cfg (wiring, gain), render_led_pos, render_parse_opt */
#include "border_chuni.h"

#define SGB_W 256
#define SGB_H 224
#define GB_W 160
#define GB_H 144
#define GB_X 48 /* the Game Boy screen inside the SNES picture */
#define GB_Y 40

enum { SGB_GREEN, SGB_GBC, SGB_GBC_LCD, SGB_NCOLORS };
enum { SGB_NATIVE, SGB_QUARTER, SGB_LINES, SGB_NRES }; /* CRT resolution */

struct sgb_cfg {
    struct render_cfg grid; /* rows, lcols, rcols, wiring and gain (as billboard.exe) */
    int color;              /* SGB_GREEN, SGB_GBC, SGB_GBC_LCD */
    int autoexp;            /* auto exposure on */
    int par;                /* 8:7 SNES pixel aspect instead of square pixels */
    int crt;                /* the whole CRT / composite look */
    int res;                /* SGB_NATIVE, SGB_QUARTER (half width and height), SGB_LINES
                               (the SNES's 224 lines, one scanline each) */
    int scan, bleed, ring, crawl, noise, persist, halo, conv; /* 0 off .. 3 high */
    int interlace, lsize;   /* interlace on (not in SGB_LINES: the SNES drew 240p); scanline
                               size 0 fine (~360 lines) / 1 TV (~270) for NATIVE / QUARTER */
    float bloom;
    int bg;                 /* outside the picture: 0 black (letterbox), 1 the border's outer
                               colour (extend) */
    int boot;               /* play the boot animation (if there is one) */
    int builtin;            /* the built-in border even when a border picture was loaded */
};

static const struct sgb_cfg sgb_defaults = {
    .grid = {.rows = 10, .lcols = 5, .rcols = 6, .lstart_top = 1, .rstart_top = 0, .gain = 10.0f},
    .color = SGB_GBC, .autoexp = 1, .par = 0, .crt = 1, .res = SGB_LINES,
    .scan = 2, .bleed = 2, .ring = 2, .crawl = 1, .noise = 1, .persist = 1, .halo = 2, .conv = 1,
    .interlace = 1, .lsize = 1, .bloom = 0.4f, .bg = 1, .boot = 1, .builtin = 0,
};

static const char *const sgb_color_opt[SGB_NCOLORS] = {"green", "gbc", "lcd"};
static const char *const sgb_res_opt[SGB_NRES] = {"native", "quarter", "lines"};

/* Parses one option. Returns args used (1 flag, 2 with value), 0 if not ours, -1 if bad. */
static inline int sgb_parse_opt(struct sgb_cfg *c, const char *a, const char *v)
{
    if (!strcmp(a, "-noauto")) { c->autoexp = 0; return 1; }
    if (!strcmp(a, "-auto")) { c->autoexp = 1; return 1; }
    if (!strcmp(a, "-par")) { c->par = 1; return 1; }
    if (!strcmp(a, "-square")) { c->par = 0; return 1; }
    if (!strcmp(a, "-crt")) { c->crt = 1; return 1; }
    if (!strcmp(a, "-nocrt")) { c->crt = 0; return 1; }
    if (!strcmp(a, "-letterbox")) { c->bg = 0; return 1; }
    if (!strcmp(a, "-extend")) { c->bg = 1; return 1; }
    if (!strcmp(a, "-boot")) { c->boot = 1; return 1; }
    if (!strcmp(a, "-noboot")) { c->boot = 0; return 1; }
    if (!strcmp(a, "-builtin")) { c->builtin = 1; return 1; }
    if (!strcmp(a, "-fileborder")) { c->builtin = 0; return 1; }
    if (!strcmp(a, "-rows") || !strcmp(a, "-lcols") || !strcmp(a, "-rcols") || !strcmp(a, "-lstart") ||
        !strcmp(a, "-rstart") || !strcmp(a, "-lmirror") || !strcmp(a, "-rmirror"))
        return render_parse_opt(&c->grid, a, v);
    static const struct { const char *name; const char *const *names; int n; size_t off; } en[] = {
        {"-color", sgb_color_opt, SGB_NCOLORS, offsetof(struct sgb_cfg, color)},
        {"-res", sgb_res_opt, SGB_NRES, offsetof(struct sgb_cfg, res)},
    };
    static const struct { const char *name; size_t off; int max; } lv[] = {
        {"-scan", offsetof(struct sgb_cfg, scan), 3},       {"-bleed", offsetof(struct sgb_cfg, bleed), 3},
        {"-ring", offsetof(struct sgb_cfg, ring), 3},       {"-crawl", offsetof(struct sgb_cfg, crawl), 3},
        {"-noise", offsetof(struct sgb_cfg, noise), 3},     {"-persist", offsetof(struct sgb_cfg, persist), 3},
        {"-halo", offsetof(struct sgb_cfg, halo), 3},       {"-conv", offsetof(struct sgb_cfg, conv), 3},
        {"-interlace", offsetof(struct sgb_cfg, interlace), 1}, {"-lsize", offsetof(struct sgb_cfg, lsize), 1},
    };
    for (size_t i = 0; i < sizeof en / sizeof en[0]; i++)
        if (!strcmp(a, en[i].name)) {
            if (!v)
                return -1;
            for (int k = 0; k < en[i].n; k++)
                if (!strcmp(v, en[i].names[k])) {
                    *(int *)((char *)c + en[i].off) = k;
                    return 2;
                }
            return -1;
        }
    for (size_t i = 0; i < sizeof lv / sizeof lv[0]; i++)
        if (!strcmp(a, lv[i].name)) {
            if (!v)
                return -1;
            int n = atoi(v);
            if (n < 0 || n > lv[i].max)
                return -1;
            *(int *)((char *)c + lv[i].off) = n;
            return 2;
        }
    if (!strcmp(a, "-gain") || !strcmp(a, "-bloom")) {
        if (!v)
            return -1;
        float f = (float)atof(v);
        if (a[1] == 'g') {
            c->grid.gain = f;
            return f > 0 ? 2 : -1;
        }
        c->bloom = f;
        return f >= 0 ? 2 : -1;
    }
    return 0;
}

/* 1 if the grid fits the boards and at least 1 LED per 6 pixels */
static inline int sgb_grid_ok(const struct render_cfg *g)
{
    int cols = g->lcols + g->rcols;
    return g->rows >= 1 && g->lcols >= 0 && g->rcols >= 0 && cols >= 1 && g->rows * g->lcols <= 53 &&
           g->rows * g->rcols <= 63 && GB_W / cols >= 6 && GB_H / g->rows >= 6;
}

#define SGB_MAXLED (53 + 63)
#define SGB_BOOT_FPS 15.0f /* boot animation: pictures per second (any other strip) */

/* Timing of the real Super Game Boy's boot, measured frame by frame from a capture, for the
 * 59-picture intro.png that make_assets.py cuts: black; the border without "Super" around
 * each of the 52 boot frames; the 6 border frames of "Super" fading in. Runs of pictures
 * first..last, each shown for `ticks` 60ths of a second; 7.37 s in all. */
#define SGB_BOOT_PICS 59
static const struct { uint8_t first, last, ticks; } sgb_boot_timing[] = {
    {0, 0, 46},   /* black */
    {1, 1, 42},   /* the border appears, screen still black */
    {2, 2, 68},   /* Nintendo(R) */
    {3, 12, 3},   /* "Super" is written */
    {13, 16, 2},  /* GAME BOY fades in, sparkle */
    {17, 21, 1},
    {22, 22, 81}, /* the full logo */
    {23, 51, 1},  /* fades out */
    {52, 52, 13}, /* black screen */
    {53, 57, 5},  /* "Super" fades into the border */
    {58, 58, 95}, /* the finished border, screen still black */
};

/* Picture of the boot animation at t seconds, or -1 when it's over. */
static inline int sgb_boot_pic(int nboot, float t)
{
    if (t < 0)
        return 0;
    if (nboot == SGB_BOOT_PICS) {
        int tick = (int)(t * 60);
        for (size_t i = 0; i < sizeof sgb_boot_timing / sizeof sgb_boot_timing[0]; i++) {
            int n = sgb_boot_timing[i].last - sgb_boot_timing[i].first + 1, len = n * sgb_boot_timing[i].ticks;
            if (tick < len)
                return sgb_boot_timing[i].first + tick / sgb_boot_timing[i].ticks;
            tick -= len;
        }
        return -1;
    }
    int f = (int)(t * SGB_BOOT_FPS);
    return f < nboot ? f : -1;
}

struct sgb {
    struct sgb_cfg c;
    int cols, rows, nled;
    int16_t idx[GB_H][GB_W]; /* LED under each Game Boy pixel, -1 = background */
    float lin[SGB_MAXLED][3];
    float boost;
    int has_file;                   /* a border picture was loaded */
    uint32_t file_border[SGB_W * SGB_H];
    uint32_t border[SGB_W * SGB_H]; /* the one in use (the file's or the built-in), 0x00RRGGBB */
    int boot_ok;                    /* the boot animation ends on that border */
    uint32_t frame[SGB_W * SGB_H];  /* the finished SNES picture */
    uint32_t edge;                  /* its most common outermost colour (for extend) */
    uint32_t *boot;                 /* boot animation: nboot pictures, 0x00RRGGBB */
    int nboot;
    float boot_t;                   /* seconds into it (< 0: not started yet) */
    int off;                        /* screen off (sgb.exe before the game sends LEDs) */
    float fade;                     /* 1 on .. 0 faded out (the game went away) */
    float on_t;                     /* seconds since the screen turned on (CRT power-on) */
};

/* Picks the border (the loaded picture unless c.builtin or there is none) and whether the
 * boot animation goes with it: its last picture must be that border outside the screen
 * (the original intro.png ends on the original border, the --parody one on the built-in). */
static inline void sgb_use_border(struct sgb *s)
{
    if (s->has_file && !s->c.builtin)
        memcpy(s->border, s->file_border, sizeof s->border);
    else
        for (size_t i = 0, o = 0; i + 1 < sizeof sgb_chuni_rle && o < SGB_W * SGB_H; i += 2)
            for (int n = 0; n < sgb_chuni_rle[i] && o < SGB_W * SGB_H; n++)
                s->border[o++] = sgb_chuni_pal[sgb_chuni_rle[i + 1]];
    s->boot_ok = 0;
    if (s->boot && s->nboot > 0) {
        const uint32_t *last = s->boot + (size_t)(s->nboot - 1) * SGB_W * SGB_H;
        int diff = 0;
        for (int y = 0; y < SGB_H; y++)
            for (int x = 0; x < SGB_W; x++)
                if (!(x >= GB_X && x < GB_X + GB_W && y >= GB_Y && y < GB_Y + GB_H) &&
                    last[y * SGB_W + x] != s->border[y * SGB_W + x])
                    diff++;
        s->boot_ok = diff <= 64; /* a few pixels of slack */
    }
}

/* Lays out the tiles; keeps the border. Switching the boot animation on replays it. */
static inline void sgb_config(struct sgb *s, const struct sgb_cfg *c)
{
    if (c->boot && !s->c.boot)
        s->boot_t = 0; /* switched on: play it again */
    s->c = *c;
    s->cols = c->grid.lcols + c->grid.rcols;
    s->rows = c->grid.rows;
    s->nled = s->cols * s->rows;
    int pitch = GB_W / s->cols < GB_H / s->rows ? GB_W / s->cols : GB_H / s->rows; /* 14 for 11 x 10 */
    int tile = pitch - 2, x0 = (GB_W - s->cols * pitch) / 2, y0 = (GB_H - s->rows * pitch) / 2;
    for (int y = 0; y < GB_H; y++)
        for (int x = 0; x < GB_W; x++) {
            s->idx[y][x] = -1;
            int cx = (x - x0) / pitch, cy = (y - y0) / pitch;
            int tx = (x - x0) % pitch - 1, ty = (y - y0) % pitch - 1;
            if (x < x0 || y < y0 || cx >= s->cols || cy >= s->rows || tx < 0 || ty < 0 || tx >= tile || ty >= tile)
                continue;
            if ((tx == 0 || tx == tile - 1) && (ty == 0 || ty == tile - 1))
                continue; /* rounded corners */
            s->idx[y][x] = (int16_t)(cy * s->cols + cx);
        }
    sgb_use_border(s);
}

static inline void sgb_init(struct sgb *s, const struct sgb_cfg *c)
{
    uint32_t *boot = s->boot; /* kept, and started again */
    int nboot = s->nboot;
    memset(s, 0, sizeof *s);
    s->boot = boot;
    s->nboot = nboot;
    s->boost = 1;
    s->fade = 1;
    s->on_t = 1000; /* long on */
    sgb_config(s, c);
}

/* Power, as towers.exe does it (sgb.exe only; sgb_rec leaves it on):
 *   off      a completely black screen until the first LED frame that isn't all dark
 *            (`live`: the game is connected and has sent one; it stays set until the
 *            game goes away), then the boot animation plays and the billboard follows
 *   on       when the game goes away, fades to black over 1.5 s and is off again, so the
 *            next start plays the boot again
 * LEDs going dark while the game runs don't restart anything. */
static inline void sgb_power(struct sgb *s, int live, float dt)
{
    if (s->off) {
        if (live) {
            s->off = 0;
            s->fade = 1;
            s->boot_t = 0;
            s->on_t = 0;
        }
        return;
    }
    if (!live) {
        s->fade -= dt / 1.5f;
        if (s->fade <= 0) {
            s->fade = 0;
            s->off = 1;
        }
    } else
        s->fade = 1; /* came back while fading: just stay on */
}

/* 256-wide copy of a picture that is 256 pixels wide or a whole multiple (sampled down);
 * transparent pixels become black. Height in *oh. NULL if the width is wrong or no memory. */
static inline uint32_t *sgb_downsample(const uint32_t *px, int w, int h, int *oh, int keep_alpha)
{
    if (w < SGB_W || w % SGB_W)
        return NULL;
    int k = w / SGB_W, sh = h / k;
    uint32_t *o = (uint32_t *)malloc((size_t)SGB_W * (sh ? sh : 1) * 4);
    if (!o)
        return NULL;
    for (int y = 0; y < sh; y++)
        for (int x = 0; x < SGB_W; x++) {
            uint32_t p = px[(size_t)(y * k + k / 2) * w + x * k + k / 2];
            o[(size_t)y * SGB_W + x] = (p >> 24) < 128 ? (keep_alpha ? 0x01000000u : 0) : (p & 0xffffff);
        }
    *oh = sh;
    return o;
}

/* Takes a boot animation: pictures of 256 x 224 stacked top to bottom (or a whole multiple of
 * that size), shown before the billboard (with the real timing for make_assets.py's strip,
 * else at SGB_BOOT_FPS). Returns NULL or what's wrong. */
static inline const char *sgb_set_boot(struct sgb *s, const uint32_t *px, int w, int h)
{
    int sh;
    uint32_t *o = sgb_downsample(px, w, h, &sh, 0);
    if (!o)
        return "the boot animation must be 256 pixels wide (or 512, 768, ...)";
    if (sh < SGB_H) {
        free(o);
        return "the boot animation must be pictures of 256 x 224 stacked top to bottom";
    }
    free(s->boot);
    s->boot = o;
    s->nboot = sh / SGB_H;
    s->boot_t = 0;
    sgb_use_border(s);
    return NULL;
}

/* Takes a border picture (used unless c.builtin; 0xAARRGGBB, top-down): 256 pixels wide, or a whole multiple of
 * that (it's scaled down by sampling). The Game Boy screen is found as the 160 x 144 area at
 * x 48 that is one solid colour (or transparent); the picture is shifted so it lands at 48,40,
 * with the edge rows repeated if that leaves a gap. Returns NULL or what's wrong. */
static inline const char *sgb_set_border(struct sgb *s, const uint32_t *px, int w, int h)
{
    int sh;
    uint32_t *src = sgb_downsample(px, w, h, &sh, 1); /* transparent: marked */
    if (!src)
        return "the border picture must be 256 pixels wide, or 512, 768, 1024, ...";
    if (sh < GB_H) {
        free(src);
        return "the border picture is too short";
    }
    int found = -1;
    for (int y0 = 0; y0 + GB_H <= sh && found < 0; y0++) {
        uint32_t c = src[y0 * SGB_W + GB_X];
        int ok = 1;
        for (int y = y0; y < y0 + GB_H && ok; y++)
            for (int x = GB_X; x < GB_X + GB_W; x++)
                if (src[y * SGB_W + x] != c) {
                    ok = 0;
                    break;
                }
        if (ok)
            found = y0;
    }
    int shift = found >= 0 ? GB_Y - found : (SGB_H - sh) / 2;
    for (int y = 0; y < SGB_H; y++) {
        int sy = y - shift;
        sy = sy < 0 ? 0 : sy >= sh ? sh - 1 : sy;
        for (int x = 0; x < SGB_W; x++) {
            uint32_t p = src[sy * SGB_W + x];
            s->file_border[y * SGB_W + x] = p >> 24 ? 0 : p;
        }
    }
    free(src);
    s->has_file = 1;
    sgb_use_border(s);
    return NULL;
}

static inline int sgb_cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* the most common colour of a picture's outermost pixels */
static inline uint32_t sgb_edge(const uint32_t *f)
{
    static uint32_t ring[2 * (SGB_W + SGB_H)];
    int n = 0;
    for (int x = 0; x < SGB_W; x++)
        ring[n++] = f[x], ring[n++] = f[(SGB_H - 1) * SGB_W + x];
    for (int y = 1; y < SGB_H - 1; y++)
        ring[n++] = f[y * SGB_W], ring[n++] = f[y * SGB_W + SGB_W - 1];
    qsort(ring, (size_t)n, 4, sgb_cmp_u32);
    uint32_t best = ring[0];
    for (int i = 0, bn = 0; i < n;) {
        int j = i;
        while (j < n && ring[j] == ring[i])
            j++;
        if (j - i > bn)
            bn = j - i, best = ring[i];
        i = j;
    }
    return best;
}

static inline float sgb_srgb(float x)
{
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    return x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f;
}

/* The SNES picture: border, then the Game Boy screen, from the per-LED colours (GBC modes) or
 * lightness (GREEN). */
static inline void sgb_compose(struct sgb *s, const uint32_t *led_col, const float *led_v)
{
    static const uint32_t green[4] = {0x081820, 0x346856, 0x88c070, 0xe0f8d0};
    memcpy(s->frame, s->border, sizeof s->frame);
    static const int8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (int y = 0; y < GB_H; y++) {
        uint32_t *dst = s->frame + (size_t)(GB_Y + y) * SGB_W + GB_X;
        for (int x = 0; x < GB_W; x++) {
            int k = s->idx[y][x];
            if (s->c.color == SGB_GREEN) {
                int sh = 0;
                if (k >= 0 && led_v[k] >= 0.04f) {
                    sh = (int)floorf(led_v[k] * 3 + (bayer[y & 3][x & 3] + 0.5f) / 16.0f);
                    sh = sh < 0 ? 0 : sh > 3 ? 3 : sh;
                }
                dst[x] = green[sh];
            } else {
                dst[x] = k >= 0 ? led_col[k] : 0;
            }
        }
    }
}

/* Feeds the LEDs (board 0 / 1 RGB bytes), advances auto exposure by dt and builds s->frame. */
static inline void sgb_update(struct sgb *s, const uint8_t *b0, const uint8_t *b1, float dt)
{
    const struct render_cfg *g = &s->c.grid;
    float peak = 0;
    for (int bd = 0; bd < 2; bd++) {
        const uint8_t *rgb = bd == 0 ? b0 : b1;
        int count = g->rows * (bd == 0 ? g->lcols : g->rcols);
        for (int i = 0; i < count; i++) {
            int gx, gy;
            render_led_pos(g, bd, i, &gx, &gy);
            float *l = s->lin[gy * s->cols + gx];
            for (int ch = 0; ch < 3; ch++) {
                l[ch] = rgb[i * 3 + ch] / 255.0f * g->gain;
                if (l[ch] > peak)
                    peak = l[ch];
            }
        }
    }
    /* auto exposure: quick to come down (no clipping), slow to go up (no pumping) */
    float target = !s->c.autoexp ? 1 : peak > 0.02f ? 1 / peak : s->boost;
    target = target < 1 ? 1 : target > 4 ? 4 : target;
    float rate = target < s->boost ? 8.0f : 1.5f;
    s->boost += (target - s->boost) * (1 - expf(-rate * dt));
    if (!s->c.autoexp)
        s->boost = 1;

    /* colour per LED for the mode */
    uint32_t led_col[SGB_MAXLED];
    float led_v[SGB_MAXLED];
    for (int k = 0; k < s->nled; k++) {
        float l[3], m = 0;
        for (int ch = 0; ch < 3; ch++)
            l[ch] = s->lin[k][ch] * s->boost, m = l[ch] > m ? l[ch] : m;
        if (m > 1) /* keep the hue */
            for (int ch = 0; ch < 3; ch++)
                l[ch] /= m;
        int off = m < 0.02f;
        if (s->c.color == SGB_GREEN) {
            /* perceived lightness, but saturated blues don't vanish */
            float v = sgb_srgb(0.2126f * l[0] + 0.7152f * l[1] + 0.0722f * l[2]);
            float vm = sgb_srgb(m > 1 ? 1 : m) * 0.6f;
            led_v[k] = off ? -1 : (v > vm ? v : vm);
        } else {
            int q[3];
            for (int ch = 0; ch < 3; ch++)
                q[ch] = (int)(sgb_srgb(l[ch]) * 31 + 0.5f);
            uint32_t r, gg, b;
            if (s->c.color == SGB_GBC_LCD) { /* the GBC screen's colour response */
                int R = q[0] * 26 + q[1] * 4 + q[2] * 2, G = q[1] * 24 + q[2] * 8, B = q[0] * 6 + q[1] * 4 + q[2] * 22;
                r = (uint32_t)((R < 960 ? R : 960) * 255 / 960);
                gg = (uint32_t)((G < 960 ? G : 960) * 255 / 960);
                b = (uint32_t)((B < 960 ? B : 960) * 255 / 960);
            } else {
                r = (uint32_t)(q[0] << 3 | q[0] >> 2);
                gg = (uint32_t)(q[1] << 3 | q[1] >> 2);
                b = (uint32_t)(q[2] << 3 | q[2] >> 2);
            }
            led_col[k] = off ? 0x141418 : (r << 16 | gg << 8 | b);
        }
    }

    if (s->off) {
        memset(s->frame, 0, sizeof s->frame);
        s->edge = 0;
        return;
    }
    s->on_t += dt;

    /* the boot animation, while it runs */
    int f = s->boot && s->c.boot && s->boot_ok ? sgb_boot_pic(s->nboot, s->boot_t) : -1;
    if (f >= 0) {
        memcpy(s->frame, s->boot + (size_t)f * SGB_W * SGB_H, sizeof s->frame);
        s->boot_t += dt;
    } else
        sgb_compose(s, led_col, led_v);
    if (s->fade < 1) { /* fading out, in linear light */
        float k = powf(s->fade, 2.2f);
        for (int i = 0; i < SGB_W * SGB_H; i++) {
            uint32_t p = s->frame[i];
            s->frame[i] = (uint32_t)((p >> 16 & 255) * k) << 16 | (uint32_t)((p >> 8 & 255) * k) << 8 |
                          (uint32_t)((p & 255) * k);
        }
    }
    s->edge = sgb_edge(s->frame);
}
