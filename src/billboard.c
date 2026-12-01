/* billboard.exe - shows the CHUNITHM (chusan) cabinet billboard LEDs on a screen.
 *
 * Reads \\.\pipe\chuni_led from segatools' stock chuniio ([led] cabLedOutputPipe=1),
 * decodes the 0xE0-framed / 0xD0-escaped packets and draws boards 0 and 1 as a grid.
 *
 *   billboard [options]
 *     -monitor N     fullscreen on monitor N (1-based, see -list); default: first
 *                    non-primary monitor, or a normal window if there is only one
 *     -window        normal resizable window instead of fullscreen
 *     -list          show the monitors and exit
 *     -test          no pipe: animated chase through the LED order (checks the mapping)
 *     -udp HOST:PORT also send every decoded frame as a UDP datagram [board, rgb...]
 *     -rows N        LEDs per column (default 10)
 *     -lcols N       columns on board 0 / left half (default 5)
 *     -rcols N       columns on board 1 / right half (default 6)
 *     -lstart top|bottom   where board 0's first column starts (default top)
 *     -rstart top|bottom   where board 1's first column starts (default bottom)
 *     -lmirror / -rmirror  board's first column is its rightmost instead of leftmost
 *   look (see src/render.h; all shared with the Mac preview and render_rec):
 *     -preset NAME   billboard (default: 9:16, tall pills, like the real cab), square (1:1),
 *                    fill (whole screen); add -flat for flat gapless cells, e.g. square-flat.
 *                    Options after -preset adjust it further.
 *     -aspect W:H    panel shape, letterboxed (default 9:16 from the billboard preset);
 *                    -aspect fill stretches to the whole screen
 *     -gain F        brightness: LED values are linear light times F (default 10; the game's
 *                    white is only ~23/255 per channel, colours peak ~60-77; LEDs that
 *                    overflow are scaled down as a whole so they keep their hue)
 *     -glow F        glow strength around each LED, 0 = off (default 0.35)
 *     -tsize F       tile size as a fraction of the cell, 1 = touching (default 0.8)
 *     -taspect W:H   tile shape (width:height, default 0.3); "cell" follows the grid cell
 *     -round F       tile corner rounding, 0 = sharp .. 1 = fully round (default 1)
 *     -dots / -squares   round dots (-dot F = size) / flat gapless cells instead of tiles
 *     -raw           bytes straight to the screen (no gain, no sRGB encode)
 *
 * Preset keys work everywhere, also while the game has focus: 7 8 9 = billboard / square /
 * fill, 0 = flat on/off (top row or numpad). They are polled with GetAsyncKeyState, like
 * segatools reads its own keys, so nothing is intercepted: the keys still reach every app.
 * -nohotkeys turns that off.
 *
 * In -window mode the look can be tuned live (the title bar shows the settings as
 * options to copy into a shortcut):
 *     7 8 9 preset (billboard square fill) | 0 flat on/off |
 *     a aspect | + - gain | g glow | s shape | [ ] tile size | , . tile narrower/wider |
 *     \ tile aspect = cell | o rounding | d dot size | r raw
 *
 * Fullscreen mode never takes focus (so it can't knock the game out of fullscreen).
 * Performance: the process runs at below-normal priority; only the pipe reader thread is
 * time-critical (it just drains and decodes, so segatools never waits on us). Frames are
 * only rendered when they change, and only the panel area is drawn.
 * Close it with a double-click on it, or Esc when it has focus.
 */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "decode.h"
#include "render.h"

#define PIPE_NAME L"\\\\.\\pipe\\chuni_led"
#define WM_APP_FRAME (WM_APP + 1)
#define NBOARDS LED_NBOARDS
#define board_bytes led_board_bytes

/* ---- config ---- */
static struct render_cfg rc;
static int cfg_monitor = 0, cfg_window = 0, cfg_test = 0, cfg_hotkeys = 1;
#define HOTKEY_TIMER 1
static char cfg_udp[256];

/* ---- shared state (reader thread -> UI thread) ---- */
static CRITICAL_SECTION lock;
static uint8_t leds[NBOARDS][63 * 3];
static volatile LONG connected;
static volatile LONG paint_pending;
static volatile LONG frames;
static HWND wnd;

static SOCKET udp_sock = INVALID_SOCKET;
static struct sockaddr_storage udp_addr;
static int udp_addrlen;

static void request_paint(void)
{
    if (wnd && InterlockedExchange(&paint_pending, 1) == 0)
        PostMessageW(wnd, WM_APP_FRAME, 0, 0);
}

