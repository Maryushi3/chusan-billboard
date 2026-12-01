/* Software renderer for the billboard: LED values -> 32-bit 0x00RRGGBB pixels.
 * The LED bytes are treated as linear light (PWM duty), scaled by `gain`, blended
 * additively (LED shape + soft glow) in linear space and encoded to sRGB at the end.
 * Shapes: rounded tiles (default: each WS28xx pixel on the cab is a vertical stack of
 * 3 LEDs, so it reads as a tall tile), round dots, or flat gapless cells.
 *
 * Also shared by every frontend: command-line options (render_parse_opt), live tuning
 * keys (render_key) and a copy-pasteable settings string (render_describe).
 * Plain C, no OS dependencies, so the same code runs in billboard.exe and host tools. */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RENDER_LIN_MAX 4095

enum { RENDER_TILES, RENDER_DOTS, RENDER_FLAT };

struct render_cfg {
    int rows, lcols, rcols;     /* grid: LEDs per column, columns on board 0 / board 1 */
    int lstart_top, rstart_top; /* where each board's first column starts */
    int lmirror, rmirror;       /* board's first column is its rightmost */
    float gain;                 /* linear brightness multiplier; an LED that overflows is
                                   scaled down as a whole, so its hue is kept */
    float glow;                 /* glow strength around each LED's edge, 0 = off */
    float aspect;               /* panel width / height; <= 0 stretches to the window */
    int shape;                  /* RENDER_TILES, RENDER_DOTS, RENDER_FLAT */
    float tsize;                /* tiles: size as a fraction of the cell (1 = touching) */
    float taspect;              /* tiles: width / height; <= 0 follows the cell shape with an
                                   even gap of (1 - tsize) * the shorter cell side */
    float round;                /* tiles: corner radius, 0 = sharp .. 1 = fully round ends */
    float dot;                  /* dots: diameter as a fraction of the smaller LED pitch */
    int raw;                    /* no gain / sRGB encode: bytes straight to the screen */
};

/* Look presets (-preset NAME, keys 7 8 9; 0 toggles flat). Each also exists as NAME-flat: flat gapless cells
 * at the same panel aspect. taspect 0 = tiles follow the cell shape. */
static const struct render_preset {
    const char *name;
    float aspect, glow, tsize, taspect, round;
} render_presets[] = {
    {"billboard", 9.0f / 16, 0.35f, 0.8f, 0.3f, 1.0f}, /* the real cab: tall pills */
    {"square", 1.0f, 0.1f, 0.8f, 1.0f, 0.3f},
    {"fill", 0, 0.1f, 0.8f, 0, 0.3f},
};
#define RENDER_NPRESETS ((int)(sizeof render_presets / sizeof render_presets[0]))

/* defaults = the "billboard" preset */
static const struct render_cfg render_defaults = {
    .rows = 10, .lcols = 5, .rcols = 6, .lstart_top = 1, .rstart_top = 0,
    .gain = 10.0f, .glow = 0.35f, .aspect = 9.0f / 16,
    .shape = RENDER_TILES, .tsize = 0.8f, .taspect = 0.3f, .round = 1.0f, .dot = 0.8f,
};

static inline void render_set_preset(struct render_cfg *c, int i, int flat)
{
    const struct render_preset *p = &render_presets[i];
    c->aspect = p->aspect;
    c->glow = p->glow;
    c->tsize = p->tsize;
    c->taspect = p->taspect;
    c->round = p->round;
    c->shape = flat ? RENDER_FLAT : RENDER_TILES;
}

/* "billboard", "square-flat", ... Returns 0 if unknown. */
static inline int render_apply_preset(struct render_cfg *c, const char *name)
{
    size_t n = strlen(name);
    int flat = n > 5 && !strcmp(name + n - 5, "-flat");
    for (int i = 0; i < RENDER_NPRESETS; i++)
        if (strlen(render_presets[i].name) == (flat ? n - 5 : n) &&
            !strncmp(render_presets[i].name, name, flat ? n - 5 : n)) {
            render_set_preset(c, i, flat);
            return 1;
        }
    return 0;
}

