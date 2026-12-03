/* OpenGL drawing for sgb.h: takes the finished 256x224 SNES picture and runs it through the
 * shared composite-video and CRT stages (src/crt_gl.h): colour bleed, ringing, dot crawl,
 * noise, phosphor persistence, bloom, halation, scanlines, aperture grille, vignette,
 * convergence and interlace, and the CRT power-on.
 *
 * The picture is scaled by a whole number to fit (8:7 wide pixels with PIXEL ASPECT 8:7),
 * centred on black. Where the CRT stages run:
 *   NATIVE      the picture at its full size on screen
 *   QUARTER     half the width and height (a quarter of the pixels), scaled up
 *   SNES LINES  the SNES's own 256 x 224: every picture row is one scanline, and no
 *               interlace (the SNES drew 240p)
 * With the CRT look off it's plain sharp pixels. */
#pragma once
#include "../src/crt_gl.h"
#include "sgb.h"

struct sgl {
    GLuint prog, pic;
};

/* the SNES picture (sRGB bytes, top row first) -> linear light */
static const char sgl_fs_pic[] =
    "#version 120\n"
    "uniform sampler2D u_pic;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "  vec3 c = texture2D(u_pic, vec2(v_uv.x, 1.0 - v_uv.y)).rgb;\n"
    "  c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));\n"
    "  gl_FragColor = vec4(c, 1.0);\n"
    "}\n";

/* Program and picture texture. Returns 0 with g->err set on failure. */
static inline int sgl_init(struct sgl *sl, struct crt *g)
{
    static const char *const a_quad[] = {"a_pos", NULL};
    memset(sl, 0, sizeof *sl);
    if (!(sl->prog = crt_program(g, crt_vs_quad, sgl_fs_pic, NULL, NULL, a_quad)))
        return 0;
    glGenTextures(1, &sl->pic);
    glBindTexture(GL_TEXTURE_2D, sl->pic);
    crt_filter(GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SGB_W, SGB_H, 0, CRT_BGRA, GL_UNSIGNED_BYTE, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static inline void sgl_free(struct sgl *sl, struct crt *g)
{
    if (sl->prog)
        g->DeleteProgram(sl->prog);
    if (sl->pic)
        glDeleteTextures(1, &sl->pic);
    memset(sl, 0, sizeof *sl);
}

/* Where the picture goes in a W x H target: whole-number scale (fit if it's smaller than
 * 256x224), 8:7 wide pixels with par. x, y from the top left. */
static inline void sgl_place(const struct sgb_cfg *c, int W, int H, int *x, int *y, int *w, int *h)
{
    double parx = c->par ? 8.0 / 7.0 : 1.0;
    double fit = (double)W / (SGB_W * parx) < (double)H / SGB_H ? (double)W / (SGB_W * parx) : (double)H / SGB_H;
    double k = fit >= 1 ? floor(fit) : fit;
    *w = (int)(SGB_W * parx * k + 0.5);
    *h = (int)(SGB_H * k + 0.5);
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
    *x = (W - *w) / 2;
    *y = (H - *h) / 2;
}

/* Renders s->frame into framebuffer `target` (0 = the window), W x H pixels. dt = seconds
 * since the last frame (for persistence). Returns 0 with g->err set on failure. */
static inline int sgl_render(struct sgl *sl, struct crt *g, const struct sgb *s, float dt, int W, int H, GLuint target)
{
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    crt_begin(g);
    const struct sgb_cfg *c = &s->c;
    if (s->pw.off) { /* screen off: just black, nothing left to persist */
        crt_black(g, target, W, H);
        return 1;
    }
    const int on = c->crt != 0, res = on ? c->res : SGB_NATIVE, lines = res == SGB_LINES;
    int px, py, pw, ph;
    sgl_place(c, W, H, &px, &py, &pw, &ph);
    int iw = pw, ih = ph;
    if (res == SGB_QUARTER)
        iw = (pw + 1) / 2, ih = (ph + 1) / 2;
    else if (lines)
        iw = SGB_W, ih = SGB_H;
    if (!crt_targets(g, iw, ih, 0))
        return 0;

    /* the picture -> linear scene (sharp pixels) */
    glBindTexture(GL_TEXTURE_2D, sl->pic);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SGB_W, SGB_H, CRT_BGRA, GL_UNSIGNED_BYTE, s->frame);
    glViewport(0, 0, iw, ih);
    g->UseProgram(sl->prog);
    g->Uniform1i(g->GetUniformLocation(sl->prog, "u_pic"), 0);
    crt_pass(g, CRT_T_SCENE, sl->pic);

    /* composite signal and phosphor persistence; bloom, and the much wider and fainter halation */
    int cur = crt_composite(g, on, c->bleed, c->ring, c->crawl, c->noise, c->persist, dt);
    float bk = on ? c->bloom : 0, hk = on ? c->halo * 0.06f : 0;
    crt_glows(g, cur, bk, hk);

    /* to the target: scale up, glows, CRT, sRGB. Letterbox: black around the picture.
     * Extend: the whole target, with the border's outer colour around it (same CRT). */
    struct crt_final f;
    memset(&f, 0, sizeof f);
    f.target = target;
    f.W = W;
    f.H = H;
    f.raster = 1;
    int gy0 = H - py - ph; /* GL: from the bottom */
    if (c->bg) {
        f.vx = 0, f.vy = 0, f.vw = W, f.vh = H;
        f.map[0] = (float)W / pw;
        f.map[1] = (float)H / ph;
        f.map[2] = -(float)px / pw;
        f.map[3] = -(float)gy0 / ph;
    } else {
        f.vx = px, f.vy = gy0, f.vw = pw, f.vh = ph;
        f.map[0] = 1, f.map[1] = 1, f.map[2] = 0, f.map[3] = 0;
    }
    for (int ch = 0; ch < 3; ch++) {
        float v = (float)(s->edge >> (16 - 8 * ch) & 255) / 255.0f;
        f.edge[ch] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
    }
    static const float full[5] = {1, 0, 1, 1, 0};
    memcpy(f.power, full, sizeof full);
    if (on)
        crt_power(s->pw.on_t, f.power);
    f.bk = bk;
    f.hk = hk;
    f.fade = 1;
    /* scanline period: one per picture row in SNES LINES; else fine ~360 / TV ~270 lines with
     * an even period (so the interlace hop is exactly half a line) */
    float sp = lines ? (float)ph / SGB_H : c->lsize ? 2 * floorf(H / 540.0f + 0.5f) : floorf(H / 360.0f + 0.5f);
    if (!lines && sp < 2)
        sp = 2;
    static const float depth[4] = {0, 0.45f, 0.70f, 0.85f};
    f.on = on;
    f.sp = sp;
    f.dep = sp >= 2 ? depth[c->scan & 3] : 0;
    f.conv = on * c->conv * 0.003f;
    f.ilace = on && !lines && c->interlace && (g->frame & 1) ? floorf(sp * 0.5f) : 0.0f;
    f.snap = lines ? (float)SGB_H : 0.0f;
    f.snap_y = (float)gy0;
    f.dither = (float)on;
    f.nearest = !on;
    crt_final_draw(g, cur, &f);
    return 1;
}
