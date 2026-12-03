/* The Windows side of the viewers, shared by every exe: reads \\.\pipe\chuni_led from
 * segatools' stock chuniio ([led] cabLedOutputPipe=1), picks the monitor and opens the window
 * (fullscreen never takes focus, so it can't knock the game out of fullscreen), polls the
 * keys from anywhere, parses the command line, loads / saves the ini next to the exe and runs
 * the OpenGL render thread with frame pacing and vsync; front_read_picture loads PNGs with
 * GDI+ (link -lgdiplus). What is drawn comes from a struct front_app.
 *
 * Threads: the UI thread only handles window messages and polls the keys (every 20 ms) into
 * a queue. The render thread owns OpenGL and all the settings: it takes the keys, the latest
 * LEDs and the pipe state, and draws. The pipe reader is the only time-critical thread: it
 * just drains and decodes, so segatools' pipe writer (which holds its LED mutex while
 * writing) never waits on us. The whole process runs at below-normal priority, the render
 * thread below that: chusan always wins.
 *
 * Keys work everywhere, also while the game has focus: they're polled with GetAsyncKeyState
 * (like segatools reads its own keys), so nothing is intercepted and they still reach every
 * app. -nohotkeys turns that off; then they only work while the window has focus.
 *   Enter / Right Shift / arrows   menu keys (FK_ENTER ...), held arrows repeat
 *   0 .. 9 (top row or numpad)     passed on as characters
 * In -window mode, typed characters are passed on too (live tuning keys).
 *
 * Include it once, from the exe's single source file, then call front_main. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "decode.h"
#include "render.h" /* struct render_cfg: the LED grid (for -test) */

#define FRONT_PIPE L"\\\\.\\pipe\\chuni_led"
#define FRONT_WM_TITLE (WM_APP + 1)
#define FRONT_HOTKEY_TIMER 1
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

/* menu keys; everything below 0x100 is a character */
enum { FK_ENTER = 0x101, FK_BACK, FK_UP, FK_DOWN, FK_LEFT, FK_RIGHT };
/* front_app.frame results */
enum { FF_IDLE = 1,   /* nothing moving (black screen, unchanged picture): wait for new LEDs */
       FF_NOSWAP = 2  /* nothing was drawn: keep the picture on screen */ };

struct front_app {
    const wchar_t *name;  /* window and message box title; the ini is NAME.ini next to the exe */
    /* -help [TOPIC] (NULL = the general one), and a plain start from Explorer */
    const wchar_t *(*help)(const char *topic);
    void (*win_size)(int *w, int *h); /* -window client size (after the options) */
    /* one command-line option (UTF-8): args used (1 flag, 2 with value), 0 = not ours,
     * -1 = bad or missing value */
    int (*parse_opt)(const char *a, const char *v);
    const char *(*check)(void);        /* after the options: NULL, or what's wrong */
    const struct render_cfg *(*grid)(void); /* the LED wiring (for -test) */
    void (*load_ini)(FILE *f);         /* before the options, so they override it (NULL: no ini yet) */
    void (*save_ini)(FILE *f);
    void (*start)(void);               /* after the options, before the window opens */
    /* the render thread, with the OpenGL context current: */
    const char *(*gl_init)(void *(*getproc)(const char *)); /* NULL, or what's wrong */
    int (*key)(int k);                 /* returns 1 if the settings should be saved now */
    /* every frame: the latest LEDs (board 0 / 1), the pipe, seconds since the start and since
     * the last frame, the window size. Draws into framebuffer 0. FF_ flags, or -1 on error. */
    int (*frame)(const uint8_t *b0, const uint8_t *b1, int connected, int has_data, float t, float dt,
                 int W, int H);
    const char *(*error)(void);        /* after gl_init / frame failed */
    void (*title)(char *buf, size_t n, int connected); /* -window title (UTF-8) */
};

static const struct front_app *fa;

/* ---- config ---- */
static int f_monitor, f_window, f_test, f_hotkeys = 1, f_fps = 60;
static char f_udp[256];
static wchar_t f_ini[MAX_PATH];

