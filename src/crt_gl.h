/* The OpenGL side shared by every viewer: the function loader, shader helpers, the render
 * targets, the composite-video pass (colour bleed, ringing, dot crawl, noise) with phosphor
 * persistence, bloom and halation, the final pass to the screen through a CRT (scanlines,
 * aperture grille, vignette, convergence, interlace; sRGB), the CRT power-on, a plain blit,
 * and the settings menu drawn on top.
 *
 * A viewer draws its picture into the scene target (linear light), then calls
 * crt_composite, crt_glows and crt_final. The final pass comes in two variants:
 *   plain    the whole target, faded with `fade` (towers)
 *   raster   the picture in a rectangle of the target or mapped over all of it, with the
 *            colour outside it, and the CRT power-on (sgb; towers while it powers on)
 *
 * Needs OpenGL 2.1 (GLSL 1.20) plus framebuffer objects: any Windows GPU from the last ~15
 * years; on macOS the legacy profile. The caller makes a context current and passes a
 * function loader (wglGetProcAddress / dlsym). */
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
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "menu.h"

#ifndef APIENTRY
#define APIENTRY
#endif

#define CRT_FRAGMENT_SHADER 0x8B30
#define CRT_VERTEX_SHADER 0x8B31
#define CRT_COMPILE_STATUS 0x8B81
#define CRT_LINK_STATUS 0x8B82
#define CRT_ARRAY_BUFFER 0x8892
#define CRT_ELEMENT_ARRAY_BUFFER 0x8893
#define CRT_STATIC_DRAW 0x88E4
#define CRT_STREAM_DRAW 0x88E0
#define CRT_FRAMEBUFFER 0x8D40
#define CRT_RENDERBUFFER 0x8D41
#define CRT_COLOR_ATTACHMENT0 0x8CE0
#define CRT_DEPTH_ATTACHMENT 0x8D00
#define CRT_FRAMEBUFFER_COMPLETE 0x8CD5
#define CRT_DEPTH_COMPONENT24 0x81A6
#define CRT_RGBA16F 0x881A
#define CRT_CLAMP_TO_EDGE 0x812F
#define CRT_GENERATE_MIPMAP 0x8191
#define CRT_TEXTURE0 0x84C0
#define CRT_BGRA 0x80E1
#define CRT_UNPACK_ROW_LENGTH 0x0CF2

typedef char crt_char;
typedef ptrdiff_t crt_sizeiptr;

#define CRT_FUNCS(X)                                                                           \
    X(void, ActiveTexture, (GLenum))                                                           \
    X(GLuint, CreateShader, (GLenum))                                                          \
    X(void, ShaderSource, (GLuint, GLsizei, const crt_char *const *, const GLint *))           \
    X(void, CompileShader, (GLuint))                                                           \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *))                                            \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, crt_char *))                        \
    X(void, DeleteShader, (GLuint))                                                            \
    X(GLuint, CreateProgram, (void))                                                           \
    X(void, AttachShader, (GLuint, GLuint))                                                    \
    X(void, BindAttribLocation, (GLuint, GLuint, const crt_char *))                            \
    X(void, LinkProgram, (GLuint))                                                             \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *))                                           \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, crt_char *))                       \
    X(void, DeleteProgram, (GLuint))                                                           \
    X(void, UseProgram, (GLuint))                                                              \
    X(GLint, GetUniformLocation, (GLuint, const crt_char *))                                   \
    X(void, Uniform1i, (GLint, GLint))                                                         \
    X(void, Uniform1f, (GLint, GLfloat))                                                       \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat))                                              \
    X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                     \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                            \
    X(void, EnableVertexAttribArray, (GLuint))                                                 \
    X(void, DisableVertexAttribArray, (GLuint))                                                \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))    \
    X(void, GenBuffers, (GLsizei, GLuint *))                                                   \
    X(void, DeleteBuffers, (GLsizei, const GLuint *))                                          \
    X(void, BindBuffer, (GLenum, GLuint))                                                      \
    X(void, BufferData, (GLenum, crt_sizeiptr, const void *, GLenum))                          \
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

enum { CRT_P_COMP, CRT_P_BRIGHT, CRT_P_BLUR, CRT_P_FINAL, CRT_P_FINAL_RASTER, CRT_P_BLIT, CRT_P_UI, CRT_NPROG };

