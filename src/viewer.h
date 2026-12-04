/* What a viewer is: one way of showing the billboard LEDs (billboard, towers, sgb, ...).
 * The host (host.h) keeps a config and a state per viewer, runs the menu, the ini and the
 * switching between viewers; the frontend (front_win.h, or the rec tool) gives it LEDs and
 * an OpenGL context. Plain C, no OS dependencies. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "menu.h"

struct crt;

/* what the exe or tool offers the viewers */
struct vw_svc {
    /* reads a picture file (PNG, BMP, GIF, JPEG) as malloc'd 0xAARRGGBB, top-down; NULL with
     * *err set */
    uint32_t *(*read_picture)(const char *path, int *w, int *h, const char **err);
    int (*exists)(const char *path);
    void (*warn)(const char *msg);
    const char *dir; /* the exe's folder with a trailing separator, for files next to it;
                        NULL = none (the tools) */
};

/* one frame's input */
struct vw_in {
    const uint8_t *b0, *b1; /* board 0 / 1 RGB bytes */
    int live;               /* the game is there and has sent LEDs that aren't all dark
                               (0 while switching away: the screen goes off) */
    float t, dt;            /* seconds since the start, since the last frame */
};

enum { VW_IDLE = 1,   /* nothing moving: the frontend may wait for new LEDs */
       VW_NOSWAP = 2, /* nothing to draw: the picture on screen is still right */
       VW_OFF = 4 };  /* the screen is off (black) */
enum { VW_CHANGED = 1, VW_SAVE = 2 }; /* key results */

struct viewer {
    const char *name;  /* -viewer NAME, ini section */
    const char *title; /* in the VIEWER row */
    const char *help;  /* its options for -help (UTF-8, tab-separated columns) */
    int win_w, win_h;  /* -window client size */
    size_t cfg_size;
    const void *defaults;
    size_t grid_off; /* where its struct render_cfg (the LED wiring) is in the config */
    /* one command-line option: args used (1 flag, 2 with value), 0 = not ours, -1 = bad */
    int (*parse_opt)(void *cfg, const char *a, const char *v);
    const char *(*check)(const void *cfg); /* after the options: NULL or what's wrong */
    const struct menu_page *pages;         /* its menu (the host puts VIEWER first) */
    int npages;
    void (*reset)(void *cfg);              /* RESET TO DEFAULTS */
    void (*loaded)(void *cfg);             /* after the ini or a menu change (NULL = nothing) */

    void *(*init)(const void *cfg, const struct vw_svc *svc); /* CPU state; NULL = no memory */
    int (*gl_init)(void *st, struct crt *g);                 /* 0 with g->err set */
    void (*config)(void *st, const void *cfg);               /* the settings changed */
    int (*key)(void *st, void *cfg, int ch);                 /* 0-9 from anywhere, others in -window */
    void (*power_off)(void *st);                             /* screen off now */
    int (*update)(void *st, const struct vw_in *in);         /* VW_ flags */
    int (*render)(void *st, struct crt *g, int W, int H, unsigned target); /* 0 with g->err */
    void (*describe)(void *st, char *buf, size_t n);         /* -window title (NULL = none) */
    void (*free)(void *st, struct crt *g);                   /* g = NULL: no GL objects made */
    /* ini lines the menu doesn't have (text settings): load 1 if it was one; save writes them
     * (NULL = none) */
    int (*ini_load)(void *cfg, const char *key, const char *val);
    void (*ini_save)(FILE *f, const void *cfg);
};
