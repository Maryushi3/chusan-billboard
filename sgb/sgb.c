/* sgb.exe - the CHUNITHM (chusan) billboard LEDs on a Game Boy screen inside a Super Game
 * Boy border, through the same composite / CRT look as towers.exe (see sgb.h, sgb_gl.h).
 *
 * Reads \\.\pipe\chuni_led from segatools' stock chuniio ([led] cabLedOutputPipe=1), like
 * billboard.exe. The border is border.png next to sgb.exe (or -border FILE), 256 pixels
 * wide or a whole multiple; without one (or with -builtin) it's the built-in SEGA CHUNITHM
 * parody. Likewise intro.png (or -intro FILE): a boot animation, 256 x 224 pictures stacked
 * top to bottom, played at start if its last picture is the border in use.
 *
 *   sgb [options]
 *     -monitor N     fullscreen on monitor N (1-based, see -list); default: first
 *                    non-primary monitor, or a normal window if there is only one
 *     -window        normal resizable window instead of fullscreen
 *     -list          show the monitors and exit
 *     -test          no pipe: animated chase through the LED order
 *     -fps N         frame rate (default 60, vsynced)
 *     -border FILE   border picture (default border.png next to the exe)
 *     -intro FILE    boot animation (default intro.png next to the exe)
 *     look: -color green|gbc|lcd  -noauto  -par  -nocrt  -res native|quarter|lines  -gain F
 *           -letterbox / -extend  -noboot  -builtin / -fileborder
 *           -scan N -bleed N -ring N -crawl N -noise N -persist N -halo N -conv N
 *           -interlace N -lsize N -bloom F   (see sgb_parse_opt in sgb.h)
 *     wiring: -rows -lcols -rcols -lstart -rstart -lmirror -rmirror (as billboard.exe)
 *
 * Menu: Enter opens it / accepts, arrows move and change values, Right Shift goes back; the
 * settings are saved to sgb.ini next to the exe (the command line overrides them). The keys
 * work also while the game has focus (polled with GetAsyncKeyState, nothing is intercepted);
 * -nohotkeys makes them work only while the window has focus.
 *
 * The screen stays off (black) until the game sends its first LEDs; then the boot animation
 * plays and the billboard follows. When the game goes away it fades out and is off again.
 *
 * Fullscreen never takes focus. The process runs at below-normal priority, the renderer
 * thread below that; only the pipe reader is time-critical (it just drains and decodes).
 * Close it with a double-click on it, or Esc when it has focus. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "../src/decode.h"
#include "sgb_gl.h"

#define PIPE_NAME L"\\\\.\\pipe\\chuni_led"
#define WM_APP_TITLE (WM_APP + 1)
#define HOTKEY_TIMER 1
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

/* GDI+ flat API, just what loading the border needs (gdiplus.dll ships with Windows) */
typedef struct { UINT32 GdiplusVersion; void *DebugEventCallback; BOOL SuppressBackgroundThread, SuppressExternalCodecs; } gdip_input;
int WINAPI GdiplusStartup(ULONG_PTR *token, const gdip_input *input, void *output);
void WINAPI GdiplusShutdown(ULONG_PTR token);
int WINAPI GdipCreateBitmapFromFile(const WCHAR *file, void **bitmap);
int WINAPI GdipGetImageWidth(void *image, UINT *w);
int WINAPI GdipGetImageHeight(void *image, UINT *h);
int WINAPI GdipBitmapGetPixel(void *bitmap, INT x, INT y, DWORD *argb);
int WINAPI GdipDisposeImage(void *image);

/* ---- config ---- */
static struct sgb_cfg sc;
static int cfg_monitor = 0, cfg_window = 0, cfg_test = 0, cfg_hotkeys = 1, cfg_fps = 60;
static wchar_t ini_path[MAX_PATH], border_path[MAX_PATH], intro_path[MAX_PATH];
static int border_given, intro_given;

/* ---- shared state ---- */
static CRITICAL_SECTION lock;
static uint8_t leds[LED_NBOARDS][63 * 3];
static volatile LONG connected, has_data, quit;
static HWND wnd;