static void commit_frame(int board, const uint8_t *rgb)
{
    EnterCriticalSection(&lock);
    memcpy(leds[board], rgb, board_bytes[board]);
    LeaveCriticalSection(&lock);
    InterlockedIncrement(&frames);

    if (udp_sock != INVALID_SOCKET) {
        uint8_t pkt[1 + 63 * 3];
        pkt[0] = (uint8_t)board;
        memcpy(pkt + 1, rgb, board_bytes[board]);
        sendto(udp_sock, (const char *)pkt, 1 + board_bytes[board], 0,
               (struct sockaddr *)&udp_addr, udp_addrlen);
    }
    if (board < 2)
        request_paint();
}

static struct led_decoder dec = {.cb = commit_frame};

/* The reader only drains and decodes: segatools' pipe thread holds its LED mutex while it
 * writes into a ~400 byte pipe buffer, and the game's LED path waits on that mutex, so
 * this thread runs at time-critical priority (it uses microseconds per frame) and never
 * waits for the UI. */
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
        request_paint();
        dec.state = 0;

        uint8_t buf[4096];
        DWORD n;
        while (ReadFile(h, buf, sizeof buf, &n, NULL) && n > 0)
            for (DWORD i = 0; i < n; i++)
                led_decode_byte(&dec, buf[i]);

        CloseHandle(h);
        InterlockedExchange(&connected, 0);
        request_paint();
        Sleep(200);
    }
    return 0;
}

/* -test: one bright LED walks the data order (board 0 then 1) with a fading trail */
static DWORD WINAPI test_thread(LPVOID unused)
{
    (void)unused;
    int n0 = rc.rows * rc.lcols, n1 = rc.rows * rc.rcols, total = n0 + n1;
    InterlockedExchange(&connected, 1);
    for (int t = 0;; t = (t + 1) % total) {
        uint8_t b[2][63 * 3];
        memset(b, 0, sizeof b);
        for (int k = 0; k < 8; k++) {
            int i = t - k;
            if (i < 0)
                i += total;
            int bd = i < n0 ? 0 : 1, idx = i < n0 ? i : i - n0;
            uint8_t v = (uint8_t)(255 >> k);
            /* board 0 = warm, board 1 = cool, head is white */
            b[bd][idx * 3 + 0] = k == 0 ? 255 : (bd == 0 ? v : v / 4);
            b[bd][idx * 3 + 1] = k == 0 ? 255 : v / 3;
            b[bd][idx * 3 + 2] = k == 0 ? 255 : (bd == 0 ? v / 4 : v);
        }
        commit_frame(0, b[0]);
        commit_frame(1, b[1]);
        Sleep(60);
    }
    return 0;
}

/* ---- drawing ----
 * Frames are rendered into a DIB section on the UI thread when they arrive (WM_APP_FRAME),
 * only if they changed, and only the panel rect is invalidated; WM_PAINT just blits the
 * invalidated part. */
static struct renderer rend;
static HDC dib_dc;
static HBITMAP dib_bmp;
static HGDIOBJ dib_old;
static uint32_t *dib_px;
static int dib_w, dib_h;
static LONG shown_connected = -1;

static void dib_resize(HWND h)
{
    RECT rcl;
    GetClientRect(h, &rcl);
    int w = rcl.right > 0 ? rcl.right : 1, ht = rcl.bottom > 0 ? rcl.bottom : 1;
    if (dib_bmp && w == dib_w && ht == dib_h)
        return;
    if (dib_bmp) {
        SelectObject(dib_dc, dib_old);
        DeleteObject(dib_bmp);
        dib_bmp = NULL;
    }
    if (!dib_dc)
        dib_dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -ht; /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    dib_bmp = CreateDIBSection(dib_dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib_bmp)
        return;
    dib_old = SelectObject(dib_dc, dib_bmp);
    dib_px = (uint32_t *)bits;
    dib_w = w;
    dib_h = ht;
    render_resize(&rend, w, ht);
}

