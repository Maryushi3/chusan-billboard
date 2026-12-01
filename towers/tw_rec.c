#define GL_SILENCE_DEPRECATION
/* Host tool (macOS): replays a udprec.py recording through towers.h + tw_gl.h, the same
 * renderer as towers.exe, in an offscreen OpenGL context.
 *   tw_rec REC OUT.png W H [opts] [-cols N] T1 [T2 ...]   contact sheet of moments
 *   tw_rec REC - W H [opts] -video FROM TO FPS             raw bgr0 frames on stdout, e.g.
 *       | ffmpeg -f rawvideo -pix_fmt bgr0 -s WxH -r FPS -i - out.mp4
 *   -connect S   (video) start black like towers.exe; LED data "starts" S seconds in
 *   tw_rec REC - W H [opts] -bench FROM N               time N frames (no readback)
 *   -keys LIST   menu keys pressed before rendering, e.g. enter,down,down,right
 *                (enter back up down left right), to see the menu
 * T = seconds since the first packet. opts: see tw_parse_opt in towers.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include <OpenGL/OpenGL.h>
#include <dlfcn.h>
#include <time.h>

#include "tw_gl.h"

static void *getproc(const char *name) { return dlsym(RTLD_DEFAULT, name); }

static struct twgl gl;
static struct tw_menu menu;
static GLuint out_fbo, out_tex;

/* offscreen legacy (2.1) context with a W x H RGBA8 framebuffer to read back */
static void gl_setup(const struct tw *r, int w, int h)
{
    CGLPixelFormatAttribute at[] = {kCGLPFAAccelerated, kCGLPFAOpenGLProfile,
                                    (CGLPixelFormatAttribute)kCGLOGLPVersion_Legacy, (CGLPixelFormatAttribute)0};
    CGLPixelFormatObj pf;
    GLint npf;
    CGLContextObj ctx;
    if (CGLChoosePixelFormat(at, &pf, &npf) || !pf || CGLCreateContext(pf, NULL, &ctx) || CGLSetCurrentContext(ctx)) {
        fprintf(stderr, "no OpenGL context\n");
        exit(1);
    }
    if (!twgl_init(&gl, r, getproc)) {
        fprintf(stderr, "%s\n", gl.err);
        exit(1);
    }
    glGenTextures(1, &out_tex);
    glBindTexture(GL_TEXTURE_2D, out_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    gl.GenFramebuffers(1, &out_fbo);
    gl.BindFramebuffer(TWGL_FRAMEBUFFER, out_fbo);
    gl.FramebufferTexture2D(TWGL_FRAMEBUFFER, TWGL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out_tex, 0);
    if (gl.CheckFramebufferStatus(TWGL_FRAMEBUFFER) != TWGL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "output framebuffer incomplete\n");
        exit(1);
    }
}

