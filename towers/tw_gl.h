/* OpenGL drawing for towers.h: the scene into the shared chain's scene target (haze
 * background, towers with grain, cap edges and distance fog into the haze, floating lights
 * on top), then the shared composite, glow and CRT passes (src/crt_gl.h).
 *
 * Native mode renders at the target size; lowres renders at `lines` rows and scales up
 * (smooth or blocky). */
#pragma once
#include "../src/crt_gl.h"
#include "towers.h"

#define TWGL_VFLOATS 14 /* pos 3, uv 2, uv scale 2, base 3, emit 3, cap 1 */
#define TWGL_MAXFACE (TW_MAXBOX * 3)

enum { TWGL_P_HAZE, TWGL_P_TOWER, TWGL_P_ORB, TWGL_NPROG };

struct twgl {
    GLuint prog[TWGL_NPROG];
    GLuint vbo, ibo, grain;
    float last_t;
    float *verts;
};

/* ---- shaders ---- */

static const char twgl_common[] =
    "#version 120\n"
    "uniform vec4 u_hp;   /* haze centre x, y (GL pixels), 1/rad^2, noise scale */\n"
    "uniform float u_time;\n"
    "float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
    "float vnoise(vec2 p) {\n"
    "  vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"
    "  float a = hash(i), b = hash(i + vec2(1.0, 0.0)), c = hash(i + vec2(0.0, 1.0)), d = hash(i + vec2(1.0, 1.0));\n"
    "  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);\n"
    "}\n"
    "vec3 haze(vec2 p) {\n"
    "  vec2 d = p - u_hp.xy; float g = exp(-dot(d, d) * u_hp.z);\n"
    "  vec2 q = p * u_hp.w;\n"
    "  float n = vnoise(q + vec2(u_time * 0.05, 0.0)) * 0.65 + vnoise(q * 2.3 + vec2(17.0, -u_time * 0.04)) * 0.35;\n"
    "  float k = g * (0.55 + 0.9 * n);\n"
    "  return vec3(0.008, 0.018, 0.140) * k + vec3(0.0010, 0.0012, 0.0020);\n"
    "}\n";

static const char twgl_fs_haze[] =
    "void main() { gl_FragColor = vec4(haze(gl_FragCoord.xy), 1.0); }\n";

static const char twgl_vs_tower[] =
    "#version 120\n"
    "attribute vec3 a_pos; attribute vec4 a_uv; attribute vec3 a_base; attribute vec4 a_emit;\n"
    "uniform vec4 u_proj; /* x scale, y scale, depth A, depth B */\n"
    "varying vec4 v_uv; varying vec3 v_base; varying vec4 v_emit; varying float v_z;\n"
    "void main() {\n"
    "  v_uv = a_uv; v_base = a_base; v_emit = a_emit; v_z = a_pos.z;\n"
    "  gl_Position = vec4(a_pos.x * u_proj.x, a_pos.y * u_proj.y, a_pos.z * u_proj.z + u_proj.w, a_pos.z);\n"
    "}\n";

static const char twgl_fs_tower[] =
    "uniform sampler2D u_grain;\n"
    "uniform vec2 u_fog; /* start, 1 / length */\n"
    "varying vec4 v_uv; varying vec3 v_base; varying vec4 v_emit; varying float v_z;\n"
    "void main() {\n"
    "  vec2 uv = v_uv.xy;\n"
    "  float g = texture2D(u_grain, uv * v_uv.zw).r * 1.25;\n"
    "  float edge = 1.0;\n"
    "  if (v_emit.w > 0.5) {\n"
    "    float m = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));\n"
    "    edge = 0.7 + 0.3 * smoothstep(0.0, 0.1, m);\n"
    "  }\n"
    "  vec3 col = v_base * g * edge + v_emit.rgb * (0.8 + 0.2 * g) * edge;\n"
    "  float f = clamp((v_z - u_fog.x) * u_fog.y, 0.0, 1.0); f = f * f * (3.0 - 2.0 * f);\n"
    "  gl_FragColor = vec4(mix(col, haze(gl_FragCoord.xy), f), 1.0);\n"
    "}\n";