/* menu keys: UI thread (polling) -> render thread (owns the menu and the settings) */
static int keyq[32], keyq_n;
static void push_key(int k)
{
    EnterCriticalSection(&lock);
    if (keyq_n < 32)
        keyq[keyq_n++] = k;
    LeaveCriticalSection(&lock);
}

static void commit_frame(int board, const uint8_t *rgb)
{
    if (board > 1)
        return; /* the slider */
    EnterCriticalSection(&lock);
    memcpy(leds[board], rgb, led_board_bytes[board]);
    LeaveCriticalSection(&lock);
    if (!has_data) /* the first frame that isn't all dark turns the screen on */
        for (int i = 0; i < led_board_bytes[board]; i++)
            if (rgb[i]) {
                InterlockedExchange(&has_data, 1);
                break;
            }
}

static struct led_decoder dec = {.cb = commit_frame};

/* Only drains and decodes, at time-critical priority, so segatools' pipe writer (which holds
 * its LED mutex while writing) never waits on us. */
static DWORD WINAPI pipe_thread(LPVOID unused)
{
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (;;) {
        HANDLE h = CreateFileW(PIPE_NAME, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_PIPE_BUSY)
                WaitNamedPipeW(PIPE_NAME, 1000);
            else
                Sleep(500);
            continue;
        }
        InterlockedExchange(&connected, 1);
        PostMessageW(wnd, WM_APP_TITLE, 0, 0);
        dec.state = 0;

        uint8_t buf[4096];
        DWORD n;
        while (ReadFile(h, buf, sizeof buf, &n, NULL) && n > 0)
            for (DWORD i = 0; i < n; i++)
                led_decode_byte(&dec, buf[i]);

        CloseHandle(h);
        InterlockedExchange(&connected, 0);
        InterlockedExchange(&has_data, 0);
        PostMessageW(wnd, WM_APP_TITLE, 0, 0);
        EnterCriticalSection(&lock);
        memset(leds, 0, sizeof leds);
        LeaveCriticalSection(&lock);
        Sleep(200);
    }
    return 0;
}

/* -test: one bright LED walks the data order (board 0 then 1) with a fading trail */
static DWORD WINAPI test_thread(LPVOID unused)
{
    (void)unused;
    const struct render_cfg *g = &sc.grid;
    int n0 = g->rows * g->lcols, n1 = g->rows * g->rcols, total = n0 + n1;
    InterlockedExchange(&connected, 1);
    PostMessageW(wnd, WM_APP_TITLE, 0, 0);
    for (int t = 0;; t = (t + 1) % total) {
        uint8_t b[2][63 * 3];
        memset(b, 0, sizeof b);
        for (int k = 0; k < 8; k++) {
            int i = t - k;
            if (i < 0)
                i += total;
            int bd = i < n0 ? 0 : 1, idx = i < n0 ? i : i - n0;
            uint8_t v = (uint8_t)(64 >> k); /* about the game's levels (white is ~23) */
            b[bd][idx * 3 + 0] = k == 0 ? 40 : (bd == 0 ? v : v / 4);
            b[bd][idx * 3 + 1] = k == 0 ? 40 : v / 3;
            b[bd][idx * 3 + 2] = k == 0 ? 40 : (bd == 0 ? v / 4 : v);
        }
        commit_frame(0, b[0]);
        commit_frame(1, b[1]);
        Sleep(60);
    }
    return 0;
}

/* ---- the border picture and the boot animation ---- */
static struct sgb rend;

typedef struct { UINT Width, Height; INT Stride; INT PixelFormat; void *Scan0; UINT_PTR Reserved; } gdip_data;
typedef struct { INT X, Y, Width, Height; } gdip_rect;
int WINAPI GdipBitmapLockBits(void *bitmap, const gdip_rect *rect, UINT flags, INT format, gdip_data *data);
int WINAPI GdipBitmapUnlockBits(void *bitmap, gdip_data *data);
#define GDIP_LOCK_READ 1
#define GDIP_32BPP_ARGB 0x26200A