/* Index of the preset the config matches exactly (tiles or flat), or -1. */
static inline int render_match_preset(const struct render_cfg *c)
{
#define RENDER_EQ(a, b) (fabsf((a) - (b)) < 1e-3f)
    if (c->shape == RENDER_DOTS)
        return -1;
    for (int i = 0; i < RENDER_NPRESETS; i++) {
        const struct render_preset *p = &render_presets[i];
        if (RENDER_EQ(c->aspect > 0 ? c->aspect : 0, p->aspect) && RENDER_EQ(c->glow, p->glow) &&
            RENDER_EQ(c->tsize, p->tsize) && RENDER_EQ(c->taspect > 0 ? c->taspect : 0, p->taspect) &&
            RENDER_EQ(c->round, p->round))
            return i;
    }
#undef RENDER_EQ
    return -1;
}

struct renderer {
    struct render_cfg c;
    int w, h;           /* output size */
    int px, py, pw, ph; /* panel rect inside the output */
    int ax, ay, aw, ah; /* drawn area: the panel plus room for the glow, clamped to the output */
    int hsx, hsy;       /* sprite half size; sprite is (2*hsx+1) x (2*hsy+1) */
    uint16_t *sprite;   /* alpha 0..256 */
    int *span;          /* per sprite row: first and last+1 column with alpha > 0 */
    uint16_t *acc;      /* linear accumulator: 3 planes (R, G, B) of aw*ah */
    uint32_t lin[256];  /* unclamped linear value, RENDER_LIN_MAX = full */
    uint8_t enc[RENDER_LIN_MAX + 1];
    uint8_t last[2][63 * 3]; /* last rendered input, to skip unchanged frames */
    int need_full;      /* next frame must be drawn and the letterbox cleared */
};

/* ---- options ---- */

/* "5:7", "0.714", or "fill"/"cell" (= 0). Returns -1 if unparseable. */
static inline float render_parse_ratio(const char *v)
{
    if (!strcmp(v, "fill") || !strcmp(v, "cell"))
        return 0;
    const char *k = strchr(v, ':');
    float a = (float)atof(v), b = k ? (float)atof(k + 1) : 1;
    return a > 0 && b > 0 ? a / b : -1;
}

/* Parses one option. Returns how many args it used (1 = flag, 2 = with value),
 * 0 if it isn't a renderer option, -1 if the value is missing or bad. */
static inline int render_parse_opt(struct render_cfg *c, const char *a, const char *v)
{
    if (!strcmp(a, "-preset")) {
        if (!v || !render_apply_preset(c, v))
            return -1;
        return 2;
    }
    if (!strcmp(a, "-dots")) { c->shape = RENDER_DOTS; return 1; }
    if (!strcmp(a, "-squares")) { c->shape = RENDER_FLAT; return 1; }
    if (!strcmp(a, "-tiles")) { c->shape = RENDER_TILES; return 1; }
    if (!strcmp(a, "-raw")) { c->raw = 1; return 1; }
    if (!strcmp(a, "-lmirror")) { c->lmirror = 1; return 1; }
    if (!strcmp(a, "-rmirror")) { c->rmirror = 1; return 1; }

    float *fp = NULL;
    int *ip = NULL;
    if (!strcmp(a, "-gain")) fp = &c->gain;
    else if (!strcmp(a, "-glow")) fp = &c->glow;
    else if (!strcmp(a, "-tsize")) fp = &c->tsize;
    else if (!strcmp(a, "-round")) fp = &c->round;
    else if (!strcmp(a, "-dot")) fp = &c->dot;
    else if (!strcmp(a, "-rows")) ip = &c->rows;
    else if (!strcmp(a, "-lcols")) ip = &c->lcols;
    else if (!strcmp(a, "-rcols")) ip = &c->rcols;
    else if (strcmp(a, "-aspect") && strcmp(a, "-taspect") && strcmp(a, "-gap") &&
             strcmp(a, "-lstart") && strcmp(a, "-rstart"))
        return 0;
    if (!v)
        return -1;
    if (fp) *fp = (float)atof(v);
    else if (ip) *ip = atoi(v);
    else if (!strcmp(a, "-gap")) c->tsize = 1 - (float)atof(v);
    else if (!strcmp(a, "-lstart")) c->lstart_top = !strcmp(v, "top");
    else if (!strcmp(a, "-rstart")) c->rstart_top = !strcmp(v, "top");
    else {
        float r = render_parse_ratio(v);
        if (r < 0)
            return -1;
        if (!strcmp(a, "-aspect")) c->aspect = r;
        else c->taspect = r;
    }
    return 2;
}