/* ---- shared state ---- */
static CRITICAL_SECTION f_lock;
static uint8_t f_leds[2][63 * 3];
static volatile LONG f_connected, f_has_data, f_quit;
static HANDLE f_data_event; /* set when the LEDs change */
static HWND f_wnd;
static wchar_t f_title[300];
static int f_keyq[64], f_keyq_n;
static SOCKET f_udp_sock = INVALID_SOCKET;
static struct sockaddr_storage f_udp_addr;
static int f_udp_addrlen;

static void f_die(const wchar_t *m)
{
    MessageBoxW(NULL, m, fa->name, MB_OK | MB_ICONERROR);
    ExitProcess(1);
}

static void f_push_key(int k)
{
    EnterCriticalSection(&f_lock);
    if (f_keyq_n < 64)
        f_keyq[f_keyq_n++] = k;
    LeaveCriticalSection(&f_lock);
}

/* path of a file next to the exe */
static void front_beside_exe(wchar_t *out, const wchar_t *name)
{
    DWORD n = GetModuleFileNameW(NULL, out, MAX_PATH);
    wchar_t *slash = n ? wcsrchr(out, L'\\') : NULL;
    if (slash && (size_t)(slash - out) + wcslen(name) + 2 < MAX_PATH)
        wcscpy(slash + 1, name);
    else
        wcscpy(out, name);
}

/* ---- pictures ----
 * GDI+ flat API, just what loading a picture needs (gdiplus.dll ships with Windows) */
typedef struct { UINT32 GdiplusVersion; void *DebugEventCallback; BOOL SuppressBackgroundThread, SuppressExternalCodecs; } gdip_input;
int WINAPI GdiplusStartup(ULONG_PTR *token, const gdip_input *input, void *output);
void WINAPI GdiplusShutdown(ULONG_PTR token);
int WINAPI GdipCreateBitmapFromFile(const WCHAR *file, void **bitmap);
int WINAPI GdipGetImageWidth(void *image, UINT *w);
int WINAPI GdipGetImageHeight(void *image, UINT *h);
int WINAPI GdipBitmapGetPixel(void *bitmap, INT x, INT y, DWORD *argb);
int WINAPI GdipDisposeImage(void *image);
typedef struct { UINT Width, Height; INT Stride; INT PixelFormat; void *Scan0; UINT_PTR Reserved; } gdip_data;
typedef struct { INT X, Y, Width, Height; } gdip_rect;
int WINAPI GdipBitmapLockBits(void *bitmap, const gdip_rect *rect, UINT flags, INT format, gdip_data *data);
int WINAPI GdipBitmapUnlockBits(void *bitmap, gdip_data *data);
#define GDIP_LOCK_READ 1
#define GDIP_32BPP_ARGB 0x26200A

/* Reads a picture file (PNG, BMP, GIF, JPEG) as 0xAARRGGBB, top-down; NULL with *err set. */
static inline uint32_t *front_read_picture(const wchar_t *path, int *ow, int *oh, const char **err)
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

/* ---- the pipe ---- */

static void f_commit_frame(int board, const uint8_t *rgb)
{
    if (f_udp_sock != INVALID_SOCKET) {
        uint8_t pkt[1 + 63 * 3];
        pkt[0] = (uint8_t)board;
        memcpy(pkt + 1, rgb, led_board_bytes[board]);
        sendto(f_udp_sock, (const char *)pkt, 1 + led_board_bytes[board], 0, (struct sockaddr *)&f_udp_addr,
               f_udp_addrlen);
    }
    if (board > 1)
        return; /* the slider */
    EnterCriticalSection(&f_lock);
    int changed = memcmp(f_leds[board], rgb, led_board_bytes[board]) != 0;
    if (changed)
        memcpy(f_leds[board], rgb, led_board_bytes[board]);
    LeaveCriticalSection(&f_lock);
    if (!f_has_data) /* the first frame that isn't all dark turns the screen on */
        for (int i = 0; i < led_board_bytes[board]; i++)
            if (rgb[i]) {
                InterlockedExchange(&f_has_data, 1);
                break;
            }
    if (changed)
        SetEvent(f_data_event);
}

static struct led_decoder f_dec = {.cb = f_commit_frame};