/* colour targets: the scene (with depth if asked for), the composite signal (two, for
 * persistence: each frame reads the other), bloom and halation (quarter size, two each for
 * the blur) */
enum { CRT_T_SCENE, CRT_T_COMP0, CRT_T_COMP1, CRT_T_BL0, CRT_T_BL1, CRT_T_HL0, CRT_T_HL1, CRT_NT };

#define CRT_UIQUADS 1024

struct crt {
#define CRT_PTR(ret, name, args) ret(APIENTRY *name) args;
    CRT_FUNCS(CRT_PTR)
#undef CRT_PTR
    GLuint prog[CRT_NPROG];
    GLuint font;
    GLuint fbo[CRT_NT], tex[CRT_NT], rb_depth;
    int sw, sh, qw, qh, depth; /* current scene / quarter sizes, scene has a depth buffer */
    int comp_cur;              /* which composite buffer this frame writes */
    int fresh;                 /* composite history is empty (just (re)created, or after black) */
    unsigned frame;
    float ui[CRT_UIQUADS * 6 * 8];
    char err[1024];
};

/* ---- shaders ---- */

static const char crt_vs_quad[] =
    "#version 120\n"
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";

/* The picture as a composite video signal: to YIQ (on gamma-encoded values, like the real
 * thing), luma slightly soft with ringing, chroma at a much lower bandwidth (smeared and
 * lagging), dot crawl (luma detail leaks into chroma as rainbows, colour edges into luma
 * as crawling dots), noise, then back to RGB, plus phosphor persistence from the previous
 * frame. Filter sizes are in pixels of a 448-line picture, so it looks the same at any
 * resolution. */
static const char crt_fs_comp[] =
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

static const char crt_fs_bright[] =
    "#version 120\n"
    "uniform sampler2D u_src; uniform vec2 u_texel; uniform float u_thr;\n"
    "varying vec2 v_uv;\n"
    "vec3 tap(vec2 o) { return max(texture2D(u_src, v_uv + o * u_texel).rgb - u_thr, 0.0); }\n"
    "void main() {\n"
    "  /* 4 bilinear taps = a 4x4 box of the full-resolution picture */\n"
    "  gl_FragColor = vec4((tap(vec2(-1.0, -1.0)) + tap(vec2(1.0, -1.0)) + tap(vec2(-1.0, 1.0)) + tap(vec2(1.0, 1.0))) * 0.25, 1.0);\n"
    "}\n";

static const char crt_fs_blur[] =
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

/* Scale up (lowres), add the glows, CRT, sRGB. Compiled twice: plain, and with RASTER
 * defined (the picture's rectangle or a mapping over the target, the colour outside it, the
 * CRT power-on; scanlines count from the picture's bottom edge). */