/* Renders the latest LEDs into the DIB; invalidates what changed. */
static void render_latest(HWND h)
{
    dib_resize(h);
    if (!dib_bmp)
        return;
    LONG conn = connected;
    if (conn != shown_connected) { /* status text appears / disappears: redraw everything */
        rend.need_full = 1;
        shown_connected = conn;
    }
    int full = rend.need_full;
    uint8_t snap[2][63 * 3];
    EnterCriticalSection(&lock);
    memcpy(snap, leds, sizeof snap);
    LeaveCriticalSection(&lock);
    if (!render_frame(&rend, snap[0], snap[1], dib_px))
        return; /* unchanged */
    GdiFlush();
    if (!conn) {
        SetBkMode(dib_dc, TRANSPARENT);
        SetTextColor(dib_dc, RGB(110, 110, 110));
        RECT tr = {8, 8, dib_w - 8, dib_h - 8};
        DrawTextW(dib_dc, L"waiting for \\\\.\\pipe\\chuni_led ...", -1, &tr, DT_LEFT | DT_TOP);
    }
    if (full) {
        InvalidateRect(h, NULL, FALSE);
    } else {
        RECT pr = {rend.ax, rend.ay, rend.ax + rend.aw, rend.ay + rend.ah};
        InvalidateRect(h, &pr, FALSE);
    }
}

static void paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    if (!dib_bmp)
        render_latest(h);
    if (dib_bmp) {
        RECT r = ps.rcPaint;
        BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, dib_dc, r.left, r.top, SRCCOPY);
    }
    EndPaint(h, &ps);
}

static void update_title(void)
{
    char d[256] = "billboard  ";
    wchar_t t[300];
    render_describe(&rc, d + strlen(d), sizeof d - strlen(d));
    MultiByteToWideChar(CP_UTF8, 0, d, -1, t, 300);
    SetWindowTextW(wnd, t);
}

static void apply_key(HWND h, int k)
{
    if (render_key(&rc, k, render_cell_aspect(&rend))) {
        render_reconfig(&rend, &rc);
        update_title();
        render_latest(h);
    }
}

/* 7 8 9 0 (top row or numpad) from anywhere: edge-detected key state polling */
static void poll_hotkeys(HWND h)
{
    static const struct { int vk, vk2; char k; } keys[] = {
        {'7', VK_NUMPAD7, '7'}, {'8', VK_NUMPAD8, '8'}, {'9', VK_NUMPAD9, '9'}, {'0', VK_NUMPAD0, '0'},
    };
    static int down[4];
    for (int i = 0; i < 4; i++) {
        int d = (GetAsyncKeyState(keys[i].vk) | GetAsyncKeyState(keys[i].vk2)) & 0x8000;
        if (d && !down[i])
            apply_key(h, keys[i].k);
        down[i] = d != 0;
    }
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == HOTKEY_TIMER)
            poll_hotkeys(h);
        return 0;
    case WM_APP_FRAME:
        InterlockedExchange(&paint_pending, 0);
        render_latest(h);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint(h);
        return 0;
    case WM_SIZE:
        render_latest(h); /* new size: renders in full */
        return 0;
    case WM_MOUSEACTIVATE:
        return cfg_window ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_LBUTTONDBLCLK:
        DestroyWindow(h);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(h);
        return 0;
    case WM_CHAR:
        if (cfg_hotkeys && wp >= '0' && wp <= '9')
            return 0; /* already handled by the poller */
        apply_key(h, (int)wp);
        return 0;
    case WM_DESTROY:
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
    MessageBoxW(NULL, s, L"billboard", MB_OK);
}

static void die(const wchar_t *m)
{
    MessageBoxW(NULL, m, L"billboard", MB_OK | MB_ICONERROR);
    ExitProcess(1);
}

static void setup_udp(void)
{
    char host[256];
    strncpy(host, cfg_udp, sizeof host - 1);
    host[sizeof host - 1] = 0;
    char *colon = strrchr(host, ':');
    if (!colon)
        die(L"-udp needs HOST:PORT");
    *colon = 0;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        die(L"WSAStartup failed");
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, colon + 1, &hints, &res) != 0 || !res)
        die(L"-udp: can't resolve host");
    udp_sock = socket(res->ai_family, SOCK_DGRAM, IPPROTO_UDP);
    memcpy(&udp_addr, res->ai_addr, res->ai_addrlen);
    udp_addrlen = (int)res->ai_addrlen;
    freeaddrinfo(res);
    if (udp_sock == INVALID_SOCKET)
        die(L"-udp: socket failed");
}

