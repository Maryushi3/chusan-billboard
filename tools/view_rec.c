#define GL_SILENCE_DEPRECATION
/* Host tool (macOS): replays a udprec.py recording through the viewers of billboard.exe
 * (src/host.h, the same code and OpenGL drawing), in an offscreen OpenGL context.
 *   view_rec REC OUT.png W H [opts] [-cols N] T1 [T2 ...]        contact sheet of moments
 *   view_rec REC - W H [opts] -video FROM TO FPS                  raw bgr0 frames on stdout
 *       | ffmpeg -f rawvideo -pix_fmt bgr0 -s WxH -r FPS -i - out.mp4
 *   view_rec REC - W H [opts] -bench FROM N                       time N frames (no readback)
 * opts:
 *   -viewer NAME   billboard (default), towers, sgb; and the viewers' own options
 *   -keys LIST     menu keys pressed before rendering, e.g. enter,down,right
 *                  (enter back up down left right, or one character like 8)
 *   -keyat T LIST  (video) the same at time T, e.g. to switch viewers
 *   -connect S     (video) start with the screen off, like the exe; the game's LEDs
 *                  "arrive" S seconds in
 *   -poweron T     the screen turned on at time T (the CRT power-on, xp's boot)
 *   -poweroff T    the game goes away at time T (xp: shutting down)
 *   -intro FILE START   sgb: boot animation (256x224 pictures stacked), starting at START
 *   -crop          sgb: save the picture's rectangle only (no black around it)
 * T = seconds since the first packet. Each moment of a contact sheet starts afresh 2 s
 * before it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

#include <ApplicationServices/ApplicationServices.h>
#include <ImageIO/ImageIO.h>
#include <OpenGL/OpenGL.h>
#include <dlfcn.h>
#include <time.h>

#include "../src/host.h"

#include "../src/bb_viewer.h"
#include "../sgb/sgb_viewer.h"
#include "../towers/tw_viewer.h"
#include "../xp/xp_viewer.h"

static const struct viewer *const viewers[] = {&vw_billboard, &vw_towers, &vw_sgb, &vw_xp};
#define NVIEWERS ((int)(sizeof viewers / sizeof viewers[0]))

static struct host host;
static GLuint out_fbo, out_tex;

static void *getproc(const char *name) { return dlsym(RTLD_DEFAULT, name); }

static void die(const char *m)
{
    fprintf(stderr, "%s\n", m);
    exit(1);
}

/* ---- pictures ---- */

/* PNG (or anything ImageIO reads) -> 0xAARRGGBB */
static uint32_t *read_picture(const char *path, int *w, int *h, const char **err)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CGImageSourceRef src = url ? CGImageSourceCreateWithURL(url, NULL) : NULL;
    CGImageRef img = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
    if (!img) {
        *err = "can't read it";
        return NULL;
    }
    *w = (int)CGImageGetWidth(img);
    *h = (int)CGImageGetHeight(img);
    uint32_t *px = calloc((size_t)*w * *h, 4);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cg = CGBitmapContextCreate(px, (size_t)*w, (size_t)*h, 8, (size_t)*w * 4, cs,
                                            kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGContextDrawImage(cg, CGRectMake(0, 0, *w, *h), img);
    CGContextRelease(cg);
    CGColorSpaceRelease(cs);
    CGImageRelease(img);
    CFRelease(src);
    CFRelease(url);
    return px;
}

static int exists(const char *path) { return access(path, R_OK) == 0; }
static void warn(const char *msg) { fprintf(stderr, "%s\n", msg); }
static const struct vw_svc svc = {read_picture, exists, warn, NULL};

/* ---- PNG out ---- */

static void put32(FILE *f, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    fwrite(b, 1, 4, f);
}

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
    put32(f, len);
    fwrite(type, 1, 4, f);
    fwrite(data, 1, len, f);
    uLong crc = crc32(0, (const Bytef *)type, 4);
    crc = crc32(crc, data, len);
    put32(f, (uint32_t)crc);
}

