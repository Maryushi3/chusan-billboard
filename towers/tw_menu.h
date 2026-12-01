/* The in-picture settings menu: menu tables, key handling, towers.ini load / save and the
 * text layout that tw_gl.h draws. Keys: Enter opens / accepts, Right Shift goes back (and
 * closes), arrows move (up / down) and change values (left / right).
 * Plain C, no OS or GL dependencies. */
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "towers.h"

enum { TK_ENTER = 1, TK_BACK, TK_UP, TK_DOWN, TK_LEFT, TK_RIGHT };
enum { TM_END, TM_ENUM, TM_INT, TM_FLOAT, TM_SUB, TM_RESET, TM_CLOSE };

struct tm_item {
    int kind;
    const char *label;
    const char *key; /* name in towers.ini */
    size_t off;      /* field in struct tw_cfg (int, or float for TM_FLOAT) */
    float min, max, step;
    const char *const *names; /* TM_ENUM: value names, value = index */
    int sub;                  /* TM_SUB: menu index */
};

#define TM_F(f) offsetof(struct tw_cfg, f)
static const char *const tm_onoff[] = {"OFF", "ON"};
static const char *const tm_level[] = {"OFF", "LOW", "MEDIUM", "HIGH"};
static const char *const tm_cam[] = {"STATIC", "DRIFT"};
static const char *const tm_res[] = {"NATIVE", "LOW-RES"};
static const char *const tm_up[] = {"BLOCKY", "SMOOTH"};
static const char *const tm_lsize[] = {"FINE", "TV"};
static const char *const tm_rows[] = {"FIXED", "ONE PER LINE"};

enum { TM_MAIN, TM_CRT, TM_LOOK, TM_NMENUS };

static const struct tm_item tm_menu_main[] = {
    {TM_ENUM, "CAMERA", "drift", TM_F(drift), 0, 1, 1, tm_cam, 0},
    {TM_ENUM, "RESOLUTION", "lowres", TM_F(lowres), 0, 1, 1, tm_res, 0},
    {TM_ENUM, "UPSCALE", "smooth", TM_F(smooth), 0, 1, 1, tm_up, 0},
    {TM_ENUM, "CRT LOOK", "crt", TM_F(crt), 0, 1, 1, tm_onoff, 0},
    {TM_SUB, "CRT AND COMPOSITE", NULL, 0, 0, 0, 0, NULL, TM_CRT},
    {TM_SUB, "TOWERS AND LIGHTS", NULL, 0, 0, 0, 0, NULL, TM_LOOK},
    {TM_RESET, "RESET TO DEFAULTS", NULL, 0, 0, 0, 0, NULL, 0},
    {TM_CLOSE, "CLOSE", NULL, 0, 0, 0, 0, NULL, 0},
    {TM_END, NULL, NULL, 0, 0, 0, 0, NULL, 0},
};

static const struct tm_item tm_menu_crt[] = {
    {TM_ENUM, "SCANLINES", "scan", TM_F(scan), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "LINE SIZE", "lsize", TM_F(lsize), 0, 1, 1, tm_lsize, 0},
    {TM_ENUM, "LOW-RES ROWS", "rowmatch", TM_F(rowmatch), 0, 1, 1, tm_rows, 0},
    {TM_ENUM, "COLOUR BLEED", "bleed", TM_F(bleed), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "RINGING", "ring", TM_F(ring), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "DOT CRAWL", "crawl", TM_F(crawl), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "NOISE", "noise", TM_F(noise), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "PERSISTENCE", "persist", TM_F(persist), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "HALATION", "halo", TM_F(halo), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "CONVERGENCE", "conv", TM_F(conv), 0, 3, 1, tm_level, 0},
    {TM_ENUM, "INTERLACE", "interlace", TM_F(interlace), 0, 1, 1, tm_onoff, 0},
    {TM_END, NULL, NULL, 0, 0, 0, 0, NULL, 0},
};