static const wchar_t help_text[] =
    L"Shows the CHUNITHM billboard LEDs from segatools (\\\\.\\pipe\\chuni_led, needs\n"
    L"[led] cabLedOutputPipe=1) on a screen.\n"
    L"\n"
    L"WHERE\n"
    L"  (default)\tfullscreen on the first non-primary monitor\n"
    L"  -monitor N\tfullscreen on monitor N (-list shows them)\n"
    L"  -window\tnormal resizable window, with live tuning keys\n"
    L"\n"
    L"LOOK\n"
    L"  -preset NAME\tbillboard (default), square, fill,\n"
    L"\t\tbillboard-flat, square-flat, fill-flat\n"
    L"  -gain F\tbrightness (default 10)\n"
    L"  -aspect W:H\tpanel shape, e.g. 9:16, 1:1, fill\n"
    L"  -glow F  -tsize F  -taspect W:H  -round F\tfine-tune the preset\n"
    L"\n"
    L"KEYS (work even while the game has focus)\n"
    L"  7 8 9\tbillboard / square / fill preset\n"
    L"  0\tflat on / off\n"
    L"  -nohotkeys\tturn these off\n"
    L"\n"
    L"OTHER\n"
    L"  -test\tno game: an LED walks through the LED order\n"
    L"  -udp HOST:PORT\tmirror the frames over UDP (for the Mac preview)\n"
    L"  -help\tthis text\n"
    L"\n"
    L"Close the fullscreen viewer by double-clicking it.\n"
    L"In launch.bat:  start \"\" billboard.exe -preset billboard";

static void parse_args(void)
{
    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc <= 1) {
        wchar_t t[sizeof help_text / sizeof help_text[0] + 64];
        swprintf(t, sizeof t / sizeof t[0], L"%ls\n\nStart with the default settings now?", help_text);
        if (MessageBoxW(NULL, t, L"billboard", MB_YESNO | MB_ICONINFORMATION) != IDYES)
            ExitProcess(0);
    }
    for (int i = 1; i < argc; i++) {
        const wchar_t *a = argv[i];
        const wchar_t *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!wcscmp(a, L"-help") || !wcscmp(a, L"--help") || !wcscmp(a, L"/?") || !wcscmp(a, L"-h")) {
            MessageBoxW(NULL, help_text, L"billboard", MB_OK | MB_ICONINFORMATION);
            ExitProcess(0);
        }
#define NEEDV() do { if (!v) die(L"Missing value for an option\n\n(-help lists the options)"); i++; } while (0)
        if (!wcscmp(a, L"-window")) cfg_window = 1;
        else if (!wcscmp(a, L"-test")) cfg_test = 1;
        else if (!wcscmp(a, L"-nohotkeys")) cfg_hotkeys = 0;
        else if (!wcscmp(a, L"-list")) { list_monitors(); ExitProcess(0); }
        else if (!wcscmp(a, L"-monitor")) { NEEDV(); cfg_monitor = _wtoi(v); }
        else if (!wcscmp(a, L"-udp")) { NEEDV(); WideCharToMultiByte(CP_UTF8, 0, v, -1, cfg_udp, sizeof cfg_udp, NULL, NULL); }
        else {
            char a8[64], v8[256];
            WideCharToMultiByte(CP_UTF8, 0, a, -1, a8, sizeof a8, NULL, NULL);
            if (v)
                WideCharToMultiByte(CP_UTF8, 0, v, -1, v8, sizeof v8, NULL, NULL);
            int used = render_parse_opt(&rc, a8, v ? v8 : NULL);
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
    if (rc.rows < 1 || rc.lcols < 0 || rc.rcols < 0 || rc.rows * rc.lcols > 53 ||
        rc.rows * rc.rcols > 63 || rc.lcols + rc.rcols < 1)
        die(L"grid doesn't fit the board LED counts (board 0: 53, board 1: 63)");
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)prev; (void)cmd; (void)show;
    SetProcessDPIAware();
    /* chusan always wins: everything here runs below normal, except the pipe reader */
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    EnumDisplayMonitors(NULL, NULL, mon_cb, 0);
    rc = render_defaults;
    parse_args();
    render_init(&rend, &rc);
    InitializeCriticalSection(&lock);
    if (cfg_udp[0])
        setup_udp();

    RECT r = {100, 100, 100 + 880, 100 + 400};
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
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"chunivirtbilb";
    RegisterClassW(&wc);

    if (cfg_window) {
        wnd = CreateWindowExW(0, wc.lpszClassName, L"billboard", WS_OVERLAPPEDWINDOW,
                              r.left, r.top, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
        update_title();
        ShowWindow(wnd, SW_SHOWNORMAL);
    } else {
        wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"billboard",
                              WS_POPUP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                              NULL, NULL, inst, NULL);
        ShowWindow(wnd, SW_SHOWNOACTIVATE);
    }
    if (!wnd)
        die(L"CreateWindow failed");

    CreateThread(NULL, 0, cfg_test ? test_thread : pipe_thread, NULL, 0, NULL);
    if (cfg_hotkeys)
        SetTimer(wnd, HOTKEY_TIMER, 50, NULL);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