/* Reads a picture file (PNG, BMP, GIF, JPEG) as 0xAARRGGBB, top-down; NULL with *err set. */
static uint32_t *read_picture(const wchar_t *path, int *ow, int *oh, const char **err)
{
    gdip_input in = {1, NULL, FALSE, FALSE};
    ULONG_PTR token;
    void *bmp = NULL;
    UINT w = 0, h = 0;
    uint32_t *px = NULL;
    *err = "can't read it (needs PNG, BMP, GIF or JPEG)";
    if (GdiplusStartup(&token, &in, NULL) != 0)
        return NULL;
    if (GdipCreateBitmapFromFile(path, &bmp) == 0 && bmp && GdipGetImageWidth(bmp, &w) == 0 &&
        GdipGetImageHeight(bmp, &h) == 0 && w > 0 && h > 0 && w <= 8192 && h <= 65536) {
        gdip_rect r = {0, 0, (INT)w, (INT)h};
        gdip_data d;
        if (GdipBitmapLockBits(bmp, &r, GDIP_LOCK_READ, GDIP_32BPP_ARGB, &d) == 0) {
            px = (uint32_t *)malloc((size_t)w * h * 4);
            if (px)
                for (UINT y = 0; y < h; y++)
                    memcpy(px + (size_t)y * w, (const char *)d.Scan0 + (ptrdiff_t)y * d.Stride, (size_t)w * 4);
            else
                *err = "out of memory";
            GdipBitmapUnlockBits(bmp, &d);
        }
    }
    if (bmp)
        GdipDisposeImage(bmp);
    GdiplusShutdown(token);
    *ow = (int)w;
    *oh = (int)h;
    return px;
}

/* what: L"Border picture" / L"Boot animation"; given: named on the command line (then a
 * missing file is reported too, else it's just optional) */
static void load_picture(const wchar_t *path, int given, const wchar_t *what, int boot)
{
    wchar_t t[MAX_PATH + 200];
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        if (given) {
            swprintf(t, MAX_PATH + 200, L"%ls: can't find\n%ls", what, path);
            MessageBoxW(NULL, t, L"sgb", MB_OK | MB_ICONWARNING);
        }
        return;
    }
    int w, h;
    const char *err;
    uint32_t *px = read_picture(path, &w, &h, &err);
    if (px) {
        err = boot ? sgb_set_boot(&rend, px, w, h) : sgb_set_border(&rend, px, w, h);
        free(px);
    }
    if (err) {
        swprintf(t, MAX_PATH + 200, L"%ls %ls:\n%hs", what, path, err);
        MessageBoxW(NULL, t, L"sgb", MB_OK | MB_ICONWARNING);
    }
}

/* ---- rendering ---- */
static struct sgl gl;
static struct sgb_menu menu;

static void save_settings(void)
{
    FILE *f = _wfopen(ini_path, L"w");
    if (f) {
        sm_save(f, &rend.c);
        fclose(f);
    }
}

static void die(const wchar_t *m);

static void *getproc(const char *name)
{
    void *p = (void *)(intptr_t)wglGetProcAddress(name);
    if (p == NULL || p == (void *)1 || p == (void *)2 || p == (void *)3 || p == (void *)-1) {
        static HMODULE lib;
        if (!lib)
            lib = LoadLibraryW(L"opengl32.dll");
        p = lib ? (void *)(intptr_t)GetProcAddress(lib, name) : NULL;
    }
    return p;
}

static void gl_die(const char *what)
{
    wchar_t t[1200];
    swprintf(t, 1200, L"OpenGL problem: %hs", what);
    die(t);
}

static HDC gl_setup(void)
{
    HDC dc = GetDC(wnd);
    PIXELFORMATDESCRIPTOR pfd;
    memset(&pfd, 0, sizeof pfd);
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = ChoosePixelFormat(dc, &pfd);
    if (!pf || !SetPixelFormat(dc, pf, &pfd))
        gl_die("no OpenGL pixel format for the window");
    HGLRC ctx = wglCreateContext(dc);
    if (!ctx || !wglMakeCurrent(dc, ctx))
        gl_die("can't create an OpenGL context (is the graphics driver installed?)");
    if (!sgl_init(&gl, getproc))
        gl_die(gl.err);
    typedef BOOL(WINAPI * swap_fn)(int);
    swap_fn swap_interval = (swap_fn)getproc("wglSwapIntervalEXT");
    if (swap_interval)
        swap_interval(1); /* vsync: no tearing, and SwapBuffers paces us */
    return dc;
}

