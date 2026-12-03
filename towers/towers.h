/* "Towers": the billboard LEDs drawn as a field of pillars in a dark blue void, in the
 * style of a certain 2000-era console boot screen. This file builds the scene (towers,
 * camera, fog, haze centre, floating lights) from the LEDs; tw_gl.h draws it with OpenGL.
 *
 * Modes:
 *   city     a field of square towers seen from above. The display (a patch of towers per
 *            LED) is the middle of it, lit towers glow in their LED's colour and rise, and the
 *            picture radiates outwards over the rest of the field.
 *   columns  every billboard column is a tower of stacked blocks lit by its LEDs, seen from
 *            the front, with a field of grey pillars behind.
 *   boot     no LED data: grey pillars rise out of the haze (shown while waiting for the game).
 * Camera: drift (slow PS2-like sway) or static (straight on, for readability).
 *
 * Plain C, no OS or GL dependencies; shares the LED wiring with src/render.h. */
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../src/render.h"

enum { TW_CITY, TW_COLUMNS, TW_BOOT, TW_NMODES };
static const char *const tw_mode_names[TW_NMODES] = {"city", "columns", "boot"};

#define TW_MAXC 16 /* grid limits (the cab is 11 x 10) */
#define TW_MAXR 16
#define TW_MAXBOX 4096
#define TW_TEX 64

struct tw_cfg {
    struct render_cfg grid; /* LED wiring (rows, lcols, rcols, ...) and gain */
    int mode;
    int drift;   /* 1 = slow camera sway, 0 = static camera */
    int lowres;  /* 1 = render at `lines` and scale up (PS2-like), 0 = native resolution */
    int lines;   /* lowres: render height in pixels */
    float cell;  /* columns: LED cell height / width (the cab's cells are tall) */
    int filler;  /* the field around the display (city) / behind the towers (columns) */
    int patchx, patchy; /* city: square towers per LED (square pixels) */
    float jitter; /* city: random height variation between towers */
    float zoom;   /* drift: camera distance factor (< 1 crops into the field) */
    float dsize;  /* city: display height as a fraction of the screen height (static camera) */
    float reach;  /* city: how far the display radiates into the outer towers (towers) */
    float delay;  /* city: radiating delay, seconds per tower of distance */
    float bloom; /* bloom strength, 0 = off */
    int orbs;    /* number of floating lights */
    int smooth;  /* lowres: bilinear upscale (1) or blocky nearest (0) */
    float bootlen; /* seconds of boot animation before the LEDs take over */
    int crt;       /* master switch for the whole CRT / composite look */
    /* CRT and composite effects, levels 0 = off, 1 = low, 2 = medium, 3 = high */
    int scan;      /* scanline depth (the aperture grille and vignette come with the CRT) */
    int bleed;     /* composite colour bleed: chroma smeared sideways */
    int ring;      /* soft luma with ringing after edges */
    int crawl;     /* dot crawl: rainbows on fine detail, dots on colour edges */
    int noise;     /* signal noise */
    int persist;   /* phosphor persistence (trails) */
    int halo;      /* halation: wide glow from the tube glass */
    int conv;      /* convergence error: R and B drift apart towards the edges */
    int interlace; /* alternate fields: the scanlines shift every other frame */
    int lsize;     /* scanline size: 0 = fine (~360 lines), 1 = TV (~270 lines, even pixels) */
    int rowmatch;  /* lowres: one render row per scanline instead of `lines` rows */
};

static const struct tw_cfg tw_defaults = {
    .grid = {.rows = 10, .lcols = 5, .rcols = 6, .lstart_top = 1, .rstart_top = 0, .gain = 10.0f},
    .mode = TW_CITY, .drift = 1, .lowres = 1, .lines = 448, .cell = 1.6f, .filler = 1, .bloom = 0.6f,
    .patchx = 2, .patchy = 2, .jitter = 3.0f, .zoom = 1.0f,
    .dsize = 0.72f, .reach = 7.0f, .delay = 0.03f,
    .orbs = 7, .smooth = 1, .bootlen = 4.0f, .crt = 1,
    .scan = 2, .bleed = 2, .ring = 2, .crawl = 1, .noise = 1, .persist = 1, .halo = 2, .conv = 1,
    .interlace = 1, .lsize = 1, .rowmatch = 0,
};

typedef struct { float x, y, z; } tw_v3;

