/* The in-picture settings menu of sgb.exe: menu tables, key handling, sgb.ini load / save
 * and the text layout that sgb_gl.h draws (the same scheme as towers' tw_menu.h).
 * Keys: Enter opens / accepts, Right Shift goes back (and closes), arrows move (up / down)
 * and change values (left / right). Plain C, no OS or GL dependencies. */
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "sgb.h"

enum { SK_ENTER = 1, SK_BACK, SK_UP, SK_DOWN, SK_LEFT, SK_RIGHT };
enum { SM_END, SM_ENUM, SM_FLOAT, SM_SUB, SM_RESET, SM_CLOSE };

struct sm_item {
    int kind;
    const char *label;
    const char *key; /* name in sgb.ini */
    size_t off;      /* field in struct sgb_cfg (int, or float for SM_FLOAT) */
    float min, max, step;
    const char *const *names; /* SM_ENUM: value names, value = index */
    int sub;                  /* SM_SUB: menu index */
};

#define SM_F(f) offsetof(struct sgb_cfg, f)
static const char *const sm_onoff[] = {"OFF", "ON"};
static const char *const sm_level[] = {"OFF", "LOW", "MEDIUM", "HIGH"};
static const char *const sm_colors[] = {"GREEN", "GBC", "GBC LCD"};
static const char *const sm_aspect[] = {"SQUARE", "8:7"};
static const char *const sm_res[] = {"NATIVE", "QUARTER", "SNES LINES"};
static const char *const sm_lsize[] = {"FINE", "TV"};
static const char *const sm_bg[] = {"LETTERBOX", "EXTEND"};
static const char *const sm_border[] = {"FILE", "BUILT-IN"};

enum { SM_MAIN, SM_CRT, SM_NMENUS };

static const struct sm_item sm_menu_main[] = {
    {SM_ENUM, "COLOURS", "color", SM_F(color), 0, 2, 1, sm_colors, 0},
    {SM_ENUM, "AUTO EXPOSURE", "auto", SM_F(autoexp), 0, 1, 1, sm_onoff, 0},
    {SM_FLOAT, "BRIGHTNESS", "gain", SM_F(grid.gain), 2, 20, 1, NULL, 0},
    {SM_ENUM, "PIXEL ASPECT", "par", SM_F(par), 0, 1, 1, sm_aspect, 0},
    {SM_ENUM, "BORDER", "builtin", SM_F(builtin), 0, 1, 1, sm_border, 0},
    {SM_ENUM, "BACKGROUND", "bg", SM_F(bg), 0, 1, 1, sm_bg, 0},
    {SM_ENUM, "CRT LOOK", "crt", SM_F(crt), 0, 1, 1, sm_onoff, 0},
    {SM_ENUM, "RESOLUTION", "res", SM_F(res), 0, 2, 1, sm_res, 0},
    {SM_SUB, "CRT AND COMPOSITE", NULL, 0, 0, 0, 0, NULL, SM_CRT},
    {SM_ENUM, "BOOT ANIMATION", "boot", SM_F(boot), 0, 1, 1, sm_onoff, 0},
    {SM_RESET, "RESET TO DEFAULTS", NULL, 0, 0, 0, 0, NULL, 0},
    {SM_CLOSE, "CLOSE", NULL, 0, 0, 0, 0, NULL, 0},
    {SM_END, NULL, NULL, 0, 0, 0, 0, NULL, 0},
};

static const struct sm_item sm_menu_crt[] = {
    {SM_ENUM, "SCANLINES", "scan", SM_F(scan), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "LINE SIZE", "lsize", SM_F(lsize), 0, 1, 1, sm_lsize, 0},
    {SM_ENUM, "COLOUR BLEED", "bleed", SM_F(bleed), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "RINGING", "ring", SM_F(ring), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "DOT CRAWL", "crawl", SM_F(crawl), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "NOISE", "noise", SM_F(noise), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "PERSISTENCE", "persist", SM_F(persist), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "HALATION", "halo", SM_F(halo), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "CONVERGENCE", "conv", SM_F(conv), 0, 3, 1, sm_level, 0},
    {SM_ENUM, "INTERLACE", "interlace", SM_F(interlace), 0, 1, 1, sm_onoff, 0},
    {SM_FLOAT, "BLOOM", "bloom", SM_F(bloom), 0, 1.5f, 0.1f, NULL, 0},
    {SM_END, NULL, NULL, 0, 0, 0, 0, NULL, 0},
};

static const struct sm_item *const sm_menus[SM_NMENUS] = {sm_menu_main, sm_menu_crt};
static const char *const sm_titles[SM_NMENUS] = {"SUPER GAME BOY", "CRT AND COMPOSITE"};

struct sgb_menu {
    int open;
    int depth;    /* 0 = main menu */
    int stack[4]; /* menu index per depth */
    int cur[4];   /* selected row per depth */
};

static inline int sm_count(int menu)
{
    int n = 0;
    while (sm_menus[menu][n].kind != SM_END)
        n++;
    return n;
}

static inline float sm_get(const struct sgb_cfg *c, const struct sm_item *it)
{
    const char *p = (const char *)c + it->off;
    return it->kind == SM_FLOAT ? *(const float *)p : (float)*(const int *)p;
}

