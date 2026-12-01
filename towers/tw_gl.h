/* OpenGL renderer for towers.h: draws the scene into a float framebuffer (haze background,
 * towers with grain, cap edges and distance fog into the haze, floating lights on top),
 * runs it through a composite-video pass (colour bleed, ringing, dot crawl, noise) with
 * phosphor persistence, adds bloom and halation, and writes it to the target through a CRT
 * (scanlines, aperture grille, vignette, convergence, interlace) as sRGB, with the settings
 * menu on top.
 *
 * Needs OpenGL 2.1 (GLSL 1.20) plus framebuffer objects: any Windows GPU from the last
 * ~15 years; on macOS the legacy profile. The caller makes a context current and passes a
 * function loader (wglGetProcAddress / dlsym).
 *
 * Native mode renders at the target size; lowres renders at `lines` rows and scales up
 * (smooth or blocky). */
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

#include "tw_menu.h"

#ifndef APIENTRY
#define APIENTRY
#endif

#define TWGL_FRAGMENT_SHADER 0x8B30
#define TWGL_VERTEX_SHADER 0x8B31
#define TWGL_COMPILE_STATUS 0x8B81
#define TWGL_LINK_STATUS 0x8B82
#define TWGL_ARRAY_BUFFER 0x8892
#define TWGL_ELEMENT_ARRAY_BUFFER 0x8893
#define TWGL_STATIC_DRAW 0x88E4
#define TWGL_STREAM_DRAW 0x88E0
#define TWGL_FRAMEBUFFER 0x8D40
#define TWGL_RENDERBUFFER 0x8D41
#define TWGL_COLOR_ATTACHMENT0 0x8CE0
#define TWGL_DEPTH_ATTACHMENT 0x8D00
#define TWGL_FRAMEBUFFER_COMPLETE 0x8CD5
#define TWGL_DEPTH_COMPONENT24 0x81A6
#define TWGL_RGBA16F 0x881A
#define TWGL_CLAMP_TO_EDGE 0x812F
#define TWGL_GENERATE_MIPMAP 0x8191
#define TWGL_TEXTURE0 0x84C0

typedef char twgl_char;
typedef ptrdiff_t twgl_sizeiptr;

#define TWGL_FUNCS(X)                                                                          \
    X(void, ActiveTexture, (GLenum))                                                           \
    X(GLuint, CreateShader, (GLenum))                                                          \
    X(void, ShaderSource, (GLuint, GLsizei, const twgl_char *const *, const GLint *))          \
    X(void, CompileShader, (GLuint))                                                           \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *))                                            \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, twgl_char *))                       \
    X(GLuint, CreateProgram, (void))                                                           \
    X(void, AttachShader, (GLuint, GLuint))                                                    \
    X(void, BindAttribLocation, (GLuint, GLuint, const twgl_char *))                           \
    X(void, LinkProgram, (GLuint))                                                             \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *))                                           \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, twgl_char *))                      \
    X(void, UseProgram, (GLuint))                                                              \
    X(GLint, GetUniformLocation, (GLuint, const twgl_char *))                                  \
    X(void, Uniform1i, (GLint, GLint))                                                         \
    X(void, Uniform1f, (GLint, GLfloat))                                                       \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat))                                              \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                            \
    X(void, EnableVertexAttribArray, (GLuint))                                                 \
    X(void, DisableVertexAttribArray, (GLuint))                                                \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))    \
    X(void, GenBuffers, (GLsizei, GLuint *))                                                   \
    X(void, BindBuffer, (GLenum, GLuint))                                                      \
    X(void, BufferData, (GLenum, twgl_sizeiptr, const void *, GLenum))                         \
    X(void, GenFramebuffers, (GLsizei, GLuint *))                                              \
    X(void, DeleteFramebuffers, (GLsizei, const GLuint *))                                     \
    X(void, BindFramebuffer, (GLenum, GLuint))                                                 \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                     \
    X(void, GenRenderbuffers, (GLsizei, GLuint *))                                             \
    X(void, DeleteRenderbuffers, (GLsizei, const GLuint *))                                    \
    X(void, BindRenderbuffer, (GLenum, GLuint))                                                \
    X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                           \
    X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                         \
    X(GLenum, CheckFramebufferStatus, (GLenum))