/* panel aspects cycled by the 'a' key; 0 = fill */
static const struct { const char *name; float v; } render_aspects[] = {
    {"5:6", 5.0f / 6}, {"5:7", 5.0f / 7}, {"4:6", 4.0f / 6}, {"9:16", 9.0f / 16}, {"1:1", 1.0f},
    {"fill", 0},
};
#define RENDER_NASPECTS ((int)(sizeof render_aspects / sizeof render_aspects[0]))

/* Settings as command-line options (shown in title bars, so they can be copied). */
static inline void render_describe(const struct render_cfg *c, char *buf, size_t n)
{
    char asp[16], tasp[16];
    int pi = render_match_preset(c);
    if (pi >= 0) {
        int o = snprintf(buf, n, "-preset %s%s -gain %.1f", render_presets[pi].name,
                         c->shape == RENDER_FLAT ? "-flat" : "", c->gain);
        if (c->raw)
            snprintf(buf + o, n - o, " -raw");
        return;
    }
    snprintf(asp, sizeof asp, "%.3f", c->aspect);
    for (int i = 0; i < RENDER_NASPECTS; i++)
        if (fabsf(render_aspects[i].v - (c->aspect > 0 ? c->aspect : 0)) < 1e-3f)
            snprintf(asp, sizeof asp, "%s", render_aspects[i].name);
    if (c->taspect > 0) snprintf(tasp, sizeof tasp, "%.3f", c->taspect); else strcpy(tasp, "cell");
    int o = snprintf(buf, n, "-aspect %s -gain %.1f -glow %.2f", asp, c->gain, c->glow);
    if (c->shape == RENDER_TILES)
        o += snprintf(buf + o, n - o, " -tsize %.3f -taspect %s -round %.2f", c->tsize, tasp, c->round);
    else if (c->shape == RENDER_DOTS)
        o += snprintf(buf + o, n - o, " -dots -dot %.2f", c->dot);
    else
        o += snprintf(buf + o, n - o, " -squares");
    if (c->raw)
        snprintf(buf + o, n - o, " -raw");
}

/* Help text for render_key. */
#define RENDER_KEYS_HELP                                                                   \
    "7 8 9 preset (billboard square fill) | 0 flat on/off | "                              \
    "a aspect (5:6 5:7 4:6 9:16 1:1 fill) | + - gain | g glow | s shape (tiles dots flat) | "       \
    "[ ] tile size | , . tile narrower/wider | \\ tile aspect = cell | o rounding | "       \
    "d dot size | r raw"

/* Live tuning: applies key `k` to the config. Returns 1 if anything changed.
 * `cell_aspect` is the current grid cell's width / height (starting point for , and .) */
static inline int render_key(struct render_cfg *c, int k, float cell_aspect)
{
    static const float glows[] = {0.2f, 0.1f, 0.35f, 0};
    static const float rounds[] = {0.35f, 0.15f, 0.6f, 1.0f, 0};
    static const float dots[] = {0.8f, 0.7f, 0.9f, 0.6f};
#define RENDER_NEXT(arr, val)                                                     \
    do {                                                                          \
        int n_ = (int)(sizeof arr / sizeof arr[0]), i_ = 0;                       \
        for (int j_ = 0; j_ < n_; j_++)                                           \
            if (fabsf(arr[j_] - (val)) < 1e-3f) i_ = (j_ + 1) % n_;               \
        (val) = arr[i_];                                                          \
    } while (0)
    switch (k) {
    case 'a': {
        int i = 0;
        for (int j = 0; j < RENDER_NASPECTS; j++)
            if (fabsf(render_aspects[j].v - (c->aspect > 0 ? c->aspect : 0)) < 1e-3f) i = (j + 1) % RENDER_NASPECTS;
        c->aspect = render_aspects[i].v;
        break;
    }
    case 'g': RENDER_NEXT(glows, c->glow); break;
    case 'o': RENDER_NEXT(rounds, c->round); break;
    case 'd': RENDER_NEXT(dots, c->dot); break;
    case '+': case '=': c->gain *= 1.15f; break;
    case '-': c->gain /= 1.15f; break;
    case 's': c->shape = (c->shape + 1) % 3; break;
    case '7': case '8': case '9':
        if (k - '7' < RENDER_NPRESETS)
            render_set_preset(c, k - '7', c->shape == RENDER_FLAT);
        break;
    case '0': c->shape = c->shape == RENDER_FLAT ? RENDER_TILES : RENDER_FLAT; break;
    case 'r': c->raw = !c->raw; break;
    case '[': c->tsize = c->tsize > 0.15f ? c->tsize - 0.025f : 0.125f; break;
    case ']': c->tsize = c->tsize < 1.3f ? c->tsize + 0.025f : c->tsize; break;
    case ',': case '.': {
        float t = c->taspect > 0 ? c->taspect : cell_aspect;
        c->taspect = k == ',' ? t / 1.05f : t * 1.05f;
        break;
    }
    case '\\': c->taspect = 0; break;
    default: return 0;
    }
#undef RENDER_NEXT
    return 1;
}

