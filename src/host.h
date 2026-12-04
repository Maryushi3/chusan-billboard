/* Runs the viewers: a config and a state for each, the settings menu (VIEWER first, then
 * the shown viewer's own items), switching between them, the command-line options and the
 * ini. The frontend (main.c on Windows, tools/view_rec.c on the Mac) feeds it LEDs and an
 * OpenGL context. Plain C, no OS dependencies.
 *
 * Switching while the screen is on: the old viewer powers off (its fade to black), then
 * the new one powers on (with its boot) once the game's LEDs are there. */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crt_gl.h"
#include "menu.h"
#include "viewer.h"

#define HOST_MAXV 8

struct host {
    const struct viewer *const *v;
    int n;
    void *cfg[HOST_MAXV], *st[HOST_MAXV];
    const char *titles[HOST_MAXV];
    int cur;  /* the one on screen */
    int want; /* the one picked (cur until the old one is off) */
    struct menu menu;
    int menu_dirty;
    struct crt crt;
    int gl_ok;
    int lastW, lastH, force;
};

static inline int host_init(struct host *h, const struct viewer *const *v, int n)
{
    memset(h, 0, sizeof *h);
    h->v = v;
    h->n = n < HOST_MAXV ? n : HOST_MAXV;
    for (int i = 0; i < h->n; i++) {
        h->titles[i] = v[i]->title;
        if (!(h->cfg[i] = malloc(v[i]->cfg_size)))
            return 0;
        memcpy(h->cfg[i], v[i]->defaults, v[i]->cfg_size);
    }
    return 1;
}

static inline int host_find(const struct host *h, const char *name)
{
    for (int i = 0; i < h->n; i++)
        if (!strcmp(h->v[i]->name, name))
            return i;
    return -1;
}

/* One command-line option: -viewer NAME, else it goes to every viewer that knows it. Args
 * used (1 flag, 2 with value), 0 = nobody's, -1 = bad. */
static inline int host_parse_opt(struct host *h, const char *a, const char *val)
{
    if (!strcmp(a, "-viewer")) {
        int i = val ? host_find(h, val) : -1;
        if (i < 0)
            return -1;
        h->cur = h->want = i;
        return 2;
    }
    int used = 0;
    for (int i = 0; i < h->n; i++) {
        int u = h->v[i]->parse_opt(h->cfg[i], a, val);
        if (u < 0)
            return -1;
        if (u > used)
            used = u;
    }
    return used;
}

/* After the options: NULL, or what's wrong (any viewer: they can all be switched to). */
static inline const char *host_check(struct host *h)
{
    static char msg[256];
    for (int i = 0; i < h->n; i++) {
        const char *e = h->v[i]->check ? h->v[i]->check(h->cfg[i]) : NULL;
        if (e) {
            snprintf(msg, sizeof msg, "%s (%s)", e, h->v[i]->name);
            return msg;
        }
    }
    return NULL;
}

static inline const struct render_cfg *host_grid(const struct host *h)
{
    return (const struct render_cfg *)((const char *)h->cfg[h->cur] + h->v[h->cur]->grid_off);
}

/* ---- the ini ---- */

/* Reads the ini (f may be NULL: none yet): viewer=NAME, then a [NAME] section per viewer.
 * A viewer without a section gets its old NAME.ini from open_old (NULL = none), from when
 * each was its own exe. */