static DWORD WINAPI f_pipe_thread(LPVOID unused)
{
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (;;) {
        HANDLE h = CreateFileW(FRONT_PIPE, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_PIPE_BUSY)
                WaitNamedPipeW(FRONT_PIPE, 1000);
            else
                Sleep(500);
            continue;
        }
        InterlockedExchange(&f_connected, 1);
        f_dec.state = 0;

        uint8_t buf[4096];
        DWORD n;
        while (ReadFile(h, buf, sizeof buf, &n, NULL) && n > 0)
            for (DWORD i = 0; i < n; i++)
                led_decode_byte(&f_dec, buf[i]);

        CloseHandle(h);
        InterlockedExchange(&f_connected, 0);
        InterlockedExchange(&f_has_data, 0);
        EnterCriticalSection(&f_lock);
        memset(f_leds, 0, sizeof f_leds);
        LeaveCriticalSection(&f_lock);
        SetEvent(f_data_event);
        Sleep(200);
    }
    return 0;
}

/* -test: black for 3 s (the game "loading"), then one bright LED walks the data order (board 0
 * then 1) with a fading trail, at about the game's levels (white is ~23) */
static DWORD WINAPI f_test_thread(LPVOID unused)
{
    (void)unused;
    const struct render_cfg *g = fa->grid();
    int n0 = g->rows * g->lcols, n1 = g->rows * g->rcols, total = n0 + n1;
    InterlockedExchange(&f_connected, 1);
    Sleep(3000);
    for (int t = 0;; t = (t + 1) % total) {
        uint8_t b[2][63 * 3];
        memset(b, 0, sizeof b);
        for (int k = 0; k < 8; k++) {
            int i = t - k;
            if (i < 0)
                i += total;
            int bd = i < n0 ? 0 : 1, idx = i < n0 ? i : i - n0;
            uint8_t v = (uint8_t)(64 >> k);
            b[bd][idx * 3 + 0] = k == 0 ? 40 : (bd == 0 ? v : v / 4);
            b[bd][idx * 3 + 1] = k == 0 ? 40 : v / 3;
            b[bd][idx * 3 + 2] = k == 0 ? 40 : (bd == 0 ? v / 4 : v);
        }
        f_commit_frame(0, b[0]);
        f_commit_frame(1, b[1]);
        Sleep(60);
    }
    return 0;
}

static void f_setup_udp(void)
{
    char host[256];
    snprintf(host, sizeof host, "%s", f_udp);
    char *colon = strrchr(host, ':');
    if (!colon)
        f_die(L"-udp needs HOST:PORT");
    *colon = 0;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        f_die(L"WSAStartup failed");
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, colon + 1, &hints, &res) != 0 || !res)
        f_die(L"-udp: can't resolve host");
    f_udp_sock = socket(res->ai_family, SOCK_DGRAM, IPPROTO_UDP);
    memcpy(&f_udp_addr, res->ai_addr, res->ai_addrlen);
    f_udp_addrlen = (int)res->ai_addrlen;
    freeaddrinfo(res);
    if (f_udp_sock == INVALID_SOCKET)
        f_die(L"-udp: socket failed");
}

/* ---- settings ---- */

static void f_save(void)
{
    FILE *f = _wfopen(f_ini, L"w");
    if (f) {
        fa->save_ini(f);
        fclose(f);
    }
}

/* ---- rendering ---- */

static void *f_getproc(const char *name)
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

static void f_gl_die(const char *what)
{
    wchar_t t[1200];
    swprintf(t, 1200, L"OpenGL problem: %hs", what ? what : "unknown");
    f_die(t);
}

static HDC f_gl_setup(void)
{
    HDC dc = GetDC(f_wnd);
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
        f_gl_die("no OpenGL pixel format for the window");
    HGLRC ctx = wglCreateContext(dc);
    if (!ctx || !wglMakeCurrent(dc, ctx))
        f_gl_die("can't create an OpenGL context (is the graphics driver installed?)");
    const char *err = fa->gl_init(f_getproc);
    if (err)
        f_gl_die(err);
    typedef BOOL(WINAPI * swap_fn)(int);
    swap_fn swap_interval = (swap_fn)f_getproc("wglSwapIntervalEXT");
    if (swap_interval)
        swap_interval(1); /* vsync: no tearing, and SwapBuffers paces us */
    return dc;
}