/* ---- rendering ---- */

/* data index on a board -> grid cell */
static inline void render_led_pos(const struct render_cfg *c, int board, int i, int *gx, int *gy)
{
    int cols = board == 0 ? c->lcols : c->rcols;
    int start_top = board == 0 ? c->lstart_top : c->rstart_top;
    int mirror = board == 0 ? c->lmirror : c->rmirror;
    int col = i / c->rows, r = i % c->rows;
    int down = (col % 2 == 0) == (start_top != 0); /* this column runs top -> bottom */
    *gy = down ? r : c->rows - 1 - r;
    int x = mirror ? cols - 1 - col : col;
    *gx = board == 0 ? x : c->lcols + x;
}

static inline void render_build_luts(struct renderer *r)
{
    const struct render_cfg *c = &r->c;
    for (int v = 0; v < 256; v++) {
        float x = c->raw ? v / 255.0f : v / 255.0f * c->gain;
        r->lin[v] = (uint32_t)(x * RENDER_LIN_MAX + 0.5f);
    }
    for (int i = 0; i <= RENDER_LIN_MAX; i++) {
        float x = (float)i / RENDER_LIN_MAX;
        float s = c->raw ? x : (x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f);
        r->enc[i] = (uint8_t)(s * 255 + 0.5f);
    }
}

/* First-time setup; call render_resize before drawing. */
static inline void render_init(struct renderer *r, const struct render_cfg *c)
{
    memset(r, 0, sizeof *r);
    r->c = *c;
    render_build_luts(r);
}

static inline void render_free(struct renderer *r)
{
    free(r->sprite);
    free(r->span);
    free(r->acc);
    r->sprite = NULL;
    r->span = NULL;
    r->acc = NULL;
}

/* Drawn area = panel grown by `margin` (so edge glow isn't cut off), clamped to the output. */
static inline int render_alloc_area(struct renderer *r, int margin)
{
    r->ax = r->px - margin > 0 ? r->px - margin : 0;
    r->ay = r->py - margin > 0 ? r->py - margin : 0;
    int x1 = r->px + r->pw + margin, y1 = r->py + r->ph + margin;
    r->aw = (x1 < r->w ? x1 : r->w) - r->ax;
    r->ah = (y1 < r->h ? y1 : r->h) - r->ay;
    r->acc = (uint16_t *)calloc((size_t)r->aw * r->ah * 3, sizeof(uint16_t));
    return r->acc != NULL;
}