static DWORD WINAPI render_thread(LPVOID unused)
{
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    HDC dc = gl_setup();
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer)
        timer = CreateWaitableTimerW(NULL, FALSE, NULL);

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    const double period = 1.0 / cfg_fps;

    while (!quit) {
        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - prev.QuadPart) / freq.QuadPart);
        LARGE_INTEGER frame_start = now;
        prev = now;
        if (dt > 0.25f)
            dt = 0.25f; /* after a stall: don't jump */

        int keys[32], nk;
        EnterCriticalSection(&lock);
        nk = keyq_n;
        memcpy(keys, keyq, sizeof keys);
        keyq_n = 0;
        LeaveCriticalSection(&lock);
        static int dirty;
        for (int i = 0; i < nk; i++) {
            struct sgb_cfg c = rend.c;
            int f = sm_key(&menu, &c, keys[i]);
            if (f & SM_CHANGED) {
                sgb_config(&rend, &c);
                dirty = 1;
            }
            if ((f & SM_CLOSED) && dirty) {
                save_settings(); /* settings are saved when the menu closes */
                dirty = 0;
            }
        }

        uint8_t snap[2][63 * 3];
        EnterCriticalSection(&lock);
        memcpy(snap, leds, sizeof snap);
        LeaveCriticalSection(&lock);
        sgb_power(&rend, connected && has_data, dt);
        sgb_update(&rend, snap[0], snap[1], dt);

        RECT rc;
        GetClientRect(wnd, &rc);
        struct sm_view view;
        int shown = sm_make_view(&menu, &rend.c, &view);
        if (!sgl_render(&gl, &rend, dt, rc.right, rc.bottom, 0, shown ? &view : NULL))
            gl_die(gl.err);
        SwapBuffers(dc);

        QueryPerformanceCounter(&now);
        double spent = (double)(now.QuadPart - frame_start.QuadPart) / freq.QuadPart;
        double wait = (rend.off && !menu.open ? 0.05 : period) - spent; /* off: idle */
        if (wait > 0.0005) {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)(wait * 1e7);
            if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE))
                WaitForSingleObject(timer, 1000);
            else
                Sleep((DWORD)(wait * 1000));
        }
    }
    return 0;
}

/* ---- window ---- */
static void update_title(void)
{
    if (!cfg_window)
        return;
    wchar_t t[160];
    swprintf(t, 160, L"sgb  %ls  (Enter menu, Esc quit)",
             connected ? L"connected" : L"waiting for \\\\.\\pipe\\chuni_led ...");
    SetWindowTextW(wnd, t);
}