static void f_update_title(int connected)
{
    if (!f_window || !fa->title)
        return;
    char t[300];
    fa->title(t, sizeof t, connected);
    EnterCriticalSection(&f_lock);
    MultiByteToWideChar(CP_UTF8, 0, t, -1, f_title, 300);
    LeaveCriticalSection(&f_lock);
    PostMessageW(f_wnd, FRONT_WM_TITLE, 0, 0);
}

static DWORD WINAPI f_render_thread(LPVOID unused)
{
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    HDC dc = f_gl_setup();
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer)
        timer = CreateWaitableTimerW(NULL, FALSE, NULL);

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    const double period = 1.0 / f_fps;
    float t = 0;
    int shown_conn = -1;

    while (!f_quit) {
        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - prev.QuadPart) / freq.QuadPart);
        LARGE_INTEGER frame_start = now;
        prev = now;
        if (dt > 0.25f)
            dt = 0.25f; /* after a stall: don't jump */
        t += dt;

        int keys[64], nk;
        EnterCriticalSection(&f_lock);
        nk = f_keyq_n;
        memcpy(keys, f_keyq, sizeof keys);
        f_keyq_n = 0;
        LeaveCriticalSection(&f_lock);
        int save = 0;
        for (int i = 0; i < nk; i++)
            save |= fa->key(keys[i]);
        if (save)
            f_save();
        int conn = f_connected != 0;
        if (nk || conn != shown_conn) {
            f_update_title(conn);
            shown_conn = conn;
        }

        uint8_t snap[2][63 * 3];
        EnterCriticalSection(&f_lock);
        memcpy(snap, f_leds, sizeof snap);
        LeaveCriticalSection(&f_lock);
        RECT rc;
        GetClientRect(f_wnd, &rc);
        int fl = fa->frame(snap[0], snap[1], conn, f_has_data != 0, t, dt, rc.right, rc.bottom);
        if (fl < 0)
            f_gl_die(fa->error());
        if (!(fl & FF_NOSWAP))
            SwapBuffers(dc);

        QueryPerformanceCounter(&now);
        double spent = (double)(now.QuadPart - frame_start.QuadPart) / freq.QuadPart;
        if (fl & FF_IDLE) { /* nothing moving: poll slowly, or right away when the LEDs change */
            double wait = 0.05 - spent;
            WaitForSingleObject(f_data_event, wait > 0.001 ? (DWORD)(wait * 1000) : 1);
            continue;
        }
        double wait = period - spent;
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

static void f_poll_hotkeys(void)
{
    static int digit_down[10];
    for (int i = 0; i < 10; i++) {
        int d = ((GetAsyncKeyState('0' + i) | GetAsyncKeyState(VK_NUMPAD0 + i)) & 0x8000) != 0;
        if (d && !digit_down[i])
            f_push_key('0' + i);
        digit_down[i] = d;
    }
    /* menu keys; held arrows repeat (after ~360 ms, then every ~80 ms at the 20 ms poll) */
    static const struct { int vk, key, repeat; } mk[] = {
        {VK_RETURN, FK_ENTER, 0}, {VK_RSHIFT, FK_BACK, 0}, {VK_UP, FK_UP, 1},
        {VK_DOWN, FK_DOWN, 1},    {VK_LEFT, FK_LEFT, 1},   {VK_RIGHT, FK_RIGHT, 1},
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
            f_push_key(mk[i].key);
    }
}

