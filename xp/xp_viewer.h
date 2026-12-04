/* The xp viewer: a Windows XP desktop (Bliss, the taskbar with a running clock, the Recycle
 * Bin) with one window showing the billboard LEDs: Notepad with the LEDs as text art (block
 * characters or plain ASCII), or Paint with each LED drawn on the canvas (ellipses, or the
 * billboard viewer's shapes), aliased like Paint draws them.
 *
 * Every piece of XP comes from xp.png next to the exe (or in -xp DIR), cut out of the user's
 * own Windows XP files by xp/make_assets.py: they are Microsoft's, so they are never part of
 * the exe or the repository. The picture's top rows hold the text saying where each piece is
 * (3 bytes per pixel). The wallpaper is bliss.jpg next to it. Without xp.png there's just the
 * wallpaper (or XP's plain blue) with the LEDs on it.
 *
 * The desktop is put together on the CPU at a fraction of the screen's size (SCALE 2X: half,
 * like a 960 x 540 desktop on a 1080p screen) and drawn with whole-pixel scaling; at 1X it's
 * the screen's size, with the normal window or a big one (its contents twice as big). Where
 * the window doesn't fit, it takes the next one down. Only what
 * changes (the window's contents, the clock) is drawn again. Fades in and out like the
 * billboard viewer, or (BOOT ANIMATION) boots like XP: the boot screen, the Welcome screen
 * with the account (its name and picture are settings), the bare desktop, then the window; when the game goes
 * away it logs off and shuts down. The whole boot takes BOOT LENGTH seconds (default 5), the
 * shutdown half that.
 * Keys: 0 Notepad / Paint, 9 the next text style or shape (saved right away). */
#pragma once
#include <time.h>

#include "../src/crt_gl.h"
#include "../src/power.h"
#include "../src/render.h"
#include "../src/viewer.h"

#define XP_PATH 1024
enum { XP_NOTEPAD, XP_PAINT };
enum { XP_BLOCKS, XP_ASCII };
enum { XP_SCALE_1X, XP_SCALE_1X_BIG, XP_SCALE_2X };
enum { XP_ELLIPSE, XP_BILLBOARD, XP_SQUARE, XP_FILL, XP_BILLBOARD_FLAT, XP_SQUARE_FLAT, XP_FILL_FLAT, XP_DOTS,
       XP_NSHAPES };

struct xp_cfg {
    struct render_cfg grid; /* the wiring and the brightness */
    int app;                /* XP_NOTEPAD, XP_PAINT */
    int text;               /* Notepad: XP_BLOCKS, XP_ASCII */
    int shape;              /* Paint: XP_ELLIPSE .. */
    int canvas;             /* Paint: 0 black, 1 white */
    int scale;              /* XP_SCALE_1X, XP_SCALE_1X_BIG (the window's contents twice as big), XP_SCALE_2X */
    int centre;             /* 0 = the window's contents in the middle of the desktop, 1 = the window */
    char dir[XP_PATH];      /* -xp DIR (UTF-8), else "" = next to the exe */
    char clock[8];          /* -clock HH:MM: a fixed time (the tools), else "" = the real one */
    int boot;               /* XP's boot, logon and shutdown screens (else it fades in and out) */
    float bootlen;          /* the boot's length in seconds (the shutdown takes half) */
    int picture;            /* the account's picture: 0 = a random one each boot, else xp_o_picture */
    char user[64];          /* the account's name (UTF-8) */
};

/* the account pictures, in the order of XP's picker (then the guest's) */
#define XP_NPICS 24
static const char *const xp_o_picture[XP_NPICS + 1] = {
    "random", "airplane", "astronaut", "beach", "butterfly", "car", "cat", "chess", "dirtbike", "dog",
    "drip", "duck", "fish", "frog", "guitar", "horses", "kick", "liftoff", "palmtree", "pinkflower",
    "redflower", "skater", "snowflake", "soccer", "guest"};
static const char *const xp_m_picture[XP_NPICS + 1] = {
    "RANDOM", "AIRPLANE", "ASTRONAUT", "BEACH", "BUTTERFLY", "CAR", "CAT", "CHESS", "DIRT BIKE", "DOG",
    "DRIP", "DUCK", "FISH", "FROG", "GUITAR", "HORSES", "KICK", "LIFT-OFF", "PALM TREE", "PINK FLOWER",
    "RED FLOWER", "SKATER", "SNOWFLAKE", "SOCCER", "GUEST"};
#define XP_PIC_CHESS 7

static const struct xp_cfg xp_defaults = {.grid = render_defaults, .app = XP_NOTEPAD, .scale = XP_SCALE_2X,
                                          .boot = 1, .bootlen = 5, .picture = XP_PIC_CHESS,
                                          .user = "Administrator"};

static const char *const xp_m_app[] = {"NOTEPAD", "PAINT"};
static const char *const xp_m_text[] = {"BLOCKS", "ASCII"};
static const char *const xp_m_shape[] = {"ELLIPSES", "BILLBOARD", "SQUARE", "FILL", "BILLBOARD FLAT",
                                         "SQUARE FLAT", "FILL FLAT", "DOTS"};
static const char *const xp_m_canvas[] = {"BLACK", "WHITE"};
static const char *const xp_m_scale[] = {"1X", "1X BIG WINDOW", "2X"};
static const char *const xp_m_centre[] = {"CONTENTS", "WINDOW"};
/* the same for the command line */
static const char *const xp_o_app[] = {"notepad", "paint"};
static const char *const xp_o_text[] = {"blocks", "ascii"};
static const char *const xp_o_shape[] = {"ellipse", "billboard", "square", "fill", "billboard-flat",
                                         "square-flat", "fill-flat", "dots"};
static const char *const xp_o_canvas[] = {"black", "white"};
static const char *const xp_o_scale[] = {"1", "1big", "2"};
static const char *const xp_o_centre[] = {"contents", "window"};

#define XP_F(f) offsetof(struct xp_cfg, f)
static const struct menu_item xp_menu_main[] = {
    {MENU_ENUM, "WINDOW", "app", XP_F(app), 0, 1, 1, xp_m_app, 0, NULL},
    {MENU_ENUM, "NOTEPAD TEXT", "text", XP_F(text), 0, 1, 1, xp_m_text, 0, NULL},
    {MENU_ENUM, "PAINT SHAPES", "shape", XP_F(shape), 0, XP_NSHAPES - 1, 1, xp_m_shape, 0, NULL},
    {MENU_ENUM, "PAINT CANVAS", "canvas", XP_F(canvas), 0, 1, 1, xp_m_canvas, 0, NULL},
    {MENU_ENUM, "SCALE", "scale", XP_F(scale), 0, 2, 1, xp_m_scale, 0, NULL},
    {MENU_ENUM, "CENTRE", "centre", XP_F(centre), 0, 1, 1, xp_m_centre, 0, NULL},
    {MENU_FLOAT, "BRIGHTNESS", "gain", XP_F(grid.gain), 2, 20, 1, NULL, 0, NULL},
    {MENU_ENUM, "BOOT ANIMATION", "boot", XP_F(boot), 0, 1, 1, menu_onoff, 0, NULL},
    {MENU_FLOAT, "BOOT LENGTH", "bootlen", XP_F(bootlen), 2, 30, 0.5f, NULL, 0, NULL},
    {MENU_ENUM, "USER PICTURE", "picture", XP_F(picture), 0, XP_NPICS, 1, xp_m_picture, 0, NULL},
    {MENU_RESET, "RESET TO DEFAULTS", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_CLOSE, "CLOSE", NULL, 0, 0, 0, 0, NULL, 0, NULL},
    {MENU_END, NULL, NULL, 0, 0, 0, 0, NULL, 0, NULL},
};

static const struct menu_page xp_pages[] = {{"WINDOWS XP", xp_menu_main}};

/* Settings only (keeps the LED wiring, the folder and the account's name). */
static void xp_reset(void *cfg)
{
    struct xp_cfg *c = (struct xp_cfg *)cfg;
    c->app = xp_defaults.app;
    c->text = xp_defaults.text;
    c->shape = xp_defaults.shape;
    c->canvas = xp_defaults.canvas;
    c->scale = xp_defaults.scale;
    c->centre = xp_defaults.centre;
    c->boot = xp_defaults.boot;
    c->bootlen = xp_defaults.bootlen;
    c->picture = xp_defaults.picture;
    c->grid.gain = render_defaults.gain;
}