/* menu keys; held arrows repeat (after ~360 ms, then every ~80 ms at the 20 ms poll) */
static void poll_hotkeys(void)
{
    static const struct { int vk, key, repeat; } mk[] = {
        {VK_RETURN, SK_ENTER, 0}, {VK_RSHIFT, SK_BACK, 0}, {VK_UP, SK_UP, 1},
        {VK_DOWN, SK_DOWN, 1},    {VK_LEFT, SK_LEFT, 1},   {VK_RIGHT, SK_RIGHT, 1},
    };
    static int held[6];
    for (int i = 0; i < 6; i++) {
        int d = (GetAsyncKeyState(mk[i].vk) & 0x8000) != 0;
        if (!d) {
            held[i] = 0;
            continue;
        }
        held[i]++;
        if (held[i] == 1 || (mk[i].repeat && held[i] > 18 && (held[i] - 18) % 4 == 0))
            push_key(mk[i].key);
    }
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == HOTKEY_TIMER)
            poll_hotkeys();
        return 0;
    case WM_APP_TITLE:
        update_title();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        ValidateRect(h, NULL); /* the render thread repaints every frame */
        return 0;
    case WM_MOUSEACTIVATE:
        return cfg_window ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_LBUTTONDBLCLK:
        DestroyWindow(h);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(h);
        if (!cfg_hotkeys) { /* menu keys only while the window has focus */
            if (wp == VK_RETURN) push_key(SK_ENTER);
            else if (wp == VK_SHIFT && (GetKeyState(VK_RSHIFT) & 0x8000)) push_key(SK_BACK);
            else if (wp == VK_UP) push_key(SK_UP);
            else if (wp == VK_DOWN) push_key(SK_DOWN);
            else if (wp == VK_LEFT) push_key(SK_LEFT);
            else if (wp == VK_RIGHT) push_key(SK_RIGHT);
        }
        return 0;
    case WM_DESTROY:
        InterlockedExchange(&quit, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- monitors ---- */
#define MAXMON 16
static MONITORINFOEXW mons[MAXMON];
static int nmons;

static BOOL CALLBACK mon_cb(HMONITOR m, HDC dc, LPRECT r, LPARAM lp)
{
    (void)dc; (void)r; (void)lp;
    if (nmons < MAXMON) {
        mons[nmons].cbSize = sizeof(MONITORINFOEXW);
        GetMonitorInfoW(m, (MONITORINFO *)&mons[nmons]);
        nmons++;
    }
    return TRUE;
}

static void list_monitors(void)
{
    wchar_t s[2048];
    int o = swprintf(s, 2048, L"Monitors (use -monitor N):\n\n");
    for (int i = 0; i < nmons && o < 1900; i++) {
        RECT r = mons[i].rcMonitor;
        o += swprintf(s + o, 2048 - o, L"%d: %ls  %ldx%ld at %ld,%ld%ls\n", i + 1, mons[i].szDevice,
                      r.right - r.left, r.bottom - r.top, r.left, r.top,
                      (mons[i].dwFlags & MONITORINFOF_PRIMARY) ? L"  (primary)" : L"");
    }
    MessageBoxW(NULL, s, L"sgb", MB_OK);
}

static void die(const wchar_t *m)
{
    MessageBoxW(NULL, m, L"sgb", MB_OK | MB_ICONERROR);
    ExitProcess(1);
}

static const wchar_t help_text[] =
    L"Shows the CHUNITHM billboard LEDs from segatools (\\\\.\\pipe\\chuni_led, needs\n"
    L"[led] cabLedOutputPipe=1) on a Game Boy screen inside a Super Game Boy\n"
    L"border, through a CRT. The border is border.png next to sgb.exe if it's\n"
    L"there (256 pixels wide, or 512, 768, 1024, ...), else the built-in\n"
    L"SEGA CHUNITHM one. intro.png next to it is a boot animation (256x224\n"
    L"pictures stacked top to bottom), played if it ends on that border.\n"
    L"\n"
    L"WHERE\n"
    L"  (default)\tfullscreen on the first non-primary monitor\n"
    L"  -monitor N\tfullscreen on monitor N (-list shows them)\n"
    L"  -window\tnormal resizable window\n"
    L"\n"
    L"LOOK\n"
    L"  -color X\tgreen, gbc (default) or lcd (GBC screen colours)\n"
    L"  -noauto\tno auto exposure (default: dim scenes are lifted, up to 4x)\n"
    L"  -gain F\tbrightness (default 10)\n"
    L"  -par\t8:7 SNES pixel aspect (default: square pixels)\n"
    L"  -letterbox\tblack around the picture (default: -extend, the border's\n"
    L"\t\touter colour fills the screen)\n"
    L"  -noboot\tskip the boot animation\n"
    L"  -nocrt\tplain sharp pixels (default: CRT look)\n"
    L"  -res X\twhere the CRT runs: native, quarter (half width and height)\n"
    L"\t\tor lines (default: the SNES's 224 lines, one scanline each)\n"
    L"  -scan N  -bleed N  -ring N  -crawl N  -noise N  -persist N  -halo N\n"
    L"  -conv N\tCRT and composite effects, 0 = off .. 3 = high\n"
    L"  -interlace N  -lsize N (0 fine, 1 TV)  -bloom F\n"
    L"  -builtin\tthe built-in border even if there's a border.png\n"
    L"  -border FILE\tanother border picture\n"
    L"  -intro FILE\tanother boot animation\n"
    L"  -fps N\tframe rate (default 60)\n"
    L"\n"
    L"The screen stays off until the game sends its first LEDs, then it boots.\n"
    L"\n"
    L"MENU: Enter opens it, arrows move and change, Enter accepts, Right Shift\n"
    L"goes back. Settings are saved in sgb.ini next to sgb.exe\n"
    L"(options on the command line override them). The keys work even while\n"
    L"the game has focus; -nohotkeys turns that off.\n"
    L"\n"
    L"OTHER\n"
    L"  -test\tno game: an LED walks the LED order\n"
    L"  -help\tthis text\n"
    L"\n"
    L"Close the fullscreen view by double-clicking it.\n"
    L"In launch.bat:  start \"\" sgb.exe";

/* Double-clicked in Explorer (our parent is explorer.exe)? Then a plain start shows the help
 * first; from launch.bat / cmd it starts right away. If we can't tell, start right away. */
static int started_from_explorer(void)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;
    DWORD me = GetCurrentProcessId(), parent = 0;
    PROCESSENTRY32W e;
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e))
        if (e.th32ProcessID == me) {
            parent = e.th32ParentProcessID;
            break;
        }
    int res = 0;
    e.dwSize = sizeof e;
    if (parent)
        for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e))
            if (e.th32ProcessID == parent) {
                res = !_wcsicmp(e.szExeFile, L"explorer.exe");
                break;
            }
    CloseHandle(snap);
    return res;
}