enum {
    TWGL_P_HAZE, TWGL_P_TOWER, TWGL_P_ORB, TWGL_P_COMP, TWGL_P_BRIGHT, TWGL_P_BLUR, TWGL_P_FINAL, TWGL_P_UI,
    TWGL_NPROG
};

/* colour targets: the scene (with depth), the composite signal (two, for persistence: each
 * frame reads the other), bloom and halation (quarter size, two each for the blur) */
enum { TWGL_T_SCENE, TWGL_T_COMP0, TWGL_T_COMP1, TWGL_T_BL0, TWGL_T_BL1, TWGL_T_HL0, TWGL_T_HL1, TWGL_NT };

#define TWGL_VFLOATS 14 /* pos 3, uv 2, uv scale 2, base 3, emit 3, cap 1 */
#define TWGL_MAXFACE (TW_MAXBOX * 3)
#define TWGL_UIQUADS 1024

struct twgl {
#define TWGL_PTR(ret, name, args) ret(APIENTRY *name) args;
    TWGL_FUNCS(TWGL_PTR)
#undef TWGL_PTR
    GLuint prog[TWGL_NPROG];
    GLuint vbo, ibo, grain, font;
    GLuint fbo[TWGL_NT], tex[TWGL_NT], rb_depth;
    int sw, sh, qw, qh; /* current scene / quarter sizes */
    int comp_cur;       /* which composite buffer this frame writes */
    int fresh;          /* composite history is empty (just (re)created) */
    unsigned frame;
    float last_t;
    float *verts;
    float ui[TWGL_UIQUADS * 6 * 8];
    char err[1024];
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

static const char twgl_vs_quad[] =
    "#version 120\n"
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";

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

/* The picture as a composite video signal: to YIQ (on gamma-encoded values, like the real
 * thing), luma slightly soft with ringing, chroma at a much lower bandwidth (smeared and
 * lagging), dot crawl (luma detail leaks into chroma as rainbows, colour edges into luma
 * as crawling dots), noise, then back to RGB, plus phosphor persistence from the previous
 * frame. Filter sizes are in pixels of a 448-line picture, so it looks the same at any
 * resolution. */
static const char twgl_fs_comp[] =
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

static const char twgl_fs_bright[] =
    "#version 120\n"
    "uniform sampler2D u_src; uniform vec2 u_texel; uniform float u_thr;\n"
    "varying vec2 v_uv;\n"
    "vec3 tap(vec2 o) { return max(texture2D(u_src, v_uv + o * u_texel).rgb - u_thr, 0.0); }\n"
    "void main() {\n"
    "  /* 4 bilinear taps = a 4x4 box of the full-resolution picture */\n"
    "  gl_FragColor = vec4((tap(vec2(-1.0, -1.0)) + tap(vec2(1.0, -1.0)) + tap(vec2(-1.0, 1.0)) + tap(vec2(1.0, 1.0))) * 0.25, 1.0);\n"
    "}\n";

static const char twgl_fs_blur[] =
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

static const char twgl_fs_final[] =
    "#version 120\n"
    "uniform sampler2D u_scene, u_bloom, u_halo; uniform float u_bk, u_hk, u_fade;\n"
    "uniform vec4 u_crt; /* on, scanline period (px), scanline depth, brightness compensation */\n"
    "uniform vec2 u_ci;  /* convergence (uv at the edge), interlace offset (px) */\n"
    "uniform float u_snap; /* > 0: picture rows, each drawn as one solid scanline */\n"
    "varying vec2 v_uv;\n"
    "vec2 sn(vec2 uv) { if (u_snap > 0.0) uv.y = (floor(uv.y * u_snap) + 0.5) / u_snap; return uv; }\n"
    "void main() {\n"
    "  vec2 d = (v_uv - 0.5) * u_ci.x;\n"
    "  vec3 c = vec3(texture2D(u_scene, sn(v_uv + d)).r, texture2D(u_scene, sn(v_uv)).g, texture2D(u_scene, sn(v_uv - d)).b);\n"
    "  c += u_bk * texture2D(u_bloom, v_uv).rgb + u_hk * texture2D(u_halo, v_uv).rgb;\n"
    "  c = max(c, 0.0);\n"
    "  if (u_crt.x > 0.5) {\n"
    "    /* scanlines: whole pixels per line, so no moire; interlace shifts them every frame */\n"
    "    float f = (mod(gl_FragCoord.y + u_ci.y, u_crt.y) + 0.5) / u_crt.y;\n"
    "    float scan = 1.0 - u_crt.z * (1.0 - sin(3.14159265 * f));\n"
    "    /* aperture grille: R G B stripes */\n"
    "    float col = mod(floor(gl_FragCoord.x), 3.0);\n"
    "    vec3 mask = vec3(0.82) + 0.18 * vec3(col < 0.5, col > 0.5 && col < 1.5, col > 1.5);\n"
    "    vec2 q = v_uv - 0.5;\n"
    "    float vig = 1.0 - 0.35 * pow(dot(q, q) * 2.0, 1.5);\n"
    "    c *= scan * mask * vig * u_crt.w;\n"
    "  }\n"
    "  float m = max(c.r, max(c.g, c.b)); if (m > 1.0) c /= m; /* keep the hue */\n"
    "  vec3 s = mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));\n"
    "  float dz = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;\n"
    "  gl_FragColor = vec4((s + dz / 255.0) * u_fade, 1.0); /* dither: no banding in the haze */\n"
    "}\n";

/* menu: solid quads (uv.x < 0) and glyphs from the font texture, alpha blended, in pixels */
static const char twgl_vs_ui[] =
    "#version 120\n"
    "attribute vec2 a_pos; attribute vec2 a_uv; attribute vec4 a_col;\n"
    "uniform vec2 u_screen;\n"
    "varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "  v_uv = a_uv; v_col = a_col;\n"
    "  gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, 1.0 - a_pos.y / u_screen.y * 2.0, 0.0, 1.0);\n"
    "}\n";

static const char twgl_fs_ui[] =
    "#version 120\n"
    "uniform sampler2D u_font;\n"
    "varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "  float a = v_uv.x < 0.0 ? 1.0 : texture2D(u_font, v_uv).r;\n"
    "  gl_FragColor = vec4(v_col.rgb, v_col.a * a);\n"
    "}\n";

/* ---- the menu font: 5 x 7 pixels in a 6 x 8 cell ---- */

static const struct { char ch; const char *rows[7]; } twgl_glyphs[] = {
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
#define TWGL_FONT_W (96 * 6) /* ASCII 32..127, 6 x 8 cells in one row */

/* ---- setup ---- */

static inline int twgl_load(struct twgl *g, void *(*getproc)(const char *))
{
    char name[64];
#define TWGL_LOAD(ret, fn, args)                                                                \
    g->fn = (ret(APIENTRY *) args)getproc("gl" #fn);                                            \
    if (!g->fn) {                                                                               \
        snprintf(name, sizeof name, "gl%sEXT", #fn);                                            \
        g->fn = (ret(APIENTRY *) args)getproc(name);                                            \
    }                                                                                           \
    if (!g->fn) {                                                                               \
        snprintf(g->err, sizeof g->err, "OpenGL function gl%s is missing (needs OpenGL 2.1 with framebuffer objects)", #fn); \
        return 0;                                                                               \
    }
    TWGL_FUNCS(TWGL_LOAD)
#undef TWGL_LOAD
    return 1;
}

static inline GLuint twgl_shader(struct twgl *g, GLenum type, const char *a, const char *b)
{
    GLuint s = g->CreateShader(type);
    const twgl_char *src[2] = {a, b ? b : ""};
    g->ShaderSource(s, 2, src, NULL);
    g->CompileShader(s);
    GLint ok = 0;
    g->GetShaderiv(s, TWGL_COMPILE_STATUS, &ok);
    if (!ok) {
        int o = snprintf(g->err, sizeof g->err, "shader compile failed:\n");
        g->GetShaderInfoLog(s, (GLsizei)(sizeof g->err - o), NULL, g->err + o);
        return 0;
    }
    return s;
}

static inline GLuint twgl_program(struct twgl *g, const char *vs, const char *fs_head, const char *fs, const char *const *attrs)
{
    GLuint v = twgl_shader(g, TWGL_VERTEX_SHADER, vs, NULL);
    GLuint f = twgl_shader(g, TWGL_FRAGMENT_SHADER, fs_head, fs);
    if (!v || !f)
        return 0;
    GLuint p = g->CreateProgram();
    g->AttachShader(p, v);
    g->AttachShader(p, f);
    for (int i = 0; attrs[i]; i++)
        g->BindAttribLocation(p, (GLuint)i, attrs[i]);
    g->LinkProgram(p);
    GLint ok = 0;
    g->GetProgramiv(p, TWGL_LINK_STATUS, &ok);
    if (!ok) {
        int o = snprintf(g->err, sizeof g->err, "shader link failed:\n");
        g->GetProgramInfoLog(p, (GLsizei)(sizeof g->err - o), NULL, g->err + o);
        return 0;
    }
    return p;
}

/* Sets up programs, buffers and textures. Returns 0 with g->err set on failure. */
static inline int twgl_init(struct twgl *g, const struct tw *r, void *(*getproc)(const char *))
{
    memset(g, 0, sizeof *g);
    if (!twgl_load(g, getproc))
        return 0;
    static const char *const a_quad[] = {"a_pos", NULL};
    static const char *const a_tower[] = {"a_pos", "a_uv", "a_base", "a_emit", NULL};
    static const char *const a_orb[] = {"a_pos", "a_off", "a_col", NULL};
    static const char *const a_ui[] = {"a_pos", "a_uv", "a_col", NULL};
    if (!(g->prog[TWGL_P_HAZE] = twgl_program(g, twgl_vs_quad, twgl_common, twgl_fs_haze, a_quad)) ||
        !(g->prog[TWGL_P_TOWER] = twgl_program(g, twgl_vs_tower, twgl_common, twgl_fs_tower, a_tower)) ||
        !(g->prog[TWGL_P_ORB] = twgl_program(g, twgl_vs_orb, twgl_fs_orb, NULL, a_orb)) ||
        !(g->prog[TWGL_P_COMP] = twgl_program(g, twgl_vs_quad, twgl_fs_comp, NULL, a_quad)) ||
        !(g->prog[TWGL_P_BRIGHT] = twgl_program(g, twgl_vs_quad, twgl_fs_bright, NULL, a_quad)) ||
        !(g->prog[TWGL_P_BLUR] = twgl_program(g, twgl_vs_quad, twgl_fs_blur, NULL, a_quad)) ||
        !(g->prog[TWGL_P_FINAL] = twgl_program(g, twgl_vs_quad, twgl_fs_final, NULL, a_quad)) ||
        !(g->prog[TWGL_P_UI] = twgl_program(g, twgl_vs_ui, twgl_fs_ui, NULL, a_ui)))
        return 0;

    g->verts = malloc((size_t)TWGL_MAXFACE * 4 * TWGL_VFLOATS * sizeof(float));
    uint16_t *idx = malloc((size_t)TWGL_MAXFACE * 6 * sizeof(uint16_t));
    if (!g->verts || !idx) {
        snprintf(g->err, sizeof g->err, "out of memory");
        free(idx);
        return 0;
    }
    for (int i = 0; i < TWGL_MAXFACE; i++) {
        uint16_t b = (uint16_t)(i * 4);
        uint16_t q[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
        memcpy(&idx[i * 6], q, sizeof q);
    }
    g->GenBuffers(1, &g->vbo);
    g->GenBuffers(1, &g->ibo);
    g->BindBuffer(TWGL_ELEMENT_ARRAY_BUFFER, g->ibo);
    g->BufferData(TWGL_ELEMENT_ARRAY_BUFFER, (twgl_sizeiptr)TWGL_MAXFACE * 6 * sizeof(uint16_t), idx, TWGL_STATIC_DRAW);
    g->BindBuffer(TWGL_ELEMENT_ARRAY_BUFFER, 0);
    free(idx);

    /* grain: stored / 1.25 so it fits a byte; mipmapped so it doesn't shimmer at 1080p */
    uint8_t tex[TW_TEX * TW_TEX];
    for (int i = 0; i < TW_TEX * TW_TEX; i++) {
        float v = r->tex[i] / 1.25f * 255 + 0.5f;
        tex[i] = (uint8_t)(v > 255 ? 255 : v);
    }
    glGenTextures(1, &g->grain);
    glBindTexture(GL_TEXTURE_2D, g->grain);
    glTexParameteri(GL_TEXTURE_2D, TWGL_GENERATE_MIPMAP, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, TW_TEX, TW_TEX, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, tex);

    /* menu font */
    static uint8_t font[8][TWGL_FONT_W];
    memset(font, 0, sizeof font);
    for (size_t i = 0; i < sizeof twgl_glyphs / sizeof twgl_glyphs[0]; i++) {
        int x0 = (twgl_glyphs[i].ch - 32) * 6;
        for (int y = 0; y < 7; y++)
            for (int x = 0; x < 5; x++)
                if (twgl_glyphs[i].rows[y][x] == '#')
                    font[y][x0 + x] = 255;
    }
    glGenTextures(1, &g->font);
    glBindTexture(GL_TEXTURE_2D, g->font);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, TWGL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, TWGL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, TWGL_FONT_W, 8, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, font);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static inline GLuint twgl_tex(int w, int h, GLenum fmt)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, TWGL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, TWGL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
    return t;
}

static inline void twgl_free_targets(struct twgl *g)
{
    if (!g->fbo[0])
        return;
    g->DeleteFramebuffers(TWGL_NT, g->fbo);
    g->DeleteRenderbuffers(1, &g->rb_depth);
    glDeleteTextures(TWGL_NT, g->tex);
    memset(g->fbo, 0, sizeof g->fbo);
    memset(g->tex, 0, sizeof g->tex);
}

/* (Re)creates the render targets for a w x h picture; all start black. */
static inline int twgl_targets(struct twgl *g, int w, int h)
{
    if (g->fbo[0] && g->sw == w && g->sh == h)
        return 1;
    twgl_free_targets(g);
    g->sw = w;
    g->sh = h;
    g->qw = (w + 3) / 4;
    g->qh = (h + 3) / 4;
    static const GLenum fmts[2] = {TWGL_RGBA16F, GL_RGBA8}; /* 8-bit only if floats fail */
    for (int fi = 0; fi < 2; fi++) {
        twgl_free_targets(g);
        g->GenFramebuffers(TWGL_NT, g->fbo);
        g->GenRenderbuffers(1, &g->rb_depth);
        g->BindRenderbuffer(TWGL_RENDERBUFFER, g->rb_depth);
        g->RenderbufferStorage(TWGL_RENDERBUFFER, TWGL_DEPTH_COMPONENT24, w, h);
        int ok = 1;
        for (int i = 0; i < TWGL_NT; i++) {
            int quarter = i >= TWGL_T_BL0;
            g->tex[i] = twgl_tex(quarter ? g->qw : w, quarter ? g->qh : h, fmts[fi]);
            g->BindFramebuffer(TWGL_FRAMEBUFFER, g->fbo[i]);
            g->FramebufferTexture2D(TWGL_FRAMEBUFFER, TWGL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->tex[i], 0);
            if (i == TWGL_T_SCENE)
                g->FramebufferRenderbuffer(TWGL_FRAMEBUFFER, TWGL_DEPTH_ATTACHMENT, TWGL_RENDERBUFFER, g->rb_depth);
            ok = ok && g->CheckFramebufferStatus(TWGL_FRAMEBUFFER) == TWGL_FRAMEBUFFER_COMPLETE;
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        g->BindFramebuffer(TWGL_FRAMEBUFFER, 0);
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

static inline void twgl_quad(struct twgl *g)
{
    static const float q[8] = {-1, -1, 1, -1, 1, 1, -1, 1};
    g->BindBuffer(TWGL_ARRAY_BUFFER, 0);
    g->EnableVertexAttribArray(0);
    g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, q);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    g->DisableVertexAttribArray(0);
}

static inline void twgl_bind_tex(struct twgl *g, int unit, GLuint t)
{
    g->ActiveTexture(TWGL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
}

/* draws target `to` from texture `from` with the current program and viewport */
static inline void twgl_pass(struct twgl *g, int to, GLuint from)
{
    g->BindFramebuffer(TWGL_FRAMEBUFFER, g->fbo[to]);
    twgl_bind_tex(g, 0, from);
    twgl_quad(g);
}

/* quarter-size glow from `src`: bright pass above thr, then 2 x (horizontal + vertical) box
 * blur of radius rad into t0 (t1 is scratch) */
static inline void twgl_glow(struct twgl *g, GLuint src, float thr, float rad, int t0, int t1)
{
    glViewport(0, 0, g->qw, g->qh);
    GLuint p = g->prog[TWGL_P_BRIGHT];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    g->Uniform2f(g->GetUniformLocation(p, "u_texel"), 1.0f / g->sw, 1.0f / g->sh);
    g->Uniform1f(g->GetUniformLocation(p, "u_thr"), thr);
    twgl_pass(g, t0, src);
    p = g->prog[TWGL_P_BLUR];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    rad = rad < 1 ? 1 : rad > 16 ? 16 : floorf(rad + 0.5f);
    g->Uniform1f(g->GetUniformLocation(p, "u_rad"), rad);
    GLint ls = g->GetUniformLocation(p, "u_step");
    for (int pass = 0; pass < 2; pass++) {
        g->Uniform2f(ls, 1.0f / g->qw, 0);
        twgl_pass(g, t1, g->tex[t0]);
        g->Uniform2f(ls, 0, 1.0f / g->qh);
        twgl_pass(g, t0, g->tex[t1]);
    }
}

/* ---- menu overlay ---- */

static inline int twgl_ui_rect(struct twgl *g, int n, float x0, float y0, float x1, float y1, float u0, float v0,
                               float u1, float v1, const float col[4])
{
    if (n >= TWGL_UIQUADS)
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

static inline int twgl_ui_text(struct twgl *g, int n, float x, float y, float k, const char *s, const float col[4])
{
    for (; *s; s++, x += 6 * k) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        if (ch <= 32 || ch > 127)
            continue;
        float u0 = (float)((ch - 32) * 6) / TWGL_FONT_W, u1 = u0 + 6.0f / TWGL_FONT_W;
        n = twgl_ui_rect(g, n, x, y, x + 6 * k, y + 8 * k, u0, 0, u1, 1, col);
    }
    return n;
}

/* The menu panel, PS2-menu blue, on top of the finished picture (target bound, W x H). */
static inline void twgl_menu(struct twgl *g, const struct tm_view *v, int W, int H)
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
    n = twgl_ui_rect(g, n, x0, y0, x0 + pw, y0 + ph, -1, 0, -1, 0, bg);
    n = twgl_ui_rect(g, n, x0, y0, x0 + pw, y0 + k, -1, 0, -1, 0, edge);
    n = twgl_ui_rect(g, n, x0, y0 + ph - k, x0 + pw, y0 + ph, -1, 0, -1, 0, edge);
    float x = x0 + pad, y = y0 + pad;
    n = twgl_ui_text(g, n, x, y, k, v->title, title);
    y += lh;
    n = twgl_ui_rect(g, n, x, y, x + cols * cw, y + k, -1, 0, -1, 0, edge);
    y += lh * 0.5f;
    for (int i = 0; i < v->n; i++, y += lh) {
        int sel = i == v->sel;
        if (sel)
            n = twgl_ui_rect(g, n, x - cw * 0.5f, y - k * 1.5f, x + (cols + 0.5f) * cw, y + 9.5f * k, -1, 0, -1, 0, bar);
        n = twgl_ui_text(g, n, x, y, k, v->label[i], sel ? hi : text);
        char val[24];
        if (v->kind[i] == TM_SUB)
            snprintf(val, sizeof val, ">");
        else if (v->value[i][0])
            snprintf(val, sizeof val, sel ? "< %s >" : "%s", v->value[i]);
        else
            val[0] = 0;
        n = twgl_ui_text(g, n, x + (cols - (float)strlen(val)) * cw, y, k, val, sel ? hi : text);
    }
    y += lh * 0.5f;
    n = twgl_ui_text(g, n, x, y, k, "ENTER OK  RSHIFT BACK  ARROWS", dim);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    GLuint p = g->prog[TWGL_P_UI];
    g->UseProgram(p);
    g->Uniform2f(g->GetUniformLocation(p, "u_screen"), (float)W, (float)H);
    g->Uniform1i(g->GetUniformLocation(p, "u_font"), 0);
    twgl_bind_tex(g, 0, g->font);
    g->BindBuffer(TWGL_ARRAY_BUFFER, 0);
    for (int a = 0; a < 3; a++)
        g->EnableVertexAttribArray((GLuint)a);
    g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui);
    g->VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui + 2);
    g->VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui + 4);
    glDrawArrays(GL_TRIANGLES, 0, n * 6);
    for (int a = 0; a < 3; a++)
        g->DisableVertexAttribArray((GLuint)a);
    twgl_bind_tex(g, 0, 0);
    glDisable(GL_BLEND);
}

/* ---- frame ---- */

/* Renders the scene for animation time t into framebuffer `target` (0 = the window), which
 * is W x H pixels, with the menu on top when `menu` is given. Returns 0 with g->err set on
 * failure. */
static inline int twgl_render(struct twgl *g, struct tw *r, float t, int W, int H, GLuint target,
                              const struct tm_view *menu)
{
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    float dt = t - g->last_t;
    dt = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
    g->last_t = t;
    g->frame++;
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    if (r->fade <= 0) { /* black screen: nothing to draw but the menu */
        g->BindFramebuffer(TWGL_FRAMEBUFFER, target);
        glViewport(0, 0, W, H);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        g->fresh = 1; /* no trails from before the black */
        if (menu)
            twgl_menu(g, menu, W, H);
        g->UseProgram(0);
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
    if (!twgl_targets(g, iw, ih))
        return 0;
    tw_prepare(r, t, iw, ih);

    /* towers -> vertex data */
    int nf = 0;
    float *v = g->verts;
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
    g->BindFramebuffer(TWGL_FRAMEBUFFER, g->fbo[TWGL_T_SCENE]);
    glViewport(0, 0, iw, ih);

    /* haze background */
    GLuint p = g->prog[TWGL_P_HAZE];
    g->UseProgram(p);
    g->Uniform4f(g->GetUniformLocation(p, "u_hp"), hp[0], hp[1], hp[2], hp[3]);
    g->Uniform1f(g->GetUniformLocation(p, "u_time"), t);
    twgl_quad(g);

    /* towers */
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    p = g->prog[TWGL_P_TOWER];
    g->UseProgram(p);
    const float zn = 0.2f, zf = 2000.0f;
    g->Uniform4f(g->GetUniformLocation(p, "u_proj"), r->fpx / (iw * 0.5f), r->fpx / (ih * 0.5f),
                 (zf + zn) / (zf - zn), -2 * zf * zn / (zf - zn));
    g->Uniform2f(g->GetUniformLocation(p, "u_fog"), r->fogn, 1 / (r->fogf - r->fogn));
    g->Uniform4f(g->GetUniformLocation(p, "u_hp"), hp[0], hp[1], hp[2], hp[3]);
    g->Uniform1f(g->GetUniformLocation(p, "u_time"), t);
    g->Uniform1i(g->GetUniformLocation(p, "u_grain"), 0);
    twgl_bind_tex(g, 0, g->grain);
    if (nf) {
        const GLsizei st = TWGL_VFLOATS * sizeof(float);
        g->BindBuffer(TWGL_ARRAY_BUFFER, g->vbo);
        g->BufferData(TWGL_ARRAY_BUFFER, (twgl_sizeiptr)nf * 4 * st, v, TWGL_STREAM_DRAW);
        for (int a = 0; a < 4; a++)
            g->EnableVertexAttribArray((GLuint)a);
        g->VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (const void *)0);
        g->VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, st, (const void *)(3 * sizeof(float)));
        g->VertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (const void *)(7 * sizeof(float)));
        g->VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, st, (const void *)(10 * sizeof(float)));
        g->BindBuffer(TWGL_ELEMENT_ARRAY_BUFFER, g->ibo);
        glDrawElements(GL_TRIANGLES, nf * 6, GL_UNSIGNED_SHORT, (const void *)0);
        g->BindBuffer(TWGL_ELEMENT_ARRAY_BUFFER, 0);
        for (int a = 0; a < 4; a++)
            g->DisableVertexAttribArray((GLuint)a);
        g->BindBuffer(TWGL_ARRAY_BUFFER, 0);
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
        g->UseProgram(g->prog[TWGL_P_ORB]);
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

    /* the composite signal and phosphor persistence (the master CRT switch turns it all off) */
    const struct tw_cfg *c = &r->c;
    const int on = c->crt != 0;
    int cur = TWGL_T_COMP0 + g->comp_cur, prev = TWGL_T_COMP0 + !g->comp_cur;
    float pk = 0;
    if (on && c->persist && !g->fresh) {
        static const float base[4] = {0, 0.40f, 0.55f, 0.70f}; /* left per 1/60 s */
        pk = powf(base[c->persist], dt * 60);
    }
    glViewport(0, 0, iw, ih);
    p = g->prog[TWGL_P_COMP];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    g->Uniform1i(g->GetUniformLocation(p, "u_prev"), 1);
    g->Uniform2f(g->GetUniformLocation(p, "u_texel"), 1.0f / iw, 1.0f / ih);
    g->Uniform1f(g->GetUniformLocation(p, "u_px"), ih / 448.0f);
    g->Uniform4f(g->GetUniformLocation(p, "u_k"), on * c->bleed * 0.5f, on * c->ring * 0.5f,
                 on * c->crawl * 0.5f, on * c->noise * 0.5f);
    g->Uniform2f(g->GetUniformLocation(p, "u_p"), pk, (float)(g->frame & 1023));
    twgl_bind_tex(g, 1, g->tex[prev]);
    twgl_pass(g, cur, g->tex[TWGL_T_SCENE]);
    twgl_bind_tex(g, 1, 0);
    g->comp_cur = !g->comp_cur;
    g->fresh = 0;

    /* bloom, and the much wider and fainter halation */
    float bk = c->bloom, hk = on ? c->halo * 0.06f : 0;
    float rad = 3.0f * g->qh / 112.0f;
    if (bk > 0)
        twgl_glow(g, g->tex[cur], 0.45f, rad, TWGL_T_BL0, TWGL_T_BL1);
    if (hk > 0)
        twgl_glow(g, g->tex[cur], 0.0f, rad * 2.5f, TWGL_T_HL0, TWGL_T_HL1);

    /* to the target: scale up (lowres), add the glows, CRT, sRGB */
    g->BindFramebuffer(TWGL_FRAMEBUFFER, target);
    glViewport(0, 0, W, H);
    p = g->prog[TWGL_P_FINAL];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_scene"), 0);
    g->Uniform1i(g->GetUniformLocation(p, "u_bloom"), 1);
    g->Uniform1i(g->GetUniformLocation(p, "u_halo"), 2);
    g->Uniform1f(g->GetUniformLocation(p, "u_bk"), bk > 0 ? bk : 0);
    g->Uniform1f(g->GetUniformLocation(p, "u_hk"), hk);
    float fd = r->fade < 1 ? r->fade : 1;
    g->Uniform1f(g->GetUniformLocation(p, "u_fade"), fd * fd * (3 - 2 * fd));
    static const float depth[4] = {0, 0.45f, 0.70f, 0.85f};
    float dep = depth[c->scan & 3];
    /* make up for what the lines (mean 1 - 0.363 depth), grille (0.88) and vignette take */
    float comp = 1 / ((1 - dep * 0.363f) * 0.88f * 0.95f);
    g->Uniform4f(g->GetUniformLocation(p, "u_crt"), (float)on, sp, dep, comp);
    g->Uniform2f(g->GetUniformLocation(p, "u_ci"), on * c->conv * 0.003f,
                 on && c->interlace && (g->frame & 1) ? floorf(sp * 0.5f) : 0.0f); /* whole pixels */
    g->Uniform1f(g->GetUniformLocation(p, "u_snap"), snap ? (float)ih : 0.0f);
    twgl_bind_tex(g, 0, g->tex[cur]);
    GLint filt = c->lowres && !c->smooth ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    twgl_bind_tex(g, 1, g->tex[TWGL_T_BL0]);
    twgl_bind_tex(g, 2, g->tex[TWGL_T_HL0]);
    twgl_quad(g);
    twgl_bind_tex(g, 2, 0);
    twgl_bind_tex(g, 1, 0);
    twgl_bind_tex(g, 0, g->tex[cur]); /* back to linear for the next frame's glow passes */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    twgl_bind_tex(g, 0, 0);
    if (menu)
        twgl_menu(g, menu, W, H);
    g->UseProgram(0);
    if (glGetError() == GL_OUT_OF_MEMORY) {
        snprintf(g->err, sizeof g->err, "OpenGL ran out of memory");
        return 0;
    }
    return 1;
}
