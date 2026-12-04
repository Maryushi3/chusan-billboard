/* billboard.exe - shows the CHUNITHM (chusan) cabinet billboard LEDs on a screen, through
 * one of several viewers, picked with -viewer NAME or live in the menu (VIEWER):
 *   billboard   the LEDs as glowing tiles, like the cab's billboard (src/bb_viewer.h)
 *   towers      a field of towers in a dark blue void (towers/tw_viewer.h)
 *   sgb         a Game Boy screen in a Super Game Boy border (sgb/sgb_viewer.h)
 *   xp          a Windows XP desktop, the LEDs in Notepad or Paint (xp/xp_viewer.h)
 *
 * Reads \\.\pipe\chuni_led from segatools' stock chuniio ([led] cabLedOutputPipe=1). The
 * screen stays black until the first LED frame that isn't all dark, then the viewer powers
 * on (with its boot animation); when the game goes away it fades back to black.
 *
 * The window, pipe, keys and render thread are src/front_win.h; the viewers, the menu and
 * the ini are src/host.h; drawing is OpenGL 2.1 (src/crt_gl.h). Settings are saved in
 * billboard.ini next to the exe (the command line overrides them); an old towers.ini or
 * sgb.ini next to it is read once if billboard.ini has no section for it yet.
 * The Super Game Boy pictures (border.png, intro.png) and the Windows XP ones (xp.png,
 * bliss.jpg) are never part of the exe: they are read from next to it. */

#include "front_win.h"
#include "host.h"

#include "bb_viewer.h"
#include "../towers/tw_viewer.h"
#include "../sgb/sgb_viewer.h"
#include "../xp/xp_viewer.h"

static const struct viewer *const viewers[] = {&vw_billboard, &vw_towers, &vw_sgb, &vw_xp};
#define NVIEWERS ((int)(sizeof viewers / sizeof viewers[0]))

static struct host host;
static char exe_dir[MAX_PATH * 3];

/* ---- what the viewers get ---- */

static int to_wide(const char *s, wchar_t *w, int n) { return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) > 0; }

static uint32_t *svc_read_picture(const char *path, int *w, int *h, const char **err)
{
    wchar_t p[MAX_PATH];
    if (!to_wide(path, p, MAX_PATH)) {
        *err = "bad file name";
        return NULL;
    }
    return front_read_picture(p, w, h, err);
}