static const struct tm_item tm_menu_look[] = {
    {TM_FLOAT, "BRIGHTNESS", "gain", TM_F(grid.gain), 2, 20, 1, NULL, 0},
    {TM_FLOAT, "BLOOM", "bloom", TM_F(bloom), 0, 1.5f, 0.1f, NULL, 0},
    {TM_INT, "FLOATING LIGHTS", "orbs", TM_F(orbs), 0, 20, 1, NULL, 0},
    {TM_INT, "TOWERS PER LED", "patch", TM_F(patchx), 1, 4, 1, NULL, 0},
    {TM_FLOAT, "HEIGHT VARIATION", "jitter", TM_F(jitter), 0, 6, 0.5f, NULL, 0},
    {TM_FLOAT, "RADIATE REACH", "reach", TM_F(reach), 1, 15, 1, NULL, 0},
    {TM_FLOAT, "RADIATE DELAY", "delay", TM_F(delay), 0, 0.1f, 0.01f, NULL, 0},
    {TM_FLOAT, "DISPLAY SIZE", "dsize", TM_F(dsize), 0.4f, 1, 0.04f, NULL, 0},
    {TM_FLOAT, "BOOT LENGTH", "boot", TM_F(bootlen), 0, 10, 0.5f, NULL, 0},
    {TM_END, NULL, NULL, 0, 0, 0, 0, NULL, 0},
};

static const struct tm_item *const tm_menus[TM_NMENUS] = {tm_menu_main, tm_menu_crt, tm_menu_look};
static const char *const tm_titles[TM_NMENUS] = {"TOWERS", "CRT AND COMPOSITE", "TOWERS AND LIGHTS"};

struct tw_menu {
    int open;
    int depth;    /* 0 = main menu */
    int stack[4]; /* menu index per depth */
    int cur[4];   /* selected row per depth */
};

static inline int tm_count(int menu)
{
    int n = 0;
    while (tm_menus[menu][n].kind != TM_END)
        n++;
    return n;
}

static inline float tm_get(const struct tw_cfg *c, const struct tm_item *it)
{
    const char *p = (const char *)c + it->off;
    return it->kind == TM_FLOAT ? *(const float *)p : (float)*(const int *)p;
}

static inline void tm_set(struct tw_cfg *c, const struct tm_item *it, float v)
{
    if (it->kind == TM_ENUM) { /* wraps around */
        int n = (int)it->max + 1, k = (int)floorf(v + 0.5f);
        k = ((k % n) + n) % n;
        *(int *)((char *)c + it->off) = k;
        return;
    }
    v = v < it->min ? it->min : v > it->max ? it->max : v;
    if (it->kind == TM_FLOAT)
        *(float *)((char *)c + it->off) = floorf(v / it->step + 0.5f) * it->step;
    else
        *(int *)((char *)c + it->off) = (int)floorf(v + 0.5f);
    if (it->off == TM_F(patchx))
        c->patchy = c->patchx; /* square patches */
}

static inline void tm_value_text(const struct tw_cfg *c, const struct tm_item *it, char *buf, size_t n)
{
    float v = tm_get(c, it);
    if (it->kind == TM_ENUM)
        snprintf(buf, n, "%s", it->names[(int)v]);
    else if (it->kind == TM_INT)
        snprintf(buf, n, "%d", (int)v);
    else if (it->kind == TM_FLOAT)
        snprintf(buf, n, it->step < 0.095f ? "%.2f" : it->step < 0.95f ? "%.1f" : "%.0f", v);
    else
        buf[0] = 0;
}

/* Settings only (keeps the LED wiring and the mode). */
static inline void tm_reset(struct tw_cfg *c)
{
    struct tw_cfg d = tw_defaults;
    d.grid = c->grid;
    d.grid.gain = tw_defaults.grid.gain;
    d.mode = c->mode;
    *c = d;
}

enum { TM_CHANGED = 1, TM_CLOSED = 2 };

