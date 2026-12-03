/* The in-picture settings menu, shared by every viewer: item tables (each viewer has its own
 * pages over its own config struct), key handling, the ini lines, and the text layout that
 * crt_gl.h draws. The main page of every viewer starts with VIEWER, which switches viewers.
 * Keys: Enter opens / accepts, Right Shift goes back (and closes), arrows move (up / down)
 * and change values (left / right). Plain C, no OS or GL dependencies. */
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MK_ENTER = 1, MK_BACK, MK_UP, MK_DOWN, MK_LEFT, MK_RIGHT };
enum { MENU_END, MENU_ENUM, MENU_INT, MENU_FLOAT, MENU_SUB, MENU_RESET, MENU_CLOSE, MENU_VIEWER };

struct menu_item {
    int kind;
    const char *label;
    const char *key; /* name in the ini */
    size_t off;      /* field in the viewer's config (int, or float for MENU_FLOAT) */
    float min, max, step;
    const char *const *names; /* MENU_ENUM: value names, value = index */
    int sub;                  /* MENU_SUB: page index */
    void (*set)(void *cfg);   /* called after this item changed (NULL = nothing) */
};

struct menu_page {
    const char *title;
    const struct menu_item *items; /* ends with MENU_END; page 0 is the main page */
};

static const char *const menu_onoff[] = {"OFF", "ON"};
static const char *const menu_level[] = {"OFF", "LOW", "MEDIUM", "HIGH"};

struct menu {
    int open;
    int depth;    /* 0 = main page */
    int stack[4]; /* page per depth */
    int cur[4];   /* selected row per depth */
};

/* the viewers, for the VIEWER row */
struct menu_viewers {
    const char *const *titles;
    int n;
    int *sel; /* the one picked */
};

static const struct menu_item menu_viewer_item = {MENU_VIEWER, "VIEWER", NULL, 0, 0, 0, 1, NULL, 0, NULL};

/* row i of a page (the main page has VIEWER in front when there's more than one viewer) */
static inline const struct menu_item *menu_row(const struct menu_page *pages, int page, int i,
                                               const struct menu_viewers *vw)
{
    if (page == 0 && vw && vw->n > 1) {
        if (i == 0)
            return &menu_viewer_item;
        i--;
    }
    return &pages[page].items[i];
}

static inline int menu_count(const struct menu_page *pages, int page, const struct menu_viewers *vw)
{
    int n = 0;
    while (pages[page].items[n].kind != MENU_END)
        n++;
    return n + (page == 0 && vw && vw->n > 1);
}

static inline float menu_get(const void *c, const struct menu_item *it)
{
    const char *p = (const char *)c + it->off;
    return it->kind == MENU_FLOAT ? *(const float *)p : (float)*(const int *)p;
}

static inline void menu_set(void *c, const struct menu_item *it, float v)
{
    if (it->kind == MENU_ENUM) { /* wraps around */
        int n = (int)it->max + 1, k = (int)floorf(v + 0.5f);
        k = ((k % n) + n) % n;
        *(int *)((char *)c + it->off) = k;
    } else {
        v = v < it->min ? it->min : v > it->max ? it->max : v;
        if (it->kind == MENU_FLOAT)
            *(float *)((char *)c + it->off) = floorf(v / it->step + 0.5f) * it->step;
        else
            *(int *)((char *)c + it->off) = (int)floorf(v + 0.5f);
    }
    if (it->set)
        it->set(c);
}

static inline void menu_value_text(const void *c, const struct menu_item *it, const struct menu_viewers *vw, char *buf,
                                   size_t n)
{
    if (it->kind == MENU_VIEWER) {
        snprintf(buf, n, "%s", vw->titles[*vw->sel]);
        return;
    }
    float v = menu_get(c, it);
    if (it->kind == MENU_ENUM)
        snprintf(buf, n, "%s", it->names[(int)v]);
    else if (it->kind == MENU_INT)
        snprintf(buf, n, "%d", (int)v);
    else if (it->kind == MENU_FLOAT)
        snprintf(buf, n, it->step < 0.095f ? "%.2f" : it->step < 0.95f ? "%.1f" : "%.0f", v);
    else
        buf[0] = 0;
}

enum { MENU_CHANGED = 1, MENU_CLOSED = 2, MENU_SWITCHED = 4 };

/* Handles one key on the viewer config c; returns MENU_ flags (MENU_SWITCHED: *vw->sel
 * changed). While closed only Enter does anything (it opens the menu). */