static inline void host_load_ini(struct host *h, FILE *f, FILE *(*open_old)(const char *name))
{
    int seen[HOST_MAXV] = {0}, sec = -2; /* -2: before any section, -1: unknown section */
    char line[512];
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == ';' || line[0] == '#' || !line[0])
            continue;
        if (line[0] == '[') {
            char *e = strchr(line, ']');
            if (e)
                *e = 0;
            sec = host_find(h, line + 1);
            if (sec >= 0)
                seen[sec] = 1;
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = 0;
        if (sec == -2 && !strcmp(line, "viewer")) {
            int i = host_find(h, eq + 1);
            if (i >= 0)
                h->cur = h->want = i;
        } else if (sec >= 0 && !menu_load_line(h->v[sec]->pages, h->v[sec]->npages, h->cfg[sec], line, eq + 1) &&
                   h->v[sec]->ini_load)
            h->v[sec]->ini_load(h->cfg[sec], line, eq + 1);
    }
    for (int i = 0; i < h->n; i++) {
        FILE *o = !seen[i] && open_old ? open_old(h->v[i]->name) : NULL;
        while (o && fgets(line, sizeof line, o)) {
            line[strcspn(line, "\r\n")] = 0;
            char *eq = strchr(line, '=');
            if (line[0] == ';' || line[0] == '#' || !eq)
                continue;
            *eq = 0;
            menu_load_line(h->v[i]->pages, h->v[i]->npages, h->cfg[i], line, eq + 1);
        }
        if (o)
            fclose(o);
        if (h->v[i]->loaded)
            h->v[i]->loaded(h->cfg[i]);
    }
}

static inline void host_save_ini(const struct host *h, FILE *f, const char *exe)
{
    fprintf(f, "; %s settings, written by its menu (Enter opens it).\n"
               "; Command-line options override these.\n",
            exe);
    fprintf(f, "viewer=%s\n", h->v[h->want]->name);
    for (int i = 0; i < h->n; i++) {
        fprintf(f, "\n[%s]\n", h->v[i]->name);
        menu_save(f, h->v[i]->pages, h->v[i]->npages, h->cfg[i]);
        if (h->v[i]->ini_save)
            h->v[i]->ini_save(f, h->cfg[i]);
    }
}

/* ---- running ---- */

/* The viewers' CPU state; off = the screen starts black (until the game's first LEDs). */
static inline const char *host_start(struct host *h, const struct vw_svc *svc, int off)
{
    for (int i = 0; i < h->n; i++) {
        if (!(h->st[i] = h->v[i]->init(h->cfg[i], svc)))
            return "out of memory";
        if (off)
            h->v[i]->power_off(h->st[i]);
    }
    return NULL;
}

/* With the OpenGL context current. NULL, or what's wrong. */
static inline const char *host_gl_init(struct host *h, void *(*getproc)(const char *))
{
    if (!crt_init(&h->crt, getproc))
        return h->crt.err;
    for (int i = 0; i < h->n; i++)
        if (!h->v[i]->gl_init(h->st[i], &h->crt))
            return h->crt.err;
    h->gl_ok = 1;
    h->force = 1;
    return NULL;
}

/* The settings of viewer i changed. */
static inline void host_changed(struct host *h, int i)
{
    if (h->v[i]->loaded)
        h->v[i]->loaded(h->cfg[i]);
    h->v[i]->config(h->st[i], h->cfg[i]);
    h->force = 1;
}

/* A character (the viewer's keys) or a menu key (MK_*, as 0x100 + MK_*). Returns 1 if the
 * settings should be saved now. */
#define HOST_MENU_KEY(k) (0x100 + (k))
static inline int host_key(struct host *h, int k)
{
    if (k < 0x100) {
        int f = h->v[h->cur]->key(h->st[h->cur], h->cfg[h->cur], k);
        if (f & VW_CHANGED) {
            h->v[h->cur]->config(h->st[h->cur], h->cfg[h->cur]);
            h->force = 1;
        }
        return (f & VW_SAVE) != 0;
    }
    struct menu_viewers vw = {h->titles, h->n, &h->want};
    const struct viewer *v = h->v[h->want];
    int f = menu_key(&h->menu, v->pages, h->cfg[h->want], v->reset, &vw, k - 0x100);
    h->force = 1;
    if (f & MENU_CHANGED) {
        host_changed(h, h->want);
        h->menu_dirty = 1;
    }
    if (f & MENU_SWITCHED)
        h->menu_dirty = 1;
    if ((f & MENU_CLOSED) && h->menu_dirty) {
        h->menu_dirty = 0;
        return 1;
    }
    return 0;
}