static const char xp_help[] =
    "WINDOWS XP (-viewer xp): a Windows XP desktop with the LEDs in Notepad or\n"
    "Paint. Needs xp.png next to the exe, made from your own Windows XP CD by\n"
    "xp/make_assets.py, and bliss.jpg (the wallpaper, any picture) beside it.\n"
    "  -app X\tnotepad (default) or paint\n"
    "  -text X\tNotepad: blocks (default) or ascii\n"
    "  -shape X\tPaint: ellipse (default), billboard, square, fill,\n"
    "\t\tbillboard-flat, square-flat, fill-flat, dots\n"
    "  -canvas X\tPaint: black (default) or white\n"
    "  -scale X\t2 (default): everything twice as big; 1big: the desktop at\n"
    "\t\tthe screen's size, the window's contents twice as big; 1: all\n"
    "\t\tat the screen's size. Where the window doesn't fit, the next one\n"
    "\t\tdown (2 needs about 1000 lines for Paint)\n"
    "  -centre X\tcontents (default): the canvas / text in the middle of the\n"
    "\t\tdesktop, or window\n"
    "  -gain F\tbrightness (default 10)\n"
    "  -noboot\tno XP boot and shutdown screens: fade in and out\n"
    "  -bootlen S\tthe boot's length, 2 to 30 seconds (default 5); the\n"
    "\t\tshutdown takes half that\n"
    "  -user NAME\tthe account's name (default Administrator); also\n"
    "\t\tuser=NAME in billboard.ini's [xp] section\n"
    "  -picture X\tthe account's picture: chess (default), random (a new one\n"
    "\t\teach boot), airplane, astronaut, beach, butterfly, car, cat,\n"
    "\t\tdirtbike, dog, drip, duck, fish, frog, guitar, horses, kick,\n"
    "\t\tliftoff, palmtree, pinkflower, redflower, skater, snowflake,\n"
    "\t\tsoccer, guest\n"
    "  -xp DIR\tthe folder with xp.png and bliss.jpg\n"
    "  -clock HH:MM\ta fixed time on the clock\n"
    "KEYS: 0 Notepad / Paint, 9 next text style / shape\n";

/* ---- options ---- */

static int xp_enum(const char *v, const char *const *names, int n)
{
    for (int i = 0; v && i < n; i++)
        if (!strcmp(v, names[i]))
            return i;
    return -1;
}