static const char crt_fs_final[] =
    "uniform sampler2D u_scene, u_bloom, u_halo; uniform float u_bk, u_hk, u_fade;\n"
    "uniform vec4 u_crt; /* on, scanline period (px), scanline depth, brightness compensation */\n"
    "uniform vec2 u_ci;  /* convergence (uv at the edge), interlace offset (px) */\n"
    "#ifdef RASTER\n"
    "uniform vec2 u_snap; /* picture rows (> 0: each drawn as one solid scanline), bottom edge y */\n"
    "uniform float u_dz;  /* output dither on */\n"
    "uniform vec4 u_map;  /* drawn area uv -> picture uv: scale, offset */\n"
    "uniform vec3 u_edge; /* linear colour outside the picture */\n"
    "uniform vec4 u_pw;   /* power-on: raster height (0..1), line glow, picture gain, width */\n"
    "uniform float u_lift; /* power-on: grey raster glow */\n"
    "varying vec2 v_uv;\n"
    "vec2 sn(vec2 uv) { if (u_snap.x > 0.0) uv.y = (floor(uv.y * u_snap.x) + 0.5) / u_snap.x; return uv; }\n"
    "#else\n"
    "uniform float u_snap; /* > 0: picture rows, each drawn as one solid scanline */\n"
    "varying vec2 v_uv;\n"
    "vec2 sn(vec2 uv) { if (u_snap > 0.0) uv.y = (floor(uv.y * u_snap) + 0.5) / u_snap; return uv; }\n"
    "#endif\n"
    "void main() {\n"
    "#ifdef RASTER\n"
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
    "#else\n"
    "  vec2 d = (v_uv - 0.5) * u_ci.x;\n"
    "  vec3 c = vec3(texture2D(u_scene, sn(v_uv + d)).r, texture2D(u_scene, sn(v_uv)).g, texture2D(u_scene, sn(v_uv - d)).b);\n"
    "  c += u_bk * texture2D(u_bloom, v_uv).rgb + u_hk * texture2D(u_halo, v_uv).rgb;\n"
    "  c = max(c, 0.0);\n"
    "#endif\n"
    "  if (u_crt.x > 0.5) {\n"
    "    /* scanlines: whole pixels per line, so no moire; interlace shifts them every frame */\n"
    "#ifdef RASTER\n"
    "    float f = (mod(gl_FragCoord.y - u_snap.y + u_ci.y, u_crt.y) + 0.5) / u_crt.y;\n"
    "#else\n"
    "    float f = (mod(gl_FragCoord.y + u_ci.y, u_crt.y) + 0.5) / u_crt.y;\n"
    "#endif\n"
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
    "#ifdef RASTER\n"
    "  gl_FragColor = vec4((s + u_dz * dz / 255.0) * u_fade, 1.0);\n"
    "#else\n"
    "  gl_FragColor = vec4((s + dz / 255.0) * u_fade, 1.0); /* dither: no banding in the haze */\n"
    "#endif\n"
    "}\n";

/* a finished picture (sRGB bytes, top row first, the target's size) as it is, faded */
static const char crt_fs_blit[] =
    "#version 120\n"
    "uniform sampler2D u_pic; uniform vec2 u_size; uniform float u_fade;\n"
    "void main() {\n"
    "  vec2 p = floor(gl_FragCoord.xy) + 0.5;\n"
    "  gl_FragColor = vec4(texture2D(u_pic, vec2(p.x / u_size.x, 1.0 - p.y / u_size.y)).rgb * u_fade, 1.0);\n"
    "}\n";

/* menu: solid quads (uv.x < 0) and glyphs from the font texture, alpha blended, in pixels */
static const char crt_vs_ui[] =
    "#version 120\n"
    "attribute vec2 a_pos; attribute vec2 a_uv; attribute vec4 a_col;\n"
    "uniform vec2 u_screen;\n"
    "varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "  v_uv = a_uv; v_col = a_col;\n"
    "  gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, 1.0 - a_pos.y / u_screen.y * 2.0, 0.0, 1.0);\n"
    "}\n";

static const char crt_fs_ui[] =
    "#version 120\n"
    "uniform sampler2D u_font;\n"
    "varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "  float a = v_uv.x < 0.0 ? 1.0 : texture2D(u_font, v_uv).r;\n"
    "  gl_FragColor = vec4(v_col.rgb, v_col.a * a);\n"
    "}\n";

/* ---- the menu font: 5 x 7 pixels in a 6 x 8 cell ---- */