static int svc_exists(const char *path)
{
    wchar_t p[MAX_PATH];
    return to_wide(path, p, MAX_PATH) && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static void svc_warn(const char *msg)
{
    wchar_t t[2048];
    if (to_wide(msg, t, 2048))
        MessageBoxW(NULL, t, L"billboard", MB_OK | MB_ICONWARNING);
}

static struct vw_svc svc = {svc_read_picture, svc_exists, svc_warn, NULL};

/* ---- help ---- */

static const char help_head[] =
    "Shows the CHUNITHM billboard LEDs from segatools (\\\\.\\pipe\\chuni_led, needs\n"
    "[led] cabLedOutputPipe=1) on a screen. The screen stays black until the game\n"
    "sends its first LEDs, then the viewer powers on.\n"
    "\n"
    "VIEWER\n"
    "  -viewer NAME\tbillboard (default), towers, sgb or xp; also in\n\t\tthe menu\n"
    "  -help NAME\ta viewer's own options\n"
    "\n"
    "WHERE\n"
    "  (default)\tfullscreen on the first non-primary monitor\n"
    "  -monitor N\tfullscreen on monitor N (-list shows them)\n"
    "  -window\tnormal resizable window\n"
    "\n";

static const char help_tail[] =
    "\n"
    "MENU: Enter opens it, arrows move and change, Enter accepts, Right Shift\n"
    "goes back. Settings are saved in billboard.ini next to billboard.exe\n"
    "(options on the command line override them). The keys work even while the\n"
    "game has focus; -nohotkeys turns that off.\n"
    "\n"
    "OTHER\n"
    "  -fps N\tframe rate (default 60)\n"
    "  -test\tno game: 3 s black, then an LED walks the LED order\n"
    "  -udp HOST:PORT\tmirror the frames over UDP (for the Mac preview)\n"
    "  -help\tthis text\n"
    "\n"
    "Close the fullscreen view by double-clicking it.\n"
    "In launch.bat:  start \"\" billboard.exe";

static const wchar_t *app_help(const char *topic)
{
    static wchar_t w[8192];
    static char t[8192];
    int i = topic ? host_find(&host, topic) : -1;
    if (i < 0)
        i = host.cur;
    snprintf(t, sizeof t, "%s%s%s", help_head, viewers[i]->help, help_tail);
    if (!to_wide(t, w, 8192))
        w[0] = 0;
    return w;
}

/* ---- the frontend's callbacks ---- */

static int app_parse_opt(const char *a, const char *v) { return host_parse_opt(&host, a, v); }
static const char *app_check(void) { return host_check(&host); }
static const struct render_cfg *app_grid(void) { return host_grid(&host); }

/* the old towers.ini / sgb.ini next to the exe (from when each was its own exe) */
static FILE *open_old(const char *name)
{
    wchar_t w[64], p[MAX_PATH];
    if (!strcmp(name, "billboard") || !to_wide(name, w, 60))
        return NULL;
    wcscat(w, L".ini");
    front_beside_exe(p, w);
    return _wfopen(p, L"r");
}

static void app_load_ini(FILE *f) { host_load_ini(&host, f, open_old); }
static void app_save_ini(FILE *f) { host_save_ini(&host, f, "billboard.exe"); }

static void app_win_size(int *w, int *h)
{
    *w = viewers[host.cur]->win_w;
    *h = viewers[host.cur]->win_h;
}

static void app_start(void)
{
    const char *e = host_start(&host, &svc, 1);
    if (e) {
        wchar_t t[256];
        swprintf(t, 256, L"%hs", e);
        f_die(t);
    }
}

static const char *app_gl_init(void *(*getproc)(const char *)) { return host_gl_init(&host, getproc); }

static int app_key(int k)
{
    if (k >= FK_ENTER && k <= FK_RIGHT)
        return host_key(&host, HOST_MENU_KEY(MK_ENTER + (k - FK_ENTER)));
    return host_key(&host, k);
}

static int app_frame(const uint8_t *b0, const uint8_t *b1, int connected, int has_data, float t, float dt, int W,
                     int H)
{
    int f = host_frame(&host, b0, b1, connected && has_data, t, dt, W, H, 0);
    if (f < 0)
        return -1;
    return (f & VW_IDLE ? FF_IDLE : 0) | (f & VW_NOSWAP ? FF_NOSWAP : 0);
}

static const char *app_error(void) { return host.crt.err; }

static void app_title(char *buf, size_t n, int connected) { host_title(&host, buf, n, "billboard", connected); }

static const struct front_app app = {
    .name = L"billboard", .help = app_help, .win_size = app_win_size,
    .parse_opt = app_parse_opt, .check = app_check, .grid = app_grid, .load_ini = app_load_ini,
    .save_ini = app_save_ini, .start = app_start, .gl_init = app_gl_init, .key = app_key,
    .frame = app_frame, .error = app_error, .title = app_title,
};

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)prev; (void)cmd; (void)show;
    wchar_t d[MAX_PATH];
    front_beside_exe(d, L"");
    if (WideCharToMultiByte(CP_UTF8, 0, d, -1, exe_dir, sizeof exe_dir, NULL, NULL) > 0 && strchr(exe_dir, '\\'))
        svc.dir = exe_dir;
    if (!host_init(&host, viewers, NVIEWERS)) {
        MessageBoxW(NULL, L"out of memory", L"billboard", MB_OK | MB_ICONERROR);
        return 1;
    }
    return front_main(inst, &app);
}
