/* OpenGL renderer for sgb.h: takes the finished 256x224 SNES picture and runs it through the
 * same composite-video and CRT stages as towers (tw_gl.h): colour bleed, ringing, dot crawl,
 * noise, phosphor persistence, bloom, halation, scanlines, aperture grille, vignette,
 * convergence and interlace, with the settings menu on top.
 *
 * The picture is scaled by a whole number to fit (8:7 wide pixels with PIXEL ASPECT 8:7),
 * centred on black. Where the CRT stages run:
 *   NATIVE      the picture at its full size on screen
 *   QUARTER     half the width and height (a quarter of the pixels), scaled up
 *   SNES LINES  the SNES's own 256 x 224: every picture row is one scanline, and no
 *               interlace (the SNES drew 240p)
 * With the CRT look off it's plain sharp pixels.
 *
 * Needs OpenGL 2.1 (GLSL 1.20) plus framebuffer objects; on macOS the legacy profile. The
 * caller makes a context current and passes a function loader (wglGetProcAddress / dlsym). */
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <GL/gl.h>
#else
#ifndef GL_SILENCE_DEPRECATION
#define GL_SILENCE_DEPRECATION
#endif
#include <OpenGL/gl.h>
#endif
#include <stddef.h>
#include <stdio.h>

#include "sgb_menu.h"

#ifndef APIENTRY
#define APIENTRY
#endif

#define SGL_FRAGMENT_SHADER 0x8B30
#define SGL_VERTEX_SHADER 0x8B31
#define SGL_COMPILE_STATUS 0x8B81
#define SGL_LINK_STATUS 0x8B82
#define SGL_ARRAY_BUFFER 0x8892
#define SGL_FRAMEBUFFER 0x8D40
#define SGL_COLOR_ATTACHMENT0 0x8CE0
#define SGL_FRAMEBUFFER_COMPLETE 0x8CD5
#define SGL_RGBA16F 0x881A
#define SGL_CLAMP_TO_EDGE 0x812F
#define SGL_TEXTURE0 0x84C0
#define SGL_BGRA 0x80E1

typedef char sgl_char;

#define SGL_FUNCS(X)                                                                           \
    X(void, ActiveTexture, (GLenum))                                                           \
    X(GLuint, CreateShader, (GLenum))                                                          \
    X(void, ShaderSource, (GLuint, GLsizei, const sgl_char *const *, const GLint *))           \
    X(void, CompileShader, (GLuint))                                                           \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *))                                            \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, sgl_char *))                        \
    X(GLuint, CreateProgram, (void))                                                           \
    X(void, AttachShader, (GLuint, GLuint))                                                    \
    X(void, BindAttribLocation, (GLuint, GLuint, const sgl_char *))                            \
    X(void, LinkProgram, (GLuint))                                                             \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *))                                           \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, sgl_char *))                       \
    X(void, UseProgram, (GLuint))                                                              \
    X(GLint, GetUniformLocation, (GLuint, const sgl_char *))                                   \
    X(void, Uniform1i, (GLint, GLint))                                                         \
    X(void, Uniform1f, (GLint, GLfloat))                                                       \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat))                                              \
    X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                     \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                            \
    X(void, EnableVertexAttribArray, (GLuint))                                                 \
    X(void, DisableVertexAttribArray, (GLuint))                                                \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))    \
    X(void, BindBuffer, (GLenum, GLuint))                                                      \
    X(void, GenFramebuffers, (GLsizei, GLuint *))                                              \
    X(void, DeleteFramebuffers, (GLsizei, const GLuint *))                                     \
    X(void, BindFramebuffer, (GLenum, GLuint))                                                 \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                     \
    X(GLenum, CheckFramebufferStatus, (GLenum))

enum { SGL_P_PIC, SGL_P_COMP, SGL_P_BRIGHT, SGL_P_BLUR, SGL_P_FINAL, SGL_P_UI, SGL_NPROG };

/* colour targets: the scene, the composite signal (two, for persistence: each frame reads
 * the other), bloom and halation (quarter size, two each for the blur) */
enum { SGL_T_SCENE, SGL_T_COMP0, SGL_T_COMP1, SGL_T_BL0, SGL_T_BL1, SGL_T_HL0, SGL_T_HL1, SGL_NT };

#define SGL_UIQUADS 1024

struct sgl {
#define SGL_PTR(ret, name, args) ret(APIENTRY *name) args;
    SGL_FUNCS(SGL_PTR)
#undef SGL_PTR
    GLuint prog[SGL_NPROG];
    GLuint pic, font;
    GLuint fbo[SGL_NT], tex[SGL_NT];
    int sw, sh, qw, qh; /* current scene / quarter sizes */
    int comp_cur;       /* which composite buffer this frame writes */
    int fresh;          /* composite history is empty (just (re)created) */
    unsigned frame;
    float ui[SGL_UIQUADS * 6 * 8];
    char err[1024];
};