/* renders and reads back top-down 0x00RRGGBB */
static void gl_frame(struct tw *r, float t, int w, int h, uint32_t *out)
{
    struct tm_view view;
    int shown = tm_make_view(&menu, &r->c, &view);
    if (!twgl_render(&gl, r, t, w, h, out_fbo, shown ? &view : NULL)) {
        fprintf(stderr, "%s\n", gl.err);
        exit(1);
    }
    gl.BindFramebuffer(TWGL_FRAMEBUFFER, out_fbo);
    for (int y = 0; y < h; y++) /* GL rows are bottom-up */
        glReadPixels(0, h - 1 - y, w, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, out + (size_t)y * w);
    for (size_t i = 0; i < (size_t)w * h; i++)
        out[i] &= 0xffffff;
}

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

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: tw_rec REC OUT.png|- W H [opts] [-cols N] [-video FROM TO FPS] T1 [T2 ...]\n");
        return 2;
    }
    struct tw_cfg cfg = tw_defaults;
    int fw = atoi(argv[3]), fh = atoi(argv[4]), sheet_cols = 3, video = 0;
    double times[64], vfrom = 0, vto = 0, vfps = 30, connect = -1;
    int bench = 0;
    int nt = 0;
    for (int i = 5; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        int used = tw_parse_opt(&cfg, a, v);
        if (used < 0) { fprintf(stderr, "bad value for %s\n", a); return 2; }
        if (used > 0) { i += used - 1; continue; }
        if (!strcmp(a, "-cols") && v) { sheet_cols = atoi(v); i++; }
        else if (!strcmp(a, "-connect") && v) { connect = atof(v); i++; }
        else if (!strcmp(a, "-keys") && v) {
            static const char *const names[] = {"", "enter", "back", "up", "down", "left", "right"};
            char buf[512];
            snprintf(buf, sizeof buf, "%s", v);
            for (char *k = strtok(buf, ", "); k; k = strtok(NULL, ", ")) {
                int key = 0;
                for (int n = 1; n < 7; n++)
                    if (!strcmp(k, names[n]))
                        key = n;
                if (!key) { fprintf(stderr, "unknown key %s\n", k); return 2; }
                tm_key(&menu, &cfg, key);
            }
            i++;
        }
        else if (!strcmp(a, "-bench") && i + 2 < argc) { vfrom = atof(argv[i + 1]); bench = atoi(argv[i + 2]); i += 2; }
        else if (!strcmp(a, "-video") && i + 3 < argc) {
            video = 1;
            vfrom = atof(argv[i + 1]);
            vto = atof(argv[i + 2]);
            vfps = atof(argv[i + 3]);
            i += 3;
        } else if (nt < 64) times[nt++] = atof(a);
    }
    load(argv[1]);

    static struct tw r;
    tw_init(&r, &cfg);
    gl_setup(&r, fw, fh);
    uint32_t *frame = malloc((size_t)fw * fh * 4);

    if (bench > 0) {
        struct timespec a, b;
        double cpu = 0, total = 0;
        for (int i = 0; i < bench; i++) {
            float t = (float)(vfrom + i / 60.0);
            seek(t);
            tw_update(&r, cur[0], cur[1], 1 / 60.0f);
            clock_gettime(CLOCK_MONOTONIC, &a);
            tw_prepare(&r, t, fw, fh); /* the CPU part alone (twgl_render does it again) */
            clock_gettime(CLOCK_MONOTONIC, &b);
            cpu += (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
            clock_gettime(CLOCK_MONOTONIC, &a);
            if (!twgl_render(&gl, &r, t, fw, fh, out_fbo, NULL))
                return 1;
            glFinish();
            clock_gettime(CLOCK_MONOTONIC, &b);
            total += (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
        }
        printf("%dx%d: scene (CPU) %.2f ms, full frame incl. GPU %.2f ms\n", fw, fh, cpu * 1000 / bench,
               total * 1000 / bench);
        return 0;
    }
    if (video) {
        const double step = 1 / vfps;
        for (double t = vfrom - 2; t < vfrom; t += step) { /* warm up the smoothing */
            seek(t);
            tw_update(&r, cur[0], cur[1], (float)step);
        }
        if (connect >= 0)
            tw_start_black(&r);
        for (double t = vfrom; t < vto; t += step) {
            seek(t);
            tw_update(&r, cur[0], cur[1], (float)step);
            if (connect >= 0)
                tw_tick(&r, 1, t - vfrom >= connect, (float)step);
            gl_frame(&r, (float)t, fw, fh, frame);
            fwrite(frame, 4, (size_t)fw * fh, stdout);
        }
        return 0;
    }

    int sc = nt < sheet_cols ? nt : sheet_cols, sr = (nt + sheet_cols - 1) / sheet_cols, gap = 8;
    int W = sc * fw + (sc - 1) * gap, H = sr * fh + (sr - 1) * gap;
    uint32_t *sheet = malloc((size_t)W * H * 4);
    for (size_t i = 0; i < (size_t)W * H; i++)
        sheet[i] = 0x202020;
    for (int ti = 0; ti < nt; ti++) {
        tw_reset(&r);
        for (double t = times[ti] - 2; t <= times[ti]; t += 1 / 60.0) {
            seek(t);
            tw_update(&r, cur[0], cur[1], 1 / 60.0f);
        }
        gl_frame(&r, (float)times[ti], fw, fh, frame);
        int ox = (ti % sheet_cols) * (fw + gap), oy = (ti / sheet_cols) * (fh + gap);
        for (int y = 0; y < fh; y++)
            memcpy(&sheet[(size_t)(oy + y) * W + ox], &frame[(size_t)y * fw], (size_t)fw * 4);
    }
    if (!write_png(argv[2], sheet, W, H))
        return 1;
    printf("%s: %d frames, %dx%d each\n", argv[2], nt, fw, fh);
    return 0;
}