/* Handles one key; returns TM_CHANGED / TM_CLOSED flags. While closed only Enter does
 * anything (it opens the menu). */
static inline int tm_key(struct tw_menu *m, struct tw_cfg *c, int key)
{
    if (!m->open) {
        if (key == TK_ENTER) {
            m->open = 1;
            m->depth = 0;
            m->stack[0] = TM_MAIN;
            m->cur[0] = 0;
        }
        return 0;
    }
    int menu = m->stack[m->depth], n = tm_count(menu), *cur = &m->cur[m->depth];
    const struct tm_item *it = &tm_menus[menu][*cur];
    switch (key) {
    case TK_UP:
        *cur = (*cur + n - 1) % n;
        return 0;
    case TK_DOWN:
        *cur = (*cur + 1) % n;
        return 0;
    case TK_LEFT:
    case TK_RIGHT:
        if (it->kind == TM_ENUM || it->kind == TM_INT || it->kind == TM_FLOAT) {
            float step = it->kind == TM_ENUM ? 1 : it->step;
            tm_set(c, it, tm_get(c, it) + (key == TK_RIGHT ? step : -step));
            return TM_CHANGED;
        }
        return 0;
    case TK_ENTER:
        switch (it->kind) {
        case TM_SUB:
            if (m->depth + 1 < 4) {
                m->depth++;
                m->stack[m->depth] = it->sub;
                m->cur[m->depth] = 0;
            }
            return 0;
        case TM_ENUM:
            tm_set(c, it, tm_get(c, it) + 1);
            return TM_CHANGED;
        case TM_RESET:
            tm_reset(c);
            return TM_CHANGED;
        case TM_CLOSE:
            m->open = 0;
            return TM_CLOSED;
        }
        return 0;
    case TK_BACK:
        if (m->depth > 0) {
            m->depth--;
            return 0;
        }
        m->open = 0;
        return TM_CLOSED;
    }
    return 0;
}

/* ---- towers.ini ---- */

static inline void tm_save(FILE *f, const struct tw_cfg *c)
{
    fprintf(f, "; towers.exe settings, written by its menu (Enter opens it).\n"
               "; Command-line options override these.\n");
    for (int mi = 0; mi < TM_NMENUS; mi++)
        for (const struct tm_item *it = tm_menus[mi]; it->kind != TM_END; it++)
            if (it->key)
                fprintf(f, "%s=%g\n", it->key, tm_get(c, it));
}

static inline void tm_load(FILE *f, struct tw_cfg *c)
{
    char line[128];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == ';' || line[0] == '#' || !eq)
            continue;
        *eq = 0;
        for (int mi = 0; mi < TM_NMENUS; mi++)
            for (const struct tm_item *it = tm_menus[mi]; it->kind != TM_END; it++)
                if (it->key && !strcmp(it->key, line)) {
                    float v = (float)atof(eq + 1);
                    if (it->kind == TM_ENUM && (v < 0 || v > it->max))
                        continue; /* don't wrap bad values */
                    tm_set(c, it, v);
                }
    }
}

/* ---- what to draw ---- */

#define TM_MAXROWS 16
struct tm_view {
    const char *title;
    int n, sel;
    const char *label[TM_MAXROWS];
    char value[TM_MAXROWS][16];
    int kind[TM_MAXROWS];
};

/* Fills v and returns 1 if the menu is open. */
static inline int tm_make_view(const struct tw_menu *m, const struct tw_cfg *c, struct tm_view *v)
{
    if (!m->open)
        return 0;
    int menu = m->stack[m->depth];
    v->title = tm_titles[menu];
    v->n = 0;
    v->sel = m->cur[m->depth];
    for (const struct tm_item *it = tm_menus[menu]; it->kind != TM_END && v->n < TM_MAXROWS; it++, v->n++) {
        v->label[v->n] = it->label;
        v->kind[v->n] = it->kind;
        tm_value_text(c, it, v->value[v->n], sizeof v->value[0]);
    }
    return 1;
}