/* ---- shaders ---- */

static const char sgl_vs_quad[] =
    "#version 120\n"
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";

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

/* Composite video, as in tw_gl.h: luma soft with ringing, chroma at a much lower bandwidth,
 * dot crawl, noise, then back to RGB, plus phosphor persistence from the previous frame.
 * Filter sizes are in pixels of a 448-line picture, so it looks the same at any resolution. */
static const char sgl_fs_comp[] =
    "#version 120\n"
    "uniform sampler2D u_src, u_prev;\n"
    "uniform vec2 u_texel;  /* 1 / render size */\n"
    "uniform float u_px;    /* render pixels per 448-line pixel */\n"
    "uniform vec4 u_k;      /* colour bleed, ringing, dot crawl, noise (1 = medium) */\n"
    "uniform vec2 u_p;      /* persistence factor, frame number */\n"
    "varying vec2 v_uv;\n"
    "const mat3 TO_YIQ = mat3(0.299, 0.596, 0.211, 0.587, -0.274, -0.523, 0.114, -0.322, 0.312);\n"
    "const mat3 TO_RGB = mat3(1.0, 1.0, 1.0, 0.956, -0.272, -1.106, 0.621, -0.647, 1.703);\n"
    "vec3 sig(float dx) {\n"
    "  vec3 c = texture2D(u_src, v_uv + vec2(dx * u_texel.x * u_px, 0.0)).rgb;\n"
    "  return TO_YIQ * pow(max(c, 0.0), vec3(1.0 / 2.2));\n"
    "}\n"
    "float h1(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
    "void main() {\n"
    "  vec3 c0 = sig(0.0), m1 = sig(-1.0), p1 = sig(1.0), m2 = sig(-2.0), p2 = sig(2.0), m3 = sig(-3.0), p3 = sig(3.0);\n"
    "  float ys = 0.72 * c0.x + 0.28 * (m1.x + p1.x) - 0.10 * (m2.x + p2.x) - 0.04 * (m3.x + p3.x);\n"
    "  float Y = mix(c0.x, ys, u_k.y);\n"
    "  vec2 C = c0.yz;\n"
    "  if (u_k.x > 0.0) {\n"
    "    float sg = 2.6 * u_k.x; vec2 s = vec2(0.0); float n = 0.0;\n"
    "    for (int i = -10; i <= 10; i++) {\n"
    "      float fi = float(i), w = exp(-fi * fi / (2.0 * sg * sg));\n"
    "      s += w * sig(fi - 1.2 * u_k.x).yz; n += w;\n"
    "    }\n"
    "    C = s / n;\n"
    "  }\n"
    "  if (u_k.z > 0.0) {\n"
    "    vec2 pp = floor(gl_FragCoord.xy / u_px);\n"
    "    float ph = 1.5707963 * pp.x + 3.1415927 * (pp.y + u_p.y);\n"
    "    vec2 sc = vec2(cos(ph), sin(ph));\n"
    "    C += u_k.z * 0.9 * (c0.x - 0.5 * (m1.x + p1.x)) * sc;\n"
    "    Y += u_k.z * 0.30 * dot(p1.yz - m1.yz, sc);\n"
    "  }\n"
    "  if (u_k.w > 0.0) {\n"
    "    vec2 q = floor(gl_FragCoord.xy / u_px) + vec2(u_p.y * 13.0, u_p.y * 7.0);\n"
    "    Y += u_k.w * 0.05 * (h1(q) - 0.5);\n"
    "    C += u_k.w * 0.03 * (vec2(h1(q * 1.31 + 5.0), h1(q * 0.77 - 9.0)) - 0.5);\n"
    "  }\n"
    "  vec3 rgb = pow(max(TO_RGB * vec3(Y, C), 0.0), vec3(2.2));\n"
    "  rgb = max(rgb, texture2D(u_prev, v_uv).rgb * u_p.x);\n"
    "  gl_FragColor = vec4(rgb, 1.0);\n"
    "}\n";

static const char sgl_fs_bright[] =
    "#version 120\n"
    "uniform sampler2D u_src; uniform vec2 u_texel; uniform float u_thr;\n"
    "varying vec2 v_uv;\n"
    "vec3 tap(vec2 o) { return max(texture2D(u_src, v_uv + o * u_texel).rgb - u_thr, 0.0); }\n"
    "void main() {\n"
    "  gl_FragColor = vec4((tap(vec2(-1.0, -1.0)) + tap(vec2(1.0, -1.0)) + tap(vec2(-1.0, 1.0)) + tap(vec2(1.0, 1.0))) * 0.25, 1.0);\n"
    "}\n";