/* (Re)builds the layout and sprite for an output of w x h. */
static inline int render_resize(struct renderer *r, int w, int h)
{
    render_free(r);
    r->need_full = 1;
    r->w = w > 0 ? w : 1;
    r->h = h > 0 ? h : 1;

    const struct render_cfg *c = &r->c;
    if (c->aspect > 0) {
        if ((float)r->w / r->h > c->aspect) {
            r->ph = r->h;
            r->pw = (int)(r->h * c->aspect + 0.5f);
        } else {
            r->pw = r->w;
            r->ph = (int)(r->w / c->aspect + 0.5f);
        }
        if (r->pw > r->w) r->pw = r->w;
        if (r->ph > r->h) r->ph = r->h;
        if (r->pw < 1) r->pw = 1;
        if (r->ph < 1) r->ph = 1;
    } else {
        r->pw = r->w;
        r->ph = r->h;
    }
    r->px = (r->w - r->pw) / 2;
    r->py = (r->h - r->ph) / 2;
    if (c->shape == RENDER_FLAT)
        return render_alloc_area(r, 0);
    int cols = c->lcols + c->rcols;
    float cw = (float)r->pw / cols, ch = (float)r->ph / c->rows;
    float pitch = cw < ch ? cw : ch;
    float hx, hy, rad; /* shape: rounded rect with half extents hx, hy and corner radius rad */
    if (c->shape == RENDER_DOTS) {
        hx = hy = rad = c->dot * pitch / 2;
    } else {
        if (c->taspect > 0) { /* fit the requested tile shape into the scaled cell */
            hx = cw * c->tsize / 2;
            hy = ch * c->tsize / 2;
            if (hx / hy > c->taspect) hx = hy * c->taspect;
            else hy = hx / c->taspect;
        } else { /* follow the cell: the same gap in both directions, sized off the shorter side */
            float gap = (1 - c->tsize) * pitch;
            hx = (cw - gap) / 2;
            hy = (ch - gap) / 2;
            if (hx < 0.5f) hx = 0.5f;
            if (hy < 0.5f) hy = 0.5f;
        }
        rad = c->round * (hx < hy ? hx : hy);
    }
    /* glow falls below 1/256 at d = gs * sqrt(ln(256 * glow)) */
    float gs = 0.3f * pitch;
    float ext = c->glow * 256 > 1 ? gs * sqrtf(logf(c->glow * 256)) + 1 : 1;
    r->hsx = (int)ceilf(hx + ext);
    r->hsy = (int)ceilf(hy + ext);
    int nx = 2 * r->hsx + 1, ny = 2 * r->hsy + 1;
    r->sprite = (uint16_t *)malloc((size_t)nx * ny * sizeof(uint16_t));
    r->span = (int *)malloc((size_t)ny * 2 * sizeof(int));
    if (!r->sprite || !r->span)
        return 0;
    for (int y = 0; y < ny; y++) {
        int first = nx, last = 0;
        for (int x = 0; x < nx; x++) {
            /* signed distance to the rounded rect (negative inside) */
            float qx = fabsf((float)(x - r->hsx)) - (hx - rad);
            float qy = fabsf((float)(y - r->hsy)) - (hy - rad);
            float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
            float in = qx > qy ? qx : qy;
            float d = sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - rad;
            float a = 0.5f - d; /* 1px antialiased edge */
            a = a < 0 ? 0 : (a > 1 ? 1 : a);
            if (d > 0)
                a += c->glow * expf(-(d / gs) * (d / gs));
            uint16_t v = (uint16_t)(a >= 1 ? 256 : a * 256 + 0.5f);
            r->sprite[y * nx + x] = v;
            if (v) {
                if (x < first) first = x;
                last = x + 1;
            }
        }
        r->span[y * 2] = first < last ? first : 0;
        r->span[y * 2 + 1] = first < last ? last : 0;
    }
    return render_alloc_area(r, (int)ceilf(ext));
}

/* Applies a changed config to a live renderer, keeping its output size. */
static inline int render_reconfig(struct renderer *r, const struct render_cfg *c)
{
    r->c = *c;
    render_build_luts(r);
    return render_resize(r, r->w, r->h);
}

/* Current grid cell width / height (for render_key). */
static inline float render_cell_aspect(const struct renderer *r)
{
    int cols = r->c.lcols + r->c.rcols;
    return r->ph > 0 && cols > 0 ? ((float)r->pw / cols) / ((float)r->ph / r->c.rows) : 1;
}

/* Renders into out (w*h pixels, row-major, top-down, 0x00RRGGBB). Only the drawn area (panel
 * + glow margin) is written; the rest is cleared after a resize. Returns 0 (and touches nothing) when the
 * input equals the last rendered frame, so callers can skip presenting it.
 * b0 / b1 = board 0 / board 1 RGB bytes (53*3 / 63*3). */
