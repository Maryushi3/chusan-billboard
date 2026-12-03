#define GL_SILENCE_DEPRECATION
/* Host tool (macOS): replays a udprec.py recording through sgb.h + sgb_gl.h, the same
 * renderer as sgb.exe, in an offscreen OpenGL context.
 *   sgb_rec REC OUT.png W H [opts] [-border FILE] [-cols N] T1 [T2 ...]   contact sheet
 *   sgb_rec REC - W H [opts] [-border FILE] -video FROM TO FPS             raw bgr0 frames on stdout
 *       | ffmpeg -f rawvideo -pix_fmt bgr0 -s WxH -r FPS -i - out.mp4
 *   -keys LIST   menu keys pressed before rendering, e.g. enter,down,right
 *                (enter back up down left right), to see the menu
 *   -crop        save the picture's 256x224 rectangle only (no black around it)
 *   -intro FILE START   boot animation (256x224 pictures stacked), starting at time START
 *   -poweron T   the screen turns on at time T (CRT power-on)
 * T = seconds since the first packet. opts: see sgb_parse_opt in sgb.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include <ApplicationServices/ApplicationServices.h>
#include <ImageIO/ImageIO.h>
#include <OpenGL/OpenGL.h>
#include <dlfcn.h>

#include "sgb_gl.h"

static void *getproc(const char *name) { return dlsym(RTLD_DEFAULT, name); }

static struct sgl gl;
static struct sgb_menu menu;
static GLuint out_fbo, out_tex;

static void gl_setup(int w, int h)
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
    if (!sgl_init(&gl, getproc)) {
        fprintf(stderr, "%s\n", gl.err);
        exit(1);
    }
    glGenTextures(1, &out_tex);
    glBindTexture(GL_TEXTURE_2D, out_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    gl.GenFramebuffers(1, &out_fbo);
    gl.BindFramebuffer(SGL_FRAMEBUFFER, out_fbo);
    gl.FramebufferTexture2D(SGL_FRAMEBUFFER, SGL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out_tex, 0);
    if (gl.CheckFramebufferStatus(SGL_FRAMEBUFFER) != SGL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "output framebuffer incomplete\n");
        exit(1);
    }
}

/* renders and reads back top-down 0x00RRGGBB */
static void gl_frame(const struct sgb *s, float dt, int w, int h, uint32_t *out)
{
    struct sm_view view;
    int shown = sm_make_view(&menu, &s->c, &view);
    if (!sgl_render(&gl, s, dt, w, h, out_fbo, shown ? &view : NULL)) {
        fprintf(stderr, "%s\n", gl.err);
        exit(1);
    }
    gl.BindFramebuffer(SGL_FRAMEBUFFER, out_fbo);
    for (int y = 0; y < h; y++) /* GL rows are bottom-up */
        glReadPixels(0, h - 1 - y, w, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, out + (size_t)y * w);
    for (size_t i = 0; i < (size_t)w * h; i++)
        out[i] &= 0xffffff;
}