static int xp_parse(void *cfg, const char *a, const char *v)
{
    struct xp_cfg *c = (struct xp_cfg *)cfg;
    static const struct { const char *name; const char *const *names; int n; size_t off; } en[] = {
        {"-app", xp_o_app, 2, XP_F(app)},
        {"-text", xp_o_text, 2, XP_F(text)},
        {"-shape", xp_o_shape, XP_NSHAPES, XP_F(shape)},
        {"-canvas", xp_o_canvas, 2, XP_F(canvas)},
        {"-scale", xp_o_scale, 3, XP_F(scale)},
        {"-centre", xp_o_centre, 2, XP_F(centre)},
        {"-picture", xp_o_picture, XP_NPICS + 1, XP_F(picture)},
    };
    for (size_t i = 0; i < sizeof en / sizeof en[0]; i++)
        if (!strcmp(a, en[i].name)) {
            int k = xp_enum(v, en[i].names, en[i].n);
            if (k < 0)
                return -1;
            *(int *)((char *)c + en[i].off) = k;
            return 2;
        }
    if (!strcmp(a, "-xp")) {
        if (!v || !v[0] || strlen(v) >= XP_PATH - 1)
            return -1;
        snprintf(c->dir, XP_PATH, "%s", v);
        return 2;
    }
    if (!strcmp(a, "-noboot")) {
        c->boot = 0;
        return 1;
    }
    if (!strcmp(a, "-bootlen")) {
        float f = v ? (float)atof(v) : 0;
        if (f < 2 || f > 30)
            return -1;
        c->bootlen = f;
        return 2;
    }
    if (!strcmp(a, "-user")) {
        if (!v || !v[0] || strlen(v) >= sizeof c->user)
            return -1;
        snprintf(c->user, sizeof c->user, "%s", v);
        return 2;
    }
    if (!strcmp(a, "-clock")) {
        int h, m;
        if (!v || sscanf(v, "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59)
            return -1;
        snprintf(c->clock, sizeof c->clock, "%02d:%02d", h, m);
        return 2;
    }
    if (!strcmp(a, "-gain") || !strcmp(a, "-rows") || !strcmp(a, "-lcols") || !strcmp(a, "-rcols") ||
        !strcmp(a, "-lstart") || !strcmp(a, "-rstart") || !strcmp(a, "-lmirror") || !strcmp(a, "-rmirror"))
        return render_parse_opt(&c->grid, a, v);
    return 0;
}

/* the account's name in the ini (the menu can't edit text) */
static int xp_ini_load(void *cfg, const char *key, const char *val)
{
    struct xp_cfg *c = (struct xp_cfg *)cfg;
    if (strcmp(key, "user") || !val[0] || strlen(val) >= sizeof c->user)
        return 0;
    snprintf(c->user, sizeof c->user, "%s", val);
    return 1;
}

static void xp_ini_save(FILE *f, const void *cfg) { fprintf(f, "user=%s\n", ((const struct xp_cfg *)cfg)->user); }

static const char *xp_check(const void *cfg)
{
    const struct render_cfg *g = &((const struct xp_cfg *)cfg)->grid;
    if (g->rows < 1 || g->lcols < 0 || g->rcols < 0 || g->lcols + g->rcols < 1 || g->rows * g->lcols > 53 ||
        g->rows * g->rcols > 63)
        return "grid doesn't fit the board LED counts (board 0: 53, board 1: 63)";
    return NULL;
}

/* ---- the pieces (xp.png) ---- */

struct xp_rect { int x, y, w, h; };
enum { XP_S_TASKBAR, XP_S_START, XP_S_TASK_NOTEPAD, XP_S_TASK_PAINT, XP_S_TRAY_BG, XP_S_TRAY_ICON, XP_S_BIN,
       XP_S_NOTEPAD, XP_S_PAINT, XP_S_NOTEPAD_BIG, XP_S_PAINT_BIG,
       XP_S_BOOT, /* from here: booting and shutting down (an older xp.png has none: then it fades) */
       XP_S_BOOT_BAR, XP_S_LOGON_GLOW, XP_S_LOGON_LOGO, XP_S_LOGON_TOP, XP_S_LOGON_BOTTOM, XP_S_LOGON_DIVIDER,
       XP_S_LOGON_FRAME, XP_S_LOGON_FRAME_SEL, XP_S_LOGON_POWER, XP_S_LOGON_TILE,
       XP_S_T_HELP, /* the texts: each has a pen (below) */
       XP_S_T_POWER, XP_S_T_INSTRUCT, XP_S_T_LOADING, XP_S_T_HELLO, XP_S_T_LOGOFF, XP_S_T_SAVING, XP_S_T_SHUTDOWN,
       XP_NSPRITES };
static const char *const xp_sprite_names[XP_NSPRITES] = {
    "taskbar", "start", "task_notepad", "task_paint", "tray_bg", "tray_icon", "bin", "notepad", "paint",
    "notepad_big", "paint_big", "boot", "boot_bar", "logon_glow", "logon_logo", "logon_top", "logon_bottom",
    "logon_divider", "logon_frame", "logon_frame_sel", "logon_power", "logon_tile", "t_help", "t_power",
    "t_instruct", "t_loading", "t_hello", "t_logoff", "t_saving", "t_shutdown"};
#define XP_NTEXTS (XP_NSPRITES - XP_S_T_HELP)
#define XP_NGLYPHS 256
enum { XP_G_NP, XP_G_CLOCK, XP_G_NP2, XP_G_USER }; /* glyph sets: Notepad's text (10 pt, 20 pt), the clock,
                                                     the account's name (a pixel of room each side) */
struct xp_glyph { int set; unsigned code; struct xp_rect r; };

/* one window size's layout (in the window sprite) */
struct xp_layout {
    int np_text[2];      /* Notepad: where the art starts */
    int np_art[5];       /* characters, lines per LED, spaces between LEDs, character w, line h */
    int paint_canvas[4]; /* Paint: the canvas (its size for the LED shapes at 24 x 30 per LED) */
    int paint_ws[4];     /* Paint: the grey workspace inside its edge */
};

struct xp_assets {
    uint32_t *px; /* premultiplied 0xAARRGGBB */
    int w, h;
    struct xp_rect s[XP_NSPRITES];
    struct xp_glyph g[XP_NGLYPHS];
    int ng;
    int ampm;                                   /* clock_fmt h:mm tt */
    int task_x, tray_m[2], tray[6], bin_at[2];  /* tray: icon_x icon_w gap pad icon_y clock_y */
    struct xp_layout L[2];                      /* the normal and the big windows */
    float cov[2][5];                            /* the blocks' ink (of a full block), per size */
    int boot;                                   /* the boot and shutdown pieces are there */
    int pen[XP_NTEXTS][4];                      /* each text's pen in its sprite (the right edge if it's
                                                   right aligned), width, line height */
    struct xp_rect pic[XP_NPICS];               /* the account pictures (w = 0: not there) */
};

/* "name n n n" lines -> the numbers; 1 if every one was there */
static int xp_values(const char *line, const char *name, int *out, int n)
{
    size_t k = strlen(name);
    if (strncmp(line, name, k) || line[k] != ' ')
        return 0;
    const char *p = line + k;
    for (int i = 0; i < n; i++) {
        char *e;
        out[i] = (int)strtol(p, &e, 10);
        if (e == p)
            return 0;
        p = e;
    }
    return 1;
}

static const char *xp_load_assets(struct xp_assets *a, uint32_t *px, int w, int h)
{
    /* the text: bytes in the top rows' R, G, B, up to a 0 */
    size_t cap = (size_t)w * 3 * (h < 8 ? h : 8), n = 0;
    char *text = (char *)malloc(cap + 1);
    if (!text)
        return "out of memory";
    for (size_t i = 0; n < cap; i++) {
        uint32_t p = px[i];
        unsigned char b[3] = {(unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p};
        int end = 0;
        for (int k = 0; k < 3; k++) {
            if (!b[k]) { end = 1; break; }
            text[n++] = (char)b[k];
        }
        if (end)
            break;
    }
    text[n] = 0;
    if (strncmp(text, "xp 1\n", 5)) {
        free(text);
        return "not a picture from xp/make_assets.py";
    }
    unsigned have = 0, vals = 0, pens = 0;
    for (char *line = text, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        char name[32];
        struct xp_rect r;
        unsigned code;
        int pen[4];
        if (sscanf(line, "sprite %31s %d %d %d %d", name, &r.x, &r.y, &r.w, &r.h) == 5) {
            if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x + r.w > w || r.y + r.h > h)
                continue;
            for (int i = 0; i < XP_NSPRITES; i++)
                if (!strcmp(name, xp_sprite_names[i])) {
                    a->s[i] = r;
                    have |= 1u << i;
                }
            for (int i = 0; i < XP_NPICS; i++)
                if (!strncmp(name, "pic_", 4) && !strcmp(name + 4, xp_o_picture[i + 1]) && r.w == 48 && r.h == 48)
                    a->pic[i] = r;
        } else if (sscanf(line, "pen_%31s %d %d %d %d", name, &pen[0], &pen[1], &pen[2], &pen[3]) == 5) {
            for (int i = 0; i < XP_NTEXTS; i++)
                if (!strcmp(name, xp_sprite_names[XP_S_T_HELP + i]) && pen[3] > 0) {
                    memcpy(a->pen[i], pen, sizeof pen);
                    pens |= 1u << i;
                }
        } else if (sscanf(line, "glyph %31s %u %d %d %d %d", name, &code, &r.x, &r.y, &r.w, &r.h) == 6) {
            if (a->ng < XP_NGLYPHS && r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 && r.x + r.w <= w &&
                r.y + r.h <= h) {
                a->g[a->ng].set = !strcmp(name, "clock")  ? XP_G_CLOCK
                                  : !strcmp(name, "np2")  ? XP_G_NP2
                                  : !strcmp(name, "user") ? XP_G_USER
                                                          : XP_G_NP;
                a->g[a->ng].code = code;
                a->g[a->ng++].r = r;
            }
        } else if (!strncmp(line, "clock_fmt ", 10))
            a->ampm = strstr(line, "tt") != NULL;
        else {
            vals |= xp_values(line, "task_x", &a->task_x, 1) << 0;
            vals |= xp_values(line, "tray_margins", a->tray_m, 2) << 1;
            vals |= xp_values(line, "tray", a->tray, 6) << 2;
            vals |= xp_values(line, "bin_at", a->bin_at, 2) << 3;
            for (int k = 0; k < 2; k++) {
                char nm[32];
                const char *sfx = k ? "_big" : "";
                snprintf(nm, sizeof nm, "notepad_text%s", sfx);
                vals |= xp_values(line, nm, a->L[k].np_text, 2) << (4 + 4 * k);
                snprintf(nm, sizeof nm, "notepad_art%s", sfx);
                vals |= xp_values(line, nm, a->L[k].np_art, 5) << (5 + 4 * k);
                snprintf(nm, sizeof nm, "paint_canvas%s", sfx);
                vals |= xp_values(line, nm, a->L[k].paint_canvas, 4) << (6 + 4 * k);
                snprintf(nm, sizeof nm, "paint_ws%s", sfx);
                vals |= xp_values(line, nm, a->L[k].paint_ws, 4) << (7 + 4 * k);
            }
        }
    }
    free(text);
    int ok = (have & ((1u << XP_S_BOOT) - 1)) == (1u << XP_S_BOOT) - 1 && vals == 4095;
    a->boot = have >> XP_S_BOOT == (1u << (XP_NSPRITES - XP_S_BOOT)) - 1 && pens == (1u << XP_NTEXTS) - 1;
    for (int k = 0; k < 2 && ok; k++)
        ok = a->L[k].paint_canvas[2] >= 11 && a->L[k].paint_canvas[3] >= 10 && a->L[k].paint_ws[2] >= 17 &&
             a->L[k].paint_ws[3] >= 16 && a->L[k].np_art[3] > 0 && a->L[k].np_art[4] > 0;
    if (!ok)
        return "pieces missing: make it again with xp/make_assets.py";
    /* premultiply if it came straight (any colour above its alpha) */
    size_t np = (size_t)w * h;
    int straight = 0;
    for (size_t i = 0; i < np && !straight; i++) {
        uint32_t p = px[i], al = p >> 24;
        straight = ((p >> 16) & 255) > al || ((p >> 8) & 255) > al || (p & 255) > al;
    }
    if (straight)
        for (size_t i = 0; i < np; i++) {
            uint32_t p = px[i], al = p >> 24;
            uint32_t r = (((p >> 16) & 255) * al + 127) / 255, g = (((p >> 8) & 255) * al + 127) / 255,
                     b = ((p & 255) * al + 127) / 255;
            px[i] = al << 24 | r << 16 | g << 8 | b;
        }
    a->px = px;
    a->w = w;
    a->h = h;
    /* how much ink each block glyph has, for matching the LEDs' brightness */
    static const unsigned blocks[5] = {' ', 0x2591, 0x2592, 0x2593, 0x2588};
    for (int k = 0; k < 2; k++) {
        float ink[5] = {0};
        for (int b = 0; b < 5; b++)
            for (int i = 0; i < a->ng; i++)
                if (a->g[i].set == (k ? XP_G_NP2 : XP_G_NP) && a->g[i].code == blocks[b]) {
                    const struct xp_rect *r = &a->g[i].r;
                    for (int y = 0; y < r->h; y++)
                        for (int x = 0; x < r->w; x++)
                            ink[b] += (px[(size_t)(r->y + y) * w + r->x + x] >> 24) / 255.0f;
                }
        for (int b = 0; b < 5; b++)
            a->cov[k][b] = ink[4] > 0 ? ink[b] / ink[4] : b / 4.0f;
    }
    return NULL;
}

/* ---- drawing into 0x00RRGGBB pictures ---- */

struct xp_pic { uint32_t *px; int w, h; };

static inline uint32_t xp_over(uint32_t s, uint32_t d)
{
    uint32_t a = s >> 24;
    if (a == 255)
        return s & 0xffffff;
    if (a == 0)
        return d;
    uint32_t k = 255 - a, o = 0;
    for (int sh = 0; sh <= 16; sh += 8)
        o |= (((s >> sh) & 255) + (((d >> sh) & 255) * k + 127) / 255) << sh;
    return o;
}

/* part (sx, sy, w, h) of the pieces at x, y */
static void xp_blit(const struct xp_assets *a, struct xp_pic *d, int sx, int sy, int w, int h, int x, int y)
{
    for (int j = 0; j < h; j++) {
        int ty = y + j;
        if (ty < 0 || ty >= d->h)
            continue;
        const uint32_t *s = a->px + (size_t)(sy + j) * a->w + sx;
        uint32_t *o = d->px + (size_t)ty * d->w;
        for (int i = 0; i < w; i++) {
            int tx = x + i;
            if (tx >= 0 && tx < d->w)
                o[tx] = xp_over(s[i], o[tx]);
        }
    }
}

static void xp_sprite(const struct xp_assets *a, struct xp_pic *d, int i, int x, int y)
{
    const struct xp_rect *r = &a->s[i];
    xp_blit(a, d, r->x, r->y, r->w, r->h, x, y);
}

/* part (sx, sy, sw, sh) of the pieces stretched to w x h at x, y (nearest) */
static void xp_scaled(const struct xp_assets *a, struct xp_pic *d, int sx, int sy, int sw, int sh, int x, int y, int w,
                      int h)
{
    for (int j = 0; j < h; j++) {
        int ty = y + j;
        if (ty < 0 || ty >= d->h)
            continue;
        const uint32_t *s = a->px + (size_t)(sy + j * sh / h) * a->w + sx;
        uint32_t *o = d->px + (size_t)ty * d->w;
        for (int i = 0; i < w; i++) {
            int tx = x + i;
            if (tx >= 0 && tx < d->w)
                o[tx] = xp_over(s[i * sw / w], o[tx]);
        }
    }
}

static void xp_fill(struct xp_pic *d, int x, int y, int w, int h, uint32_t rgb)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < d->h; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < d->w; i++)
            d->px[(size_t)j * d->w + i] = rgb;
}

static void xp_copy(struct xp_pic *d, const struct xp_pic *s, int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > d->w) w = d->w - x;
    if (y + h > d->h) h = d->h - y;
    for (int j = 0; j < h; j++)
        memcpy(d->px + (size_t)(y + j) * d->w + x, s->px + (size_t)(y + j) * s->w + x, (size_t)(w > 0 ? w : 0) * 4);
}