static inline int render_frame(struct renderer *r, const uint8_t *b0, const uint8_t *b1, uint32_t *out)
{
    const struct render_cfg *c = &r->c;
    if (!r->need_full && !memcmp(r->last[0], b0, sizeof r->last[0]) &&
        !memcmp(r->last[1], b1, sizeof r->last[1]))
        return 0;
    memcpy(r->last[0], b0, sizeof r->last[0]);
    memcpy(r->last[1], b1, sizeof r->last[1]);
    if (r->need_full) {
        memset(out, 0, (size_t)r->w * r->h * 4);
        r->need_full = 0;
    }

    /* LEDs are placed in panel coordinates; the accumulator covers the (larger) drawn area */
    const int pw = r->pw, ph = r->ph, aw = r->aw, ah = r->ah, cols = c->lcols + c->rcols;
    const int dx = r->px - r->ax, dy = r->py - r->ay;
    const size_t plane = (size_t)aw * ah;
    uint16_t *R = r->acc, *G = R + plane, *B = G + plane;
    memset(r->acc, 0, plane * 3 * sizeof(uint16_t));
    const int nx = 2 * r->hsx + 1, ny = 2 * r->hsy + 1;

    for (int bd = 0; bd < 2; bd++) {
        const uint8_t *rgb = bd == 0 ? b0 : b1;
        int count = c->rows * (bd == 0 ? c->lcols : c->rcols);
        for (int i = 0; i < count; i++) {
            const uint8_t *p = &rgb[i * 3];
            uint32_t lr = r->lin[p[0]], lg = r->lin[p[1]], lb = r->lin[p[2]];
            if (!(lr | lg | lb))
                continue;
            uint32_t mx = lr > lg ? (lr > lb ? lr : lb) : (lg > lb ? lg : lb);
            if (mx > RENDER_LIN_MAX) { /* hue-preserving clip */
                lr = lr * RENDER_LIN_MAX / mx;
                lg = lg * RENDER_LIN_MAX / mx;
                lb = lb * RENDER_LIN_MAX / mx;
            }
            int gx, gy;
            render_led_pos(c, bd, i, &gx, &gy);
            if (c->shape == RENDER_FLAT) {
                int x0 = dx + gx * pw / cols, x1 = dx + (gx + 1) * pw / cols;
                int y0 = dy + gy * ph / c->rows, y1 = dy + (gy + 1) * ph / c->rows;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++) {
                        size_t o = (size_t)y * aw + x;
                        R[o] = (uint16_t)lr;
                        G[o] = (uint16_t)lg;
                        B[o] = (uint16_t)lb;
                    }
                continue;
            }
            /* sprite origin in drawn-area coordinates */
            int ox = dx + (int)((gx + 0.5f) * pw / cols) - r->hsx;
            int oy = dy + (int)((gy + 0.5f) * ph / c->rows) - r->hsy;
            for (int sy = 0; sy < ny; sy++) {
                int y = oy + sy;
                if (y < 0 || y >= ah)
                    continue;
                int s0 = r->span[sy * 2], s1 = r->span[sy * 2 + 1];
                if (ox + s0 < 0) s0 = -ox;
                if (ox + s1 > aw) s1 = aw - ox;
                if (s0 >= s1)
                    continue;
                const uint16_t *sp = r->sprite + (size_t)sy * nx + s0;
                size_t o = (size_t)y * aw + ox + s0;
                uint16_t *pr = R + o, *pg = G + o, *pb = B + o;
                int n = s1 - s0;
                /* simple loop so the compiler can vectorise it */
                for (int k = 0; k < n; k++) {
                    uint32_t a = sp[k];
                    uint32_t vr = pr[k] + ((lr * a) >> 8);
                    uint32_t vg = pg[k] + ((lg * a) >> 8);
                    uint32_t vb = pb[k] + ((lb * a) >> 8);
                    pr[k] = (uint16_t)(vr < RENDER_LIN_MAX ? vr : RENDER_LIN_MAX);
                    pg[k] = (uint16_t)(vg < RENDER_LIN_MAX ? vg : RENDER_LIN_MAX);
                    pb[k] = (uint16_t)(vb < RENDER_LIN_MAX ? vb : RENDER_LIN_MAX);
                }
            }
        }
    }

    for (int y = 0; y < ah; y++) {
        uint32_t *dst = out + (size_t)(r->ay + y) * r->w + r->ax;
        const size_t o = (size_t)y * aw;
        for (int x = 0; x < aw; x++)
            dst[x] = ((uint32_t)r->enc[R[o + x]] << 16) | ((uint32_t)r->enc[G[o + x]] << 8) |
                     r->enc[B[o + x]];
    }
    return 1;
}