/* PNG (or anything ImageIO reads) -> 0xAARRGGBB */
static uint32_t *load_image(const char *path, int *w, int *h)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CGImageSourceRef src = url ? CGImageSourceCreateWithURL(url, NULL) : NULL;
    CGImageRef img = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
    if (!img)
        return NULL;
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
        fprintf(stderr, "usage: sgb_rec REC OUT.png|- W H [opts] [-border FILE] [-intro FILE START] [-keys LIST] [-crop] "
                        "[-cols N] [-video FROM TO FPS] T1 [T2 ...]\n");
        return 2;
    }
    struct sgb_cfg cfg = sgb_defaults;
    int fw = atoi(argv[3]), fh = atoi(argv[4]), sheet_cols = 3, video = 0, crop = 0;
    double times[64], vfrom = 0, vto = 0, vfps = 30;
    const char *border = NULL, *keys = NULL, *intro = NULL;
    double intro_at = 0, power_at = -1e9;
    int nt = 0;
    for (int i = 5; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        int used = sgb_parse_opt(&cfg, a, v);
        if (used < 0) { fprintf(stderr, "bad value for %s\n", a); return 2; }
        if (used > 0) { i += used - 1; continue; }
        if (!strcmp(a, "-cols") && v) { sheet_cols = atoi(v); i++; }
        else if (!strcmp(a, "-border") && v) { border = v; i++; }
        else if (!strcmp(a, "-keys") && v) { keys = v; i++; }
        else if (!strcmp(a, "-intro") && i + 2 < argc) { intro = v; intro_at = atof(argv[i + 2]); i += 2; }
        else if (!strcmp(a, "-crop")) crop = 1;
        else if (!strcmp(a, "-poweron") && v) { power_at = atof(v); i++; }
        else if (!strcmp(a, "-video") && i + 3 < argc) {
            video = 1;
            vfrom = atof(argv[i + 1]);
            vto = atof(argv[i + 2]);
            vfps = atof(argv[i + 3]);
            i += 3;
        } else if (nt < 64) times[nt++] = atof(a);
    }
    if (!sgb_grid_ok(&cfg.grid)) {
        fprintf(stderr, "grid doesn't fit\n");
        return 2;
    }
    if (keys) {
        static const char *const names[] = {"", "enter", "back", "up", "down", "left", "right"};
        char buf[512];
        snprintf(buf, sizeof buf, "%s", keys);
        for (char *k = strtok(buf, ", "); k; k = strtok(NULL, ", ")) {
            int key = 0;
            for (int n = 1; n < 7; n++)
                if (!strcmp(k, names[n]))
                    key = n;
            if (!key) { fprintf(stderr, "unknown key %s\n", k); return 2; }
            sm_key(&menu, &cfg, key);
        }
    }
    load(argv[1]);

    static struct sgb s;
    sgb_init(&s, &cfg);
    if (border) {
        int bw, bh;
        uint32_t *px = load_image(border, &bw, &bh);
        if (!px) { fprintf(stderr, "can't read %s\n", border); return 1; }
        const char *e = sgb_set_border(&s, px, bw, bh);
        if (e) { fprintf(stderr, "%s: %s\n", border, e); return 1; }
        free(px);
    }
    if (intro) {
        int bw, bh;
        uint32_t *px = load_image(intro, &bw, &bh);
        if (!px) { fprintf(stderr, "can't read %s\n", intro); return 1; }
        const char *e = sgb_set_boot(&s, px, bw, bh);
        if (e) { fprintf(stderr, "%s: %s\n", intro, e); return 1; }
        free(px);
    }
    gl_setup(fw, fh);
    uint32_t *frame = malloc((size_t)fw * fh * 4);
    int px0, py0, pw, ph;
    sgl_place(&cfg, fw, fh, &px0, &py0, &pw, &ph);

    if (video) {
        const double step = 1 / vfps;
        s.boot_t = (float)(vfrom - 2 - intro_at);
        s.on_t = (float)(vfrom - 2 - power_at);
        for (double t = vfrom - 2; t < vfrom; t += step) { /* warm up auto exposure */
            seek(t);
            sgb_update(&s, cur[0], cur[1], (float)step);
        }
        for (double t = vfrom; t < vto; t += step) {
            seek(t);
            sgb_update(&s, cur[0], cur[1], (float)step);
            gl_frame(&s, (float)step, fw, fh, frame);
            fwrite(frame, 4, (size_t)fw * fh, stdout);
        }
        return 0;
    }

    int cw = crop ? pw : fw, ch = crop ? ph : fh;
    int sc = nt < sheet_cols ? nt : sheet_cols, sr = (nt + sheet_cols - 1) / sheet_cols, gap = 8;
    int W = sc * cw + (sc - 1) * gap, H = sr * ch + (sr - 1) * gap;
    uint32_t *sheet = malloc((size_t)W * H * 4);
    for (size_t i = 0; i < (size_t)W * H; i++)
        sheet[i] = 0x202020;
    for (int ti = 0; ti < nt; ti++) {
        sgb_init(&s, &cfg);
        if (border) { /* sgb_init cleared it */
            int bw, bh;
            uint32_t *px = load_image(border, &bw, &bh);
            sgb_set_border(&s, px, bw, bh);
            free(px);
        }
        gl.fresh = 1;
        s.boot_t = (float)(times[ti] - 2 - intro_at);
        s.on_t = (float)(times[ti] - 2 - power_at);
        for (double t = times[ti] - 2; t <= times[ti]; t += 1 / 60.0) {
            seek(t);
            sgb_update(&s, cur[0], cur[1], 1 / 60.0f);
            if (t > times[ti] - 0.2) /* a few frames, for persistence */
                gl_frame(&s, 1 / 60.0f, fw, fh, frame);
        }
        int ox = (ti % sheet_cols) * (cw + gap), oy = (ti / sheet_cols) * (ch + gap);
        for (int y = 0; y < ch; y++)
            memcpy(&sheet[(size_t)(oy + y) * W + ox], &frame[(size_t)(y + (crop ? py0 : 0)) * fw + (crop ? px0 : 0)],
                   (size_t)cw * 4);
    }
    if (!write_png(argv[2], sheet, W, H))
        return 1;
    printf("%s: %d frames, %dx%d each\n", argv[2], nt, cw, ch);
    return 0;
}