static const struct xp_glyph *xp_find(const struct xp_assets *a, int set, unsigned code)
{
    for (int i = 0; i < a->ng; i++)
        if (a->g[i].set == set && a->g[i].code == code)
            return &a->g[i];
    return NULL;
}

/* the clock's text in the pieces' width */
static int xp_clock_w(const struct xp_assets *a, const char *s)
{
    int w = 0;
    for (; *s; s++) {
        const struct xp_glyph *g = xp_find(a, XP_G_CLOCK, (unsigned char)*s);
        w += g ? g->r.w : 0;
    }
    return w;
}

/* The wallpaper over the whole picture (cover: cropped to the screen's shape, centred),
 * Lanczos-3 resampled in two passes. */
static int xp_wallpaper(const uint32_t *src, int sw, int sh, struct xp_pic *d)
{
    float s = (float)d->w / sw > (float)d->h / sh ? (float)d->w / sw : (float)d->h / sh;
    float l = (sw * s - d->w) * 0.5f, t = (sh * s - d->h) * 0.5f;
    float *tmp = (float *)malloc((size_t)sh * d->w * 3 * sizeof(float));
    if (!tmp)
        return 0;
    float f = s < 1 ? 1 / s : 1, sup = 3 * f; /* kernel stretched when shrinking */
#define XP_LANCZOS(x) ((x) == 0 ? 1.0f : fabsf(x) >= 3 ? 0.0f : 3 * sinf(3.14159265f * (x)) * sinf(3.14159265f * (x) / 3) / (9.8696044f * (x) * (x)))
    for (int x = 0; x < d->w; x++) { /* horizontal: every source row, the output's columns */
        float u = (x + l + 0.5f) / s - 0.5f, ws = 0, wt[64];
        int i0 = (int)ceilf(u - sup), n = 0;
        for (int i = i0; i <= u + sup && n < 64; i++, n++)
            ws += wt[n] = XP_LANCZOS((i - u) / f);
        for (int y = 0; y < sh; y++) {
            float acc[3] = {0, 0, 0};
            for (int k = 0; k < n; k++) {
                int i = i0 + k < 0 ? 0 : i0 + k >= sw ? sw - 1 : i0 + k;
                uint32_t p = src[(size_t)y * sw + i];
                acc[0] += wt[k] * ((p >> 16) & 255);
                acc[1] += wt[k] * ((p >> 8) & 255);
                acc[2] += wt[k] * (p & 255);
            }
            float *o = tmp + ((size_t)y * d->w + x) * 3;
            o[0] = acc[0] / ws, o[1] = acc[1] / ws, o[2] = acc[2] / ws;
        }
    }
    for (int y = 0; y < d->h; y++) { /* vertical */
        float u = (y + t + 0.5f) / s - 0.5f, ws = 0, wt[64];
        int i0 = (int)ceilf(u - sup), n = 0;
        for (int i = i0; i <= u + sup && n < 64; i++, n++)
            ws += wt[n] = XP_LANCZOS((i - u) / f);
        for (int x = 0; x < d->w; x++) {
            float acc[3] = {0, 0, 0};
            for (int k = 0; k < n; k++) {
                int i = i0 + k < 0 ? 0 : i0 + k >= sh ? sh - 1 : i0 + k;
                const float *p = tmp + ((size_t)i * d->w + x) * 3;
                acc[0] += wt[k] * p[0], acc[1] += wt[k] * p[1], acc[2] += wt[k] * p[2];
            }
            uint32_t o = 0;
            for (int c = 0; c < 3; c++) {
                float v = acc[c] / ws + 0.5f;
                o = o << 8 | (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v);
            }
            d->px[(size_t)y * d->w + x] = o;
        }
    }
#undef XP_LANCZOS
    free(tmp);
    return 1;
}

/* ---- the viewer ---- */

struct xp_view {
    struct xp_cfg c;
    struct power pw;
    struct xp_assets a;
    int have;                  /* xp.png loaded */
    uint32_t *wall;            /* the wallpaper as read, or NULL */
    int wall_w, wall_h;
    struct xp_pic base, pic;   /* the desktop without what changes; the picture shown */
    struct xp_pic wall_pic;    /* the wallpaper at the picture's size (kept: resampling is slow) */
    GLuint tex;
    int tex_w, tex_h;
    uint8_t leds[2][63 * 3];
    int need_base, need_leds, need_clock;
    int shown_off;
    char clock[16];
    int tray_w;                /* the tray as drawn */
    /* the window's contents: where (in the picture) and how */
    struct xp_rect content;    /* Notepad: the text's top left; Paint: the canvas */
    int16_t *owner;            /* Paint: canvas pixel -> LED cell (gy * cols + gx), -1 = canvas */
    int own_w, own_h;
    int dirty[4][4], ndirty;   /* rectangles to upload */
    int big;                   /* the big window (1x with the contents twice as big) */
    /* booting and shutting down */
    float shut_t;              /* seconds since the game went away (shutting down), -1 = it's there */
    int pic_rand;              /* this boot's random picture */
    unsigned rnd;
    int scene, scene_bar;      /* what the picture shows (XP_SC_, -1 = to draw), the boot bar's place */
};

enum { XP_SC_DESK, XP_SC_BLACK, XP_SC_SPLASH, XP_SC_USERS, XP_SC_LOADING, XP_SC_HELLO, XP_SC_WALL, XP_SC_EMPTY, XP_SC_LOGOFF,
       XP_SC_SAVING, XP_SC_SHUTDOWN };
/* the boot screen's progress box (in its 640 x 480): the blocks run through its inside at 75
 * pixels a second */
#define XP_BAR_X 257
#define XP_BAR_Y 354
#define XP_BAR_W 122
#define XP_BAR_SPEED 75.0f

static void xp_mark(struct xp_view *v, int x, int y, int w, int h)
{
    if (v->ndirty < 4) {
        int *d = v->dirty[v->ndirty++];
        d[0] = x, d[1] = y, d[2] = w, d[3] = h;
    } else { /* everything */
        v->ndirty = 1;
        v->dirty[0][0] = v->dirty[0][1] = 0;
        v->dirty[0][2] = v->pic.w, v->dirty[0][3] = v->pic.h;
    }
}

static void xp_load(struct xp_view *v, const struct vw_svc *svc)
{
    char dir[XP_PATH + 2], path[XP_PATH + 64], msg[XP_PATH + 300];
    const struct xp_cfg *c = &v->c;
    if (c->dir[0]) {
        size_t n = strlen(c->dir);
        snprintf(dir, sizeof dir, "%s%s", c->dir, c->dir[n - 1] == '/' || c->dir[n - 1] == '\\' ? "" : "/");
    } else if (svc->dir)
        snprintf(dir, sizeof dir, "%s", svc->dir);
    else
        dir[0] = 0;
    int w, h;
    const char *err = NULL;
    snprintf(path, sizeof path, "%sxp.png", dir);
    if (!dir[0] || !svc->exists(path)) {
        if (c->dir[0]) { /* only asked for: next to the exe it's optional, like sgb's pictures */
            snprintf(msg, sizeof msg,
                     "Windows XP: no xp.png in\n%s\nMake it from your Windows XP CD with xp/make_assets.py "
                     "(see the README).",
                     dir);
            svc->warn(msg);
        }
    } else {
        uint32_t *px = svc->read_picture(path, &w, &h, &err);
        if (px && !(err = xp_load_assets(&v->a, px, w, h)))
            v->have = 1;
        else
            free(px);
        if (err) {
            snprintf(msg, sizeof msg, "Windows XP: %s:\n%s", path, err);
            svc->warn(msg);
        }
    }
    snprintf(path, sizeof path, "%sbliss.jpg", dir);
    if (dir[0] && svc->exists(path)) {
        v->wall = svc->read_picture(path, &v->wall_w, &v->wall_h, &err);
        if (!v->wall) {
            snprintf(msg, sizeof msg, "Windows XP: wallpaper %s:\n%s", path, err);
            svc->warn(msg);
        }
    }
}

static void *xp_init(const void *cfg, const struct vw_svc *svc)
{
    struct xp_view *v = (struct xp_view *)calloc(1, sizeof *v);
    if (!v)
        return NULL;
    v->c = *(const struct xp_cfg *)cfg;
    power_init(&v->pw);
    xp_load(v, svc);
    v->need_base = 1;
    v->shut_t = -1;
    v->scene = -1;
    v->rnd = (unsigned)time(NULL) * 2654435761u;
    v->pic_rand = XP_PIC_CHESS - 1;
    return v;
}