static const struct { char ch; const char *rows[7]; } crt_glyphs[] = {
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
#define CRT_FONT_W (96 * 6) /* ASCII 32..127, 6 x 8 cells in one row */

/* ---- setup ---- */

static inline int crt_load(struct crt *g, void *(*getproc)(const char *))
{
    char name[64];
#define CRT_LOAD(ret, fn, args)                                                                 \
    g->fn = (ret(APIENTRY *) args)getproc("gl" #fn);                                            \
    if (!g->fn) {                                                                               \
        snprintf(name, sizeof name, "gl%sEXT", #fn);                                            \
        g->fn = (ret(APIENTRY *) args)getproc(name);                                            \
    }                                                                                           \
    if (!g->fn) {                                                                               \
        snprintf(g->err, sizeof g->err, "OpenGL function gl%s is missing (needs OpenGL 2.1 with framebuffer objects)", #fn); \
        return 0;                                                                               \
    }
    CRT_FUNCS(CRT_LOAD)
#undef CRT_LOAD
    return 1;
}

/* a shader from up to three pieces of source (NULL = none) */
static inline GLuint crt_shader(struct crt *g, GLenum type, const char *a, const char *b, const char *c)
{
    GLuint s = g->CreateShader(type);
    const crt_char *src[3] = {a, b ? b : "", c ? c : ""};
    g->ShaderSource(s, 3, src, NULL);
    g->CompileShader(s);
    GLint ok = 0;
    g->GetShaderiv(s, CRT_COMPILE_STATUS, &ok);
    if (!ok) {
        int o = snprintf(g->err, sizeof g->err, "shader compile failed:\n");
        g->GetShaderInfoLog(s, (GLsizei)(sizeof g->err - o), NULL, g->err + o);
        return 0;
    }
    return s;
}

/* vertex shader vs, fragment shader fs1 + fs2 + fs3; attrs[i] gets location i */
static inline GLuint crt_program(struct crt *g, const char *vs, const char *fs1, const char *fs2, const char *fs3,
                                 const char *const *attrs)
{
    GLuint v = crt_shader(g, CRT_VERTEX_SHADER, vs, NULL, NULL);
    GLuint f = crt_shader(g, CRT_FRAGMENT_SHADER, fs1, fs2, fs3);
    if (!v || !f)
        return 0;
    GLuint p = g->CreateProgram();
    g->AttachShader(p, v);
    g->AttachShader(p, f);
    for (int i = 0; attrs[i]; i++)
        g->BindAttribLocation(p, (GLuint)i, attrs[i]);
    g->LinkProgram(p);
    g->DeleteShader(v);
    g->DeleteShader(f);
    GLint ok = 0;
    g->GetProgramiv(p, CRT_LINK_STATUS, &ok);
    if (!ok) {
        int o = snprintf(g->err, sizeof g->err, "shader link failed:\n");
        g->GetProgramInfoLog(p, (GLsizei)(sizeof g->err - o), NULL, g->err + o);
        return 0;
    }
    return p;
}

static inline void crt_filter(GLint f)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, CRT_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, CRT_CLAMP_TO_EDGE);
}

/* Programs and the font. Returns 0 with g->err set on failure. */
static inline int crt_init(struct crt *g, void *(*getproc)(const char *))
{
    memset(g, 0, sizeof *g);
    if (!crt_load(g, getproc))
        return 0;
    static const char *const a_quad[] = {"a_pos", NULL};
    static const char *const a_ui[] = {"a_pos", "a_uv", "a_col", NULL};
    if (!(g->prog[CRT_P_COMP] = crt_program(g, crt_vs_quad, crt_fs_comp, NULL, NULL, a_quad)) ||
        !(g->prog[CRT_P_BRIGHT] = crt_program(g, crt_vs_quad, crt_fs_bright, NULL, NULL, a_quad)) ||
        !(g->prog[CRT_P_BLUR] = crt_program(g, crt_vs_quad, crt_fs_blur, NULL, NULL, a_quad)) ||
        !(g->prog[CRT_P_FINAL] = crt_program(g, crt_vs_quad, "#version 120\n", NULL, crt_fs_final, a_quad)) ||
        !(g->prog[CRT_P_FINAL_RASTER] =
              crt_program(g, crt_vs_quad, "#version 120\n", "#define RASTER\n", crt_fs_final, a_quad)) ||
        !(g->prog[CRT_P_BLIT] = crt_program(g, crt_vs_quad, crt_fs_blit, NULL, NULL, a_quad)) ||
        !(g->prog[CRT_P_UI] = crt_program(g, crt_vs_ui, crt_fs_ui, NULL, NULL, a_ui)))
        return 0;

    static uint8_t font[8][CRT_FONT_W];
    memset(font, 0, sizeof font);
    for (size_t i = 0; i < sizeof crt_glyphs / sizeof crt_glyphs[0]; i++) {
        int x0 = (crt_glyphs[i].ch - 32) * 6;
        for (int y = 0; y < 7; y++)
            for (int x = 0; x < 5; x++)
                if (crt_glyphs[i].rows[y][x] == '#')
                    font[y][x0 + x] = 255;
    }
    glGenTextures(1, &g->font);
    glBindTexture(GL_TEXTURE_2D, g->font);
    crt_filter(GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, CRT_FONT_W, 8, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, font);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

static inline GLuint crt_tex(int w, int h, GLenum fmt)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    crt_filter(GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
    return t;
}

static inline void crt_free_targets(struct crt *g)
{
    if (!g->fbo[0])
        return;
    g->DeleteFramebuffers(CRT_NT, g->fbo);
    if (g->rb_depth)
        g->DeleteRenderbuffers(1, &g->rb_depth);
    glDeleteTextures(CRT_NT, g->tex);
    memset(g->fbo, 0, sizeof g->fbo);
    memset(g->tex, 0, sizeof g->tex);
    g->rb_depth = 0;
}

/* (Re)creates the render targets for a w x h scene (with a depth buffer if `depth`); all
 * start black. */
static inline int crt_targets(struct crt *g, int w, int h, int depth)
{
    if (g->fbo[0] && g->sw == w && g->sh == h && g->depth == depth)
        return 1;
    g->sw = w;
    g->sh = h;
    g->depth = depth;
    g->qw = (w + 3) / 4;
    g->qh = (h + 3) / 4;
    static const GLenum fmts[2] = {CRT_RGBA16F, GL_RGBA8}; /* 8-bit only if floats fail */
    for (int fi = 0; fi < 2; fi++) {
        crt_free_targets(g);
        g->GenFramebuffers(CRT_NT, g->fbo);
        if (depth) {
            g->GenRenderbuffers(1, &g->rb_depth);
            g->BindRenderbuffer(CRT_RENDERBUFFER, g->rb_depth);
            g->RenderbufferStorage(CRT_RENDERBUFFER, CRT_DEPTH_COMPONENT24, w, h);
        }
        int ok = 1;
        for (int i = 0; i < CRT_NT; i++) {
            int quarter = i >= CRT_T_BL0;
            g->tex[i] = crt_tex(quarter ? g->qw : w, quarter ? g->qh : h, fmts[fi]);
            g->BindFramebuffer(CRT_FRAMEBUFFER, g->fbo[i]);
            g->FramebufferTexture2D(CRT_FRAMEBUFFER, CRT_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->tex[i], 0);
            if (i == CRT_T_SCENE && depth)
                g->FramebufferRenderbuffer(CRT_FRAMEBUFFER, CRT_DEPTH_ATTACHMENT, CRT_RENDERBUFFER, g->rb_depth);
            ok = ok && g->CheckFramebufferStatus(CRT_FRAMEBUFFER) == CRT_FRAMEBUFFER_COMPLETE;
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        g->BindFramebuffer(CRT_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (ok) {
            g->fresh = 1;
            return 1;
        }
    }
    snprintf(g->err, sizeof g->err, "can't create the framebuffers (%dx%d)", w, h);
    return 0;
}

static inline void crt_free(struct crt *g)
{
    crt_free_targets(g);
    for (int i = 0; i < CRT_NPROG; i++)
        if (g->prog[i])
            g->DeleteProgram(g->prog[i]);
    if (g->font)
        glDeleteTextures(1, &g->font);
    memset(g->prog, 0, sizeof g->prog);
    g->font = 0;
}

/* ---- drawing ---- */

static inline void crt_quad(struct crt *g)
{
    static const float q[8] = {-1, -1, 1, -1, 1, 1, -1, 1};
    g->BindBuffer(CRT_ARRAY_BUFFER, 0);
    g->EnableVertexAttribArray(0);
    g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, q);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    g->DisableVertexAttribArray(0);
}

static inline void crt_bind_tex(struct crt *g, int unit, GLuint t)
{
    g->ActiveTexture(CRT_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
}

/* draws target `to` from texture `from` with the current program and viewport */
static inline void crt_pass(struct crt *g, int to, GLuint from)
{
    g->BindFramebuffer(CRT_FRAMEBUFFER, g->fbo[to]);
    crt_bind_tex(g, 0, from);
    crt_quad(g);
}

/* Starts a frame: the state every viewer begins from. */
static inline void crt_begin(struct crt *g)
{
    g->frame++;
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

/* A black target (screen off); nothing left to persist. */
static inline void crt_black(struct crt *g, GLuint target, int W, int H)
{
    g->BindFramebuffer(CRT_FRAMEBUFFER, target);
    glViewport(0, 0, W, H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    g->fresh = 1;
}

/* The composite signal and phosphor persistence, from the scene (iw x ih, the targets' size)
 * into the next composite buffer, whose index it returns. Levels 0 = off .. 3 = high; `on` =
 * the CRT look (off: a straight copy). dt = seconds since the last frame. */
static inline int crt_composite(struct crt *g, int on, int bleed, int ring, int crawl, int noise, int persist, float dt)
{
    const int iw = g->sw, ih = g->sh;
    int cur = CRT_T_COMP0 + g->comp_cur, prev = CRT_T_COMP0 + !g->comp_cur;
    float pk = 0;
    if (on && persist && !g->fresh) {
        static const float base[4] = {0, 0.40f, 0.55f, 0.70f}; /* left per 1/60 s */
        float d = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
        pk = powf(base[persist & 3], d * 60);
    }
    glViewport(0, 0, iw, ih);
    GLuint p = g->prog[CRT_P_COMP];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    g->Uniform1i(g->GetUniformLocation(p, "u_prev"), 1);
    g->Uniform2f(g->GetUniformLocation(p, "u_texel"), 1.0f / iw, 1.0f / ih);
    g->Uniform1f(g->GetUniformLocation(p, "u_px"), ih / 448.0f);
    g->Uniform4f(g->GetUniformLocation(p, "u_k"), on * bleed * 0.5f, on * ring * 0.5f, on * crawl * 0.5f,
                 on * noise * 0.5f);
    g->Uniform2f(g->GetUniformLocation(p, "u_p"), pk, (float)(g->frame & 1023));
    crt_bind_tex(g, 1, g->tex[prev]);
    crt_pass(g, cur, g->tex[CRT_T_SCENE]);
    crt_bind_tex(g, 1, 0);
    g->comp_cur = !g->comp_cur;
    g->fresh = 0;
    return cur;
}

/* quarter-size glow from `src`: bright pass above thr, then 2 x (horizontal + vertical) box
 * blur of radius rad into t0 (t1 is scratch) */
static inline void crt_glow(struct crt *g, GLuint src, float thr, float rad, int t0, int t1)
{
    glViewport(0, 0, g->qw, g->qh);
    GLuint p = g->prog[CRT_P_BRIGHT];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    g->Uniform2f(g->GetUniformLocation(p, "u_texel"), 1.0f / g->sw, 1.0f / g->sh);
    g->Uniform1f(g->GetUniformLocation(p, "u_thr"), thr);
    crt_pass(g, t0, src);
    p = g->prog[CRT_P_BLUR];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_src"), 0);
    rad = rad < 1 ? 1 : rad > 16 ? 16 : floorf(rad + 0.5f);
    g->Uniform1f(g->GetUniformLocation(p, "u_rad"), rad);
    GLint ls = g->GetUniformLocation(p, "u_step");
    for (int pass = 0; pass < 2; pass++) {
        g->Uniform2f(ls, 1.0f / g->qw, 0);
        crt_pass(g, t1, g->tex[t0]);
        g->Uniform2f(ls, 0, 1.0f / g->qh);
        crt_pass(g, t0, g->tex[t1]);
    }
}

/* bloom (strength bk) and the much wider and fainter halation (hk) of composite buffer cur */
static inline void crt_glows(struct crt *g, int cur, float bk, float hk)
{
    float rad = 3.0f * g->qh / 112.0f;
    if (bk > 0)
        crt_glow(g, g->tex[cur], 0.45f, rad, CRT_T_BL0, CRT_T_BL1);
    if (hk > 0)
        crt_glow(g, g->tex[cur], 0.0f, rad * 2.5f, CRT_T_HL0, CRT_T_HL1);
}

/* CRT power-on, t seconds after the screen turned on: a bright line in the middle opens up
 * to the full raster (0 .. 0.4 s), glowing while it's thin; the raster is a little grey and
 * overscanned at first, and the picture comes up as the tube warms (to ~1.5 s); all done at
 * 2 s. out: raster height, line glow, picture gain, width, grey lift. */
#define CRT_POWER_LEN 2.0f
static inline void crt_power(float t, float out[5])
{
    float h = 1, line = 0, gain = 1, w = 1, lift = 0;
    if (t < CRT_POWER_LEN) {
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

/* the final pass's settings */
struct crt_final {
    GLuint target;
    int W, H;         /* the target's size */
    int raster;       /* the RASTER variant (else plain: the whole target, from the whole scene) */
    int vx, vy, vw, vh; /* raster: where it draws (GL, from the bottom left) */
    float map[4];     /* raster: drawn uv -> scene uv (scale x y, offset x y) */
    float edge[3];    /* raster: linear colour outside the scene */
    float power[5];   /* raster: crt_power output ({1, 0, 1, 1, 0} = fully on) */
    float snap_y;     /* raster: bottom edge of the picture (scanlines count from there) */
    float dither;     /* raster: output dither on (the plain variant always dithers) */
    float fade;       /* output multiplier */
    float bk, hk;     /* bloom, halation strength */
    int on;           /* the CRT look: scanlines, grille, vignette */
    float sp, dep;    /* scanline period (output px), depth */
    float conv;       /* convergence: uv offset at the edge */
    float ilace;      /* interlace offset this frame (px) */
    float snap;       /* > 0: scene rows, each drawn as one solid scanline */
    int nearest;      /* sample the scene without filtering */
};

static inline void crt_final_draw(struct crt *g, int cur, const struct crt_final *f)
{
    g->BindFramebuffer(CRT_FRAMEBUFFER, f->target);
    glViewport(0, 0, f->W, f->H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    GLuint p = g->prog[f->raster ? CRT_P_FINAL_RASTER : CRT_P_FINAL];
    g->UseProgram(p);
    if (f->raster) {
        glViewport(f->vx, f->vy, f->vw, f->vh);
        g->Uniform4f(g->GetUniformLocation(p, "u_map"), f->map[0], f->map[1], f->map[2], f->map[3]);
        g->Uniform3f(g->GetUniformLocation(p, "u_edge"), f->edge[0], f->edge[1], f->edge[2]);
        g->Uniform4f(g->GetUniformLocation(p, "u_pw"), f->power[0], f->power[1], f->power[2], f->power[3]);
        g->Uniform1f(g->GetUniformLocation(p, "u_lift"), f->power[4]);
        g->Uniform2f(g->GetUniformLocation(p, "u_snap"), f->snap, f->snap_y);
        g->Uniform1f(g->GetUniformLocation(p, "u_dz"), f->dither);
    } else {
        g->Uniform1f(g->GetUniformLocation(p, "u_snap"), f->snap);
    }
    g->Uniform1i(g->GetUniformLocation(p, "u_scene"), 0);
    g->Uniform1i(g->GetUniformLocation(p, "u_bloom"), 1);
    g->Uniform1i(g->GetUniformLocation(p, "u_halo"), 2);
    g->Uniform1f(g->GetUniformLocation(p, "u_bk"), f->bk > 0 ? f->bk : 0);
    g->Uniform1f(g->GetUniformLocation(p, "u_hk"), f->hk);
    g->Uniform1f(g->GetUniformLocation(p, "u_fade"), f->fade);
    /* make up for what the lines (mean 1 - 0.363 depth), grille (0.88) and vignette take */
    float comp = 1 / ((1 - f->dep * 0.363f) * 0.88f * 0.95f);
    g->Uniform4f(g->GetUniformLocation(p, "u_crt"), (float)f->on, f->sp, f->dep, comp);
    g->Uniform2f(g->GetUniformLocation(p, "u_ci"), f->conv, f->ilace);
    crt_bind_tex(g, 0, g->tex[cur]);
    GLint filt = f->nearest ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    crt_bind_tex(g, 1, g->tex[CRT_T_BL0]);
    crt_bind_tex(g, 2, g->tex[CRT_T_HL0]);
    crt_quad(g);
    crt_bind_tex(g, 2, 0);
    crt_bind_tex(g, 1, 0);
    crt_bind_tex(g, 0, g->tex[cur]); /* back to linear for the next frame's glow passes */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    crt_bind_tex(g, 0, 0);
    glViewport(0, 0, f->W, f->H);
}

/* A finished W x H picture texture (sRGB, top row first) onto the target as it is. */
static inline void crt_blit(struct crt *g, GLuint tex, GLuint target, int W, int H, float fade)
{
    g->BindFramebuffer(CRT_FRAMEBUFFER, target);
    glViewport(0, 0, W, H);
    GLuint p = g->prog[CRT_P_BLIT];
    g->UseProgram(p);
    g->Uniform1i(g->GetUniformLocation(p, "u_pic"), 0);
    g->Uniform2f(g->GetUniformLocation(p, "u_size"), (float)W, (float)H);
    g->Uniform1f(g->GetUniformLocation(p, "u_fade"), fade);
    crt_bind_tex(g, 0, tex);
    crt_quad(g);
    crt_bind_tex(g, 0, 0);
}

/* ---- menu overlay ---- */

static inline int crt_ui_rect(struct crt *g, int n, float x0, float y0, float x1, float y1, float u0, float v0,
                              float u1, float v1, const float col[4])
{
    if (n >= CRT_UIQUADS)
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

static inline int crt_ui_text(struct crt *g, int n, float x, float y, float k, const char *s, const float col[4])
{
    for (; *s; s++, x += 6 * k) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        if (ch <= 32 || ch > 127)
            continue;
        float u0 = (float)((ch - 32) * 6) / CRT_FONT_W, u1 = u0 + 6.0f / CRT_FONT_W;
        n = crt_ui_rect(g, n, x, y, x + 6 * k, y + 8 * k, u0, 0, u1, 1, col);
    }
    return n;
}

/* The menu panel, PS2-menu blue, on top of the finished picture (target bound, W x H). */
static inline void crt_menu(struct crt *g, const struct menu_view *v, int W, int H)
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
    n = crt_ui_rect(g, n, x0, y0, x0 + pw, y0 + ph, -1, 0, -1, 0, bg);
    n = crt_ui_rect(g, n, x0, y0, x0 + pw, y0 + k, -1, 0, -1, 0, edge);
    n = crt_ui_rect(g, n, x0, y0 + ph - k, x0 + pw, y0 + ph, -1, 0, -1, 0, edge);
    float x = x0 + pad, y = y0 + pad;
    n = crt_ui_text(g, n, x, y, k, v->title, title);
    y += lh;
    n = crt_ui_rect(g, n, x, y, x + cols * cw, y + k, -1, 0, -1, 0, edge);
    y += lh * 0.5f;
    for (int i = 0; i < v->n; i++, y += lh) {
        int sel = i == v->sel;
        if (sel)
            n = crt_ui_rect(g, n, x - cw * 0.5f, y - k * 1.5f, x + (cols + 0.5f) * cw, y + 9.5f * k, -1, 0, -1, 0, bar);
        n = crt_ui_text(g, n, x, y, k, v->label[i], sel ? hi : text);
        char val[40];
        if (v->kind[i] == MENU_SUB)
            snprintf(val, sizeof val, ">");
        else if (v->value[i][0])
            snprintf(val, sizeof val, sel ? "< %s >" : "%s", v->value[i]);
        else
            val[0] = 0;
        n = crt_ui_text(g, n, x + (cols - (float)strlen(val)) * cw, y, k, val, sel ? hi : text);
    }
    y += lh * 0.5f;
    n = crt_ui_text(g, n, x, y, k, "ENTER OK  RSHIFT BACK  ARROWS", dim);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    GLuint p = g->prog[CRT_P_UI];
    g->UseProgram(p);
    g->Uniform2f(g->GetUniformLocation(p, "u_screen"), (float)W, (float)H);
    g->Uniform1i(g->GetUniformLocation(p, "u_font"), 0);
    crt_bind_tex(g, 0, g->font);
    g->BindBuffer(CRT_ARRAY_BUFFER, 0);
    for (int a = 0; a < 3; a++)
        g->EnableVertexAttribArray((GLuint)a);
    g->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui);
    g->VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui + 2);
    g->VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), g->ui + 4);
    glDrawArrays(GL_TRIANGLES, 0, n * 6);
    for (int a = 0; a < 3; a++)
        g->DisableVertexAttribArray((GLuint)a);
    crt_bind_tex(g, 0, 0);
    glDisable(GL_BLEND);
}