static inline void sm_set(struct sgb_cfg *c, const struct sm_item *it, float v)
{
    if (it->kind == SM_ENUM) { /* wraps around */
        int n = (int)it->max + 1, k = (int)floorf(v + 0.5f);
        k = ((k % n) + n) % n;
        *(int *)((char *)c + it->off) = k;
        return;
    }
    v = v < it->min ? it->min : v > it->max ? it->max : v;
    *(float *)((char *)c + it->off) = floorf(v / it->step + 0.5f) * it->step;
}

static inline void sm_value_text(const struct sgb_cfg *c, const struct sm_item *it, char *buf, size_t n)
{
    float v = sm_get(c, it);
    if (it->kind == SM_ENUM)
        snprintf(buf, n, "%s", it->names[(int)v]);
    else if (it->kind == SM_FLOAT)
        snprintf(buf, n, it->step < 0.95f ? "%.1f" : "%.0f", v);
    else
        buf[0] = 0;
}

/* Settings only (keeps the LED wiring). */
static inline void sm_reset(struct sgb_cfg *c)
{
    struct sgb_cfg d = sgb_defaults;
    d.grid = c->grid;
    d.grid.gain = sgb_defaults.grid.gain;
    *c = d;
}

enum { SM_CHANGED = 1, SM_CLOSED = 2 };

/* Handles one key; returns SM_CHANGED / SM_CLOSED flags. While closed only Enter does
 * anything (it opens the menu). */
static inline int sm_key(struct sgb_menu *m, struct sgb_cfg *c, int key)
{
    if (!m->open) {
        if (key == SK_ENTER) {
            m->open = 1;
            m->depth = 0;
            m->stack[0] = SM_MAIN;
            m->cur[0] = 0;
        }
        return 0;
    }
    int menu = m->stack[m->depth], n = sm_count(menu), *cur = &m->cur[m->depth];
    const struct sm_item *it = &sm_menus[menu][*cur];
    switch (key) {
    case SK_UP:
        *cur = (*cur + n - 1) % n;
        return 0;
    case SK_DOWN:
        *cur = (*cur + 1) % n;
        return 0;
    case SK_LEFT:
    case SK_RIGHT:
        if (it->kind == SM_ENUM || it->kind == SM_FLOAT) {
            float step = it->kind == SM_ENUM ? 1 : it->step;
            sm_set(c, it, sm_get(c, it) + (key == SK_RIGHT ? step : -step));
            return SM_CHANGED;
        }
        return 0;
    case SK_ENTER:
        switch (it->kind) {
        case SM_SUB:
            if (m->depth + 1 < 4) {
                m->depth++;
                m->stack[m->depth] = it->sub;
                m->cur[m->depth] = 0;
            }
            return 0;
        case SM_ENUM:
            sm_set(c, it, sm_get(c, it) + 1);
            return SM_CHANGED;
        case SM_RESET:
            sm_reset(c);
            return SM_CHANGED;
        case SM_CLOSE:
            m->open = 0;
            return SM_CLOSED;
        }
        return 0;
    case SK_BACK:
        if (m->depth > 0) {
            m->depth--;
            return 0;
        }
        m->open = 0;
        return SM_CLOSED;
    }
    return 0;
}

/* ---- sgb.ini ---- */

static inline void sm_save(FILE *f, const struct sgb_cfg *c)
{
    fprintf(f, "; sgb.exe settings, written by its menu (Enter opens it).\n"
               "; Command-line options override these.\n");
    for (int mi = 0; mi < SM_NMENUS; mi++)
        for (const struct sm_item *it = sm_menus[mi]; it->kind != SM_END; it++)
            if (it->key)
                fprintf(f, "%s=%g\n", it->key, sm_get(c, it));
}

static inline void sm_load(FILE *f, struct sgb_cfg *c)
{
    char line[128];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == ';' || line[0] == '#' || !eq)
            continue;
        *eq = 0;
        for (int mi = 0; mi < SM_NMENUS; mi++)
            for (const struct sm_item *it = sm_menus[mi]; it->kind != SM_END; it++)
                if (it->key && !strcmp(it->key, line)) {
                    float v = (float)atof(eq + 1);
                    if (it->kind == SM_ENUM && (v < 0 || v > it->max))
                        continue; /* don't wrap bad values */
                    sm_set(c, it, v);
                }
    }
}

/* ---- what to draw ---- */

#define SM_MAXROWS 16
struct sm_view {
    const char *title;
    int n, sel;
    const char *label[SM_MAXROWS];
    char value[SM_MAXROWS][16];
    int kind[SM_MAXROWS];
};

/* Fills v and returns 1 if the menu is open. */
static inline int sm_make_view(const struct sgb_menu *m, const struct sgb_cfg *c, struct sm_view *v)
{
    if (!m->open)
        return 0;
    int menu = m->stack[m->depth];
    v->title = sm_titles[menu];
    v->n = 0;
    v->sel = m->cur[m->depth];
    for (const struct sm_item *it = sm_menus[menu]; it->kind != SM_END && v->n < SM_MAXROWS; it++, v->n++) {
        v->label[v->n] = it->label;
        v->kind[v->n] = it->kind;
        sm_value_text(c, it, v->value[v->n], sizeof v->value[0]);
    }
    return 1;
}