static int xp_gl_init(void *st, struct crt *g)
{
    (void)g;
    struct xp_view *v = (struct xp_view *)st;
    glGenTextures(1, &v->tex);
    glBindTexture(GL_TEXTURE_2D, v->tex);
    crt_filter(GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static void xp_config(void *st, const void *cfg)
{
    struct xp_view *v = (struct xp_view *)st;
    char dir[XP_PATH];
    memcpy(dir, v->c.dir, sizeof dir); /* the files stay as loaded */
    v->c = *(const struct xp_cfg *)cfg;
    memcpy(v->c.dir, dir, sizeof dir);
    v->need_base = 1;
    v->scene = -1;
}

static int xp_key(void *st, void *cfg, int ch)
{
    (void)st;
    struct xp_cfg *c = (struct xp_cfg *)cfg;
    if (ch == '0')
        c->app ^= 1;
    else if (ch == '9' && c->app == XP_NOTEPAD)
        c->text ^= 1;
    else if (ch == '9')
        c->shape = (c->shape + 1) % XP_NSHAPES;
    else
        return 0;
    return VW_CHANGED | VW_SAVE;
}

static void xp_power_off(void *st)
{
    struct xp_view *v = (struct xp_view *)st;
    v->pw.off = 1;
    v->pw.fade = 0;
}

static void xp_now(const struct xp_view *v, char *buf, size_t n)
{
    int ampm = v->have && v->a.ampm, h, m;
    if (v->c.clock[0])
        sscanf(v->c.clock, "%d:%d", &h, &m);
    else {
        time_t t = time(NULL);
        struct tm *lt = localtime(&t);
        h = lt ? lt->tm_hour : 0;
        m = lt ? lt->tm_min : 0;
    }
    if (ampm)
        snprintf(buf, n, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
    else
        snprintf(buf, n, "%02d:%02d", h, m);
}

static int xp_booting(const struct xp_view *v) { return v->c.boot && v->have && v->a.boot; }

/* The screen's power (power.h), but with the boot: when the game goes away it shuts down
 * (shut_t counts) instead of fading, and goes back to the desktop if the game comes back. */
static void xp_tick(struct xp_view *v, int live, float dt)
{
    struct power *p = &v->pw;
    if (!xp_booting(v)) {
        v->shut_t = -1;
        power_tick(p, live, dt);
        return;
    }
    if (p->off) {
        if (!live)
            return;
        p->off = 0;
        p->fade = 1;
        p->on_t = 0;
        p->starts++;
        /* a random picture of the ones there */
        int n = 0, have[XP_NPICS];
        for (int i = 0; i < XP_NPICS; i++)
            if (v->a.pic[i].w)
                have[n++] = i;
        v->rnd = v->rnd * 1103515245u + 12345u;
        if (n)
            v->pic_rand = have[(v->rnd >> 16) % n];
    } else if (!live) {
        v->shut_t = v->shut_t < 0 ? 0 : v->shut_t + dt;
        if (v->shut_t >= v->c.bootlen * 0.5f) {
            p->off = 1;
            p->fade = 0;
            v->shut_t = -1;
            return;
        }
    } else
        v->shut_t = -1;
    p->fade = 1;
    p->on_t += dt;
}

/* What's on the screen while booting or shutting down (XP_SC_DESK: the desktop), and where
 * the boot bar is. In parts of the boot's length: black, the boot screen, black, the Welcome
 * screen, the account picked (loading the settings), "Welcome", the wallpaper alone, the
 * desktop without the window (a second of the default 5); shutting down: logging off, saving
 * the settings, shutting down, black. */
static int xp_scene(const struct xp_view *v, int *bar)
{
    *bar = 0;
    if (!xp_booting(v) || v->pw.off)
        return XP_SC_DESK;
    float L = v->c.bootlen;
    if (v->shut_t >= 0) {
        float f = v->shut_t / L;
        return f < 0.10f ? XP_SC_LOGOFF : f < 0.22f ? XP_SC_SAVING : f < 0.44f ? XP_SC_SHUTDOWN : XP_SC_BLACK;
    }
    float f = v->pw.on_t / L;
    if (f >= 1)
        return XP_SC_DESK;
    if (f < 0.05f || (f >= 0.38f && f < 0.41f))
        return XP_SC_BLACK;
    if (f < 0.38f) {
        int bw = v->a.s[XP_S_BOOT_BAR].w;
        *bar = (int)((v->pw.on_t - 0.05f * L) * XP_BAR_SPEED) % (XP_BAR_W + bw) - bw;
        return XP_SC_SPLASH;
    }
    return f < 0.52f   ? XP_SC_USERS
           : f < 0.63f ? XP_SC_LOADING
           : f < 0.74f ? XP_SC_HELLO
           : f < 0.80f ? XP_SC_WALL
                       : XP_SC_EMPTY;
}

static int xp_update(void *st, const struct vw_in *in)
{
    struct xp_view *v = (struct xp_view *)st;
    xp_tick(v, in->live, in->dt);
    if (memcmp(v->leds[0], in->b0, sizeof v->leds[0]) || memcmp(v->leds[1], in->b1, sizeof v->leds[1])) {
        memcpy(v->leds[0], in->b0, sizeof v->leds[0]);
        memcpy(v->leds[1], in->b1, sizeof v->leds[1]);
        v->need_leds = 1;
    }
    char now[16];
    xp_now(v, now, sizeof now);
    if (strcmp(now, v->clock)) {
        snprintf(v->clock, sizeof v->clock, "%s", now);
        v->need_clock = 1;
    }
    if (v->pw.off)
        return VW_IDLE | VW_OFF | (v->shown_off ? VW_NOSWAP : 0);
    if (xp_booting(v) ? v->pw.on_t < v->c.bootlen || v->shut_t >= 0 : v->pw.on_t < 1 || v->pw.fade < 1)
        return 0;
    return VW_IDLE | (v->need_base || v->need_leds || v->need_clock || v->shown_off ? 0 : VW_NOSWAP);
}

/* the LEDs as sRGB colours (gain, the overflowing ones scaled down whole) and luminance 0..1 */
static void xp_colours(const struct xp_view *v, uint32_t *rgb, float *luma)
{
    const struct render_cfg *g = &v->c.grid;
    int cols = g->lcols + g->rcols;
    for (int i = 0; i < g->rows * cols; i++)
        rgb[i] = 0, luma[i] = 0;
    for (int bd = 0; bd < 2; bd++)
        for (int i = 0; i < g->rows * (bd ? g->rcols : g->lcols); i++) {
            int gx, gy;
            render_led_pos(g, bd, i, &gx, &gy);
            const uint8_t *p = v->leds[bd] + i * 3;
            float l[3], m = 0;
            for (int k = 0; k < 3; k++) {
                l[k] = p[k] / 255.0f * g->gain;
                m = l[k] > m ? l[k] : m;
            }
            float y = 0.2126f * l[0] + 0.7152f * l[1] + 0.0722f * l[2];
            y = y > 1 ? 1 : y;
            luma[gy * cols + gx] = y <= 0.0031308f ? 12.92f * y : 1.055f * powf(y, 1 / 2.4f) - 0.055f;
            uint32_t o = 0;
            for (int k = 0; k < 3; k++) {
                float x = m > 1 ? l[k] / m : l[k];
                float s = x <= 0.0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - 0.055f;
                o = o << 8 | (uint32_t)(s * 255 + 0.5f);
            }
            rgb[gy * cols + gx] = o;
        }
}

/* Paint's canvas size for the shape: 30 pixels per LED row (60 in the big window), as wide
 * as the shape wants; fill and fill-flat take the whole workspace (less the size handles) */
static void xp_canvas_size(const struct xp_view *v, int *w, int *h)
{
    const struct xp_layout *L = &v->a.L[v->big];
    int ch = v->have ? L->paint_canvas[3] : 300, ew = v->have ? L->paint_canvas[2] : 264;
    int s = v->c.shape;
    if (v->have && (s == XP_FILL || s == XP_FILL_FLAT)) {
        *w = L->paint_ws[2] - 6;
        *h = L->paint_ws[3] - 6;
        return;
    }
    *h = ch;
    *w = s == XP_BILLBOARD || s == XP_BILLBOARD_FLAT ? (int)(ch * 9.0f / 16 + 0.5f)
         : s == XP_SQUARE || s == XP_SQUARE_FLAT ? ch : ew;
}

/* Which canvas pixel belongs to which LED: the shapes drawn aliased, a pixel is in if its
 * centre is (the billboard's tile geometry from render.h, Paint's ellipse tool's look) */
static int xp_build_owner(struct xp_view *v, int W, int H)
{
    const struct render_cfg *g = &v->c.grid;
    int cols = g->lcols + g->rcols, rows = g->rows, s = v->c.shape;
    free(v->owner);
    v->owner = (int16_t *)malloc((size_t)W * H * sizeof(int16_t));
    if (!v->owner)
        return 0;
    v->own_w = W, v->own_h = H;
    for (size_t i = 0; i < (size_t)W * H; i++)
        v->owner[i] = -1;
    float cw = (float)W / cols, ch = (float)H / rows, pitch = cw < ch ? cw : ch;
    float hx = 0, hy = 0, rad = 0;
    int preset = s == XP_BILLBOARD || s == XP_BILLBOARD_FLAT ? 0 : s == XP_SQUARE || s == XP_SQUARE_FLAT ? 1 : 2;
    int flat = s == XP_BILLBOARD_FLAT || s == XP_SQUARE_FLAT || s == XP_FILL_FLAT;
    if (s == XP_DOTS)
        hx = hy = rad = 0.8f * pitch / 2;
    else if (s != XP_ELLIPSE && !flat) {
        const struct render_preset *p = &render_presets[preset];
        if (p->taspect > 0) {
            hx = cw * p->tsize / 2;
            hy = ch * p->tsize / 2;
            if (hx / hy > p->taspect) hx = hy * p->taspect;
            else hy = hx / p->taspect;
        } else {
            float gap = (1 - p->tsize) * pitch;
            hx = (cw - gap) / 2;
            hy = (ch - gap) / 2;
        }
        rad = p->round * (hx < hy ? hx : hy);
    }
    for (int gy = 0; gy < rows; gy++)
        for (int gx = 0; gx < cols; gx++) {
            int x0 = gx * W / cols, x1 = (gx + 1) * W / cols, y0 = gy * H / rows, y1 = (gy + 1) * H / rows;
            float mx = (gx + 0.5f) * cw, my = (gy + 0.5f) * ch;
            /* the ellipse: 2/3 x 4/5 of the cell, at whole pixels (16 x 24 in 24 x 30) */
            int ew = (x1 - x0) * 2 / 3, eh = (y1 - y0) * 4 / 5;
            int ex = x0 + (x1 - x0 - ew) / 2, ey = y0 + (y1 - y0 - eh) / 2;
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) {
                    int in;
                    if (flat)
                        in = 1;
                    else if (s == XP_ELLIPSE) {
                        float a = ew / 2.0f, b = eh / 2.0f;
                        float dx = (x - ex + 0.5f - a) / a, dy = (y - ey + 0.5f - b) / b;
                        in = dx * dx + dy * dy <= 1;
                    } else {
                        float qx = fabsf(x + 0.5f - mx) - (hx - rad), qy = fabsf(y + 0.5f - my) - (hy - rad);
                        float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, mq = qx > qy ? qx : qy;
                        in = sqrtf(ox * ox + oy * oy) + (mq < 0 ? mq : 0) - rad <= 0;
                    }
                    if (in)
                        v->owner[(size_t)y * W + x] = (int16_t)(gy * cols + gx);
                }
        }
    return 1;
}

static const unsigned xp_ramp_blocks[] = {' ', 0x2591, 0x2592, 0x2593, 0x2588};
/* ASCII: the classic ramp by brightness */
static const char xp_ramp_ascii[] = " .:-=+*#%@";

/* the window's contents into the picture (over a fresh copy of the base) */
static void xp_draw_content(struct xp_view *v)
{
    const struct render_cfg *g = &v->c.grid;
    int cols = g->lcols + g->rcols;
    uint32_t rgb[128];
    float luma[128];
    xp_colours(v, rgb, luma);
    struct xp_rect *r = &v->content;
    int ymax = v->pic.h - (v->have ? 30 : 0); /* not over the taskbar */
    xp_copy(&v->pic, &v->base, r->x, r->y, r->w, (r->y + r->h < ymax ? r->y + r->h : ymax) - r->y);
    if (v->c.app == XP_NOTEPAD && v->have) {
        const struct xp_assets *a = &v->a;
        const int *art = a->L[v->big].np_art;
        int cpl = art[0], lpl = art[1], gap = art[2], cw = art[3], lh = art[4];
        const float *cov = a->cov[v->big];
        for (int gy = 0; gy < g->rows; gy++)
            for (int gx = 0; gx < cols; gx++) {
                float y = luma[gy * cols + gx];
                unsigned code;
                if (v->c.text == XP_BLOCKS) {
                    /* the block whose ink looks as dark as the LED looks bright: the ink's share
                     * the LED's light would leave on white paper, from its sRGB value */
                    float paper = 1 - y, lin = paper <= 0.04045f ? paper / 12.92f
                                                                 : powf((paper + 0.055f) / 1.055f, 2.4f);
                    float ink = 1 - lin;
                    int best = 0;
                    for (int b = 1; b < 5; b++)
                        if (fabsf(cov[b] - ink) < fabsf(cov[best] - ink))
                            best = b;
                    code = xp_ramp_blocks[best];
                } else {
                    int k = (int)(y * 9 + 0.5f);
                    code = (unsigned char)xp_ramp_ascii[k < 10 ? k : 9];
                }
                const struct xp_glyph *gl = xp_find(a, v->big ? XP_G_NP2 : XP_G_NP, code);
                if (!gl || code == ' ')
                    continue;
                for (int l = 0; l < lpl; l++)
                    for (int c = 0; c < cpl; c++) {
                        int x = r->x + (gx * (cpl + gap) + c) * cw, y = r->y + (gy * lpl + l) * lh;
                        if (x + gl->r.w <= r->x + r->w && y + gl->r.h <= r->y + r->h && y + gl->r.h <= ymax)
                            xp_blit(a, &v->pic, gl->r.x, gl->r.y, gl->r.w, gl->r.h, x, y);
                    }
            }
    } else if (v->owner) {
        uint32_t bg = v->c.canvas ? 0xffffff : 0;
        for (int y = 0; y < v->own_h && r->y + y < ymax; y++)
            for (int x = 0; x < v->own_w && r->x + x < v->pic.w; x++) {
                int o = v->owner[(size_t)y * v->own_w + x];
                if (r->x + x >= 0 && r->y + y >= 0)
                    v->pic.px[(size_t)(r->y + y) * v->pic.w + r->x + x] = o < 0 ? bg : rgb[o];
            }
    }
    xp_mark(v, r->x, r->y, r->w, r->h);
}

/* the tray (its width follows the clock's) */
static void xp_draw_tray(struct xp_view *v)
{
    if (!v->have)
        return;
    const struct xp_assets *a = &v->a;
    int W = v->pic.w, tb = v->pic.h - 30;
    int cw = xp_clock_w(a, v->clock);
    int tw = a->tray[0] + a->tray[1] + a->tray[2] + cw + a->tray[3];
    int old = v->tray_w > tw ? v->tray_w : tw;
    xp_copy(&v->pic, &v->base, W - old, tb, old, 30);
    /* the background: its margins as they are, the middle stretched (nearest), like uxtheme */
    const struct xp_rect *s = &a->s[XP_S_TRAY_BG];
    int l = a->tray_m[0], rm = a->tray_m[1];
    if (l + rm > tw) { l = tw * l / (l + rm); rm = tw - l; }
    xp_blit(a, &v->pic, s->x, s->y, l, s->h, W - tw, tb);
    int mid = tw - l - rm, smid = s->w - a->tray_m[0] - a->tray_m[1];
    for (int i = 0; i < mid && smid > 0; i++)
        xp_blit(a, &v->pic, s->x + a->tray_m[0] + i * smid / mid, s->y, 1, s->h, W - tw + l + i, tb);
    xp_blit(a, &v->pic, s->x + s->w - rm, s->y, rm, s->h, W - rm, tb);
    xp_sprite(a, &v->pic, XP_S_TRAY_ICON, W - tw + a->tray[0], tb + a->tray[4]);
    int x = W - a->tray[3] - cw;
    for (const char *p = v->clock; *p; p++) {
        const struct xp_glyph *gl = xp_find(a, XP_G_CLOCK, (unsigned char)*p);
        if (gl) {
            xp_blit(a, &v->pic, gl->r.x, gl->r.y, gl->r.w, gl->r.h, x, tb + a->tray[5]);
            x += gl->r.w;
        }
    }
    v->tray_w = tw;
    xp_mark(v, W - old, tb, old, 30);
}

/* the wallpaper at the picture's size into b (resampled once per size) */
static void xp_wall(struct xp_view *v, struct xp_pic *b)
{
    struct xp_pic *wp = &v->wall_pic;
    if (v->wall && (wp->w != b->w || wp->h != b->h || !wp->px)) {
        free(wp->px);
        wp->px = (uint32_t *)malloc((size_t)b->w * b->h * 4);
        wp->w = b->w, wp->h = b->h;
        if (wp->px && !xp_wallpaper(v->wall, v->wall_w, v->wall_h, wp)) {
            free(wp->px);
            wp->px = NULL;
        }
    }
    if (v->wall && wp->px)
        memcpy(b->px, wp->px, (size_t)b->w * b->h * 4);
    else
        xp_fill(b, 0, 0, b->w, b->h, 0x004e98); /* XP's desktop blue without a wallpaper */
}

/* the taskbar at the bottom of b, with the window's button (task: an XP_S_ sprite) or none (-1) */
static void xp_taskbar(const struct xp_assets *a, struct xp_pic *b, int task)
{
    int W = b->w, tb = b->h - 30;
    for (int x = 0; x < W; x += a->s[XP_S_TASKBAR].w)
        xp_sprite(a, b, XP_S_TASKBAR, x, tb);
    xp_sprite(a, b, XP_S_START, 0, tb);
    if (task >= 0)
        xp_sprite(a, b, task, a->task_x, tb);
}

/* the desktop without the window's contents and the tray */
static int xp_build_base(struct xp_view *v)
{
    struct xp_pic *b = &v->base;
    xp_wall(v, b);
    int W = b->w, H = b->h, tb = H - 30, cw, ch;
    xp_canvas_size(v, &cw, &ch);
    v->tray_w = 0;
    if (!v->have) { /* just the canvas in the middle */
        v->content = (struct xp_rect){(W - cw) / 2, (H - ch) / 2, cw, ch};
        return xp_build_owner(v, cw, ch);
    }
    const struct xp_assets *a = &v->a;
    const struct xp_layout *L = &a->L[v->big];
    xp_sprite(a, b, XP_S_BIN, W + a->bin_at[0], tb + a->bin_at[1]);
    int paint = v->c.app == XP_PAINT;
    int si = paint ? (v->big ? XP_S_PAINT_BIG : XP_S_PAINT) : (v->big ? XP_S_NOTEPAD_BIG : XP_S_NOTEPAD);
    const struct xp_rect *ws = &a->s[si];
    /* the contents, in the window: Notepad's text up to the scroll bars (4 frame + 2 edge +
     * 17 bar from the right and the bottom), Paint's canvas */
    struct xp_rect in;
    if (!paint) {
        const struct render_cfg *g = &v->c.grid;
        const int *art = L->np_art;
        int cols = g->lcols + g->rcols;
        in.x = L->np_text[0], in.y = L->np_text[1];
        in.w = (cols * (art[0] + art[2]) - art[2]) * art[3];
        in.h = g->rows * art[1] * art[4] + 1;
        if (in.w > ws->w - 23 - in.x) in.w = ws->w - 23 - in.x;
        if (in.h > ws->h - 23 - in.y) in.h = ws->h - 23 - in.y;
    } else
        in = (struct xp_rect){L->paint_canvas[0], L->paint_canvas[1], cw, ch};
    /* centred on the desktop above the taskbar: the contents or the whole window, as long as
     * the window stays on the desktop */
    int wx = v->c.centre ? (W - ws->w) / 2 : W / 2 - in.x - in.w / 2;
    int wy = v->c.centre ? (tb - ws->h) / 2 : tb / 2 - in.y - in.h / 2;
    wx = wx < W - ws->w ? wx : W - ws->w;
    wy = wy < tb - ws->h ? wy : tb - ws->h;
    wx = wx > 0 ? wx : 0;
    wy = wy > 0 ? wy : 0;
    xp_sprite(a, b, si, wx, wy);
    xp_taskbar(a, b, paint ? XP_S_TASK_PAINT : XP_S_TASK_NOTEPAD); /* on top */
    v->content = (struct xp_rect){wx + in.x, wy + in.y, in.w, in.h};
    if (!paint)
        return 1;
    int kx = v->content.x, ky = v->content.y;
    static const int hs[3][2] = {{2, 1}, {1, 2}, {2, 2}}; /* the size handles: right, bottom, corner */
    for (int i = 0; i < 3; i++)
        xp_fill(b, hs[i][0] == 2 ? kx + cw : kx + cw / 2 - 1, hs[i][1] == 2 ? ky + ch : ky + ch / 2 - 1, 3, 3,
                0x000080);
    return xp_build_owner(v, cw, ch);
}

/* ---- booting and shutting down ---- */

/* text i (XP_S_T_...) with its pen (or right edge) at x, y */
static void xp_text(const struct xp_assets *a, struct xp_pic *d, int i, int x, int y)
{
    const int *pen = a->pen[i - XP_S_T_HELP];
    xp_sprite(a, d, i, x - pen[0], y - pen[1]);
}

/* the next character of a UTF-8 string (0 at its end; bad bytes as themselves) */
static unsigned xp_utf8(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    unsigned c = *s;
    int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (!c)
        return 0;
    c = n ? c & (0x3f >> n) : c;
    s++;
    for (int k = 0; k < n && (*s & 0xc0) == 0x80; k++)
        c = c << 6 | (*s++ & 0x3f);
    *p = (const char *)s;
    return c;
}

/* the account's name with its pen at x, y, cut with "..." past maxw (like XP's endellipsis);
 * letters the pieces don't have are left out */
static void xp_user_name(const struct xp_assets *a, struct xp_pic *d, const char *name, int x, int y, int maxw)
{
    const struct xp_glyph *gl[64], *dot = xp_find(a, XP_G_USER, '.');
    int n = 0, w = 0, cut = -1, dots = dot ? 3 * (dot->r.w - 2) : 0;
    for (const char *p = name; n < 64;) {
        unsigned c = xp_utf8(&p);
        if (!c)
            break;
        const struct xp_glyph *g = xp_find(a, XP_G_USER, c);
        if (!g)
            continue;
        if (cut < 0 && w + g->r.w - 2 + dots > maxw)
            cut = n; /* where the "..." goes if it all doesn't fit */
        gl[n++] = g;
        w += g->r.w - 2;
    }
    if (w <= maxw)
        cut = n;
    for (int i = 0; i < cut + (cut < n ? 3 : 0); i++) {
        const struct xp_glyph *g = i < cut ? gl[i] : dot;
        xp_blit(a, d, g->r.x, g->r.y, g->r.w, g->r.h, x - 1, y);
        x += g->r.w - 2;
    }
}

/* the boot screen: its 640 x 480 picture as big as it fits whole, the blocks bar pixels into
 * the box (only the box again if bar_only) */
static void xp_draw_splash(struct xp_view *v, int bar, int bar_only)
{
    struct xp_pic *d = &v->pic;
    const struct xp_assets *a = &v->a;
    const struct xp_rect *b = &a->s[XP_S_BOOT], *br = &a->s[XP_S_BOOT_BAR];
    int k = d->w / b->w < d->h / b->h ? d->w / b->w : d->h / b->h;
    k = k < 1 ? 1 : k;
    int ox = (d->w - b->w * k) / 2, oy = (d->h - b->h * k) / 2;
    int ix = ox + XP_BAR_X * k, iy = oy + XP_BAR_Y * k;
    if (!bar_only) {
        xp_fill(d, 0, 0, d->w, d->h, 0);
        xp_scaled(a, d, b->x, b->y, b->w, b->h, ox, oy, b->w * k, b->h * k);
        xp_mark(v, 0, 0, d->w, d->h);
    } else
        xp_mark(v, ix, iy, XP_BAR_W * k, br->h * k);
    xp_fill(d, ix, iy, XP_BAR_W * k, br->h * k, 0);
    int x0 = bar > 0 ? bar : 0, x1 = bar + br->w < XP_BAR_W ? bar + br->w : XP_BAR_W;
    if (x1 > x0)
        xp_scaled(a, d, br->x + x0 - bar, br->y, x1 - x0, br->h, ix + x0 * k, iy, (x1 - x0) * k, br->h * k);
}

/* The Welcome screen and the screens of logging on and off (logonui's layout: the bands top
 * and bottom, the panels in the middle of the space between; the places fitted on native
 * 800 x 600 screenshots, from its middle) */
static void xp_draw_logon(struct xp_view *v, int sc)
{
    struct xp_pic *d = &v->pic;
    const struct xp_assets *a = &v->a;
    int W = d->w, H = d->h, bot = H - 96, cx = W / 2, cy = (80 + bot - 1) / 2; /* bot: the bottom band */
    xp_fill(d, 0, 0, W, 78, 0x00309c);
    const struct xp_rect *r = &a->s[XP_S_LOGON_TOP];
    xp_scaled(a, d, r->x, r->y, r->w, r->h, 0, 78, W, r->h);
    xp_fill(d, 0, 80, W, bot - 80, 0x5a7edc);
    xp_sprite(a, d, XP_S_LOGON_GLOW, 0, 80);
    r = &a->s[XP_S_LOGON_BOTTOM];
    xp_scaled(a, d, r->x, r->y, r->w, 2, 0, bot, W, 2); /* its divider is 2 high: the bitmap's top rows */
    for (int x = 0; x < W; x++) { /* the bottom band: rgb(57,52,173) on the left to rgb(0,48,156) */
        float f = W > 1 ? (float)x / (W - 1) : 0;
        uint32_t c = (uint32_t)(57 - 57 * f + 0.5f) << 16 | (uint32_t)(52 - 4 * f + 0.5f) << 8 |
                     (uint32_t)(173 - 17 * f + 0.5f);
        xp_fill(d, x, bot + 2, 1, H - bot - 2, c);
    }
    if (sc == XP_SC_USERS || sc == XP_SC_LOADING) {
        r = &a->s[XP_S_LOGON_DIVIDER];
        xp_scaled(a, d, r->x, r->y, r->w, r->h, cx - 2, 80, 1, bot - 81);
        xp_sprite(a, d, XP_S_LOGON_LOGO, cx - 159, cy - 63);
        xp_text(a, d, XP_S_T_HELP, cx - 38, cy + 43);
        int sel = sc == XP_SC_LOADING;
        if (sel)
            xp_sprite(a, d, XP_S_LOGON_TILE, cx + 25, cy - 39);
        xp_sprite(a, d, sel ? XP_S_LOGON_FRAME_SEL : XP_S_LOGON_FRAME, cx + 32, cy - 32);
        int pi = v->c.picture ? v->c.picture - 1 : v->pic_rand;
        const struct xp_rect *pr = &a->pic[pi];
        if (pr->w)
            xp_blit(a, d, pr->x, pr->y, pr->w, pr->h, cx + 37, cy - 27);
        xp_user_name(a, d, v->c.user, cx + 100, cy - 33, 262);
        if (sel)
            xp_text(a, d, XP_S_T_LOADING, cx + 100, cy - 5);
        xp_sprite(a, d, XP_S_LOGON_POWER, 25, H - 74);
        xp_text(a, d, XP_S_T_POWER, 56, H - 75);
        xp_text(a, d, XP_S_T_INSTRUCT, cx + 70, H - 74);
    } else if (sc == XP_SC_HELLO) /* "Welcome" in the left panel alone, in the middle */
        xp_text(a, d, XP_S_T_HELLO, cx + 170, cy - a->pen[XP_S_T_HELLO - XP_S_T_HELP][3] / 2);
    else { /* the left panel alone: the logo, the status under it */
        xp_sprite(a, d, XP_S_LOGON_LOGO, cx + 35, cy - 63);
        xp_text(a, d, sc == XP_SC_LOGOFF ? XP_S_T_LOGOFF : sc == XP_SC_SAVING ? XP_S_T_SAVING : XP_S_T_SHUTDOWN,
                cx + 155, cy + 43);
    }
    xp_mark(v, 0, 0, W, H);
}

static void xp_draw_scene(struct xp_view *v, int sc, int bar, int bar_only)
{
    if (sc == XP_SC_BLACK) {
        xp_fill(&v->pic, 0, 0, v->pic.w, v->pic.h, 0);
        xp_mark(v, 0, 0, v->pic.w, v->pic.h);
        xp_wall(v, &v->base); /* resampling the wallpaper takes a moment: while it's black */
    } else if (sc == XP_SC_SPLASH)
        xp_draw_splash(v, bar, bar_only);
    else if (sc == XP_SC_WALL) {
        xp_wall(v, &v->pic);
        xp_mark(v, 0, 0, v->pic.w, v->pic.h);
    } else if (sc == XP_SC_EMPTY) { /* the desktop before the window opens: in base, for the tray */
        struct xp_pic *b = &v->base;
        xp_wall(v, b);
        xp_sprite(&v->a, b, XP_S_BIN, b->w + v->a.bin_at[0], b->h - 30 + v->a.bin_at[1]);
        xp_taskbar(&v->a, b, -1);
        memcpy(v->pic.px, b->px, (size_t)b->w * b->h * 4);
        v->tray_w = 0;
        xp_draw_tray(v);
        xp_mark(v, 0, 0, v->pic.w, v->pic.h);
    } else
        xp_draw_logon(v, sc);
}

/* the picture at whole-pixel scale: s screen pixels per picture pixel, cut on the top and the
 * right if the screen isn't a multiple of s */
static void xp_show(struct xp_view *v, struct crt *g, unsigned target, int W, int H, int s, float fade)
{
    g->BindFramebuffer(CRT_FRAMEBUFFER, target);
    glViewport(0, 0, W, H);
    GLuint p = g->prog[CRT_P_BLIT];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_pic"), 0);
    g->Uniform2f(g->GetUniformLocation(p, "u_size"), (float)(v->pic.w * s), (float)(v->pic.h * s));
    g->Uniform1f(g->GetUniformLocation(p, "u_fade"), fade);
    crt_bind_tex(g, 0, v->tex);
    crt_quad(g);
    crt_bind_tex(g, 0, 0);
}

static int xp_render(void *st, struct crt *g, int W, int H, unsigned target)
{
    struct xp_view *v = (struct xp_view *)st;
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    crt_begin(g);
    if (v->pw.off) {
        crt_black(g, target, W, H);
        v->shown_off = 1;
        return 1;
    }
    v->shown_off = 0;
    /* the scale asked for, or the next one down where the window fits: 2x, 1x with the big
     * window, 1x */
    int s = v->c.scale == XP_SCALE_2X ? 2 : 1, big = v->c.scale == XP_SCALE_1X_BIG;
    if (v->have) {
        int paint = v->c.app == XP_PAINT;
        const struct xp_rect *nw = &v->a.s[paint ? XP_S_PAINT : XP_S_NOTEPAD];
        const struct xp_rect *bw = &v->a.s[paint ? XP_S_PAINT_BIG : XP_S_NOTEPAD_BIG];
        if (s == 2 && (nw->w > W / 2 || nw->h + 30 > H / 2))
            s = 1, big = 1;
        if (big && (bw->w > W || bw->h + 30 > H))
            big = 0;
    } else
        big = 0;
    if (big != v->big) {
        v->big = big;
        v->need_base = 1;
    }
    int vw = (W + s - 1) / s, vh = (H + s - 1) / s;
    glBindTexture(GL_TEXTURE_2D, v->tex);
    if (vw != v->pic.w || vh != v->pic.h || !v->pic.px) {
        free(v->pic.px);
        free(v->base.px);
        v->pic.px = (uint32_t *)malloc((size_t)vw * vh * 4);
        v->base.px = (uint32_t *)malloc((size_t)vw * vh * 4);
        if (!v->pic.px || !v->base.px) {
            snprintf(g->err, sizeof g->err, "out of memory");
            return 0;
        }
        v->pic.w = v->base.w = vw;
        v->pic.h = v->base.h = vh;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vw, vh, 0, CRT_BGRA, GL_UNSIGNED_BYTE, NULL);
        v->need_base = 1;
        v->scene = -1;
    }
    int bar, sc = xp_scene(v, &bar);
    if (sc != XP_SC_DESK) { /* booting or shutting down */
        if (sc != v->scene || (sc == XP_SC_SPLASH && bar != v->scene_bar))
            xp_draw_scene(v, sc, bar, sc == v->scene);
        else if (sc == XP_SC_EMPTY && v->need_clock)
            xp_draw_tray(v);
        v->scene = sc;
        v->scene_bar = bar;
        v->need_base = 1; /* the desktop is all drawn again after */
    } else if (v->need_base) {
        v->scene = XP_SC_DESK;
        if (!xp_build_base(v)) {
            snprintf(g->err, sizeof g->err, "out of memory");
            return 0;
        }
        memcpy(v->pic.px, v->base.px, (size_t)vw * vh * 4);
        v->ndirty = 0;
        xp_draw_content(v);
        xp_draw_tray(v);
        v->ndirty = 0;
        xp_mark(v, 0, 0, vw, vh);
    } else {
        if (v->need_leds)
            xp_draw_content(v);
        if (v->need_clock)
            xp_draw_tray(v);
    }
    v->need_base = sc != XP_SC_DESK;
    v->need_leds = v->need_clock = 0;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(CRT_UNPACK_ROW_LENGTH, vw);
    for (int i = 0; i < v->ndirty; i++) {
        int *d = v->dirty[i], x0 = d[0] < 0 ? 0 : d[0], y0 = d[1] < 0 ? 0 : d[1];
        int x1 = d[0] + d[2] < vw ? d[0] + d[2] : vw, y1 = d[1] + d[3] < vh ? d[1] + d[3] : vh;
        if (x1 > x0 && y1 > y0)
            glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, x1 - x0, y1 - y0, CRT_BGRA, GL_UNSIGNED_BYTE,
                            v->pic.px + (size_t)y0 * vw + x0);
    }
    glPixelStorei(CRT_UNPACK_ROW_LENGTH, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    v->ndirty = 0;
    float f = v->pw.off ? 0 : sc != XP_SC_DESK || xp_booting(v) ? 1 : (v->pw.on_t < 1 ? v->pw.on_t : 1) * v->pw.fade;
    xp_show(v, g, target, W, H, s, f * f * (3 - 2 * f));
    return 1;
}

static void xp_describe(void *st, char *buf, size_t n)
{
    struct xp_view *v = (struct xp_view *)st;
    const struct xp_cfg *c = &v->c;
    if (c->app == XP_NOTEPAD)
        snprintf(buf, n, "-app notepad -text %s -scale %s -centre %s -gain %.1f", xp_o_text[c->text],
                 xp_o_scale[c->scale], xp_o_centre[c->centre], c->grid.gain);
    else
        snprintf(buf, n, "-app paint -shape %s -canvas %s -scale %s -centre %s -gain %.1f", xp_o_shape[c->shape],
                 xp_o_canvas[c->canvas], xp_o_scale[c->scale], xp_o_centre[c->centre], c->grid.gain);
}

static void xp_free(void *st, struct crt *g)
{
    struct xp_view *v = (struct xp_view *)st;
    if (g && v->tex)
        glDeleteTextures(1, &v->tex);
    free(v->a.px);
    free(v->wall);
    free(v->base.px);
    free(v->pic.px);
    free(v->wall_pic.px);
    free(v->owner);
    free(v);
}

static const struct viewer vw_xp = {
    .name = "xp", .title = "WINDOWS XP", .help = xp_help, .win_w = 960, .win_h = 540,
    .cfg_size = sizeof(struct xp_cfg), .defaults = &xp_defaults, .grid_off = offsetof(struct xp_cfg, grid),
    .parse_opt = xp_parse, .check = xp_check, .pages = xp_pages, .npages = 1, .reset = xp_reset,
    .init = xp_init, .gl_init = xp_gl_init, .config = xp_config, .key = xp_key, .power_off = xp_power_off,
    .update = xp_update, .render = xp_render, .describe = xp_describe, .free = xp_free,
    .ini_load = xp_ini_load, .ini_save = xp_ini_save,
};