static int write_png(const char *path, const uint32_t *px, int w, int h)
{
    size_t rawlen = (size_t)h * (1 + (size_t)w * 3);
    uint8_t *raw = malloc(rawlen), *z;
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (1 + w * 3);
        row[0] = 0;
        for (int x = 0; x < w; x++) {
            uint32_t p = px[(size_t)y * w + x];
            row[1 + x * 3] = (uint8_t)(p >> 16);
            row[2 + x * 3] = (uint8_t)(p >> 8);
            row[3 + x * 3] = (uint8_t)p;
        }
    }
    uLongf zlen = compressBound(rawlen);
    z = malloc(zlen);
    compress2(z, &zlen, raw, rawlen, 6);
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ihdr[13] = {0};
    for (int i = 0; i < 4; i++) {
        ihdr[i] = (uint8_t)(w >> (24 - 8 * i));
        ihdr[4 + i] = (uint8_t)(h >> (24 - 8 * i));
    }
    ihdr[8] = 8;
    ihdr[9] = 2;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)zlen);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
    return 1;
}

/* ---- the recording ---- */

struct ev { double t; int board; uint8_t rgb[63 * 3]; };
static struct ev *evs;
static int nev;

static void load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(1);
    }
    double t, t0 = -1;
    uint16_t len;
    uint8_t pkt[1024];
    int cap = 0;
    while (fread(&t, 8, 1, f) == 1 && fread(&len, 2, 1, f) == 1 && len <= sizeof pkt &&
           fread(pkt, 1, len, f) == len) {
        if (t0 < 0)
            t0 = t;
        if (len < 2 || pkt[0] > 1)
            continue;
        if (nev == cap) {
            cap = cap ? cap * 2 : 4096;
            evs = realloc(evs, (size_t)cap * sizeof *evs);
        }
        struct ev *e = &evs[nev++];
        memset(e, 0, sizeof *e);
        e->t = t - t0;
        e->board = pkt[0];
        memcpy(e->rgb, pkt + 1, len - 1 < sizeof e->rgb ? len - 1 : sizeof e->rgb);
    }
    fclose(f);
}

/* LED state at time t, replayed from the start */
static uint8_t cur[2][63 * 3];
static int cur_i;
static double cur_t = -1;
static void seek(double t)
{
    if (t < cur_t) {
        memset(cur, 0, sizeof cur);
        cur_i = 0;
    }
    while (cur_i < nev && evs[cur_i].t <= t) {
        memcpy(cur[evs[cur_i].board], evs[cur_i].rgb, sizeof cur[0]);
        cur_i++;
    }
    cur_t = t;
}

/* ---- OpenGL ---- */