static void parse_args(void)
{
    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc <= 1 && started_from_explorer()) {
        wchar_t t[sizeof help_text / sizeof help_text[0] + 64];
        swprintf(t, sizeof t / sizeof t[0], L"%ls\n\nStart with the default settings now?", help_text);
        if (MessageBoxW(NULL, t, L"sgb", MB_YESNO | MB_ICONINFORMATION) != IDYES)
            ExitProcess(0);
    }
    for (int i = 1; i < argc; i++) {
        const wchar_t *a = argv[i];
        const wchar_t *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!wcscmp(a, L"-help") || !wcscmp(a, L"--help") || !wcscmp(a, L"/?") || !wcscmp(a, L"-h")) {
            MessageBoxW(NULL, help_text, L"sgb", MB_OK | MB_ICONINFORMATION);
            ExitProcess(0);
        }
#define NEEDV() do { if (!v) die(L"Missing value for an option\n\n(-help lists the options)"); i++; } while (0)
        if (!wcscmp(a, L"-window")) cfg_window = 1;
        else if (!wcscmp(a, L"-test")) cfg_test = 1;
        else if (!wcscmp(a, L"-nohotkeys")) cfg_hotkeys = 0;
        else if (!wcscmp(a, L"-list")) { list_monitors(); ExitProcess(0); }
        else if (!wcscmp(a, L"-monitor")) { NEEDV(); cfg_monitor = _wtoi(v); }
        else if (!wcscmp(a, L"-border")) {
            NEEDV();
            if (!GetFullPathNameW(v, MAX_PATH, border_path, NULL))
                die(L"bad -border path");
            border_given = 1;
        } else if (!wcscmp(a, L"-intro")) {
            NEEDV();
            if (!GetFullPathNameW(v, MAX_PATH, intro_path, NULL))
                die(L"bad -intro path");
            intro_given = 1;
        } else if (!wcscmp(a, L"-fps")) {
            NEEDV();
            cfg_fps = _wtoi(v);
            if (cfg_fps < 1 || cfg_fps > 240)
                die(L"-fps must be 1..240");
        } else {
            char a8[64], v8[256];
            WideCharToMultiByte(CP_UTF8, 0, a, -1, a8, sizeof a8, NULL, NULL);
            if (v)
                WideCharToMultiByte(CP_UTF8, 0, v, -1, v8, sizeof v8, NULL, NULL);
            int used = sgb_parse_opt(&sc, a8, v ? v8 : NULL);
            if (used < 0) {
                wchar_t t[256];
                swprintf(t, 256, L"Missing or bad value for %ls\n\n(-help lists the options)", a);
                die(t);
            }
            if (used == 0) {
                wchar_t t[sizeof help_text / sizeof help_text[0] + 128];
                swprintf(t, sizeof t / sizeof t[0], L"Unknown option: %ls\n\n%ls", a, help_text);
                die(t);
            }
            i += used - 1;
        }