static const char sgl_fs_blur[] =
    "#version 120\n"
    "uniform sampler2D u_src; uniform vec2 u_step; uniform float u_rad;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "  vec3 s = vec3(0.0); float n = 0.0;\n"
    "  for (int i = -16; i <= 16; i++) {\n"
    "    float fi = float(i);\n"
    "    if (abs(fi) <= u_rad) { s += texture2D(u_src, v_uv + u_step * fi).rgb; n += 1.0; }\n"
    "  }\n"
    "  gl_FragColor = vec4(s / n, 1.0);\n"
    "}\n";

/* as tw_gl.h's, drawn into the picture's rectangle: scanlines count from its bottom edge */
static const char sgl_fs_final[] =
    "#version 120\n"
    "uniform sampler2D u_scene, u_bloom, u_halo; uniform float u_bk, u_hk;\n"
    "uniform vec4 u_crt; /* on, scanline period (px), scanline depth, brightness compensation */\n"
    "uniform vec2 u_ci;  /* convergence (uv at the edge), interlace offset (px) */\n"
    "uniform vec2 u_snap; /* picture rows (> 0: each drawn as one solid scanline), bottom edge y */\n"
    "uniform float u_dz;  /* output dither on */\n"
    "uniform vec4 u_map;  /* drawn area uv -> picture uv: scale, offset */\n"
    "uniform vec3 u_edge; /* linear colour outside the picture (extend) */\n"
    "uniform vec4 u_pw;   /* power-on: raster height (0..1), line glow, picture gain, width */\n"
    "uniform float u_lift; /* power-on: grey raster glow */\n"
    "varying vec2 v_uv;\n"
    "vec2 sn(vec2 uv) { if (u_snap.x > 0.0) uv.y = (floor(uv.y * u_snap.x) + 0.5) / u_snap.x; return uv; }\n"
    "void main() {\n"
    "  float yo = v_uv.y - 0.5, hh = 0.5 * u_pw.x;\n"
    "  vec2 rv = vec2(0.5 + (v_uv.x - 0.5) / u_pw.w, 0.5 + yo / u_pw.x); /* the raster squeezed into the band */\n"
    "  vec2 uv = rv * u_map.xy + u_map.zw;\n"
    "  vec2 d = (v_uv - 0.5) * u_ci.x;\n"
    "  vec3 c = vec3(texture2D(u_scene, sn(uv + d)).r, texture2D(u_scene, sn(uv)).g, texture2D(u_scene, sn(uv - d)).b);\n"
    "  if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) c = u_edge;\n"
    "  c += u_bk * texture2D(u_bloom, uv).rgb + u_hk * texture2D(u_halo, uv).rgb;\n"
    "  c = max(c, 0.0);\n"
    "  float band = clamp((hh - abs(yo)) * 400.0 + 0.5, 0.0, 1.0);\n"
    "  c = (c * u_pw.z + u_lift) * band + u_pw.y * vec3(0.92, 0.96, 1.0) * exp(-max(abs(yo) - hh, 0.0) * 40.0);\n"
    "  if (u_crt.x > 0.5) {\n"
    "    float f = (mod(gl_FragCoord.y - u_snap.y + u_ci.y, u_crt.y) + 0.5) / u_crt.y;\n"
    "    float scan = 1.0 - u_crt.z * (1.0 - sin(3.14159265 * f));\n"
    "    float col = mod(floor(gl_FragCoord.x), 3.0);\n"
    "    vec3 mask = vec3(0.82) + 0.18 * vec3(col < 0.5, col > 0.5 && col < 1.5, col > 1.5);\n"
    "    vec2 q = v_uv - 0.5;\n"
    "    float vig = 1.0 - 0.35 * pow(dot(q, q) * 2.0, 1.5);\n"
    "    c *= scan * mask * vig * u_crt.w;\n"
    "  }\n"
    "  float m = max(c.r, max(c.g, c.b)); if (m > 1.0) c /= m; /* keep the hue */\n"
    "  vec3 s = mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));\n"
    "  float dz = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;\n"
    "  gl_FragColor = vec4(s + u_dz * dz / 255.0, 1.0);\n"
    "}\n";

static const char sgl_vs_ui[] =
    "#version 120\n"
    "attribute vec2 a_pos; attribute vec2 a_uv; attribute vec4 a_col;\n"
    "uniform vec2 u_screen;\n"
    "varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "  v_uv = a_uv; v_col = a_col;\n"
    "  gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, 1.0 - a_pos.y / u_screen.y * 2.0, 0.0, 1.0);\n"
    "}\n";

static const char sgl_fs_ui[] =
    "#version 120\n"
    "uniform sampler2D u_font;\n"
    "varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "  float a = v_uv.x < 0.0 ? 1.0 : texture2D(u_font, v_uv).r;\n"
    "  gl_FragColor = vec4(v_col.rgb, v_col.a * a);\n"
    "}\n";