static inline tw_v3 tw_v(float x, float y, float z) { tw_v3 r = {x, y, z}; return r; }
static inline tw_v3 tw_add(tw_v3 a, tw_v3 b) { return tw_v(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline tw_v3 tw_sub(tw_v3 a, tw_v3 b) { return tw_v(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline tw_v3 tw_mul(tw_v3 a, float k) { return tw_v(a.x * k, a.y * k, a.z * k); }
static inline float tw_dot(tw_v3 a, tw_v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline tw_v3 tw_cross(tw_v3 a, tw_v3 b)
{
    return tw_v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline tw_v3 tw_norm(tw_v3 a)
{
    float l = sqrtf(tw_dot(a, a));
    return l > 0 ? tw_mul(a, 1 / l) : a;
}

static inline float tw_hash(int x, int y, int s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xffffff) / 16777216.0f;
}

static inline float tw_clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static inline float tw_smooth(float a, float b, float x)
{
    float t = tw_clamp01((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}

struct tw_box {
    tw_v3 lo, hi;
    float body[3];   /* lit surface colour */
    float emit[3];   /* light of its own (the LED) */
    float side_emit; /* fraction of emit on the side faces; the +z face ("cap") gets all of it */
};

#define TW_HIST 96 /* LED frames kept for the radiating delay */
#define TW_LAGS 48 /* delay buckets of 1/30 s */
struct tw_hist {
    float t;
    float led[TW_MAXR][TW_MAXC][3];
    float lvl[TW_MAXR][TW_MAXC];
};

struct tw_orb {
    float x, y;   /* render pixels, top-down */
    float sigma;  /* glow radius, pixels */
    float a;      /* intensity */
    float col[3];
};
#define TW_MAXORB 32

struct tw {
    struct tw_cfg c;
    int iw, ih;                   /* render size in pixels (set by the renderer) */
    float tex[TW_TEX * TW_TEX];   /* grain texture, ~0.7 .. 1.15 */
    float led[TW_MAXR][TW_MAXC][3]; /* LED colours, linear, clipped */
    float lvl[TW_MAXR][TW_MAXC];    /* smoothed brightness 0..1 (drives height) */
    struct tw_hist hist[TW_HIST];   /* ring of past frames, newest at hpos */
    int hpos, hn;
    float now;                      /* sum of the update dts */
    float boot;                     /* 1 = no game yet (boot look) .. 0 = live LEDs */
    float rise;                     /* seconds since the towers started rising */
    int phase;                      /* TW_BLACK .. TW_RUNNING, see tw_tick */
    float fade;                     /* 0 = black screen .. 1 = fully shown */
    float since;                    /* seconds since the data started */
    struct tw_box box[TW_MAXBOX];
    int nbox;
    /* camera */
    tw_v3 eye, right, up, fwd, light;
    float fpx, fogn, fogf;
    float hx, hy;                 /* haze centre, render pixels, top-down */
    struct tw_orb orb[TW_MAXORB];
    int norb;
};

/* ---- setup ---- */

static inline void tw_build_tex(struct tw *r)
{
    /* grainy texture with horizontal streaks, like scanned text */
    float row[TW_TEX];
    for (int y = 0; y < TW_TEX; y++) {
        float rb = 0.85f + 0.15f * tw_hash(0, y, 7);
        for (int x = 0; x < TW_TEX; x++)
            row[x] = tw_hash(x, y, 3);
        for (int x = 0; x < TW_TEX; x++) {
            float s = (row[x] + row[(x + 1) % TW_TEX] + row[(x + 2) % TW_TEX]) / 3;
            float speck = tw_hash(x, y, 11) > 0.93f ? 0.12f : 0;
            r->tex[y * TW_TEX + x] = rb * (0.80f + 0.22f * s) + speck;
        }
    }
}

static inline void tw_init(struct tw *r, const struct tw_cfg *c)
{
    memset(r, 0, sizeof *r);
    r->c = *c;
    r->rise = 1e6f; /* already risen, shown, live (tools); the exe starts with tw_start_black */
    r->since = 1e6f;
    r->phase = 2;
    r->fade = 1;
    r->iw = 16;
    r->ih = 9;
    tw_build_tex(r);
}

/* ---- LED input ---- */

static inline int tw_cols(const struct tw *r) { return r->c.grid.lcols + r->c.grid.rcols; }

/* Takes a new LED frame and advances the height smoothing by dt seconds. */
static inline void tw_update(struct tw *r, const uint8_t *b0, const uint8_t *b1, float dt)
{
    const struct render_cfg *g = &r->c.grid;
    for (int bd = 0; bd < 2; bd++) {
        const uint8_t *rgb = bd == 0 ? b0 : b1;
        int count = g->rows * (bd == 0 ? g->lcols : g->rcols);
        for (int i = 0; i < count; i++) {
            int gx, gy;
            render_led_pos(g, bd, i, &gx, &gy);
            if (gx < 0 || gx >= TW_MAXC || gy < 0 || gy >= TW_MAXR)
                continue;
            float c[3], mx = 0;
            for (int k = 0; k < 3; k++) {
                c[k] = rgb[i * 3 + k] / 255.0f * g->gain;
                if (c[k] > mx) mx = c[k];
            }
            float s = mx > 1 ? 1 / mx : 1; /* hue-preserving clip */
            for (int k = 0; k < 3; k++)
                r->led[gy][gx][k] = c[k] * s;
            float target = mx > 1 ? 1 : mx;
            /* rise fast, sink slowly */
            float tau = target > r->lvl[gy][gx] ? 0.06f : 0.45f;
            float a = dt <= 0 ? 1 : 1 - expf(-dt / tau);
            r->lvl[gy][gx] += (target - r->lvl[gy][gx]) * a;
        }
    }
    r->now += dt > 0 ? dt : 0;
    r->hpos = (r->hpos + 1) % TW_HIST;
    struct tw_hist *h = &r->hist[r->hpos];
    h->t = r->now;
    memcpy(h->led, r->led, sizeof h->led);
    memcpy(h->lvl, r->lvl, sizeof h->lvl);
    if (r->hn < TW_HIST)
        r->hn++;
}

enum { TW_BLACK, TW_BOOTING, TW_RUNNING };

static inline float tw_approach(float v, float target, float step)
{
    return v < target ? (v + step < target ? v + step : target) : (v - step > target ? v - step : target);
}

/* The start-up sequence:
 *   black    until the first LED frame that isn't all dark (the game is still loading)
 *   booting  fades in from black while the towers rise; after `bootlen` s it blends into
 *            the live LEDs over 1.5 s
 *   running  live; when the game goes away (connected = 0) it fades back to black and
 *            the next data plays the boot again.
 * LEDs going dark while the game runs don't restart anything. */
static inline void tw_tick(struct tw *r, int connected, int has_data, float dt)
{
    if (r->phase == TW_BLACK) {
        if (connected && has_data) {
            r->phase = TW_BOOTING;
            r->rise = 0;
            r->since = 0;
            r->boot = 1;
        }
        r->fade = 0;
        return;
    }
    r->rise += dt;
    r->since += dt;
    if (!connected) { /* game gone: fade out, then wait for it again */
        r->fade = tw_approach(r->fade, 0, dt / 1.5f);
        if (r->fade <= 0)
            r->phase = TW_BLACK;
        return;
    }
    r->fade = tw_approach(r->fade, 1, dt / 1.0f);
    r->boot = tw_approach(r->boot, r->since >= r->c.bootlen ? 0.0f : 1.0f, dt / 1.5f);
    if (r->boot <= 0)
        r->phase = TW_RUNNING;
}

/* The exe: start on a black screen and wait for data. */
static inline void tw_start_black(struct tw *r)
{
    r->phase = TW_BLACK;
    r->fade = 0;
    r->boot = 1;
    r->rise = 0;
}

/* Forgets the smoothing and the history (e.g. after seeking in a recording). */
static inline void tw_reset(struct tw *r)
{
    memset(r->lvl, 0, sizeof r->lvl);
    r->hn = 0;
}

/* lag[b] = the newest frame at least b/30 s old (or the oldest one kept) */
static inline void tw_lags(const struct tw *r, const struct tw_hist *lag[TW_LAGS])
{
    int k = 0;
    for (int b = 0; b < TW_LAGS; b++) {
        float want = r->now - b / 30.0f;
        while (k + 1 < r->hn && r->hist[(r->hpos - k + TW_HIST) % TW_HIST].t > want)
            k++;
        lag[b] = r->hn ? &r->hist[(r->hpos - k + TW_HIST) % TW_HIST] : NULL;
    }
}

/* bilinear LED colour and level at LED-grid coordinates (cell centres at integers) */
static inline void tw_sample(const struct tw *r, const struct tw_hist *h, float lx, float ly, float col[3], float *lv)
{
    const int cols = tw_cols(r), rows = r->c.grid.rows;
    lx = lx < 0 ? 0 : lx > cols - 1 ? (float)(cols - 1) : lx;
    ly = ly < 0 ? 0 : ly > rows - 1 ? (float)(rows - 1) : ly;
    int x0 = (int)lx, y0 = (int)ly, x1 = x0 + 1 < cols ? x0 + 1 : x0, y1 = y0 + 1 < rows ? y0 + 1 : y0;
    float fx = lx - x0, fy = ly - y0;
    const float(*led)[TW_MAXC][3] = h ? h->led : r->led;
    const float(*lvl)[TW_MAXC] = h ? h->lvl : r->lvl;
    for (int k = 0; k < 3; k++) {
        float a = led[y0][x0][k] + (led[y0][x1][k] - led[y0][x0][k]) * fx;
        float b = led[y1][x0][k] + (led[y1][x1][k] - led[y1][x0][k]) * fx;
        col[k] = a + (b - a) * fy;
    }
    float a = lvl[y0][x0] + (lvl[y0][x1] - lvl[y0][x0]) * fx;
    float b = lvl[y1][x0] + (lvl[y1][x1] - lvl[y1][x0]) * fx;
    *lv = a + (b - a) * fy;
}

/* ---- camera ---- */

static inline void tw_look(struct tw *r, tw_v3 eye, tw_v3 target, tw_v3 uphint, float roll, float fov_deg)
{
    r->eye = eye;
    r->fwd = tw_norm(tw_sub(target, eye));
    tw_v3 rt = tw_norm(tw_cross(r->fwd, uphint));
    tw_v3 up = tw_cross(rt, r->fwd);
    float cr = cosf(roll), sr = sinf(roll);
    r->right = tw_add(tw_mul(rt, cr), tw_mul(up, sr));
    r->up = tw_sub(tw_mul(up, cr), tw_mul(rt, sr));
    r->fpx = (r->ih * 0.5f) / tanf(fov_deg * 3.14159265f / 360);
}

static inline tw_v3 tw_to_cam(const struct tw *r, tw_v3 p)
{
    tw_v3 d = tw_sub(p, r->eye);
    return tw_v(tw_dot(d, r->right), tw_dot(d, r->up), tw_dot(d, r->fwd));
}

/* ---- geometry for the renderer ---- */

struct tw_face {
    float p[4][3];  /* corners, camera space (x right, y up, z forward) */
    float uv[4][2]; /* 0..1 across the face */
    float us, vs;   /* grain texture repeats along u / v */
    float base[3];  /* lit surface colour */
    float emit[3];  /* own light */
    int cap;        /* the +z face: gets the edge darkening */
};

/* The visible faces of a box (at most 3); 0 if it's outside the view. */
static inline int tw_box_faces(const struct tw *r, const struct tw_box *b, struct tw_face *out)
{
    static const int faces[6][4] = {{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3},
                                    {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 2, 3, 1}};
    static const float nrm[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    tw_v3 wc[8], cc[8];
    for (int i = 0; i < 8; i++) {
        wc[i] = tw_v(i & 1 ? b->hi.x : b->lo.x, i & 2 ? b->hi.y : b->lo.y, i & 4 ? b->hi.z : b->lo.z);
        cc[i] = tw_to_cam(r, wc[i]);
    }
    { /* skip boxes entirely outside the view */
        const float ax = (r->iw * 0.5f + 2) / r->fpx, ay = (r->ih * 0.5f + 2) / r->fpx;
        int o[5] = {1, 1, 1, 1, 1};
        for (int i = 0; i < 8; i++) {
            const tw_v3 p = cc[i];
            if (p.x > -ax * p.z) o[0] = 0;
            if (p.x < ax * p.z) o[1] = 0;
            if (p.y > -ay * p.z) o[2] = 0;
            if (p.y < ay * p.z) o[3] = 0;
            if (p.z > 0.2f) o[4] = 0;
        }
        if (o[0] || o[1] || o[2] || o[3] || o[4])
            return 0;
    }
    float ref = fminf(b->hi.x - b->lo.x, b->hi.y - b->lo.y);
    if (ref <= 0)
        return 0;
    int n = 0;
    for (int f = 0; f < 6; f++) {
        tw_v3 nv = tw_v(nrm[f][0], nrm[f][1], nrm[f][2]);
        tw_v3 c = tw_mul(tw_add(wc[faces[f][0]], wc[faces[f][2]]), 0.5f);
        if (tw_dot(nv, tw_sub(c, r->eye)) >= 0)
            continue; /* back face */
        struct tw_face *o = &out[n++];
        int cap = f == 4;
        /* bright caps, darker sides, like the reference */
        float lit = cap ? 1.0f : 0.12f + 0.5f * fmaxf(0, tw_dot(nv, r->light));
        float em = cap ? 1 : b->side_emit;
        for (int k = 0; k < 3; k++) {
            o->base[k] = b->body[k] * lit;
            o->emit[k] = b->emit[k] * em;
        }
        o->cap = cap;
        if (cap) {
            o->us = o->vs = 1;
        } else {
            tw_v3 e1 = tw_sub(wc[faces[f][1]], wc[faces[f][0]]);
            tw_v3 e2 = tw_sub(wc[faces[f][2]], wc[faces[f][1]]);
            o->us = sqrtf(tw_dot(e1, e1)) / ref;
            o->vs = sqrtf(tw_dot(e2, e2)) / ref;
        }
        for (int i = 0; i < 4; i++) {
            tw_v3 p = cc[faces[f][i]];
            o->p[i][0] = p.x;
            o->p[i][1] = p.y;
            o->p[i][2] = p.z;
            o->uv[i][0] = uv[i][0];
            o->uv[i][1] = uv[i][1];
        }
    }
    return n;
}

/* floating lights somewhere in the box lo..hi, drawn in front of everything */
static inline void tw_place_orbs(struct tw *r, tw_v3 lo, tw_v3 hi, float t)
{
    static const float col[3][3] = {{1.0f, 0.08f, 0.12f}, {0.15f, 1.0f, 0.25f}, {1.0f, 0.3f, 0.7f}};
    r->norb = 0;
    for (int i = 0; i < r->c.orbs && r->norb < TW_MAXORB; i++) {
        float fx = 0.5f + 0.5f * sinf(t * (0.05f + 0.013f * i) + i * 2.1f);
        float fy = 0.5f + 0.5f * sinf(t * (0.04f + 0.011f * i) + i * 1.3f + 1);
        float fz = 0.5f + 0.5f * sinf(t * 0.21f + i * 0.7f);
        tw_v3 p = tw_v(lo.x + (hi.x - lo.x) * fx, lo.y + (hi.y - lo.y) * fy, lo.z + (hi.z - lo.z) * fz);
        tw_v3 c = tw_to_cam(r, p);
        if (c.z < 0.5f)
            continue;
        struct tw_orb *o = &r->orb[r->norb++];
        float iz = 1 / c.z;
        o->x = r->iw * 0.5f + c.x * iz * r->fpx;
        o->y = r->ih * 0.5f - c.y * iz * r->fpx;
        /* at least ~1 pixel of a 448-line picture, so it doesn't vanish at native res */
        o->sigma = fmaxf(0.9f * r->ih / 448.0f, 0.12f * r->fpx * iz);
        o->a = 1.6f * (0.6f + 0.4f * sinf(t * 2.3f + i * 4.0f)); /* twinkle */
        memcpy(o->col, col[i % 3], sizeof o->col);
    }
}

/* ---- scenes ---- */

static inline struct tw_box *tw_newbox(struct tw *r)
{
    if (r->nbox >= TW_MAXBOX)
        return NULL;
    struct tw_box *b = &r->box[r->nbox++];
    memset(b, 0, sizeof *b);
    return b;
}

static inline void tw_grey(struct tw_box *b, float k)
{
    b->body[0] = 0.42f * k;
    b->body[1] = 0.47f * k;
    b->body[2] = 0.62f * k;
}

/* camera sway: three slow, unrelated sines (period ~30-60 s) */
static inline void tw_sway(float t, float *a, float *b, float *c)
{
    const float tau = 6.2831853f;
    *a = sinf(tau * t / 41) * 0.8f + sinf(tau * t / 17 + 1) * 0.2f;
    *b = sinf(tau * t / 29 + 2) * 0.8f + sinf(tau * t / 13) * 0.2f;
    *c = sinf(tau * t / 53 + 4);
}

/* boot: 1 = boot look (no LEDs, rough grey field), 0 = live; in between blends the two.
 * rise: seconds since the towers started rising out of the haze. */
static inline void tw_scene_city(struct tw *r, float t, float boot, float rise, tw_v3 *haze, tw_v3 *olo, tw_v3 *ohi)
{
    /* The display (each LED a patch of patchx x patchy square towers) sits in the middle of a
     * bigger field. Every outer tower shows the display edge where a ray from the centre
     * leaves it, fading with distance and arriving later, so the picture radiates outwards. */
    const int cols = tw_cols(r), rows = r->c.grid.rows, ppx = r->c.patchx, ppy = r->c.patchy;
    const int dw = cols * ppx, dh = rows * ppy;
    const float w = 0.80f, H0 = 4.0f, HK = 3.0f, J = r->c.jitter;
    const float dcx = dw * 0.5f, dcy = dh * 0.5f; /* display centre, tower coords (y down) */
    const float fov = 50, tf = tanf(fov * 3.14159265f / 360), aspect = (float)r->iw / r->ih;
    float fit = fmaxf(dh * 0.5f, dw * 0.5f / aspect) * 1.04f;
    float half = r->c.filler ? fit / r->c.dsize : fit; /* visible half height at the tops */
    int fy = r->c.filler ? (int)ceilf(half * 1.35f - dcy) : 0;
    int fx = r->c.filler ? (int)ceilf(half * aspect * 1.35f - dcx) : 0;
    const struct tw_hist *lag[TW_LAGS];
    tw_lags(r, lag);
    const float fr = sqrtf((dcx + fx) * (dcx + fx) + (dcy + fy) * (dcy + fy));

    for (int ty = -fy; ty < dh + fy; ty++)
        for (int tx = -fx; tx < dw + fx; tx++) {
            int in = tx >= 0 && tx < dw && ty >= 0 && ty < dh;
            if (!in && tw_hash(tx, ty, 21) < 0.08f)
                continue; /* a few gaps in the outer field */
            float col[3] = {0, 0, 0}, lv = 0;
            float qx = tx + 0.5f - dcx, qy = ty + 0.5f - dcy;
            if (boot < 1 && in) {
                int gx = tx / ppx, gy = ty / ppy;
                memcpy(col, r->led[gy][gx], sizeof col);
                lv = r->lvl[gy][gx];
            } else if (boot < 1) {
                float sx = fabsf(qx) > 1e-4f ? dcx / fabsf(qx) : 1e9f;
                float sy = fabsf(qy) > 1e-4f ? dcy / fabsf(qy) : 1e9f;
                float k = fminf(sx, sy) * 0.999f, px = qx * k, py = qy * k;
                float d = sqrtf((qx - px) * (qx - px) + (qy - py) * (qy - py));
                int bk = (int)(d * r->c.delay * 30);
                tw_sample(r, lag[bk < TW_LAGS ? bk : TW_LAGS - 1], (px + dcx) / ppx - 0.5f,
                          (py + dcy) / ppy - 0.5f, col, &lv);
                /* a dimmer halo, so the display itself still reads as the bright middle */
                float att = 0.6f * expf(-d / r->c.reach);
                for (int c = 0; c < 3; c++)
                    col[c] *= att;
                lv *= att * att; /* the outer towers glow more than they rise */
            }
            for (int c = 0; c < 3; c++)
                col[c] *= 1 - boot;
            lv *= 1 - boot;
            float h = H0 + J * (tw_hash(tx, ty, 22) - 0.5f) + HK * lv;
            if (boot > 0) { /* the boot field is rougher and bobs a little */
                float hb = 1.5f + 6.5f * powf(tw_hash(tx, ty, 23), 1.4f) +
                           0.3f * sinf(t * 0.7f + 6.28f * tw_hash(tx, ty, 25));
                h += (hb - h) * boot;
            }
            { /* rise out of the haze, rippling out from the centre */
                float dn = sqrtf(qx * qx + qy * qy) / fr;
                float start = 2.0f * dn + 0.5f * tw_hash(tx, ty, 24);
                float k = tw_clamp01((rise - start) / 2.2f);
                h *= 1 - (1 - k) * (1 - k) * (1 - k);
            }
            if (h <= 0.01f)
                continue;
            struct tw_box *b = tw_newbox(r);
            if (!b)
                return;
            /* grey PS2 tower; the LED colour takes over as it lights up */
            tw_grey(b, (0.8f + 0.2f * tw_hash(tx, ty, 26)) * (1 - 0.8f * lv));
            memcpy(b->emit, col, sizeof col);
            b->side_emit = 0.3f;
            float x = tx + 0.5f, y = dh - 1 - ty + 0.5f; /* LED row 0 at the top */
            b->lo = tw_v(x - w / 2, y - w / 2, 0);
            b->hi = tw_v(x + w / 2, y + w / 2, h);
        }

    if (boot <= 0 && !r->c.drift) {
        /* straight down, the gaps near the centre are seen end-on: give them a dark floor
         * instead of a line of haze */
        struct tw_box *b = tw_newbox(r);
        if (b) {
            b->lo = tw_v((float)-fx, (float)-fy, 0);
            b->hi = tw_v((float)(dw + fx), (float)(dh + fy), H0 - 1.6f);
            tw_grey(b, 0.06f);
        }
    }
    float dtop = half / tf, dist = dtop + H0 * 0.5f, roll = 0;
    /* above a tower centre, not down the gap between two */
    tw_v3 target = tw_v(dw % 2 ? dcx : dcx + 0.5f, dh % 2 ? dcy : dcy + 0.5f, H0 * 0.5f);
    tw_v3 eye = tw_add(target, tw_v(0, 0, dist));
    float sway = r->c.drift ? 1 : boot; /* booting always drifts */
    if (sway > 0) {
        float a, b, c;
        tw_sway(t, &a, &b, &c);
        float ax = 0.42f * a * sway, ay = 0.30f * b * sway;
        c *= sway;
        dist *= 1 + (r->c.zoom - 1) * sway;
        eye = tw_add(target, tw_v(dist * sinf(ax), dist * sinf(ay), dist * cosf(ax) * cosf(ay)));
        roll = 0.35f * c;
    }
    tw_look(r, eye, target, tw_v(0, 1, 0), roll, fov);
    r->fogn = dist - H0 * 0.5f + 0.3f;
    r->fogf = dist + H0 * 0.5f + 1.5f;
    *haze = tw_v(dcx, dh - dcy, 0);
    /* the lights float between the camera and the tower tops */
    *olo = tw_v(dcx - half * aspect * 0.8f, dh - dcy - half * 0.8f, H0 + HK + 1.5f);
    *ohi = tw_v(dcx + half * aspect * 0.8f, dh - dcy + half * 0.8f, H0 + HK + 5);
}

static inline void tw_scene_columns(struct tw *r, float t, tw_v3 *haze, tw_v3 *olo, tw_v3 *ohi)
{
    const int cols = tw_cols(r), rows = r->c.grid.rows;
    const float px = 1.3f, py = r->c.cell * 0.9f, bw = 1.0f, bh = py - 0.14f;
    float cx = cols * px * 0.5f, cy = rows * py * 0.5f;
    for (int gy = 0; gy < rows; gy++)
        for (int gx = 0; gx < cols; gx++) {
            struct tw_box *b = tw_newbox(r);
            if (!b)
                return;
            float x = (gx + 0.5f) * px, y = (rows - 1 - gy + 0.5f) * py;
            float d = 0.7f + 1.3f * r->lvl[gy][gx];
            b->lo = tw_v(x - bw / 2, y - bh / 2, 0);
            b->hi = tw_v(x + bw / 2, y + bh / 2, d);
            for (int k = 0; k < 3; k++)
                b->emit[k] = r->led[gy][gx][k];
            tw_grey(b, 0.13f);
            b->side_emit = 0.4f;
        }
    /* the field behind, pointing at the camera */
    const float fp = 2.2f, fz = -70;
    if (r->c.filler)
        for (int gy = -9; gy < 16; gy++)
            for (int gx = -14; gx < 21; gx++) {
                if (tw_hash(gx, gy, 31) < 0.1f)
                    continue;
                struct tw_box *b = tw_newbox(r);
                if (!b)
                    return;
                float x = cx + gx * fp, y = cy + gy * fp, len = 15 + 38 * tw_hash(gx, gy, 32);
                b->lo = tw_v(x - 0.9f, y - 0.9f, fz);
                b->hi = tw_v(x + 0.9f, y + 0.9f, fz + len);
                tw_grey(b, 0.9f + 0.2f * tw_hash(gx, gy, 33));
            }

    tw_v3 target = tw_v(cx, cy, 0);
    tw_v3 eye = tw_v(cx, cy - 2, 21);
    float roll = 0;
    if (r->c.drift) {
        float a, b, c;
        tw_sway(t, &a, &b, &c);
        float yaw = 0.45f * a, pitch = -0.1f + 0.2f * b;
        eye = tw_add(target, tw_v(21 * sinf(yaw) * cosf(pitch), 21 * sinf(pitch), 21 * cosf(yaw) * cosf(pitch)));
        roll = 0.15f * c;
    }
    tw_look(r, eye, target, tw_v(0, 1, 0), roll, 50);
    r->fogn = 30;
    r->fogf = 92;
    *haze = tw_v(cx, cy, fz);
    *olo = tw_v(cx - 14, cy - 10, -40);
    *ohi = tw_v(cx + 14, cy + 10, -5);
}

/* ---- frame ---- */

/* Builds the scene for animation time t (seconds) at the render size iw x ih. */
static inline void tw_prepare(struct tw *r, float t, int iw, int ih)
{
    r->iw = iw > 1 ? iw : 1;
    r->ih = ih > 1 ? ih : 1;
    r->nbox = 0;
    tw_v3 hz, olo, ohi;
    if (r->c.mode == TW_COLUMNS)
        tw_scene_columns(r, t, &hz, &olo, &ohi);
    else
        tw_scene_city(r, t, r->c.mode == TW_BOOT ? 1 : r->boot, r->c.mode == TW_BOOT ? t : r->rise, &hz, &olo, &ohi);
    /* light from the upper left of the view */
    r->light = tw_norm(tw_add(tw_add(tw_mul(r->up, 0.7f), tw_mul(r->right, -0.45f)), tw_mul(r->fwd, -0.55f)));
    tw_v3 c = tw_to_cam(r, hz);
    r->hx = r->iw * 0.5f;
    r->hy = r->ih * 0.5f;
    if (c.z > 0.1f) {
        r->hx += c.x / c.z * r->fpx;
        r->hy -= c.y / c.z * r->fpx;
    }
    tw_place_orbs(r, olo, ohi, t);
}

/* ---- options ---- */

/* Parses one option; same contract as render_parse_opt (1/2 = args used, 0 = not ours,
 * -1 = bad value). */
static inline int tw_parse_opt(struct tw_cfg *c, const char *a, const char *v)
{
    if (!strcmp(a, "-mode")) {
        if (!v)
            return -1;
        for (int i = 0; i < TW_NMODES; i++)
            if (!strcmp(v, tw_mode_names[i])) {
                c->mode = i;
                return 2;
            }
        return -1;
    }
    if (!strcmp(a, "-static")) { c->drift = 0; return 1; }
    if (!strcmp(a, "-drift")) { c->drift = 1; return 1; }
    if (!strcmp(a, "-nofiller")) { c->filler = 0; return 1; }
    if (!strcmp(a, "-blocky")) { c->smooth = 0; return 1; }
    if (!strcmp(a, "-lowres")) { c->lowres = 1; return 1; }
    if (!strcmp(a, "-crt")) { c->crt = 1; return 1; }
    if (!strcmp(a, "-nocrt")) { c->crt = 0; return 1; }
    if (!strcmp(a, "-native")) { c->lowres = 0; return 1; }
    /* LED wiring options are shared with the billboard viewer */
    if (!strcmp(a, "-rows") || !strcmp(a, "-lcols") || !strcmp(a, "-rcols") || !strcmp(a, "-lstart") ||
        !strcmp(a, "-rstart") || !strcmp(a, "-lmirror") || !strcmp(a, "-rmirror"))
        return render_parse_opt(&c->grid, a, v);
    if (!v)
        return 0;
    if (!strcmp(a, "-gain")) { c->grid.gain = (float)atof(v); return c->grid.gain > 0 ? 2 : -1; }
    if (!strcmp(a, "-lines")) { c->lines = atoi(v); return c->lines >= 16 ? 2 : -1; }
    if (!strcmp(a, "-patch")) {
        int px = atoi(v);
        const char *k = strchr(v, 'x');
        int py = k ? atoi(k + 1) : px;
        if (px < 1 || py < 1 || px > 8 || py > 8)
            return -1;
        c->patchx = px;
        c->patchy = py;
        return 2;
    }
    if (!strcmp(a, "-jitter")) { c->jitter = (float)atof(v); return 2; }
    if (!strcmp(a, "-dsize")) { c->dsize = (float)atof(v); return c->dsize > 0 && c->dsize <= 1 ? 2 : -1; }
    if (!strcmp(a, "-reach")) { c->reach = (float)atof(v); return c->reach > 0 ? 2 : -1; }
    if (!strcmp(a, "-delay")) { c->delay = (float)atof(v); return c->delay >= 0 ? 2 : -1; }
    {
        static const struct { const char *name; size_t off; } lv[] = {
            {"-scan", offsetof(struct tw_cfg, scan)}, {"-bleed", offsetof(struct tw_cfg, bleed)},
            {"-ring", offsetof(struct tw_cfg, ring)}, {"-crawl", offsetof(struct tw_cfg, crawl)},
            {"-noise", offsetof(struct tw_cfg, noise)}, {"-persist", offsetof(struct tw_cfg, persist)},
            {"-halo", offsetof(struct tw_cfg, halo)}, {"-conv", offsetof(struct tw_cfg, conv)},
            {"-interlace", offsetof(struct tw_cfg, interlace)}, {"-lsize", offsetof(struct tw_cfg, lsize)},
            {"-rowmatch", offsetof(struct tw_cfg, rowmatch)},
        };
        for (size_t i = 0; i < sizeof lv / sizeof lv[0]; i++)
            if (!strcmp(a, lv[i].name)) {
                int n = atoi(v);
                if (n < 0 || n > 3)
                    return -1;
                *(int *)((char *)c + lv[i].off) = n;
                return 2;
            }
    }
    if (!strcmp(a, "-boot")) { c->bootlen = (float)atof(v); return c->bootlen >= 0 ? 2 : -1; }
    if (!strcmp(a, "-zoom")) { c->zoom = (float)atof(v); return c->zoom > 0 ? 2 : -1; }
    if (!strcmp(a, "-cell")) { float k = render_parse_ratio(v); if (k <= 0) return -1; c->cell = 1 / k; return 2; }
    if (!strcmp(a, "-bloom")) { c->bloom = (float)atof(v); return 2; }
    if (!strcmp(a, "-orbs")) { c->orbs = atoi(v); return c->orbs >= 0 ? 2 : -1; }
    return 0;
}