static void gl_setup(int w, int h)
{
    CGLPixelFormatAttribute at[] = {kCGLPFAAccelerated, kCGLPFAOpenGLProfile,
                                    (CGLPixelFormatAttribute)kCGLOGLPVersion_Legacy, (CGLPixelFormatAttribute)0};
    CGLPixelFormatObj pf;
    GLint npf;
    CGLContextObj ctx;
    if (CGLChoosePixelFormat(at, &pf, &npf) || !pf || CGLCreateContext(pf, NULL, &ctx) || CGLSetCurrentContext(ctx))
        die("no OpenGL context");
    const char *e = host_gl_init(&host, getproc);
    if (e)
        die(e);
    struct crt *g = &host.crt;
    glGenTextures(1, &out_tex);
    glBindTexture(GL_TEXTURE_2D, out_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    g->GenFramebuffers(1, &out_fbo);
    g->BindFramebuffer(CRT_FRAMEBUFFER, out_fbo);
    g->FramebufferTexture2D(CRT_FRAMEBUFFER, CRT_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out_tex, 0);
    if (g->CheckFramebufferStatus(CRT_FRAMEBUFFER) != CRT_FRAMEBUFFER_COMPLETE)
        die("output framebuffer incomplete");
}

static void check(int f)
{
    if (f < 0)
        die(host.crt.err);
}

/* reads back top-down 0x00RRGGBB */
static void read_out(int w, int h, uint32_t *out)
{
    host.crt.BindFramebuffer(CRT_FRAMEBUFFER, out_fbo);
    for (int y = 0; y < h; y++) /* GL rows are bottom-up */
        glReadPixels(0, h - 1 - y, w, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, out + (size_t)y * w);
    for (size_t i = 0; i < (size_t)w * h; i++)
        out[i] &= 0xffffff;
}

/* ---- keys ---- */

static int press(const char *list)
{
    static const char *const names[] = {"", "enter", "back", "up", "down", "left", "right"};
    char buf[512];
    snprintf(buf, sizeof buf, "%s", list);
    for (char *k = strtok(buf, ", "); k; k = strtok(NULL, ", ")) {
        int key = 0;
        for (int n = 1; n < 7; n++)
            if (!strcmp(k, names[n]))
                key = HOST_MENU_KEY(n);
        if (!key && strlen(k) == 1)
            key = (unsigned char)k[0];
        if (!key) {
            fprintf(stderr, "unknown key %s\n", k);
            return 0;
        }
        host_key(&host, key);
    }
    return 1;
}

/* ---- the viewers' own clocks ---- */

static double intro_at = 0, power_at = -1e9, off_at = 1e9;

/* the boot animation and the CRT power-on as if they had started at intro_at / power_at,
 * seen from time t */
static void set_clocks(double t)
{
    const struct viewer *v = host.v[host.cur];
    if (v == &vw_sgb) {
        struct sgb_view *s = (struct sgb_view *)host.st[host.cur];
        s->s.boot_t = (float)(t - intro_at);
        s->s.pw.on_t = (float)(t - power_at);
    } else if (v == &vw_towers)
        ((struct tw_view *)host.st[host.cur])->on_t = (float)(t - power_at);
    else if (v == &vw_xp) {
        struct xp_view *x = (struct xp_view *)host.st[host.cur];
        x->pw.on_t = (float)(t - power_at);
        x->shut_t = t >= off_at ? (float)(t - off_at) : -1;
    }
}

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: view_rec REC OUT.png|- W H [-viewer NAME] [opts] [-keys LIST] [-keyat T LIST] "
                        "[-connect S] [-poweron T] [-poweroff T] [-intro FILE START] [-crop] [-cols N] [-video FROM TO FPS] "
                        "[-bench FROM N] T1 [T2 ...]\n");
        return 2;
    }
    if (!host_init(&host, viewers, NVIEWERS))
        die("out of memory");
    int fw = atoi(argv[3]), fh = atoi(argv[4]), sheet_cols = 3, video = 0, crop = 0, bench = 0;
    double times[64], vfrom = 0, vto = 0, vfps = 30, connect = -1;
    const char *keys = NULL;
    struct { double t; const char *keys; int done; } keyat[16];
    int nt = 0, nka = 0;
    for (int i = 5; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "-intro") && i + 2 < argc) { /* the sgb option, plus its start time */
            if (host_parse_opt(&host, a, v) != 2)
                die("bad -intro");
            intro_at = atof(argv[i + 2]);
            i += 2;
            continue;
        }
        if (!strcmp(a, "-cols") && v) { sheet_cols = atoi(v); i++; continue; }
        if (!strcmp(a, "-keys") && v) { keys = v; i++; continue; }
        if (!strcmp(a, "-keyat") && i + 2 < argc && nka < 16) {
            keyat[nka].t = atof(v);
            keyat[nka].keys = argv[i + 2];
            keyat[nka++].done = 0;
            i += 2;
            continue;
        }
        if (!strcmp(a, "-connect") && v) { connect = atof(v); i++; continue; }
        if (!strcmp(a, "-poweron") && v) { power_at = atof(v); i++; continue; }
        if (!strcmp(a, "-poweroff") && v) { off_at = atof(v); i++; continue; }
        if (!strcmp(a, "-crop")) { crop = 1; continue; }
        if (!strcmp(a, "-bench") && i + 2 < argc) { vfrom = atof(v); bench = atoi(argv[i + 2]); i += 2; continue; }
        if (!strcmp(a, "-video") && i + 3 < argc) {
            video = 1;
            vfrom = atof(argv[i + 1]);
            vto = atof(argv[i + 2]);
            vfps = atof(argv[i + 3]);
            i += 3;
            continue;
        }
        int used = host_parse_opt(&host, a, v);
        if (used < 0) { fprintf(stderr, "bad value for %s\n", a); return 2; }
        if (used > 0) { i += used - 1; continue; }
        if (a[0] == '-' && (a[1] < '0' || a[1] > '9')) { fprintf(stderr, "unknown option %s\n", a); return 2; }
        if (nt < 64)
            times[nt++] = atof(a);
    }
    const char *e = host_check(&host);
    if (e)
        die(e);
    for (int i = 0; i < host.n; i++)
        if (host.v[i]->loaded)
            host.v[i]->loaded(host.cfg[i]);
    load(argv[1]);
    if ((e = host_start(&host, &svc, 0)))
        die(e);
    gl_setup(fw, fh);
    if (keys && !press(keys))
        return 2;
    uint32_t *frame = malloc((size_t)fw * fh * 4);

    if (bench > 0) {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        for (int i = 0; i < bench; i++) {
            double t = vfrom + i / 60.0;
            seek(t);
            check(host_frame(&host, cur[0], cur[1], 1, (float)t, 1 / 60.0f, fw, fh, out_fbo));
            glFinish();
        }
        clock_gettime(CLOCK_MONOTONIC, &b);
        double total = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
        printf("%s %dx%d: full frame incl. GPU %.2f ms\n", host.v[host.cur]->name, fw, fh, total * 1000 / bench);
        return 0;
    }

    if (video) {
        const double step = 1 / vfps;
        set_clocks(vfrom - 2);
        for (double t = vfrom - 2; t < vfrom; t += step) { /* warm up the smoothing, auto exposure */
            seek(t);
            host_update(&host, cur[0], cur[1], 1, (float)t, (float)step);
        }
        if (connect >= 0)
            host.v[host.cur]->power_off(host.st[host.cur]);
        for (double t = vfrom; t < vto; t += step) {
            seek(t);
            for (int k = 0; k < nka; k++)
                if (!keyat[k].done && t >= keyat[k].t) {
                    keyat[k].done = 1;
                    if (!press(keyat[k].keys))
                        return 2;
                }
            int live = (connect < 0 || t - vfrom >= connect) && t < off_at;
            check(host_frame(&host, cur[0], cur[1], live, (float)t, (float)step, fw, fh, out_fbo));
            read_out(fw, fh, frame);
            fwrite(frame, 4, (size_t)fw * fh, stdout);
        }
        return 0;
    }

    int px0 = 0, py0 = 0, cw = fw, ch = fh;
    if (crop && host.v[host.cur] == &vw_sgb)
        sgl_place(&((struct sgb_vcfg *)host.cfg[host.cur])->c, fw, fh, &px0, &py0, &cw, &ch);
    int sc = nt < sheet_cols ? nt : sheet_cols, sr = (nt + sheet_cols - 1) / sheet_cols, gap = 8;
    int W = sc * cw + (sc - 1) * gap, H = sr * ch + (sr - 1) * gap;
    uint32_t *sheet = malloc((size_t)W * H * 4);
    for (size_t i = 0; i < (size_t)W * H; i++)
        sheet[i] = 0x202020;
    /* sgb draws its last few frames (persistence), the others just the moment itself, with
     * the animation clock at that moment */
    const int few = host.v[host.cur] == &vw_sgb;
    for (int ti = 0; ti < nt; ti++) {
        if ((e = host_restart(&host, host.cur, &svc)))
            die(e);
        const double T = times[ti];
        set_clocks(T - 2);
        for (double t = T - 2; t <= T; t += 1 / 60.0) {
            seek(t);
            int f = host_update(&host, cur[0], cur[1], t < off_at, (float)(few ? t : T), 1 / 60.0f);
            if (few && t > T - 0.2)
                check(host_render(&host, f, fw, fh, out_fbo));
        }
        if (!few)
            check(host_render(&host, 0, fw, fh, out_fbo));
        read_out(fw, fh, frame);
        int ox = (ti % sheet_cols) * (cw + gap), oy = (ti / sheet_cols) * (ch + gap);
        for (int y = 0; y < ch; y++)
            memcpy(&sheet[(size_t)(oy + y) * W + ox], &frame[(size_t)(y + py0) * fw + px0], (size_t)cw * 4);
    }
    if (!write_png(argv[2], sheet, W, H))
        return 1;
    printf("%s: %d frames, %dx%d each\n", argv[2], nt, cw, ch);
    return 0;
}