/* ---- the menu font (towers'): 5 x 7 pixels in a 6 x 8 cell ---- */

static const struct { char ch; const char *rows[7]; } sgl_glyphs[] = {
    {'A', {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    {'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
    {'C', {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
    {'D', {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."}},
    {'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
    {'F', {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
    {'G', {".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"}},
    {'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    {'I', {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'J', {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."}},
    {'K', {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
    {'L', {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
    {'M', {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}},
    {'N', {"#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"}},
    {'O', {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    {'P', {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
    {'Q', {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
    {'R', {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
    {'S', {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
    {'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
    {'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    {'V', {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
    {'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."}},
    {'X', {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
    {'Y', {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
    {'Z', {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
    {'0', {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
    {'1', {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'2', {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
    {'3', {"#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###."}},
    {'4', {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
    {'5', {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
    {'6', {"..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."}},
    {'7', {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
    {'8', {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
    {'9', {".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."}},
    {'-', {".....", ".....", ".....", "#####", ".....", ".....", "....."}},
    {'.', {".....", ".....", ".....", ".....", ".....", ".##..", ".##.."}},
    {',', {".....", ".....", ".....", ".....", ".##..", "..#..", ".#..."}},
    {'<', {"...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."}},
    {'>', {".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."}},
    {':', {".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."}},
    {'/', {"....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."}},
    {'+', {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."}},
    {'%', {"##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##"}},
    {'(', {"...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."}},
    {')', {".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."}},
    {'?', {".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."}},
    {'!', {"..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."}},
    {'=', {".....", ".....", "#####", ".....", "#####", ".....", "....."}},
};
#define SGL_FONT_W (96 * 6) /* ASCII 32..127, 6 x 8 cells in one row */

/* ---- setup ---- */

static inline int sgl_load(struct sgl *g, void *(*getproc)(const char *))
{
    char name[64];
#define SGL_LOAD(ret, fn, args)                                                                 \
    g->fn = (ret(APIENTRY *) args)getproc("gl" #fn);                                            \
    if (!g->fn) {                                                                               \
        snprintf(name, sizeof name, "gl%sEXT", #fn);                                            \
        g->fn = (ret(APIENTRY *) args)getproc(name);                                            \
    }                                                                                           \
    if (!g->fn) {                                                                               \
        snprintf(g->err, sizeof g->err, "OpenGL function gl%s is missing (needs OpenGL 2.1 with framebuffer objects)", #fn); \
        return 0;                                                                               \
    }
    SGL_FUNCS(SGL_LOAD)
#undef SGL_LOAD
    return 1;
}

static inline GLuint sgl_shader(struct sgl *g, GLenum type, const char *src)
{
    GLuint s = g->CreateShader(type);
    g->ShaderSource(s, 1, &src, NULL);
    g->CompileShader(s);
    GLint ok = 0;
    g->GetShaderiv(s, SGL_COMPILE_STATUS, &ok);
    if (!ok) {
        int o = snprintf(g->err, sizeof g->err, "shader compile failed:\n");
        g->GetShaderInfoLog(s, (GLsizei)(sizeof g->err - o), NULL, g->err + o);
        return 0;
    }
    return s;
}

static inline GLuint sgl_program(struct sgl *g, const char *vs, const char *fs, const char *const *attrs)
{
    GLuint v = sgl_shader(g, SGL_VERTEX_SHADER, vs);
    GLuint f = sgl_shader(g, SGL_FRAGMENT_SHADER, fs);
    if (!v || !f)
        return 0;
    GLuint p = g->CreateProgram();
    g->AttachShader(p, v);
    g->AttachShader(p, f);
    for (int i = 0; attrs[i]; i++)
        g->BindAttribLocation(p, (GLuint)i, attrs[i]);
    g->LinkProgram(p);
    GLint ok = 0;
    g->GetProgramiv(p, SGL_LINK_STATUS, &ok);
    if (!ok) {
        int o = snprintf(g->err, sizeof g->err, "shader link failed:\n");
        g->GetProgramInfoLog(p, (GLsizei)(sizeof g->err - o), NULL, g->err + o);
        return 0;
    }
    return p;
}

static inline void sgl_filter(GLint f)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, SGL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, SGL_CLAMP_TO_EDGE);
}

/* Sets up programs and textures. Returns 0 with g->err set on failure. */
static inline int sgl_init(struct sgl *g, void *(*getproc)(const char *))
{
    memset(g, 0, sizeof *g);
    if (!sgl_load(g, getproc))
        return 0;
    static const char *const a_quad[] = {"a_pos", NULL};
    static const char *const a_ui[] = {"a_pos", "a_uv", "a_col", NULL};
    if (!(g->prog[SGL_P_PIC] = sgl_program(g, sgl_vs_quad, sgl_fs_pic, a_quad)) ||
        !(g->prog[SGL_P_COMP] = sgl_program(g, sgl_vs_quad, sgl_fs_comp, a_quad)) ||
        !(g->prog[SGL_P_BRIGHT] = sgl_program(g, sgl_vs_quad, sgl_fs_bright, a_quad)) ||
        !(g->prog[SGL_P_BLUR] = sgl_program(g, sgl_vs_quad, sgl_fs_blur, a_quad)) ||
        !(g->prog[SGL_P_FINAL] = sgl_program(g, sgl_vs_quad, sgl_fs_final, a_quad)) ||
        !(g->prog[SGL_P_UI] = sgl_program(g, sgl_vs_ui, sgl_fs_ui, a_ui)))
        return 0;

    glGenTextures(1, &g->pic);
    glBindTexture(GL_TEXTURE_2D, g->pic);
    sgl_filter(GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SGB_W, SGB_H, 0, SGL_BGRA, GL_UNSIGNED_BYTE, NULL);

    static uint8_t font[8][SGL_FONT_W];
    memset(font, 0, sizeof font);
    for (size_t i = 0; i < sizeof sgl_glyphs / sizeof sgl_glyphs[0]; i++) {
        int x0 = (sgl_glyphs[i].ch - 32) * 6;
        for (int y = 0; y < 7; y++)
            for (int x = 0; x < 5; x++)
                if (sgl_glyphs[i].rows[y][x] == '#')
                    font[y][x0 + x] = 255;
    }
    glGenTextures(1, &g->font);
    glBindTexture(GL_TEXTURE_2D, g->font);
    sgl_filter(GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, SGL_FONT_W, 8, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, font);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static inline GLuint sgl_tex(int w, int h, GLenum fmt)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    sgl_filter(GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
    return t;
}

static inline void sgl_free_targets(struct sgl *g)
{
    if (!g->fbo[0])
        return;
    g->DeleteFramebuffers(SGL_NT, g->fbo);
    glDeleteTextures(SGL_NT, g->tex);
    memset(g->fbo, 0, sizeof g->fbo);
    memset(g->tex, 0, sizeof g->tex);
}

/* (Re)creates the render targets for a w x h scene; all start black. */
static inline int sgl_targets(struct sgl *g, int w, int h)
{
    if (g->fbo[0] && g->sw == w && g->sh == h)
        return 1;
    g->sw = w;
    g->sh = h;
    g->qw = (w + 3) / 4;
    g->qh = (h + 3) / 4;
    static const GLenum fmts[2] = {SGL_RGBA16F, GL_RGBA8}; /* 8-bit only if floats fail */
    for (int fi = 0; fi < 2; fi++) {
        sgl_free_targets(g);
        g->GenFramebuffers(SGL_NT, g->fbo);
        int ok = 1;
        for (int i = 0; i < SGL_NT; i++) {
            int quarter = i >= SGL_T_BL0;
            g->tex[i] = sgl_tex(quarter ? g->qw : w, quarter ? g->qh : h, fmts[fi]);
            g->BindFramebuffer(SGL_FRAMEBUFFER, g->fbo[i]);
            g->FramebufferTexture2D(SGL_FRAMEBUFFER, SGL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->tex[i], 0);
            ok = ok && g->CheckFramebufferStatus(SGL_FRAMEBUFFER) == SGL_FRAMEBUFFER_COMPLETE;
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        g->BindFramebuffer(SGL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (ok) {
            g->fresh = 1;
            return 1;
        }
    }
    snprintf(g->err, sizeof g->err, "can't create the framebuffers (%dx%d)", w, h);
    return 0;
}

/* ---- drawing ---- */

static inline void sgl_quad(struct sgl *g)
{
    static const float q[8] = {-1, -1, 1, -1, 1, 1, -1, 1};
    g->BindBuffer(SGL_ARRAY_BUFFER, 0);
    g->EnableVertexAttribArray(0);
    g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, q);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    g->DisableVertexAttribArray(0);
}

static inline void sgl_bind_tex(struct sgl *g, int unit, GLuint t)
{
    g->ActiveTexture(SGL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
}

static inline void sgl_pass(struct sgl *g, int to, GLuint from)
{
    g->BindFramebuffer(SGL_FRAMEBUFFER, g->fbo[to]);
    sgl_bind_tex(g, 0, from);
    sgl_quad(g);
}

/* quarter-size glow from `src`: bright pass above thr, then 2 x (horizontal + vertical) box
 * blur of radius rad into t0 (t1 is scratch) */
static inline void sgl_glow(struct sgl *g, GLuint src, float thr, float rad, int t0, int t1)
{
    glViewport(0, 0, g->qw, g->qh);
    GLuint p = g->prog[SGL_P_BRIGHT];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    g->Uniform2f(g->GetUniformLocation(p, "u_texel"), 1.0f / g->sw, 1.0f / g->sh);
    g->Uniform1f(g->GetUniformLocation(p, "u_thr"), thr);
    sgl_pass(g, t0, src);
    p = g->prog[SGL_P_BLUR];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    rad = rad < 1 ? 1 : rad > 16 ? 16 : floorf(rad + 0.5f);
    g->Uniform1f(g->GetUniformLocation(p, "u_rad"), rad);
    GLint ls = g->GetUniformLocation(p, "u_step");
    for (int pass = 0; pass < 2; pass++) {
        g->Uniform2f(ls, 1.0f / g->qw, 0);
        sgl_pass(g, t1, g->tex[t0]);
        g->Uniform2f(ls, 0, 1.0f / g->qh);
        sgl_pass(g, t0, g->tex[t1]);
    }
}

/* ---- menu overlay ---- */

static inline int sgl_ui_rect(struct sgl *g, int n, float x0, float y0, float x1, float y1, float u0, float v0,
                              float u1, float v1, const float col[4])
{
    if (n >= SGL_UIQUADS)
        return n;
    const float p[6][4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1},
                           {x0, y0, u0, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}};
    float *o = &g->ui[n * 6 * 8];
    for (int i = 0; i < 6; i++, o += 8) {
        o[0] = p[i][0];
        o[1] = p[i][1];
        o[2] = p[i][2];
        o[3] = p[i][3];
        memcpy(o + 4, col, 4 * sizeof(float));
    }
    return n + 1;
}

static inline int sgl_ui_text(struct sgl *g, int n, float x, float y, float k, const char *s, const float col[4])
{
    for (; *s; s++, x += 6 * k) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        if (ch <= 32 || ch > 127)
            continue;
        float u0 = (float)((ch - 32) * 6) / SGL_FONT_W, u1 = u0 + 6.0f / SGL_FONT_W;
        n = sgl_ui_rect(g, n, x, y, x + 6 * k, y + 8 * k, u0, 0, u1, 1, col);
    }
    return n;
}

/* The menu panel, as towers' (target bound, W x H). */
static inline void sgl_menu(struct sgl *g, const struct sm_view *v, int W, int H)
{
    float k = floorf(H / 270.0f + 0.5f); /* font pixel size: 4 at 1080p */
    if (k < 1) k = 1;
    const int cols = 32;
    const float cw = 6 * k, lh = 11 * k, pad = 2 * cw;
    float pw = cols * cw + 2 * pad, ph = (v->n + 3) * lh + 2 * pad;
    float x0 = floorf(W * 0.06f), y0 = floorf((H - ph) * 0.5f);
    static const float bg[4] = {0.02f, 0.03f, 0.10f, 0.84f}, edge[4] = {0.35f, 0.45f, 0.95f, 0.9f};
    static const float bar[4] = {0.15f, 0.30f, 0.85f, 0.55f}, title[4] = {0.75f, 0.85f, 1.0f, 1.0f};
    static const float text[4] = {0.82f, 0.86f, 0.95f, 1.0f}, dim[4] = {0.45f, 0.52f, 0.70f, 1.0f};
    static const float hi[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int n = 0;
    n = sgl_ui_rect(g, n, x0, y0, x0 + pw, y0 + ph, -1, 0, -1, 0, bg);
    n = sgl_ui_rect(g, n, x0, y0, x0 + pw, y0 + k, -1, 0, -1, 0, edge);
    n = sgl_ui_rect(g, n, x0, y0 + ph - k, x0 + pw, y0 + ph, -1, 0, -1, 0, edge);
    float x = x0 + pad, y = y0 + pad;
    n = sgl_ui_text(g, n, x, y, k, v->title, title);
    y += lh;
    n = sgl_ui_rect(g, n, x, y, x + cols * cw, y + k, -1, 0, -1, 0, edge);
    y += lh * 0.5f;
    for (int i = 0; i < v->n; i++, y += lh) {
        int sel = i == v->sel;
        if (sel)
            n = sgl_ui_rect(g, n, x - cw * 0.5f, y - k * 1.5f, x + (cols + 0.5f) * cw, y + 9.5f * k, -1, 0, -1, 0, bar);
        n = sgl_ui_text(g, n, x, y, k, v->label[i], sel ? hi : text);
        char val[24];
        if (v->kind[i] == SM_SUB)
            snprintf(val, sizeof val, ">");
        else if (v->value[i][0])
            snprintf(val, sizeof val, sel ? "< %s >" : "%s", v->value[i]);
        else
            val[0] = 0;
        n = sgl_ui_text(g, n, x + (cols - (float)strlen(val)) * cw, y, k, val, sel ? hi : text);
    }
    y += lh * 0.5f;
    n = sgl_ui_text(g, n, x, y, k, "ENTER OK  RSHIFT BACK  ARROWS", dim);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    GLuint p = g->prog[SGL_P_UI];
    g->UseProgram(p);
    g->Uniform2f(g->GetUniformLocation(p, "u_screen"), (float)W, (float)H);
    g->Uniform1i(g->GetUniformLocation(p, "u_font"), 0);
    sgl_bind_tex(g, 0, g->font);
    g->BindBuffer(SGL_ARRAY_BUFFER, 0);
    for (int a = 0; a < 3; a++)
        g->EnableVertexAttribArray((GLuint)a);
    g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui);
    g->VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui + 2);
    g->VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui + 4);
    glDrawArrays(GL_TRIANGLES, 0, n * 6);
    for (int a = 0; a < 3; a++)
        g->DisableVertexAttribArray((GLuint)a);
    sgl_bind_tex(g, 0, 0);
    glDisable(GL_BLEND);
}

/* ---- frame ---- */

/* CRT power-on, t seconds after the screen turned on: a bright line in the middle opens up
 * to the full raster (0 .. 0.4 s), glowing while it's thin; the raster is a little grey and
 * overscanned at first, and the picture comes up as the tube warms (to ~1.5 s).
 * out: raster height, line glow, picture gain, width, grey lift. */
static inline void sgl_power(float t, float out[5])
{
    float h = 1, line = 0, gain = 1, w = 1, lift = 0;
    if (t < 2.0f) {
        if (t < 0.06f) {
            h = 0.004f;
            line = 2.5f * t / 0.06f;
        } else if (t < 0.40f) {
            float u = (t - 0.06f) / 0.34f;
            u = 1 - (1 - u) * (1 - u) * (1 - u); /* ease out */
            h = 0.004f + 0.996f * u;
            line = 0.01f / h > 2.5f ? 2.5f : 0.01f / h;
            line *= 1 - u; /* gone once it's open */
        }
        lift = t < 0.06f ? 0 : 0.05f * expf(-(t - 0.06f) * 5.0f);
        gain = 0.55f + 0.45f * (1 - expf(-t * 2.5f));
        w = 1 + 0.04f * expf(-t * 4.0f);
    }
    out[0] = h;
    out[1] = line;
    out[2] = gain;
    out[3] = w;
    out[4] = lift;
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

/* Renders s->frame into framebuffer `target` (0 = the window), W x H pixels, with the menu
 * on top when `menu` is given. dt = seconds since the last frame (for persistence).
 * Returns 0 with g->err set on failure. */
static inline int sgl_render(struct sgl *g, const struct sgb *s, float dt, int W, int H, GLuint target,
                             const struct sm_view *menu)
{
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    g->frame++;
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    const struct sgb_cfg *c = &s->c;
    if (s->off) { /* screen off: just black (and the menu), nothing left to persist */
        g->BindFramebuffer(SGL_FRAMEBUFFER, target);
        glViewport(0, 0, W, H);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (menu)
            sgl_menu(g, menu, W, H);
        g->UseProgram(0);
        g->fresh = 1;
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
    if (!sgl_targets(g, iw, ih))
        return 0;

    /* the picture -> linear scene (sharp pixels) */
    glBindTexture(GL_TEXTURE_2D, g->pic);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SGB_W, SGB_H, SGL_BGRA, GL_UNSIGNED_BYTE, s->frame);
    glViewport(0, 0, iw, ih);
    GLuint p = g->prog[SGL_P_PIC];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_pic"), 0);
    sgl_pass(g, SGL_T_SCENE, g->pic);

    /* composite signal and phosphor persistence */
    int cur = SGL_T_COMP0 + g->comp_cur, prev = SGL_T_COMP0 + !g->comp_cur;
    float pk = 0;
    if (on && c->persist && !g->fresh) {
        static const float base[4] = {0, 0.40f, 0.55f, 0.70f}; /* left per 1/60 s */
        float d = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
        pk = powf(base[c->persist & 3], d * 60);
    }
    glViewport(0, 0, iw, ih);
    p = g->prog[SGL_P_COMP];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    g->Uniform1i(g->GetUniformLocation(p, "u_prev"), 1);
    g->Uniform2f(g->GetUniformLocation(p, "u_texel"), 1.0f / iw, 1.0f / ih);
    g->Uniform1f(g->GetUniformLocation(p, "u_px"), ih / 448.0f);
    g->Uniform4f(g->GetUniformLocation(p, "u_k"), on * c->bleed * 0.5f, on * c->ring * 0.5f, on * c->crawl * 0.5f,
                 on * c->noise * 0.5f);
    g->Uniform2f(g->GetUniformLocation(p, "u_p"), pk, (float)(g->frame & 1023));
    sgl_bind_tex(g, 1, g->tex[prev]);
    sgl_pass(g, cur, g->tex[SGL_T_SCENE]);
    sgl_bind_tex(g, 1, 0);
    g->comp_cur = !g->comp_cur;
    g->fresh = 0;

    /* bloom, and the much wider and fainter halation */
    float bk = on ? c->bloom : 0, hk = on ? c->halo * 0.06f : 0;
    float rad = 3.0f * g->qh / 112.0f;
    if (bk > 0)
        sgl_glow(g, g->tex[cur], 0.45f, rad, SGL_T_BL0, SGL_T_BL1);
    if (hk > 0)
        sgl_glow(g, g->tex[cur], 0.0f, rad * 2.5f, SGL_T_HL0, SGL_T_HL1);

    /* to the target: scale up, glows, CRT, sRGB. Letterbox: black around the picture.
     * Extend: the whole target, with the border's outer colour around it (same CRT). */
    g->BindFramebuffer(SGL_FRAMEBUFFER, target);
    glViewport(0, 0, W, H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    int gy0 = H - py - ph; /* GL: from the bottom */
    p = g->prog[SGL_P_FINAL];
    g->UseProgram(p);
    if (c->bg) {
        glViewport(0, 0, W, H);
        g->Uniform4f(g->GetUniformLocation(p, "u_map"), (float)W / pw, (float)H / ph, -(float)px / pw,
                     -(float)gy0 / ph);
    } else {
        glViewport(px, gy0, pw, ph);
        g->Uniform4f(g->GetUniformLocation(p, "u_map"), 1, 1, 0, 0);
    }
    float e[3];
    for (int ch = 0; ch < 3; ch++) {
        float v = (float)(s->edge >> (16 - 8 * ch) & 255) / 255.0f;
        e[ch] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
    }
    g->Uniform3f(g->GetUniformLocation(p, "u_edge"), e[0], e[1], e[2]);
    float pwr[5] = {1, 0, 1, 1, 0};
    if (on)
        sgl_power(s->on_t, pwr);
    g->Uniform4f(g->GetUniformLocation(p, "u_pw"), pwr[0], pwr[1], pwr[2], pwr[3]);
    g->Uniform1f(g->GetUniformLocation(p, "u_lift"), pwr[4]);
    g->Uniform1i(g->GetUniformLocation(p, "u_scene"), 0);
    g->Uniform1i(g->GetUniformLocation(p, "u_bloom"), 1);
    g->Uniform1i(g->GetUniformLocation(p, "u_halo"), 2);
    g->Uniform1f(g->GetUniformLocation(p, "u_bk"), bk > 0 ? bk : 0);
    g->Uniform1f(g->GetUniformLocation(p, "u_hk"), hk);
    /* scanline period: one per picture row in SNES LINES; else fine ~360 / TV ~270 lines with
     * an even period (so the interlace hop is exactly half a line) */
    float sp = lines ? (float)ph / SGB_H : c->lsize ? 2 * floorf(H / 540.0f + 0.5f) : floorf(H / 360.0f + 0.5f);
    if (!lines && sp < 2)
        sp = 2;
    static const float depth[4] = {0, 0.45f, 0.70f, 0.85f};
    float dep = sp >= 2 ? depth[c->scan & 3] : 0;
    float comp = 1 / ((1 - dep * 0.363f) * 0.88f * 0.95f); /* what lines, grille and vignette take */
    g->Uniform4f(g->GetUniformLocation(p, "u_crt"), (float)on, sp, dep, comp);
    g->Uniform2f(g->GetUniformLocation(p, "u_ci"), on * c->conv * 0.003f,
                 on && !lines && c->interlace && (g->frame & 1) ? floorf(sp * 0.5f) : 0.0f);
    g->Uniform2f(g->GetUniformLocation(p, "u_snap"), lines ? (float)SGB_H : 0.0f, (float)gy0);
    g->Uniform1f(g->GetUniformLocation(p, "u_dz"), (float)on);
    sgl_bind_tex(g, 0, g->tex[cur]);
    GLint filt = on ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    sgl_bind_tex(g, 1, g->tex[SGL_T_BL0]);
    sgl_bind_tex(g, 2, g->tex[SGL_T_HL0]);
    sgl_quad(g);
    sgl_bind_tex(g, 2, 0);
    sgl_bind_tex(g, 1, 0);
    sgl_bind_tex(g, 0, g->tex[cur]); /* back to linear for the next frame's glow passes */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    sgl_bind_tex(g, 0, 0);
    glViewport(0, 0, W, H);
    if (menu)
        sgl_menu(g, menu, W, H);
    g->UseProgram(0);
    if (glGetError() == GL_OUT_OF_MEMORY) {
        snprintf(g->err, sizeof g->err, "OpenGL ran out of memory");
        return 0;
    }
    return 1;
}