static inline int menu_key(struct menu *m, const struct menu_page *pages, void *c, void (*reset)(void *),
                           const struct menu_viewers *vw, int key)
{
    if (!m->open) {
        if (key == MK_ENTER) {
            m->open = 1;
            m->depth = 0;
            m->stack[0] = 0;
            m->cur[0] = 0;
        }
        return 0;
    }
    int page = m->stack[m->depth], n = menu_count(pages, page, vw), *cur = &m->cur[m->depth];
    if (*cur >= n)
        *cur = n - 1;
    const struct menu_item *it = menu_row(pages, page, *cur, vw);
    switch (key) {
    case MK_UP:
        *cur = (*cur + n - 1) % n;
        return 0;
    case MK_DOWN:
        *cur = (*cur + 1) % n;
        return 0;
    case MK_LEFT:
    case MK_RIGHT:
        if (it->kind == MENU_VIEWER) {
            *vw->sel = (*vw->sel + (key == MK_RIGHT ? 1 : vw->n - 1)) % vw->n;
            return MENU_SWITCHED;
        }
        if (it->kind == MENU_ENUM || it->kind == MENU_INT || it->kind == MENU_FLOAT) {
            float step = it->kind == MENU_ENUM ? 1 : it->step;
            menu_set(c, it, menu_get(c, it) + (key == MK_RIGHT ? step : -step));
            return MENU_CHANGED;
        }
        return 0;
    case MK_ENTER:
        switch (it->kind) {
        case MENU_VIEWER:
            *vw->sel = (*vw->sel + 1) % vw->n;
            return MENU_SWITCHED;
        case MENU_SUB:
            if (m->depth + 1 < 4) {
                m->depth++;
                m->stack[m->depth] = it->sub;
                m->cur[m->depth] = 0;
            }
            return 0;
        case MENU_ENUM:
            menu_set(c, it, menu_get(c, it) + 1);
            return MENU_CHANGED;
        case MENU_RESET:
            reset(c);
            return MENU_CHANGED;
        case MENU_CLOSE:
            m->open = 0;
            return MENU_CLOSED;
        }
        return 0;
    case MK_BACK:
        if (m->depth > 0) {
            m->depth--;
            return 0;
        }
        m->open = 0;
        return MENU_CLOSED;
    }
    return 0;
}

/* ---- the ini ---- */

/* key=value lines of every item that has a key */
static inline void menu_save(FILE *f, const struct menu_page *pages, int npages, const void *c)
{
    for (int pi = 0; pi < npages; pi++)
        for (const struct menu_item *it = pages[pi].items; it->kind != MENU_END; it++)
            if (it->key)
                fprintf(f, "%s=%g\n", it->key, menu_get(c, it));
}

/* One "key=value" line (already split); 1 if it was one of ours. */
static inline int menu_load_line(const struct menu_page *pages, int npages, void *c, const char *key, const char *val)
{
    int found = 0;
    for (int pi = 0; pi < npages; pi++)
        for (const struct menu_item *it = pages[pi].items; it->kind != MENU_END; it++)
            if (it->key && !strcmp(it->key, key)) {
                found = 1;
                float v = (float)atof(val);
                if (it->kind == MENU_ENUM && (v < 0 || v > it->max))
                    continue; /* don't wrap bad values */
                menu_set(c, it, v);
            }
    return found;
}

/* ---- what to draw ---- */

#define MENU_MAXROWS 16
struct menu_view {
    const char *title;
    int n, sel;
    const char *label[MENU_MAXROWS];
    char value[MENU_MAXROWS][24];
    int kind[MENU_MAXROWS];
};

/* Fills v and returns 1 if the menu is open. */
static inline int menu_make_view(const struct menu *m, const struct menu_page *pages, const void *c,
                                 const struct menu_viewers *vw, struct menu_view *v)
{
    if (!m->open)
        return 0;
    int page = m->stack[m->depth], n = menu_count(pages, page, vw);
    v->title = pages[page].title;
    v->n = 0;
    v->sel = m->cur[m->depth] < n ? m->cur[m->depth] : n - 1;
    for (int i = 0; i < n && v->n < MENU_MAXROWS; i++, v->n++) {
        const struct menu_item *it = menu_row(pages, page, i, vw);
        v->label[v->n] = it->label;
        v->kind[v->n] = it->kind;
        menu_value_text(c, it, vw, v->value[v->n], sizeof v->value[0]);
    }
    return 1;
}