static LRESULT CALLBACK f_wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == FRONT_HOTKEY_TIMER)
            f_poll_hotkeys();
        return 0;
    case FRONT_WM_TITLE: {
        wchar_t t[300];
        EnterCriticalSection(&f_lock);
        wcscpy(t, f_title);
        LeaveCriticalSection(&f_lock);
        SetWindowTextW(h, t);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        ValidateRect(h, NULL); /* the render thread draws */
        return 0;
    case WM_MOUSEACTIVATE:
        return f_window ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_LBUTTONDBLCLK:
        DestroyWindow(h);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(h);
        if (!f_hotkeys) { /* menu keys only while the window has focus */
            if (wp == VK_RETURN) f_push_key(FK_ENTER);
            else if (wp == VK_SHIFT && (GetKeyState(VK_RSHIFT) & 0x8000)) f_push_key(FK_BACK);
            else if (wp == VK_UP) f_push_key(FK_UP);
            else if (wp == VK_DOWN) f_push_key(FK_DOWN);
            else if (wp == VK_LEFT) f_push_key(FK_LEFT);
            else if (wp == VK_RIGHT) f_push_key(FK_RIGHT);
        }
        return 0;
    case WM_CHAR:
        if (f_hotkeys && wp >= '0' && wp <= '9')
            return 0; /* already seen by the poller */
        if (wp >= 32 && wp < 127)
            f_push_key((int)wp);
        return 0;
    case WM_DESTROY:
        InterlockedExchange(&f_quit, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- monitors ---- */
#define FRONT_MAXMON 16
static MONITORINFOEXW f_mons[FRONT_MAXMON];
static int f_nmons;

static BOOL CALLBACK f_mon_cb(HMONITOR m, HDC dc, LPRECT r, LPARAM lp)
{
    (void)dc; (void)r; (void)lp;
    if (f_nmons < FRONT_MAXMON) {
        f_mons[f_nmons].cbSize = sizeof(MONITORINFOEXW);
        GetMonitorInfoW(m, (MONITORINFO *)&f_mons[f_nmons]);
        f_nmons++;
    }
    return TRUE;
}

static void f_list_monitors(void)
{
    wchar_t s[2048];
    int o = swprintf(s, 2048, L"Monitors (use -monitor N):\n\n");
    for (int i = 0; i < f_nmons && o < 1900; i++) {
        RECT r = f_mons[i].rcMonitor;
        o += swprintf(s + o, 2048 - o, L"%d: %ls  %ldx%ld at %ld,%ld%ls\n", i + 1, f_mons[i].szDevice,
                      r.right - r.left, r.bottom - r.top, r.left, r.top,
                      (f_mons[i].dwFlags & MONITORINFOF_PRIMARY) ? L"  (primary)" : L"");
    }
    MessageBoxW(NULL, s, fa->name, MB_OK);
}

/* ---- command line ---- */

/* Double-clicked in Explorer (our parent is explorer.exe)? Then a plain start shows the help
 * first; from launch.bat / cmd it starts right away. If we can't tell, start right away. */
static int f_started_from_explorer(void)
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

static void f_parse_args(void)
{
    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const wchar_t *help = fa->help(NULL);
    size_t hn = wcslen(help) + 256;
    wchar_t *t = (wchar_t *)malloc(hn * sizeof(wchar_t));
    if (!t)
        f_die(L"out of memory");
    if (argc <= 1 && f_started_from_explorer()) {
        swprintf(t, hn, L"%ls\n\nStart with the default settings now?", help);
        if (MessageBoxW(NULL, t, fa->name, MB_YESNO | MB_ICONINFORMATION) != IDYES)
            ExitProcess(0);
    }
    for (int i = 1; i < argc; i++) {
        const wchar_t *a = argv[i];
        const wchar_t *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!wcscmp(a, L"-help") || !wcscmp(a, L"--help") || !wcscmp(a, L"/?") || !wcscmp(a, L"-h")) {
            char topic[64] = "";
            if (v && v[0] != L'-')
                WideCharToMultiByte(CP_UTF8, 0, v, -1, topic, sizeof topic, NULL, NULL);
            MessageBoxW(NULL, fa->help(topic[0] ? topic : NULL), fa->name, MB_OK | MB_ICONINFORMATION);
            ExitProcess(0);
        }
#define F_NEEDV() do { if (!v) f_die(L"Missing value for an option\n\n(-help lists the options)"); i++; } while (0)
        if (!wcscmp(a, L"-window")) f_window = 1;
        else if (!wcscmp(a, L"-test")) f_test = 1;
        else if (!wcscmp(a, L"-nohotkeys")) f_hotkeys = 0;
        else if (!wcscmp(a, L"-list")) { f_list_monitors(); ExitProcess(0); }
        else if (!wcscmp(a, L"-monitor")) { F_NEEDV(); f_monitor = _wtoi(v); }
        else if (!wcscmp(a, L"-udp")) { F_NEEDV(); WideCharToMultiByte(CP_UTF8, 0, v, -1, f_udp, sizeof f_udp, NULL, NULL); }
        else if (!wcscmp(a, L"-fps")) {
            F_NEEDV();
            f_fps = _wtoi(v);
            if (f_fps < 1 || f_fps > 240)
                f_die(L"-fps must be 1..240");
        } else {
            char a8[64], v8[MAX_PATH * 3];
            WideCharToMultiByte(CP_UTF8, 0, a, -1, a8, sizeof a8, NULL, NULL);
            if (v)
                WideCharToMultiByte(CP_UTF8, 0, v, -1, v8, sizeof v8, NULL, NULL);
            int used = fa->parse_opt(a8, v ? v8 : NULL);
            if (used < 0) {
                swprintf(t, hn, L"Missing or bad value for %ls\n\n(-help lists the options)", a);
                f_die(t);
            }
            if (used == 0) {
                swprintf(t, hn, L"Unknown option: %ls\n\n%ls", a, help);
                f_die(t);
            }
            i += used - 1;
        }
#undef F_NEEDV
    }
    LocalFree(argv);
    const char *err = fa->check ? fa->check() : NULL;
    if (err) {
        swprintf(t, hn, L"%hs", err);
        f_die(t);
    }
    free(t);
}

/* ---- main ---- */

static int front_main(HINSTANCE inst, const struct front_app *app)
{
    fa = app;
    SetProcessDPIAware();
    /* chusan always wins: everything here runs below normal, except the pipe reader */
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    EnumDisplayMonitors(NULL, NULL, f_mon_cb, 0);
    InitializeCriticalSection(&f_lock);
    f_data_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    { /* saved settings first, so the command line overrides them */
        wchar_t name[64];
        swprintf(name, 64, L"%ls.ini", fa->name);
        front_beside_exe(f_ini, name);
        FILE *f = _wfopen(f_ini, L"r");
        fa->load_ini(f);
        if (f)
            fclose(f);
    }
    f_parse_args();
    if (f_udp[0])
        f_setup_udp();
    fa->start();

    int ww, wh;
    fa->win_size(&ww, &wh);
    RECT r = {100, 100, 100 + ww, 100 + wh};
    if (!f_window) {
        int pick = -1;
        if (f_monitor >= 1 && f_monitor <= f_nmons)
            pick = f_monitor - 1;
        else if (f_monitor)
            f_die(L"no such monitor (try -list)");
        else
            for (int i = 0; i < f_nmons; i++)
                if (!(f_mons[i].dwFlags & MONITORINFOF_PRIMARY)) {
                    pick = i;
                    break;
                }
        if (pick < 0)
            f_window = 1; /* single monitor: don't cover the game */
        else
            r = f_mons[pick].rcMonitor;
    }

    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_DBLCLKS | CS_OWNDC; /* own DC: OpenGL keeps using it */
    wc.lpfnWndProc = f_wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"chunivirtbilb";
    RegisterClassW(&wc);

    if (f_window) {
        RECT wr = r;
        AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
        f_wnd = CreateWindowExW(0, wc.lpszClassName, fa->name, WS_OVERLAPPEDWINDOW, r.left, r.top,
                                wr.right - wr.left, wr.bottom - wr.top, NULL, NULL, inst, NULL);
        if (!f_wnd)
            f_die(L"CreateWindow failed");
        f_update_title(0);
        ShowWindow(f_wnd, SW_SHOWNORMAL);
    } else {
        f_wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, fa->name, WS_POPUP,
                                r.left, r.top, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
        if (!f_wnd)
            f_die(L"CreateWindow failed");
        ShowWindow(f_wnd, SW_SHOWNOACTIVATE);
    }

    CreateThread(NULL, 0, f_test ? f_test_thread : f_pipe_thread, NULL, 0, NULL);
    CreateThread(NULL, 0, f_render_thread, NULL, 0, NULL);
    if (f_hotkeys)
        SetTimer(f_wnd, FRONT_HOTKEY_TIMER, 20, NULL);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    ExitProcess(0);
}