static const char twgl_vs_orb[] =
    "#version 120\n"
    "attribute vec2 a_pos; attribute vec2 a_off; attribute vec4 a_col;\n"
    "varying vec2 v_off; varying vec4 v_col;\n"
    "void main() { v_off = a_off; v_col = a_col; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";

static const char twgl_fs_orb[] =
    "#version 120\n"
    "varying vec2 v_off; varying vec4 v_col; /* rgb * intensity, sigma */\n"
    "void main() { gl_FragColor = vec4(v_col.rgb * exp(-dot(v_off, v_off) / (2.0 * v_col.w * v_col.w)), 1.0); }\n";

/* ---- setup ---- */

/* Programs, buffers and the grain texture. Returns 0 with g->err set on failure. */
static inline int twgl_init(struct twgl *tg, struct crt *g, const struct tw *r)
{
    memset(tg, 0, sizeof *tg);
    static const char *const a_quad[] = {"a_pos", NULL};
    static const char *const a_tower[] = {"a_pos", "a_uv", "a_base", "a_emit", NULL};
    static const char *const a_orb[] = {"a_pos", "a_off", "a_col", NULL};
    if (!(tg->prog[TWGL_P_HAZE] = crt_program(g, crt_vs_quad, twgl_common, twgl_fs_haze, NULL, a_quad)) ||
        !(tg->prog[TWGL_P_TOWER] = crt_program(g, twgl_vs_tower, twgl_common, twgl_fs_tower, NULL, a_tower)) ||
        !(tg->prog[TWGL_P_ORB] = crt_program(g, twgl_vs_orb, twgl_fs_orb, NULL, NULL, a_orb)))
        return 0;

    tg->verts = malloc((size_t)TWGL_MAXFACE * 4 * TWGL_VFLOATS * sizeof(float));
    uint16_t *idx = malloc((size_t)TWGL_MAXFACE * 6 * sizeof(uint16_t));
    if (!tg->verts || !idx) {
        snprintf(g->err, sizeof g->err, "out of memory");
        free(idx);
        return 0;
    }
    for (int i = 0; i < TWGL_MAXFACE; i++) {
        uint16_t b = (uint16_t)(i * 4);
        uint16_t q[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
        memcpy(&idx[i * 6], q, sizeof q);
    }
    g->GenBuffers(1, &tg->vbo);
    g->GenBuffers(1, &tg->ibo);
    g->BindBuffer(CRT_ELEMENT_ARRAY_BUFFER, tg->ibo);
    g->BufferData(CRT_ELEMENT_ARRAY_BUFFER, (crt_sizeiptr)TWGL_MAXFACE * 6 * sizeof(uint16_t), idx, CRT_STATIC_DRAW);
    g->BindBuffer(CRT_ELEMENT_ARRAY_BUFFER, 0);
    free(idx);

    /* grain: stored / 1.25 so it fits a byte; mipmapped so it doesn't shimmer at 1080p */
    uint8_t tex[TW_TEX * TW_TEX];
    for (int i = 0; i < TW_TEX * TW_TEX; i++) {
        float v = r->tex[i] / 1.25f * 255 + 0.5f;
        tex[i] = (uint8_t)(v > 255 ? 255 : v);
    }
    glGenTextures(1, &tg->grain);
    glBindTexture(GL_TEXTURE_2D, tg->grain);
    glTexParameteri(GL_TEXTURE_2D, CRT_GENERATE_MIPMAP, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, TW_TEX, TW_TEX, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, tex);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static inline void twgl_free(struct twgl *tg, struct crt *g)
{
    for (int i = 0; i < TWGL_NPROG; i++)
        if (tg->prog[i])
            g->DeleteProgram(tg->prog[i]);
    if (tg->vbo)
        g->DeleteBuffers(1, &tg->vbo);
    if (tg->ibo)
        g->DeleteBuffers(1, &tg->ibo);
    if (tg->grain)
        glDeleteTextures(1, &tg->grain);
    free(tg->verts);
    memset(tg, 0, sizeof *tg);
}

/* ---- frame ---- */

/* Renders the scene for animation time t into framebuffer `target` (0 = the window), which
 * is W x H pixels; on_t = seconds since the screen turned on (the CRT power-on, with the CRT
 * look). Returns 0 with g->err set on failure. */
static inline int twgl_render(struct twgl *tg, struct crt *g, struct tw *r, float t, float on_t, int W, int H,
                              GLuint target)
{
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    float dt = t - tg->last_t;
    dt = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
    tg->last_t = t;
    crt_begin(g);
    if (r->fade <= 0) { /* black screen */
        crt_black(g, target, W, H); /* no trails from before the black */
        return 1;
    }
    /* scanline period in output pixels: fine ~360 lines, TV ~270 lines with an even period
     * (so the interlace hop is exactly half a line) */
    float sp = r->c.lsize ? 2 * floorf(H / 540.0f + 0.5f) : floorf(H / 360.0f + 0.5f);
    sp = sp < 2 ? 2 : sp;
    int iw = W, ih = H, rows = r->c.rowmatch ? (int)(H / sp) : r->c.lines;
    if (r->c.lowres && H > rows) {
        ih = rows;
        iw = (int)((double)ih * W / H + 0.5);
        if (iw < 1) iw = 1;
    }
    const int snap = r->c.lowres && r->c.rowmatch && ih < H;
    if (!crt_targets(g, iw, ih, 1))
        return 0;
    tw_prepare(r, t, iw, ih);

    /* towers -> vertex data */
    int nf = 0;
    float *v = tg->verts;
    for (int i = 0; i < r->nbox && nf + 3 <= TWGL_MAXFACE; i++) {
        struct tw_face f[6];
        int n = tw_box_faces(r, &r->box[i], f);
        for (int k = 0; k < n; k++, nf++)
            for (int c = 0; c < 4; c++) {
                float *o = v + ((size_t)nf * 4 + c) * TWGL_VFLOATS;
                o[0] = f[k].p[c][0];
                o[1] = f[k].p[c][1];
                o[2] = f[k].p[c][2];
                o[3] = f[k].uv[c][0];
                o[4] = f[k].uv[c][1];
                o[5] = f[k].us;
                o[6] = f[k].vs;
                o[7] = f[k].base[0];
                o[8] = f[k].base[1];
                o[9] = f[k].base[2];
                o[10] = f[k].emit[0];
                o[11] = f[k].emit[1];
                o[12] = f[k].emit[2];
                o[13] = (float)f[k].cap;
            }
    }

    const float hp[4] = {r->hx, ih - r->hy, 1 / (0.42f * ih * 0.42f * ih), 6.0f / ih};
    g->BindFramebuffer(CRT_FRAMEBUFFER, g->fbo[CRT_T_SCENE]);
    glViewport(0, 0, iw, ih);

    /* haze background */
    GLuint p = tg->prog[TWGL_P_HAZE];
    g->UseProgram(p);
    g->Uniform4f(g->GetUniformLocation(p, "u_hp"), hp[0], hp[1], hp[2], hp[3]);
    g->Uniform1f(g->GetUniformLocation(p, "u_time"), t);
    crt_quad(g);

    /* towers */
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    p = tg->prog[TWGL_P_TOWER];
    g->UseProgram(p);
    const float zn = 0.2f, zf = 2000.0f;
    g->Uniform4f(g->GetUniformLocation(p, "u_proj"), r->fpx / (iw * 0.5f), r->fpx / (ih * 0.5f),
                 (zf + zn) / (zf - zn), -2 * zf * zn / (zf - zn));
    g->Uniform2f(g->GetUniformLocation(p, "u_fog"), r->fogn, 1 / (r->fogf - r->fogn));
    g->Uniform4f(g->GetUniformLocation(p, "u_hp"), hp[0], hp[1], hp[2], hp[3]);
    g->Uniform1f(g->GetUniformLocation(p, "u_time"), t);
    g->Uniform1i(g->GetUniformLocation(p, "u_grain"), 0);
    crt_bind_tex(g, 0, tg->grain);
    if (nf) {
        const GLsizei st = TWGL_VFLOATS * sizeof(float);
        g->BindBuffer(CRT_ARRAY_BUFFER, tg->vbo);
        g->BufferData(CRT_ARRAY_BUFFER, (crt_sizeiptr)nf * 4 * st, v, CRT_STREAM_DRAW);
        for (int a = 0; a < 4; a++)
            g->EnableVertexAttribArray((GLuint)a);
        g->VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (const void *)0);
        g->VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, st, (const void *)(3 * sizeof(float)));
        g->VertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (const void *)(7 * sizeof(float)));
        g->VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, st, (const void *)(10 * sizeof(float)));
        g->BindBuffer(CRT_ELEMENT_ARRAY_BUFFER, tg->ibo);
        glDrawElements(GL_TRIANGLES, nf * 6, GL_UNSIGNED_SHORT, (const void *)0);
        g->BindBuffer(CRT_ELEMENT_ARRAY_BUFFER, 0);
        for (int a = 0; a < 4; a++)
            g->DisableVertexAttribArray((GLuint)a);
        g->BindBuffer(CRT_ARRAY_BUFFER, 0);
    }
    glDisable(GL_DEPTH_TEST);

    /* floating lights: additive, always in front */
    if (r->norb) {
        float ov[TW_MAXORB * 4 * 8];
        int n = 0;
        for (int i = 0; i < r->norb; i++) {
            const struct tw_orb *o = &r->orb[i];
            float R = o->sigma * 3.5f;
            static const float cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (int c = 0; c < 4; c++, n++) {
                float px = o->x + cs[c][0] * R, py = o->y + cs[c][1] * R;
                float *q = &ov[n * 8];
                q[0] = px / iw * 2 - 1;
                q[1] = 1 - py / ih * 2;
                q[2] = cs[c][0] * R;
                q[3] = cs[c][1] * R;
                q[4] = o->col[0] * o->a;
                q[5] = o->col[1] * o->a;
                q[6] = o->col[2] * o->a;
                q[7] = o->sigma;
            }
        }
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        g->UseProgram(tg->prog[TWGL_P_ORB]);
        for (int a = 0; a < 3; a++)
            g->EnableVertexAttribArray((GLuint)a);
        g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), ov);
        g->VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), ov + 2);
        g->VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), ov + 4);
        for (int i = 0; i < r->norb; i++)
            glDrawArrays(GL_TRIANGLE_FAN, i * 4, 4);
        for (int a = 0; a < 3; a++)
            g->DisableVertexAttribArray((GLuint)a);
        glDisable(GL_BLEND);
    }

    /* the composite signal and phosphor persistence (the master CRT switch turns it all off),
     * bloom, and the much wider and fainter halation */
    const struct tw_cfg *c = &r->c;
    const int on = c->crt != 0;
    int cur = crt_composite(g, on, c->bleed, c->ring, c->crawl, c->noise, c->persist, dt);
    float bk = c->bloom, hk = on ? c->halo * 0.06f : 0;
    crt_glows(g, cur, bk, hk);

    /* to the target: scale up (lowres), add the glows, CRT, sRGB */
    static const float depth[4] = {0, 0.45f, 0.70f, 0.85f};
    float fd = r->fade < 1 ? r->fade : 1;
    struct crt_final f;
    memset(&f, 0, sizeof f);
    f.target = target;
    f.W = W;
    f.H = H;
    f.fade = fd * fd * (3 - 2 * fd);
    f.bk = bk;
    f.hk = hk;
    f.on = on;
    f.sp = sp;
    f.dep = depth[c->scan & 3];
    f.conv = on * c->conv * 0.003f;
    f.ilace = on && c->interlace && (g->frame & 1) ? floorf(sp * 0.5f) : 0.0f; /* whole pixels */
    f.snap = snap ? (float)ih : 0.0f;
    f.nearest = c->lowres && !c->smooth;
    if (on && on_t < CRT_POWER_LEN) { /* powering on: the raster variant over the whole target */
        f.raster = 1;
        f.vw = W;
        f.vh = H;
        f.map[0] = f.map[1] = 1;
        crt_power(on_t, f.power);
        f.dither = 1;
    }
    crt_final_draw(g, cur, &f);
    return 1;
}