/* The settings menu over what's drawn (target bound, W x H). */
static inline void host_menu(struct host *h, unsigned target, int W, int H)
{
    struct menu_viewers vw = {h->titles, h->n, &h->want};
    struct menu_view view;
    const struct viewer *v = h->v[h->want];
    if (!menu_make_view(&h->menu, v->pages, h->cfg[h->want], &vw, &view))
        return;
    h->crt.BindFramebuffer(CRT_FRAMEBUFFER, target);
    glViewport(0, 0, W, H);
    crt_menu(&h->crt, &view, W, H);
}

/* Advances the shown viewer: live = the game is there and has sent LEDs that aren't all
 * dark. Switches over once the old viewer is off. VW_ flags. */
static inline int host_update(struct host *h, const uint8_t *b0, const uint8_t *b1, int live, float t, float dt)
{
    struct vw_in in = {b0, b1, live && h->cur == h->want, t, dt};
    int f = h->v[h->cur]->update(h->st[h->cur], &in);
    if (h->cur != h->want && (f & VW_OFF)) { /* the old one is off: over to the new one */
        h->cur = h->want;
        h->v[h->cur]->power_off(h->st[h->cur]);
        h->crt.fresh = 1;
        h->force = 1;
        in.live = live;
        f = h->v[h->cur]->update(h->st[h->cur], &in);
    }
    return f;
}

/* Draws into framebuffer `target`, W x H, unless nothing changed (f: host_update's flags).
 * VW_IDLE / VW_NOSWAP flags (VW_NOSWAP: nothing was drawn), or -1 on error (h->crt.err). */
static inline int host_render(struct host *h, int f, int W, int H, unsigned target)
{
    if (W != h->lastW || H != h->lastH || h->menu.open)
        h->force = 1;
    h->lastW = W;
    h->lastH = H;
    int idle = (f & VW_IDLE) && !h->menu.open && h->cur == h->want;
    if ((f & VW_NOSWAP) && !h->force)
        return VW_NOSWAP | (idle ? VW_IDLE : 0);
    h->force = 0;
    if (!h->v[h->cur]->render(h->st[h->cur], &h->crt, W, H, target))
        return -1;
    host_menu(h, target, W, H);
    h->crt.UseProgram(0);
    if (glGetError() == GL_OUT_OF_MEMORY) {
        snprintf(h->crt.err, sizeof h->crt.err, "OpenGL ran out of memory");
        return -1;
    }
    return idle ? VW_IDLE : 0;
}

static inline int host_frame(struct host *h, const uint8_t *b0, const uint8_t *b1, int live, float t, float dt,
                             int W, int H, unsigned target)
{
    return host_render(h, host_update(h, b0, b1, live, t, dt), W, H, target);
}

/* Starts viewer i over (the tools: each moment of a contact sheet on its own). */
static inline const char *host_restart(struct host *h, int i, const struct vw_svc *svc)
{
    h->v[i]->free(h->st[i], h->gl_ok ? &h->crt : NULL);
    if (!(h->st[i] = h->v[i]->init(h->cfg[i], svc)))
        return "out of memory";
    if (h->gl_ok && !h->v[i]->gl_init(h->st[i], &h->crt))
        return h->crt.err;
    h->crt.fresh = 1;
    h->crt.frame = 0;
    h->force = 1;
    return NULL;
}

/* "connected  <the viewer's own>" for the -window title */
static inline void host_title(struct host *h, char *buf, size_t n, const char *exe, int connected)
{
    int o = snprintf(buf, n, "%s  %s  %s", exe, h->v[h->cur]->title,
                     connected ? "connected" : "waiting for \\\\.\\pipe\\chuni_led ...");
    if (h->v[h->cur]->describe && o > 0 && (size_t)o + 2 < n) {
        snprintf(buf + o, n - o, "  ");
        h->v[h->cur]->describe(h->st[h->cur], buf + o + 2, n - o - 2);
    }
}

static inline void host_free(struct host *h)
{
    for (int i = 0; i < h->n; i++) {
        if (h->st[i])
            h->v[i]->free(h->st[i], h->gl_ok ? &h->crt : NULL);
        free(h->cfg[i]);
    }
    if (h->gl_ok)
        crt_free(&h->crt);
    memset(h, 0, sizeof *h);
}