#undef NEEDV
    }
    LocalFree(argv);
    if (!sgb_grid_ok(&sc.grid))
        die(L"grid doesn't fit the board LED counts (board 0: 53, board 1: 63)");
}

/* path of a file next to the exe */
static void beside_exe(wchar_t *out, const wchar_t *name)
{
    DWORD n = GetModuleFileNameW(NULL, out, MAX_PATH);
    wchar_t *slash = n ? wcsrchr(out, L'\\') : NULL;
    if (slash && (size_t)(slash - out) + wcslen(name) + 2 < MAX_PATH)
        wcscpy(slash + 1, name);
    else
        wcscpy(out, name);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)prev; (void)cmd; (void)show;
    SetProcessDPIAware();
    /* chusan always wins: everything here runs below normal, except the pipe reader */
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    EnumDisplayMonitors(NULL, NULL, mon_cb, 0);
    sc = sgb_defaults;
    beside_exe(ini_path, L"sgb.ini");
    beside_exe(border_path, L"border.png");
    beside_exe(intro_path, L"intro.png");
    { /* saved settings first, so the command line overrides them */
        FILE *f = _wfopen(ini_path, L"r");
        if (f) {
            sm_load(f, &sc);
            fclose(f);
        }
    }
    parse_args();
    InitializeCriticalSection(&lock);
    sgb_init(&rend, &sc);
    load_picture(border_path, border_given, L"Border picture", 0);
    load_picture(intro_path, intro_given, L"Boot animation", 1);
    rend.off = 1; /* until the game sends its first LEDs */

    RECT r = {100, 100, 100 + 1024, 100 + 896};
    if (!cfg_window) {
        int pick = -1;
        if (cfg_monitor >= 1 && cfg_monitor <= nmons)
            pick = cfg_monitor - 1;
        else if (cfg_monitor)
            die(L"no such monitor (try -list)");
        else
            for (int i = 0; i < nmons; i++)
                if (!(mons[i].dwFlags & MONITORINFOF_PRIMARY)) { pick = i; break; }
        if (pick < 0)
            cfg_window = 1; /* single monitor: don't cover the game */
        else
            r = mons[pick].rcMonitor;
    }

    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_DBLCLKS | CS_OWNDC; /* own DC: OpenGL keeps using it */
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"chunivirtbilb_sgb";
    RegisterClassW(&wc);

    if (cfg_window) {
        RECT wr = r;
        AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
        wnd = CreateWindowExW(0, wc.lpszClassName, L"sgb", WS_OVERLAPPEDWINDOW, r.left, r.top,
                              wr.right - wr.left, wr.bottom - wr.top, NULL, NULL, inst, NULL);
        if (!wnd)
            die(L"CreateWindow failed");
        update_title();
        ShowWindow(wnd, SW_SHOWNORMAL);
    } else {
        wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"sgb", WS_POPUP,
                              r.left, r.top, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
        if (!wnd)
            die(L"CreateWindow failed");
        ShowWindow(wnd, SW_SHOWNOACTIVATE);
    }

    CreateThread(NULL, 0, cfg_test ? test_thread : pipe_thread, NULL, 0, NULL);
    CreateThread(NULL, 0, render_thread, NULL, 0, NULL);
    if (cfg_hotkeys)
        SetTimer(wnd, HOTKEY_TIMER, 20, NULL);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    ExitProcess(0);
}
