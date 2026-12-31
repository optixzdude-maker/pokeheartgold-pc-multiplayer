/* render3d.c - see render3d.h.
 *
 * Follows the software rasteriser (nitro/gpu3d_pc.c) in all that decides what
 * is seen: order, depth test, alpha rules, polygon ID and shadow polygons
 * (stencil buffer: bits 0-5 polygon ID, 6 translucent, 7 shadow mask), toon,
 * fog. Not done: edge marking (dark outlines, that hide the DS's low
 * resolution). New: resolution, smoothed edges, colours that are not cut to 5
 * bits, and the shadows of the sun. */
#include "render3d.h"
#include "battle_world.h"
#include "platform_pc.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include <SDL_opengl.h>
/* words of Windows from the days of 16 bits */
#undef near
#undef far

#define FUNCS(X)                                                               \
    X(PFNGLCREATESHADERPROC, glCreateShader)                                   \
    X(PFNGLSHADERSOURCEPROC, glShaderSource)                                   \
    X(PFNGLCOMPILESHADERPROC, glCompileShader)                                 \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv)                                     \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)                           \
    X(PFNGLDELETESHADERPROC, glDeleteShader)                                   \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                                 \
    X(PFNGLATTACHSHADERPROC, glAttachShader)                                   \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram)                                     \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                                   \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)                         \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram)                                 \
    X(PFNGLUSEPROGRAMPROC, glUseProgram)                                       \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)                       \
    X(PFNGLUNIFORM1FPROC, glUniform1f)                                         \
    X(PFNGLUNIFORM1IPROC, glUniform1i)                                         \
    X(PFNGLUNIFORM2FPROC, glUniform2f)                                         \
    X(PFNGLUNIFORM3FPROC, glUniform3f)                                         \
    X(PFNGLUNIFORM4FPROC, glUniform4f)                                         \
    X(PFNGLUNIFORM1FVPROC, glUniform1fv)                                       \
    X(PFNGLUNIFORM3FVPROC, glUniform3fv)                                       \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)                           \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)                             \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)                             \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)                       \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                                       \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                                       \
    X(PFNGLBUFFERDATAPROC, glBufferData)                                       \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                                 \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)                     \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)             \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                             \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                             \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers)                       \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)                   \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)               \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers)                           \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer)                           \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers)                     \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer)             \
    X(PFNGLTEXIMAGE2DMULTISAMPLEPROC, glTexImage2DMultisample)                 \
    X(PFNGLDRAWBUFFERSPROC, glDrawBuffers)                                     \
    X(PFNGLCLEARBUFFERFVPROC, glClearBufferfv)                                 \
    X(PFNGLCOLORMASKIPROC, glColorMaski)                                       \
    X(PFNGLENABLEIPROC, glEnablei)                                             \
    X(PFNGLBLENDEQUATIONSEPARATEPROC, glBlendEquationSeparate)                 \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture)

#define DECLARE(type, name) static type p_##name;
FUNCS(DECLARE)

#define SHADOW_SIZE 2048
#define SAMPLES     4

static bool s_wanted = true, s_ready, s_light = true;
static const R3dFrame  *s_frame;
static const R3dLayers *s_layers;
static R3dDecode s_decode;
static bool s_new_scene, s_new_layers;

static GLuint s_scene_prog, s_sun_prog, s_join_prog, s_final_prog, s_blur_prog, s_look_prog;
static GLuint s_vao, s_empty_vao, s_vbo;
/* Multisampled: the colour times how much is covered, with the alpha of the DS
 * (the highest of those that lie over each other); the thickness of the fog;
 * how much is covered. */
static GLuint s_ms_fbo, s_ms_tex[4], s_ms_depth;
static int    s_samples;
/* The result, and how far away all of it is: of the game's 3D picture, and of the
 * world behind a battle. Then the same with light and depth of field. */
enum { GAME, WORLD };
static GLuint s_fbo[2], s_color[2], s_far[2], s_look_fbo[2], s_look[2];
static bool   s_has_look[2];
#define SMALL 4                                    /* two of half the size, two of an eighth: blurred */
static GLuint s_small_fbo[SMALL], s_small[SMALL];
static GLuint s_tree_tex;                          /* where trees are, around what the camera looks at */
static float  s_tree_at[3];                        /* its corner (x, z), and 1 / its size */
static Uint32 s_clock;                             /* for water, clouds, leaves: 1/60 s */
static GLuint s_sun_fbo, s_sun_map;
static GLuint s_layer_tex[4];                      /* over, rest, the air, how much of the world */
static int    s_w, s_h;
static R3dFrame s_drawn;   /* what s_color shows; serial 0: nothing */
static uint32_t s_drawn_step;   /* and the splashes in it */

static bool (*s_ask_weather)(const R3dScene *scene, float side, R3dWeather *out);
static R3dWeather s_weather;    /* air NULL: none */
static GLuint s_splash_tex;

/* ------------------------------------------------------------- shaders */

static const char k_scene_vs[] =
    "#version 330 core\n"
    "layout(location=0) in vec4 a_clip;\n"
    "layout(location=1) in vec3 a_world;\n"
    "layout(location=3) in vec3 a_color;\n"
    "layout(location=4) in vec2 a_uv;\n"
    "layout(location=5) in vec4 a_box;\n"
    "flat out vec4 v_box;\n"
    "uniform vec4 u_view;\n"       /* the polygon's viewport in the screen: scale, offset */
    "uniform float u_near;\n"      /* > 0: w buffer */
    "out vec3 v_color; out vec2 v_uv; out vec3 v_world; out float v_depth;\n"
    "out float gl_ClipDistance[2];\n"
    "void main() {\n"
    "    v_color = a_color; v_uv = a_uv; v_world = a_world; v_box = a_box;\n"
    "    gl_ClipDistance[0] = a_clip.w + a_clip.z;\n"
    "    gl_ClipDistance[1] = a_clip.w - a_clip.z;\n"
    "    float z = u_near > 0.0 ? a_clip.w - 2.0 * u_near : a_clip.z;\n"
    "    gl_Position = vec4(a_clip.xy * u_view.xy + a_clip.w * u_view.zw, z, a_clip.w);\n"
    "}\n";

/* Texels are crisp squares whose edges are smoothed over one pixel. */
#define NOISE_GLSL \
    "float hash(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x * 7.13 + p.y); }\n" \
    "float noise(vec2 p) {\n" \
    "    vec2 i = floor(p), f = fract(p);\n" \
    "    f = f * f * (3.0 - 2.0 * f);\n" \
    "    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);\n" \
    "}\n" \
    /* how far it is to the edge between two cells */ \
    "float cells(vec2 p, float t) {\n" \
    "    vec2 i = floor(p);\n" \
    "    float a = 9.0, b = 9.0;\n" \
    "    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {\n" \
    "        vec2 c = i + vec2(x, y), at = c + 0.5 + 0.38 * sin(t + 6.283 * vec2(hash(c), hash(c + 17.0)));\n" \
    "        float d = distance(p, at);\n" \
    "        if (d < a) { b = a; a = d; } else b = min(b, d);\n" \
    "    }\n" \
    "    return b - a;\n" \
    "}\n"

#define TEXEL_GLSL \
    "vec4 texel(vec2 t) {\n" \
    "    vec2 w = max(fwidth(t), vec2(1e-5)), edge = floor(t + 0.5);\n" \
    "    t = edge + clamp((t - edge) / w, -0.5, 0.5);\n" \
    "    if (v_box.z > v_box.x) t = clamp(t, v_box.xy + 0.5, v_box.zw - 0.5);\n" \
    "    vec4 c = texture(u_tex, t / u_size);\n" \
    "    return vec4(c.rgb / max(c.a, 1e-3), c.a);\n" \
    "}\n"

static const char k_scene_fs[] =
    "#version 330 core\n"
    "in vec3 v_color; in vec2 v_uv; in vec3 v_world;\n"
    "flat in vec4 v_box;\n"
    "layout(location=0) out vec4 o_color;\n"
    "layout(location=1) out float o_fog;\n"   /* how thick, for the end: a clear thing in front can take it away */
    "layout(location=2) out vec4 o_cover;\n"
    "uniform sampler2D u_tex;\n"
    "uniform sampler2DShadow u_sunmap;\n"
    "uniform vec2 u_size;\n"           /* 0: no texture */
    "uniform int u_mode, u_pass;\n"    /* pass 0 opaque, 1 / 2 the solid / clear parts of a translucent one */
    "uniform bool u_highlight, u_blend, u_wbuffer;\n"
    "uniform float u_alpha, u_ref;\n"
    "uniform vec3 u_toon[32];\n"
    "uniform bool u_fog;\n"
    "uniform vec2 u_fog_at;\n"         /* offset, step */
    "uniform float u_fog_table[32];\n"
    "uniform float u_sun;\n"           /* strength for this polygon */
    "uniform mat4 u_light;\n"
    "uniform vec3 u_to_sun, u_eye, u_lit, u_shade;\n"
    "layout(location=3) out vec4 o_far;\n"
    "uniform float u_time;\n"
    "uniform bool u_outside;\n"          /* the overworld, under the sky */
    "uniform int u_what;\n"              /* 0 other, 1 the map, 2 its water, 3 a tuft of grass */
    "uniform sampler2D u_trees;\n"
    "uniform vec3 u_trees_at;\n"
    "uniform vec3 u_cut;\n"              /* nearer than x and higher than y: gone. z: 1 for the map */
    "uniform vec4 u_haze;\n"             /* its colour, and 1 / how far away it is that thick */
    "uniform float u_haze_from;\n"
    "uniform sampler2D u_battlers;\n"    /* those who battle, as the game draws them */
    "uniform vec3 u_feet[2], u_ahead, u_cast;\n"
    "uniform mat4 u_to_clip;\n"
    "uniform bool u_triple;\n"
    "uniform float u_battle, u_widen;\n"
    TEXEL_GLSL
    NOISE_GLSL
    /* The shadow of a cloud that goes over the land, and light that comes through
     * leaves where trees are near. Both are the same along a ray of the sun. */
    "float through(vec3 p) {\n"
    "    vec2 q = p.xz - u_to_sun.xz / u_to_sun.y * p.y;\n"
    "    float trees = texture(u_trees, (p.xz - u_trees_at.xy) * u_trees_at.z).r;\n"
    "    vec2 wind = vec2(sin(u_time * 0.5), cos(u_time * 0.37)) * 1.6;\n"
    "    float n = noise((q + wind) / 23.0) * 0.62 + noise((q - wind * 1.4) / 10.0 + 7.3) * 0.38;\n"
    "    float leaves = smoothstep(0.43, 0.55, n);\n"
    "    float c = noise(q / 210.0 + vec2(u_time * 0.035, u_time * 0.02)) * 0.7 + noise(q / 90.0 + vec2(u_time * 0.05, 3.0)) * 0.3;\n"
    "    return mix(1.0, leaves, smoothstep(0.05, 0.6, trees)) * mix(0.55, 1.0, smoothstep(0.30, 0.46, c));\n"
    "}\n"
    /* The picture of those who battle stands on the ground: what is on the way
     * from there to the sun? */
    "float battlers(vec3 p) {\n"
    "    float dark = 0.0;\n"
    "    for (int i = 0; i < 2; i++) {\n"
    "        vec3 to = u_feet[i] - p;\n"
    "        float t = dot(to, u_ahead) / dot(u_cast, u_ahead);\n"
    "        if (t < 0.0 || t > 70.0 || abs(to.y) > 12.0) continue;\n"
    "        vec3 h = p + u_cast * t;\n"
    "        h.y -= 0.6;\n"
    "        vec4 c = u_to_clip * vec4(h, 1.0);\n"
    "        c.xy /= c.w;\n"
    "        if (u_triple ? (i == 0 ? c.y < 0.0 : c.y > 0.02) : i == 0 ? c.x < -0.25 || c.y < -0.2 : c.x > 0.25) continue;\n"
    "        vec2 at = vec2(0.5 + c.x * 0.5 * u_widen, 0.5 + c.y * 0.5), px = vec2(0.0022, 0.0035);\n"
    "        float a = 0.0;\n"
    "        for (int k = 0; k < 4; k++) a += smoothstep(0.6, 0.95, texture(u_battlers, at + px * (vec2(k & 1, k >> 1) - 0.5)).a);\n"
    "        dark = max(dark, a * 0.25);\n"
    "    }\n"
    "    return dark;\n"
    "}\n"
    /* Deep, with the light of the sky on it and a net of light in it; where the sun
     * meets it, single pixels sparkle. */
    "vec3 water(vec3 c, float lit) {\n"
    "    vec2 p = v_world.xz;\n"
    "    float t = u_time;\n"
    "    vec2 w = p + vec2(noise(p / 13.0 + t * 0.22), noise(p / 13.0 + 9.0 - t * 0.18)) * 9.0;\n"
    "    float big = noise(w / 46.0 + vec2(t * 0.05, 0.0)), net = cells(w / 11.0, t * 0.35);\n"
    "    vec3 deep = mix(vec3(0.05, 0.24, 0.52), vec3(0.10, 0.42, 0.72), big);\n"
    "    float own = dot(c, vec3(0.3, 0.5, 0.2));\n"
    "    deep = mix(deep, c * vec3(0.55, 0.85, 1.0), 0.28) * (0.80 + 0.35 * own);\n"
    "    deep += vec3(0.05, 0.16, 0.20) * smoothstep(0.10, 0.0, net) * 0.75;\n"
    "    float sky = noise(vec2(w.x / 17.0, w.y / 8.0) + vec2(-t * 0.16, t * 0.10)) * noise(w / 39.0 + 4.0);\n"
    "    deep = mix(deep, vec3(0.62, 0.82, 0.98), smoothstep(0.34, 0.75, sky) * 0.55);\n"
    "    vec2 cell = floor(p * vec2(0.72, 1.05));\n"
    "    float h = hash(cell), group = noise(p / 19.0 + vec2(t * 0.12, -t * 0.09));\n"
    "    float spark = step(0.90 - 0.07 * group, h) * pow(max(sin(t * (1.4 + 2.2 * hash(cell + 3.7)) + h * 91.0), 0.0), 9.0) * smoothstep(0.42, 0.66, group);\n"
    "    return mix(deep, vec3(1.0), clamp(spark * (0.25 + 0.95 * lit), 0.0, 1.0));\n"
    "}\n"
    /* Shadows are pixel art, too: the ground is made of squares as large as its
     * texels (one unit of the world) and each is in the sun or not, as
     * most of it is. Their edges are smoothed over one pixel of the window, like
     * those of the texels. */
    "float sun_at(vec3 p) {\n"
    "    vec4 q = u_light * vec4(p, 1.0);\n"
    "    vec2 far = abs(q.xy);\n"
    "    if (max(far.x, far.y) > 0.98) return 1.0;\n"
    "    return texture(u_sunmap, q.xyz * 0.5 + 0.5);\n"
    "}\n"
    "float sunlight() {\n"
    "    vec3 n = cross(dFdx(v_world), dFdy(v_world));\n"
    "    float len = length(n);\n"
    "    if (len <= 1e-9) {\n"             /* people: the same light for all of them */
    "        float sum = 0.0;\n"
    "        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++)\n"
    "            sum += sun_at(v_world + vec3(x, 0, y)) * float((2 - abs(x)) * (2 - abs(y)));\n"
    "        return sum / 16.0;\n"
    "    }\n"
    "    n /= len;\n"
    "    if (dot(n, u_eye - v_world) < 0.0) n = -n;\n"
    "    float l = dot(n, u_to_sun);\n"
    "    float facing = 0.45 + 0.55 * smoothstep(0.0, 0.3, l) + min(l, 0.0) * 4.5;\n"   /* no jump: l is not exact */
    "    if (facing <= 0.0) return 0.0;\n"
    /* the squares are those of the side of a cube that is most like the surface */
    "    vec3 m = abs(n);\n"
    "    int up = m.y > 0.6 ? 1 : m.x > m.z * 1.02 ? 0 : 2, a = up == 0 ? 2 : 0, b = up == 1 ? 2 : 1;\n"
    "    vec2 t = vec2(v_world[a], v_world[b]);\n"
    "    vec2 w = max(fwidth(t), vec2(1e-5)), edge = floor(t + 0.5);\n"
    "    vec2 part = clamp((t - edge) / w + 0.5, 0.0, 1.0);\n"
    "    float sum = 0.0;\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        vec2 side = vec2(i & 1, i >> 1), much = mix(1.0 - part, part, side);\n"
    "        if (much.x * much.y <= 0.0) continue;\n"
    "        vec2 d = edge - 0.5 + side - t;\n"
    "        vec3 p = v_world;\n"
    "        p[a] += d.x;\n"
    "        p[b] += d.y;\n"
    "        p[up] -= (n[a] * d.x + n[b] * d.y) / n[up];\n"
    "        float lit = 0.0;\n"          /* most of the square, so that a thin gap does not become dots */
    "        for (int k = 0; k < 4; k++) {\n"
    "            vec2 c = vec2(k & 1, k >> 1) * 0.6 - 0.3;\n"
    "            vec3 q = p + n * 1.5;\n"
    "            q[a] += c.x;\n"
    "            q[b] += c.y;\n"
    "            q[up] -= (n[a] * c.x + n[b] * c.y) / n[up];\n"
    "            lit += sun_at(q);\n"
    "        }\n"
    "        sum += much.x * much.y * step(2.0, lit);\n"
    "    }\n"
    "    return min(sum, facing);\n"
    "}\n"
    "void main() {\n"
    "    vec3 c = v_color;\n"
    "    float a = u_alpha;\n"
    "    vec4 t = vec4(1.0);\n"
    "    if (u_size.x > 0.0) {\n"
    "        t = texel(v_uv);\n"
    "        if (t.a < 0.02) discard;\n"
    "    }\n"
    "    vec3 toon = u_toon[int(clamp(c.r, 0.0, 1.0) * 31.0 + 0.5)];\n"
    "    if (u_size.x <= 0.0) { if (u_mode == 2 && !u_highlight) c = toon; }\n"
    "    else if (u_mode == 1) c = mix(c, t.rgb, t.a);\n"
    "    else if (u_mode == 2) { c = u_highlight ? min(t.rgb * c.r + toon, 1.0) : t.rgb * toon; a *= t.a; }\n"
    "    else { c *= t.rgb; a *= t.a; }\n"
    "    if (u_ref >= 0.0 && a <= u_ref) discard;\n"
    "    if (u_pass == 1 && a < 0.985) discard;\n"
    "    if (u_pass == 2 && a >= 0.985) discard;\n"
    "    float far = 1.0 / gl_FragCoord.w;\n"
    "    if (u_cut.z > 0.0 && v_world.y > u_cut.y && far < u_cut.x) discard;\n"
    "    float lit = 1.0;\n"
    "    if (u_sun > 0.0) lit = (u_what == 3 ? sun_at(v_world + u_to_sun * 5.0) : sunlight()) * (u_outside ? through(v_world) : 1.0);\n"
    "    if (u_outside && u_what > 0) {\n"      /* less of the mint green of the DS */
    "        float green = clamp((c.g - max(c.r, c.b * 0.85)) * 3.5, 0.0, 1.0);\n"
    "        c *= mix(vec3(1.0), vec3(1.06, 0.93, 0.62), green);\n"
    "    }\n"
    "    if (u_what == 2) c = water(c, lit * u_sun) * clamp(dot(v_color, vec3(0.4)), 0.25, 1.0);\n"
    "    if (u_battle > 0.0 && u_what > 0) lit *= 1.0 - battlers(v_world) * (u_sun > 0.0 ? 1.0 : 0.0);\n"
    "    if (u_sun > 0.0) c *= mix(vec3(1.0), mix(u_shade, mix(u_lit, vec3(0.95, 0.93, 0.88), smoothstep(0.7, 1.0, dot(c, vec3(0.34)))), lit), u_sun);\n"
    "    if (u_battle > 0.0 && u_what > 0) c *= 1.0 - (u_sun > 0.0 ? 0.22 : 0.35) * battlers(v_world);\n"
    "    if (u_haze.a > 0.0) c = mix(c, u_haze.rgb, clamp((far - u_haze_from) * u_haze.a, 0.0, 0.85));\n"
    "    o_fog = 0.0;\n"
    "    if (u_fog) {\n"
    "        float z = u_wbuffer ? 64.0 / gl_FragCoord.w : gl_FragCoord.z * 32767.0;\n"
    "        float i = clamp((z - u_fog_at.x) / u_fog_at.y, 0.0, 31.0);\n"
    "        o_fog = mix(u_fog_table[int(i)], u_fog_table[min(int(i) + 1, 31)], fract(i));\n"
    "    }\n"
    "    if (u_pass == 1) a = 1.0;\n"
    "    o_color = u_pass == 0 ? vec4(c, a) : vec4(c * a, a);\n"
    "    o_cover = vec4(u_pass == 0 ? 1.0 : a, 0.0, 0.0, a);\n"
    "    o_far = vec4(u_what == 3 ? -far : far, 0.0, 0.0, 1.0);\n"
    "}\n";

static const char k_sun_vs[] =
    "#version 330 core\n"
    "layout(location=2) in vec3 a_cast;\n"
    "layout(location=4) in vec2 a_uv;\n"
    "uniform mat4 u_light;\n"
    "out vec2 v_uv;\n"
    "void main() { v_uv = a_uv; gl_Position = u_light * vec4(a_cast, 1.0); }\n";

static const char k_sun_fs[] =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec2 u_size;\n"
    "void main() { if (u_size.x > 0.0 && texture(u_tex, v_uv / u_size).a < 0.5) discard; }\n";

static const char k_final_vs[] =
    "#version 330 core\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    v_uv = vec2(p.x, 1.0 - p.y);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

/* Fog, then the samples of a pixel become one. */
static const char k_join_fs[] =
    "#version 330 core\n"
    "layout(location=0) out vec4 o_color;\n"
    "layout(location=1) out float o_far;\n"
    "uniform sampler2DMS u_scene, u_fog, u_cover, u_far;\n"
    "uniform int u_samples;\n"
    "uniform vec4 u_fog_color;\n"
    "uniform bool u_fog_alpha;\n"
    "void main() {\n"
    "    vec4 sum = vec4(0.0);\n"
    "    for (int i = 0; i < u_samples; i++) {\n"
    "        vec4 c = texelFetch(u_scene, ivec2(gl_FragCoord.xy), i);\n"
    "        float fog = texelFetch(u_fog, ivec2(gl_FragCoord.xy), i).r;\n"
    "        c.rgb /= max(texelFetch(u_cover, ivec2(gl_FragCoord.xy), i).r, 1e-3);\n"
    "        if (c.a > 0.0) c = mix(c, vec4(u_fog_alpha ? c.rgb : u_fog_color.rgb, u_fog_color.a), fog);\n"
    "        c.rgb *= c.a;\n"
    "        sum += c;\n"
    "    }\n"
    "    o_color = sum / float(u_samples);\n"
    "    o_far = texelFetch(u_far, ivec2(gl_FragCoord.xy), 0).r;\n"
    "}\n";

/* What is out of focus, blurred: two times, once for each direction. The first one
 * also makes it smaller and says what may go into it: for the depth of field only
 * what is out of focus itself, for the glow only what is bright. */
#define FOCUS_GLSL \
    "uniform vec4 u_focus;\n"             /* blurred at x and nearer, sharp from y to z, blurred at w */ \
    "float blurred(float far) { far = abs(far); return max(1.0 - smoothstep(u_focus.x, u_focus.y, far), smoothstep(u_focus.z, u_focus.w, far)); }\n"

static const char k_blur_fs[] =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_from, u_far;\n"
    "uniform vec2 u_step;\n"
    "uniform float u_night;\n"
    "uniform int u_kind;\n"               /* 0 only blur, 1 the depth of field begins, 2 the glow begins */
    FOCUS_GLSL
    "void main() {\n"
    "    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);\n"
    "    vec4 sum = vec4(0.0);\n"
    "    for (int i = -4; i <= 4; i++) {\n"
    "        vec2 at = uv + u_step * float(i);\n"
    "        float w = exp(-float(i * i) / 9.0);\n"
    "        vec4 c = texture(u_from, at);\n"
    "        if (u_kind == 1) c *= (blurred(texture(u_far, at).r) + 0.003);\n"
    "        if (u_kind == 2) { float l = max(c.r, max(c.g, c.b)), warm = smoothstep(0.62, 0.85, c.r) * clamp((c.r - c.b) * 2.6, 0.0, 1.0); c = vec4(c.rgb * mix(smoothstep(0.90, 1.0, l) * (0.35 + 0.65 * smoothstep(0.75, 1.0, min(c.g, c.b) + 0.2 * l)), warm, u_night), 1.0); }\n"
    "        sum += c * w;\n"
    "    }\n"
    "    o_color = u_kind == 1 ? sum / max(sum.a, 1e-4) * vec4(vec3(1.0), 0.0) + vec4(0.0, 0.0, 0.0, 1.0) : sum / 4.9;\n"
    "}\n";

/* The whole picture: depth of field, glow, rays of light, colours; and the sky
 * where nothing is. */
static const char k_look_fs[] =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_scene, u_far, u_soft, u_glow;\n"
    "uniform vec3 u_sky[2];\n"            /* above, and at the horizon */
    "uniform float u_sky_on, u_horizon, u_glow_by, u_rays, u_time, u_strong, u_night, u_dull;\n"
    "uniform vec2 u_shape;\n"
    FOCUS_GLSL
    NOISE_GLSL
    "void main() {\n"
    "    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);\n"
    "    vec4 c = texture(u_scene, uv);\n"
    "    float far = texture(u_far, uv).r, there = c.a;\n"
    "    if (u_sky_on > 0.0) {\n"
    "        float up = clamp((uv.y - u_horizon) * 2.2 + 0.25, 0.0, 1.0);\n"
    "        c = vec4(c.rgb + (1.0 - c.a) * mix(u_sky[1], u_sky[0], up), 1.0);\n"
    "    }\n"
    "    c.rgb = mix(c.rgb, texture(u_soft, uv).rgb, blurred(far) * smoothstep(0.5, 0.9, there));\n"
    "    c.rgb += texture(u_glow, uv).rgb * u_glow_by;\n"
    "    vec2 p = (v_uv - 0.5) * u_shape;\n"
    "    if (u_rays > 0.0) {\n"
    "        float a = p.x * 0.80 + p.y * 0.60, ray = noise(vec2(a * 7.0 + u_time * 0.04, u_time * 0.05)) * noise(vec2(a * 17.0 - u_time * 0.03, 5.0));\n"
    "        c.rgb += vec3(1.0, 0.92, 0.66) * smoothstep(0.18, 0.62, ray) * u_rays * clamp(0.75 - v_uv.y, 0.0, 1.0);\n"
    "    }\n"
    "    vec3 k = c.rgb / max(c.a, 1e-3);\n"
    "    float l = dot(k, vec3(0.3, 0.55, 0.15));\n"
    "    vec3 n = mix(vec3(l), k, 1.0 + 0.16 * u_strong - 0.42 * u_night);\n"
    "    n = mix(n, n * n * (3.0 - 2.0 * n), 0.30 * u_strong);\n"
    /* at night windows and lamps stay bright */
    "    float warm = smoothstep(0.60, 0.85, k.r) * clamp((k.r - k.b) * 2.6, 0.0, 1.0);\n"
    "    n *= mix(vec3(1.0), mix(vec3(0.72, 0.74, 0.78), vec3(1.12, 1.04, 0.90), warm), u_night);\n"
    "    n = mix(n, (n * 0.8 + 0.2 * dot(n, vec3(0.3, 0.55, 0.15))) * vec3(0.80, 0.86, 0.95), u_dull);\n"
    "    n *= 1.0 - 0.22 * u_strong * smoothstep(0.35, 1.05, length(p));\n"
    "    o_color = vec4(clamp(n, 0.0, 1.0) * c.a, c.a);\n"
    "}\n";

/* The picture filters are those of gfx_pc.c, on the 2D layers. */
static const char k_final_fs[] =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_scene, u_over, u_rest, u_air, u_world, u_much;\n"
    "uniform bool u_weather, u_behind, u_alone, u_triple;\n"
    "uniform float u_flash_white;\n"
    "uniform vec3 u_world_by, u_world_plus;\n"
    "uniform sampler2D u_world_far;\n"
    "uniform vec2 u_feet_far;\n"        /* how far away the two sides stand */
    "float g_hidden;\n"
    "vec3 g_world;\n"
    "uniform vec3 u_tint;\n"
    "uniform float u_grey, u_flash;\n"
    "uniform float u_hofs[192];\n"
    "uniform int u_bright, u_filter;\n"
    "uniform float u_bright_by, u_scale, u_side;\n"
    "vec3 at(ivec2 t) {\n"
    "    t = clamp(t + ivec2(96, 0), ivec2(0), ivec2(447, 191));\n"
    "    vec4 over = texelFetch(u_over, t, 0), rest = texelFetch(u_rest, t, 0), c = vec4(0.0);\n"
    "    if (u_behind) {\n"
    "        vec4 much = texelFetch(u_much, t, 0);\n"
    "        rest.rgb = min(rest.rgb + much.r * g_world, 1.0);\n"
    "        over.rgb = min(over.rgb + much.g * g_world, 1.0);\n"
    "    }\n"
    "    float x = v_uv.x + u_hofs[t.y] / (256.0 + 2.0 * u_side);\n"
    "    if (x >= 0.0 && x <= 1.0) c = texture(u_scene, vec2(x, 1.0 - v_uv.y));\n"
    "    c.rgb /= max(c.a, 1e-3);\n"
    "    if (u_behind && t.y < 100 && t.x - 96 > (u_triple ? 124 : 118))\n"   /* the feet of the enemies in tall grass */
    "        c.a *= 1.0 - g_hidden * step(82.0 + abs(mod(float(t.x), 6.0) - 3.0), float(t.y));\n"
    "    if (u_weather) {\n"
    "        vec4 air = texelFetch(u_air, t, 0);\n"
    "        c.rgb = mix(c.rgb, vec3(dot(c.rgb, vec3(0.3, 0.55, 0.15))), u_grey * (1.0 - u_flash)) * mix(u_tint, vec3(1.0, 1.04, 1.12), u_flash);\n"
    "        c.rgb = min(c.rgb * (1.0 - air.a) + air.rgb + vec3(0.13, 0.15, 0.2) * u_flash, 1.0);\n"
    "    }\n"
    "    vec3 r = rest.a > 0.5 ? mix(over.rgb, c.rgb, c.a) : min(over.rgb + over.a * c.rgb, 1.0);\n"
    "    return mix(rest.rgb, r, min(c.a * (rest.a > 0.5 ? 16.0 : 1.5), 1.0));\n"
    "}\n"
    "void main() {\n"
    "    if (u_alone) { o_color = vec4(mix(texture(u_world, vec2(v_uv.x, 1.0 - v_uv.y)).rgb, vec3(1.0), u_flash_white), 1.0); return; }\n"
    "    vec2 ds = v_uv * vec2(256.0 + 2.0 * u_side, 192.0) - vec2(u_side, 0.0);\n"
    "    if (u_behind) g_world = clamp(texture(u_world, vec2(v_uv.x, 1.0 - v_uv.y)).rgb * u_world_by + u_world_plus, 0.0, 1.0);\n"
    "    if (u_behind) {\n"
    "        float far = texture(u_world_far, vec2(v_uv.x, 1.0 - v_uv.y)).r;\n"
    "        g_hidden = far < 0.0 && -far < u_feet_far.x ? 1.0 : 0.0;\n"
    "    }\n"
    "    vec2 p = ds - 0.5;\n"
    "    vec2 f = fract(p);\n"
    "    ivec2 i = ivec2(floor(p));\n"
    "    if (u_filter == 0) f = step(0.5, f);\n"
    "    else if (u_filter != 2) f = clamp((f - 0.5) * max(u_scale, 1.0) + 0.5, 0.0, 1.0);\n"
    "    vec3 c = mix(mix(at(i), at(i + ivec2(1, 0)), f.x), mix(at(i + ivec2(0, 1)), at(i + ivec2(1, 1)), f.x), f.y);\n"
    "    if (u_bright == 1) c = mix(c, vec3(1.0), u_bright_by);\n"
    "    if (u_bright == 2) c *= 1.0 - u_bright_by;\n"
    "    vec2 g = fract(ds);\n"
    "    if (u_filter == 3 && u_scale >= 1.5) c *= (0.72 + 0.28 * sin(3.14159 * g.y)) * 1.12;\n"
    "    if (u_filter == 4 && u_scale >= 2.5 && (g.x < 1.0 / u_scale || g.y < 1.0 / u_scale)) c *= 0.82;\n"
    "    o_color = vec4(min(c, vec3(1.0)), 1.0);\n"
    "}\n";

static GLuint build(const char *vs, const char *fs) {
    const char *src[2] = { vs, fs };
    GLuint prog = p_glCreateProgram();
    char log[1024];
    GLint ok = 0;
    for (int i = 0; i < 2; i++) {
        GLuint s = p_glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        p_glShaderSource(s, 1, &src[i], NULL);
        p_glCompileShader(s);
        p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            p_glGetShaderInfoLog(s, sizeof log, NULL, log);
            pc_warn("remastered graphics: shader %d: %s", i, log);
            p_glDeleteShader(s);
            p_glDeleteProgram(prog);
            return 0;
        }
        p_glAttachShader(prog, s);
        p_glDeleteShader(s);
    }
    p_glLinkProgram(prog);
    p_glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        p_glGetProgramInfoLog(prog, sizeof log, NULL, log);
        pc_warn("remastered graphics: %s", log);
        p_glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

/* ------------------------------------------------------------ textures */

/* A decoded texture stays good until a page of video memory it came from
 * changes: pages of 2 KiB of texels, 256 bytes of palette. */
#define IMG_PAGE 2048u
#define PAL_PAGE 256u
#define IMG_SIZE 0x80000u
#define PAL_SIZE 0x18000u
#define MAX_TEX  1024

typedef struct {
    uint32_t tex, pltt, pal_lo, pal_hi;
    uint32_t version, used;
    int      empty;      /* rows at the bottom without a texel */
    GLuint   id;
} Texture;

static uint8_t  s_img[IMG_SIZE], s_pal[PAL_SIZE];
static uint32_t s_img_version[IMG_SIZE / IMG_PAGE], s_pal_version[PAL_SIZE / PAL_PAGE];
static uint32_t s_version = 1;
static Texture  s_textures[MAX_TEX];
static int      s_texture_count;

/* Whether something changed. */
static bool compare_memory(const uint8_t *now, uint8_t *old, uint32_t size, uint32_t page, uint32_t *versions) {
    bool changed = false;
    for (uint32_t i = 0; i < size / page; i++) {
        if (memcmp(now + i * page, old + i * page, page) != 0) {
            memcpy(old + i * page, now + i * page, page);
            versions[i] = s_version;
            changed = true;
        }
    }
    return changed;
}

static bool changed(const uint32_t *versions, uint32_t pages, uint32_t page, uint32_t from, uint32_t to, uint32_t since) {
    for (uint32_t i = from / page; i <= (to - 1) / page; i++) {
        if (versions[i % pages] > since) return true;
    }
    return false;
}

static bool is_current(const Texture *t) {
    static const uint8_t k_bits[8] = { 0, 8, 2, 4, 8, 2, 8, 16 };
    uint32_t texels = 64u << ((t->tex >> 20 & 7) + (t->tex >> 23 & 7)), format = t->tex >> 26 & 7;
    uint32_t from = (t->tex & 0xFFFF) << 3, size = texels * k_bits[format] / 8;
    if (changed(s_img_version, IMG_SIZE / IMG_PAGE, IMG_PAGE, from, from + size, t->version)) return false;
    if (format == 5) {   /* the palette indices of a compressed one */
        uint32_t at = 0x20000 + ((from & 0x1FFFF) >> 1) + (from >= 0x40000 ? 0x10000 : 0);
        if (changed(s_img_version, IMG_SIZE / IMG_PAGE, IMG_PAGE, at, at + size / 2, t->version)) return false;
    }
    return t->pal_hi <= t->pal_lo || !changed(s_pal_version, PAL_SIZE / PAL_PAGE, PAL_PAGE, t->pal_lo, t->pal_hi, t->version);
}

/* Those of the world behind a battle: the memory of the DS has others by then. */
static Texture s_kept[MAX_TEX];
static int     s_kept_count;
static bool    s_use_kept;

static const Texture *texture(uint32_t tex, uint32_t pltt) {
    static uint32_t s_pixels[1024 * 1024];
    tex &= 0x3FFFFFFF;   /* not how its coordinates are made */
    if (s_use_kept) {
        for (int i = 0; i < s_kept_count; i++) {
            if (s_kept[i].tex == tex && s_kept[i].pltt == pltt) return &s_kept[i];
        }
        return &s_kept[0];
    }
    Texture *t = NULL;
    for (int i = 0; i < s_texture_count && t == NULL; i++) {
        if (s_textures[i].tex == tex && s_textures[i].pltt == pltt) t = &s_textures[i];
    }
    if (t != NULL && (t->used == s_version || is_current(t))) {
        t->used = s_version;
        return t;
    }
    if (t == NULL) {
        if (s_texture_count < MAX_TEX) {
            t = &s_textures[s_texture_count++];
            glGenTextures(1, &t->id);
        } else {   /* the one that was not used for longest */
            t = s_textures;
            for (int i = 1; i < MAX_TEX; i++) {
                if (s_textures[i].used < t->used) t = &s_textures[i];
            }
        }
        t->tex = tex;
        t->pltt = pltt;
    }
    int w = 8 << (tex >> 20 & 7), h = 8 << (tex >> 23 & 7);
    s_decode(tex, pltt, s_pixels, &t->pal_lo, &t->pal_hi);
    t->version = t->used = s_version;
    t->empty = 0;
    for (int i = w * h - 1; i >= 0 && s_pixels[i] >> 24 < 128; i--) {
        t->empty = (w * h - i) / w;
    }
    glBindTexture(GL_TEXTURE_2D, t->id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, s_pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, !(tex >> 16 & 1) ? GL_CLAMP_TO_EDGE : tex >> 18 & 1 ? GL_MIRRORED_REPEAT : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, !(tex >> 17 & 1) ? GL_CLAMP_TO_EDGE : tex >> 19 & 1 ? GL_MIRRORED_REPEAT : GL_REPEAT);
    return t;
}

float r3d_keep_texture(uint32_t tex, uint32_t pltt) {
    tex &= 0x3FFFFFFF;
    if ((tex >> 26 & 7) == 0 || s_kept_count == MAX_TEX || !r3d_on()) return 0;
    const float rows = (float)(8 << (tex >> 23 & 7));
    for (int i = 0; i < s_kept_count; i++) {
        if (s_kept[i].tex == tex && s_kept[i].pltt == pltt) return (float)s_kept[i].empty / rows;
    }
    p_glActiveTexture(GL_TEXTURE0);
    Texture *t = (Texture *)texture(tex, pltt);
    s_kept[s_kept_count++] = *t;
    glGenTextures(1, &t->id);      /* the other one is made again when it is needed */
    t->tex = 0xFFFFFFFF;
    t->used = 0;
    return (float)t->empty / rows;
}

static void plain_texture(GLuint id, GLint format, int w, int h, GLenum from, GLenum type, GLint filter);

void r3d_keep_picture(uint32_t tex, uint32_t pltt, const uint32_t *px) {
    if (s_kept_count == MAX_TEX || !r3d_on()) return;
    Texture *t = &s_kept[s_kept_count++];
    memset(t, 0, sizeof *t);
    t->tex = tex & 0x3FFFFFFF;
    t->pltt = pltt;
    glGenTextures(1, &t->id);
    p_glActiveTexture(GL_TEXTURE0);
    plain_texture(t->id, GL_RGBA8, 8 << (tex >> 20 & 7), 8 << (tex >> 23 & 7), GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 8 << (tex >> 20 & 7), 8 << (tex >> 23 & 7), GL_RGBA, GL_UNSIGNED_BYTE, px);
}

uint32_t *r3d_kept_pixels(uint32_t tex, uint32_t pltt) {
    for (int i = 0; i < s_kept_count; i++) {
        if (s_kept[i].tex != (tex & 0x3FFFFFFF) || s_kept[i].pltt != pltt) continue;
        uint32_t *px = malloc((size_t)(8 << (tex >> 20 & 7)) * (size_t)(8 << (tex >> 23 & 7)) * 4);
        if (px != NULL) {
            p_glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, s_kept[i].id);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        }
        return px;
    }
    return NULL;
}

void r3d_forget_kept(void) {
    for (int i = 0; i < s_kept_count; i++) glDeleteTextures(1, &s_kept[i].id);
    s_kept_count = 0;
}

/* ----------------------------------------------------- start and end */

static float s_side;
static unsigned s_side_layers;

static int      s_side_last;

void r3d_set_side_layers(unsigned bits, int last) {
    s_side_layers = bits;
    s_side_last = last;
}

int r3d_side_last(void) {
    return s_side_last;
}

unsigned r3d_side_layers(void) {
    return s_side_layers;
}

void r3d_set_side(float side) {
    side = side < 0 ? 0 : side > R3D_SIDE ? R3D_SIDE : side;
    if (side != s_side) {
        s_side = side;
        s_drawn.serial = 0;   /* draw it again */
        s_new_scene = true;
    }
}

float r3d_side(void) {
    return r3d_on() ? s_side : 0;
}

void r3d_set_light(bool wanted) {
    s_light = wanted;
    s_drawn.serial = 0;
}

bool r3d_on(void) {
    return s_wanted && s_ready;
}

void r3d_set_wanted(bool wanted) {
    s_wanted = wanted;
    r3d_cancel();
}

static void plain_texture(GLuint id, GLint format, int w, int h, GLenum from, GLenum type, GLint filter) {
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, from, type, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

typedef struct { float clip[4], world[3], cast[3], color[3], uv[2], box[4]; } Vertex;   /* box: of its texture, the part that is its own */

/* A computer that draws with its processor would be far too slow. */
static bool real_card(void) {
    static const char *const k_software[] = { "llvmpipe", "softpipe", "swiftshader", "basic render", "gdi generic" };
    const char *name = (const char *)glGetString(GL_RENDERER);
    for (size_t i = 0; name != NULL && i < SDL_arraysize(k_software); i++) {
        if (SDL_strcasestr(name, k_software[i]) != NULL && getenv("PHG_TEST_REMASTERED") == NULL) {
            pc_warn("remastered graphics: need a graphics card, this is %s", name);
            return false;
        }
    }
    return true;
}

bool r3d_init(void) {
    if (!real_card()) return false;
#define LOAD(type, name)                                    \
    p_##name = (type)SDL_GL_GetProcAddress(#name);          \
    if (p_##name == NULL) {                                 \
        pc_warn("remastered graphics: no %s", #name);       \
        return false;                                       \
    }
    FUNCS(LOAD)
    s_scene_prog = build(k_scene_vs, k_scene_fs);
    s_sun_prog = build(k_sun_vs, k_sun_fs);
    s_join_prog = build(k_final_vs, k_join_fs);
    s_final_prog = build(k_final_vs, k_final_fs);
    s_blur_prog = build(k_final_vs, k_blur_fs);
    s_look_prog = build(k_final_vs, k_look_fs);
    if (!s_scene_prog || !s_sun_prog || !s_join_prog || !s_final_prog || !s_blur_prog || !s_look_prog) return false;

    p_glGenVertexArrays(1, &s_empty_vao);
    p_glGenVertexArrays(1, &s_vao);
    p_glGenBuffers(1, &s_vbo);
    p_glBindVertexArray(s_vao);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    static const struct { int size; size_t at; } k_attributes[6] = {
        { 4, offsetof(Vertex, clip) }, { 3, offsetof(Vertex, world) }, { 3, offsetof(Vertex, cast) },
        { 3, offsetof(Vertex, color) }, { 2, offsetof(Vertex, uv) }, { 4, offsetof(Vertex, box) },
    };
    for (GLuint i = 0; i < 6; i++) {
        p_glEnableVertexAttribArray(i);
        p_glVertexAttribPointer(i, k_attributes[i].size, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)k_attributes[i].at);
    }
    p_glBindVertexArray(0);

    glGenTextures(4, s_layer_tex);
    for (int i = 0; i < 4; i++) plain_texture(s_layer_tex[i], GL_RGBA8, R3D_LAYER_W, 192, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);

    glGenTextures(1, &s_sun_map);
    plain_texture(s_sun_map, GL_DEPTH_COMPONENT32F, SHADOW_SIZE, SHADOW_SIZE, GL_DEPTH_COMPONENT, GL_FLOAT, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    p_glGenFramebuffers(1, &s_sun_fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_sun_fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_sun_map, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    bool ok = p_glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    s_ready = ok;
    return ok;
}

static void free_targets(void) {
    if (s_fbo[0] != 0) {
        p_glDeleteFramebuffers(1, &s_ms_fbo);
        p_glDeleteFramebuffers(2, s_fbo);
        p_glDeleteFramebuffers(2, s_look_fbo);
        p_glDeleteFramebuffers(SMALL, s_small_fbo);
        p_glDeleteRenderbuffers(1, &s_ms_depth);
        glDeleteTextures(4, s_ms_tex);
        glDeleteTextures(2, s_color);
        glDeleteTextures(2, s_far);
        glDeleteTextures(2, s_look);
        glDeleteTextures(SMALL, s_small);
        s_fbo[0] = 0;
    }
}

void r3d_shutdown(void) {
    if (!s_ready) return;
    s_ready = false;
    r3d_cancel();
    free_targets();
    for (int i = 0; i < s_texture_count; i++) glDeleteTextures(1, &s_textures[i].id);
    s_texture_count = 0;
    glDeleteTextures(4, s_layer_tex);
    r3d_forget_kept();
    glDeleteTextures(1, &s_tree_tex);
    s_tree_tex = 0;
    glDeleteTextures(1, &s_splash_tex);
    s_splash_tex = 0;
    glDeleteTextures(1, &s_sun_map);
    p_glDeleteFramebuffers(1, &s_sun_fbo);
    p_glDeleteBuffers(1, &s_vbo);
    p_glDeleteVertexArrays(1, &s_vao);
    p_glDeleteVertexArrays(1, &s_empty_vao);
    p_glDeleteProgram(s_scene_prog);
    p_glDeleteProgram(s_sun_prog);
    p_glDeleteProgram(s_join_prog);
    p_glDeleteProgram(s_final_prog);
    p_glDeleteProgram(s_blur_prog);
    p_glDeleteProgram(s_look_prog);
}

/* A framebuffer that draws into one or two textures of that size. */
static bool one_target(GLuint *fbo, GLuint *color, GLuint *far, int w, int h) {
    static const GLenum k_both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glGenTextures(1, color);
    plain_texture(*color, GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    p_glGenFramebuffers(1, fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *color, 0);
    if (far != NULL) {
        glGenTextures(1, far);
        plain_texture(*far, GL_R16F, w, h, GL_RED, GL_FLOAT, GL_NEAREST);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, *far, 0);
        p_glDrawBuffers(2, k_both);
    }
    return p_glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static bool targets(int w, int h) {
    if (s_fbo[0] != 0 && w == s_w && h == s_h) return true;
    free_targets();
    s_w = w, s_h = h;
    s_new_scene = true;
    s_drawn.serial = 0;
    GLint most = 1, most_depth = 1;
    glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &most);
    glGetIntegerv(GL_MAX_SAMPLES, &most_depth);
    most = most_depth < most ? most_depth : most;
    s_samples = most < SAMPLES ? most : SAMPLES;
    static const GLenum k_format[4] = { GL_RGBA8, GL_R8, GL_R8, GL_R16F };
    static const GLenum k_place[4] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3 };
    p_glGenFramebuffers(1, &s_ms_fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_ms_fbo);
    p_glActiveTexture(GL_TEXTURE0);
    glGenTextures(4, s_ms_tex);
    for (int i = 0; i < 4; i++) {
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, s_ms_tex[i]);
        p_glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s_samples, k_format[i], w, h, GL_TRUE);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, k_place[i], GL_TEXTURE_2D_MULTISAMPLE, s_ms_tex[i], 0);
    }
    p_glGenRenderbuffers(1, &s_ms_depth);
    p_glBindRenderbuffer(GL_RENDERBUFFER, s_ms_depth);
    p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, s_samples, GL_DEPTH32F_STENCIL8, w, h);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s_ms_depth);
    p_glDrawBuffers(4, k_place);
    bool ok = p_glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    for (int i = 0; i < 2; i++) {
        ok = one_target(&s_fbo[i], &s_color[i], &s_far[i], w, h) && ok;
        ok = one_target(&s_look_fbo[i], &s_look[i], NULL, w, h) && ok;
    }
    for (int i = 0; i < SMALL; i++) {
        const int by = i < 2 ? 2 : 8;
        ok = one_target(&s_small_fbo[i], &s_small[i], NULL, w / by + 1, h / by + 1) && ok;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

/* ------------------------------------------------------------- the sun */

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void unit3(float *v) {
    float l = sqrtf(dot3(v, v));
    for (int i = 0; i < 3 && l > 0; i++) v[i] /= l;
}

static float ramp(float x, float a, float b) {
    x = (x - a) / (b - a);
    return x < 0 ? 0 : x > 1 ? 1 : x;
}

typedef struct {
    float to_sun[3], light[16];   /* column vectors, as OpenGL has them */
    float lit[3], shade[3], strength;
} Sun;

/* From the east in the morning to the west in the evening; always a little
 * behind the scene, so that shadows fall towards the player. The moon takes
 * the same way at night, and is faint. */
static void find_sun(const R3dScene *scene, Sun *sun) {
    float hour = scene->hour, day = ramp(hour, 4.5f, 6.5f) * (1 - ramp(hour, 17.5f, 19.5f));
    bool night = hour < 5.5f || hour >= 18.5f;
    float way = night ? (hour >= 18.5f ? hour - 18.5f : hour + 5.5f) / 11.0f : (hour - 5.5f) / 13.0f;   /* 0 rising, 1 setting */
    float side = 1.0f - 2.0f * way;                       /* 1 east, -1 west */
    float height = 0.75f + 0.40f * (1.0f - side * side);   /* never too low: endless shadows hide the map */
    sun->to_sun[0] = side * 0.95f;
    sun->to_sun[1] = height;
    sun->to_sun[2] = -0.65f;
    unit3(sun->to_sun);

    float low = day * (1 - ramp(height, 0.8f, 1.05f));      /* near sunrise and sunset */
    const float lit[3] = { 1.05f + 0.05f * low, 1.03f, 0.99f - 0.05f * low };
    const float shade[3] = { 0.64f, 0.69f, 0.79f };
    for (int i = 0; i < 3; i++) {
        sun->lit[i] = 1 + (lit[i] - 1) * day;
        sun->shade[i] = shade[i];
    }
    sun->strength = scene->sun * (0.45f + 0.55f * day);

    /* The shadow map: a square around the middle of the view, moved in whole
     * texels so that shadows do not shimmer when the camera moves. */
    float right[3] = { sun->to_sun[2], 0, -sun->to_sun[0] }, up[3];
    unit3(right);
    up[0] = sun->to_sun[1] * right[2] - sun->to_sun[2] * right[1];
    up[1] = sun->to_sun[2] * right[0] - sun->to_sun[0] * right[2];
    up[2] = sun->to_sun[0] * right[1] - sun->to_sun[1] * right[0];
    float half = scene->extent, step = 2 * half / SHADOW_SIZE, depth = 4 * half;
    float x = floorf(dot3(scene->target, right) / step) * step, y = floorf(dot3(scene->target, up) / step) * step;
    float z = dot3(scene->target, sun->to_sun);
    for (int i = 0; i < 3; i++) {
        sun->light[i * 4 + 0] = right[i] / half;
        sun->light[i * 4 + 1] = up[i] / half;
        sun->light[i * 4 + 2] = -sun->to_sun[i] / depth;
        sun->light[i * 4 + 3] = 0;
    }
    sun->light[12] = -x / half;
    sun->light[13] = -y / half;
    sun->light[14] = z / depth;
    sun->light[15] = 1;
}

/* ----------------------------------------------------------- the scene */

typedef struct { int first, count, poly; } Batch;

static Vertex *s_vertices;
static int     s_vertex_count, s_vertex_room;
static Batch  *s_batches;
static int     s_batch_count, s_batch_room;

static bool same_state(const R3dPoly *a, const R3dPoly *b) {
    return a->attr == b->attr && a->tex == b->tex && a->pltt == b->pltt && a->kind == b->kind
        && a->vx1 == b->vx1 && a->vy1 == b->vy1 && a->vx2 == b->vx2 && a->vy2 == b->vy2;
}

/* Camera to world: the camera only turns and moves. */
static void to_world(const R3dScene *scene, const float *p, float *out) {
    float d[3] = { p[0] - scene->view[3][0], p[1] - scene->view[3][1], p[2] - scene->view[3][2] };
    for (int i = 0; i < 3; i++) out[i] = dot3(d, scene->view[i]);
}

/* The trees of the map are pictures that lean back from their foot. For their
 * shadow they stand upright, too. */
static void stand_up(const R3dPoly *p, Vertex *v) {
    if (p->n != 4 || !(p->tex >> 29 & 1) || (p->tex >> 26 & 7) == 0) return;
    int a = 0;   /* the lower side: a and the next */
    float high = v[0].world[1];
    for (int i = 0; i < 4; i++) {
        high = v[i].world[1] > high ? v[i].world[1] : high;
        if (v[i].world[1] + v[(i + 1) % 4].world[1] < v[a].world[1] + v[(a + 1) % 4].world[1] - 0.01f) a = i;
    }
    const float *foot = v[a].world, *foot2 = v[(a + 1) % 4].world, *top = v[(a + 2) % 4].world, *top2 = v[(a + 3) % 4].world;
    float rise = top[1] - foot[1], back = foot[2] - top[2];
    if (fabsf(foot[1] - foot2[1]) > 0.1f || fabsf(foot[2] - foot2[2]) > 0.1f || fabsf(top[1] - top2[1]) > 0.1f
        || fabsf(top[2] - top2[2]) > 0.1f || rise < 12 || back < rise * 0.4f || back > rise * 1.6f) {
        return;
    }
    float tall = sqrtf(rise * rise + back * back), rows = (float)(8 << (p->tex >> 23 & 7));
    float empty = tall * (float)texture(p->tex, p->pltt)->empty / rows;
    float low = foot[1], z = foot[2] - empty * back / tall;
    for (int i = 0; i < 4; i++) {
        bool up = i == (a + 2) % 4 || i == (a + 3) % 4;
        v[i].cast[1] = low - 3 + (up ? tall * 0.85f - empty : -empty);
        v[i].cast[2] = z;
    }
}

static void add_poly(const R3dFrame *f, int index, bool merge) {
    const R3dPoly *p = &f->polys[index];
    if (s_vertex_count + 6 > s_vertex_room) {
        s_vertex_room = s_vertex_room ? s_vertex_room * 2 : 32768;
        s_vertices = realloc(s_vertices, sizeof *s_vertices * (size_t)s_vertex_room);
    }
    if (s_batch_count + 1 > s_batch_room) {
        s_batch_room = s_batch_room ? s_batch_room * 2 : 1024;
        s_batches = realloc(s_batches, sizeof *s_batches * (size_t)s_batch_room);
    }
    if (s_vertices == NULL || s_batches == NULL) {
        pc_fatal("out of memory (graphics)");
    }
    Vertex v[4];
    for (int i = 0; i < p->n; i++) {
        memcpy(v[i].clip, p->v[i].clip, sizeof v[i].clip);
        memcpy(v[i].color, p->v[i].color, sizeof v[i].color);
        memcpy(v[i].uv, p->v[i].uv, sizeof v[i].uv);
        to_world(&f->scene, p->v[i].pos, v[i].world);
        memcpy(v[i].cast, v[i].world, sizeof v[i].cast);
    }
    /* the pictures of people and Pokemon lie side by side in a texture: not a bit of the next one */
    float box[4] = { 1e9f, 1e9f, -1e9f, -1e9f };
    for (int i = 0; i < p->n; i++) {
        for (int c = 0; c < 2; c++) {
            box[c] = v[i].uv[c] < box[c] ? v[i].uv[c] : box[c];
            box[c + 2] = v[i].uv[c] > box[c + 2] ? v[i].uv[c] : box[c + 2];
        }
    }
    const bool own = p->n == 4 && (p->kind == R3D_SPRITE || p->kind == R3D_OTHER) && box[0] >= 0 && box[1] >= 0
        && box[2] <= (float)(8 << (p->tex >> 20 & 7)) && box[3] <= (float)(8 << (p->tex >> 23 & 7)) && box[2] - box[0] >= 2 && box[3] - box[1] >= 2;
    for (int i = 0; i < 4; i++) {
        for (int c = 0; c < 4; c++) v[i].box[c] = own ? box[c] : 0;
    }
    if (p->kind == R3D_SPRITE) {
        /* Leans back to face the camera. Its shadow is that of one that stands
         * upright where its feet are seen, and the light there is that of all
         * of it. The picture is often empty below the feet. */
        const float up[3] = { f->scene.view[0][1], f->scene.view[1][1], f->scene.view[2][1] };
        float low = dot3(v[0].world, up), high = low, end = v[0].uv[1];
        for (int i = 1; i < p->n; i++) {
            float h = dot3(v[i].world, up);
            low = h < low ? h : low;
            high = h > high ? h : high;
            end = v[i].uv[1] > end ? v[i].uv[1] : end;
        }
        float rows = (float)(8 << (p->tex >> 23 & 7)), feet = 0;
        if ((p->tex >> 26 & 7) != 0 && end == rows) {
            feet = (high - low) * (float)texture(p->tex, p->pltt)->empty / rows;
        }
        float flat = sqrtf(up[0] * up[0] + up[2] * up[2]);   /* how much the ground goes up in the picture */
        float back = flat > 0.1f ? feet / (flat * flat) : 0;
        float base[3] = { 0, 0, 0 };
        for (int i = 0; i < p->n; i++) {
            float h = dot3(v[i].world, up) - low;
            for (int k = 0; k < 3; k++) {
                float ground = v[i].world[k] - up[k] * h + (k == 1 ? 0 : up[k] * back);
                base[k] += ground / (float)p->n;
                v[i].cast[k] = ground + (k == 1 ? h - feet - 3 : 0);   /* a bit lower: no gap at the feet */
            }
        }
        for (int i = 0; i < p->n; i++) {
            v[i].world[0] = base[0];
            v[i].world[1] = base[1] + 6;
            v[i].world[2] = base[2];
        }
    }
    if (p->kind == R3D_MAP) {
        stand_up(p, v);
    }
    if (!merge || s_batch_count == 0 || !same_state(&f->polys[s_batches[s_batch_count - 1].poly], p)) {
        s_batches[s_batch_count++] = (Batch){ s_vertex_count, 0, index };
    }
    for (int i = 1; i + 1 < p->n; i++) {
        s_vertices[s_vertex_count++] = v[0];
        s_vertices[s_vertex_count++] = v[i];
        s_vertices[s_vertex_count++] = v[i + 1];
        s_batches[s_batch_count - 1].count += 3;
    }
}

static bool translucent(const R3dPoly *p) {
    int alpha = p->attr >> 16 & 31, format = p->tex >> 26 & 7;
    return (alpha > 0 && alpha < 31) || format == 1 || format == 6;
}

/* Flowers and the like, painted a little above the ground. */
static bool decal(const R3dFrame *f, const R3dPoly *p) {
    if (!(p->tex >> 29 & 1) || p->kind != R3D_MAP) return false;
    const float up[3] = { f->scene.view[1][0], f->scene.view[1][1], f->scene.view[1][2] };
    float first = dot3(p->v[0].pos, up);
    for (int i = 1; i < p->n; i++) {
        if (fabsf(dot3(p->v[i].pos, up) - first) > 0.1f) return false;
    }
    return true;
}

static bool casts(const R3dPoly *p) {
    return (p->kind == R3D_MAP || p->kind == R3D_SPRITE) && !(p->attr & R3D_TUFT) && !translucent(p) && (p->attr >> 16 & 31) != 0 && (p->attr >> 4 & 3) != 3;
}

#define U(prog, name) p_glGetUniformLocation(prog, name)
/* The same for one place in the code that always means the same program. */
#define KEPT(prog, name) __extension__({ static GLint at = -2; if (at == -2) at = U(prog, name); at; })

static void set_texture(GLuint prog, const R3dPoly *p, bool textured) {
    textured = textured && (p->tex >> 26 & 7) != 0;
    if (textured) {
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture(p->tex, p->pltt)->id);
    }
    GLint size = prog == s_sun_prog ? KEPT(s_sun_prog, "u_size") : KEPT(s_scene_prog, "u_size");
    p_glUniform2f(size, textured ? (float)(8 << (p->tex >> 20 & 7)) : 0, textured ? (float)(8 << (p->tex >> 23 & 7)) : 0);
}

static void draw_sun_map(const R3dFrame *f, const Sun *sun) {
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_sun_fbo);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_DEPTH_CLAMP);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    p_glUseProgram(s_sun_prog);
    p_glUniform1i(U(s_sun_prog, "u_tex"), 0);
    p_glUniformMatrix4fv(U(s_sun_prog, "u_light"), 1, GL_FALSE, sun->light);
    for (int i = 0; i < s_batch_count; i++) {
        const R3dPoly *p = &f->polys[s_batches[i].poly];
        if (!casts(p)) continue;
        set_texture(s_sun_prog, p, f->disp3dcnt & 1);
        glDrawArrays(GL_TRIANGLES, s_batches[i].first, s_batches[i].count);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DEPTH_CLAMP);
}

static void rgb(uint32_t c, float *out) {
    for (int i = 0; i < 3; i++) out[i] = (float)(c >> (5 * i) & 31) / 31.0f;
}

static bool s_shadow_drawn;   /* since the shadow mask was cleared */

static void draw_batch(const R3dFrame *f, const Batch *b, const Sun *sun, const BattleWorldView *view) {
    const R3dPoly *p = &f->polys[b->poly];
    const GLuint prog = s_scene_prog;
    int alpha = p->attr >> 16 & 31, mode = p->attr >> 4 & 3, id = p->attr >> 24 & 63;
    bool clear = translucent(p), wire = alpha == 0, blend = f->disp3dcnt >> 3 & 1;
    if (sun->strength > 0 && (p->kind == R3D_BLOB || (p->kind == R3D_MAP && (p->attr & R3D_BAKED)))) return;

    bool back = p->attr >> 6 & 1, front = p->attr >> 7 & 1;
    if (!back && !front) return;
    if (back && front) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(front ? GL_BACK : GL_FRONT);
    }
    float vw = (float)(p->vx2 - p->vx1 + 1), vh = (float)(p->vy2 - p->vy1 + 1);
    float wide = 256 + 2 * s_side;
    p_glUniform4f(KEPT(prog, "u_view"), vw / wide, vh / 192, (vw / 2 + (float)p->vx1 + s_side) / (wide / 2) - 1, (vh / 2 + (float)p->vy1) / 96 - 1);
    if (vw < 256 || vh < 192) {
        int x0 = (int)(((float)p->vx1 + s_side) * (float)s_w / wide), y0 = p->vy1 * s_h / 192;
        glEnable(GL_SCISSOR_TEST);
        glScissor(x0, y0, (int)(((float)p->vx2 + 1 + s_side) * (float)s_w / wide) - x0, (p->vy2 + 1) * s_h / 192 - y0);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    set_texture(prog, p, f->disp3dcnt & 1);
    p_glUniform1i(KEPT(prog, "u_mode"), mode);
    p_glUniform1f(KEPT(prog, "u_alpha"), wire ? 1.0f : (float)alpha / 31);
    bool fog = (f->disp3dcnt >> 7 & 1) && (p->attr >> 15 & 1);
    p_glUniform1i(KEPT(prog, "u_fog"), fog);
    p_glUniform1f(KEPT(prog, "u_sun"), p->kind == R3D_OTHER ? 0 : sun->strength);
    p_glUniform1i(KEPT(prog, "u_what"), p->kind != R3D_MAP ? 0 : p->attr & R3D_TUFT ? 3 : p->attr & R3D_WATER && s_light ? 2 : 1);
    if (view != NULL) p_glUniform3f(KEPT(prog, "u_cut"), view->cut, view->cut_above, p->kind == R3D_MAP && !(p->attr & R3D_TUFT));
    glPolygonMode(GL_FRONT_AND_BACK, wire ? GL_LINE : GL_FILL);
    glDepthFunc(p->attr >> 14 & 1 ? GL_LEQUAL : GL_LESS);

    if (mode == 3 && id == 0) {   /* where a shadow may fall: behind the scene */
        if (s_shadow_drawn) {
            glStencilMask(0x80);
            glClear(GL_STENCIL_BUFFER_BIT);
            s_shadow_drawn = false;
        }
        glColorMask(0, 0, 0, 0);
        glDepthMask(GL_FALSE);
        glStencilMask(0x80);
        glStencilFunc(GL_ALWAYS, 0x80, 0xFF);
        glStencilOp(GL_KEEP, GL_REPLACE, GL_KEEP);
        p_glUniform1i(KEPT(prog, "u_pass"), 0);
        glDrawArrays(GL_TRIANGLES, b->first, b->count);
        glColorMask(1, 1, 1, 1);
        return;
    }
    if (mode == 3) {   /* the shadow, not on what casts it */
        glColorMask(0, 0, 0, 0);
        glDepthMask(GL_FALSE);
        glStencilMask(0x80);
        glStencilFunc(GL_EQUAL, id, 0x3F);
        glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
        p_glUniform1i(KEPT(prog, "u_pass"), 0);
        glDrawArrays(GL_TRIANGLES, b->first, b->count);
        glColorMask(1, 1, 1, 1);
        s_shadow_drawn = true;
        p_glEnablei(GL_BLEND, 0);
        p_glEnablei(GL_BLEND, 2);
        glStencilMask(0x7F);
        glStencilFunc(GL_EQUAL, 0x80 | 0x40 | id, 0x80);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        p_glUniform1i(KEPT(prog, "u_pass"), 2);
        glDrawArrays(GL_TRIANGLES, b->first, b->count);
        glDisable(GL_BLEND);
        return;
    }
    glStencilMask(0x7F);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glStencilFunc(GL_ALWAYS, id, 0x7F);
    glDepthMask(GL_TRUE);
    if (!clear) {
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        glEnable(GL_SAMPLE_ALPHA_TO_ONE);
        p_glUniform1i(KEPT(prog, "u_pass"), 0);
        glDrawArrays(GL_TRIANGLES, b->first, b->count);
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        glDisable(GL_SAMPLE_ALPHA_TO_ONE);
        return;
    }
    if (alpha == 31) {   /* the solid parts of its texture */
        p_glUniform1i(KEPT(prog, "u_pass"), 1);
        glDrawArrays(GL_TRIANGLES, b->first, b->count);
    }
    glDepthMask(p->attr >> 11 & 1 ? GL_TRUE : GL_FALSE);
    glStencilFunc(GL_NOTEQUAL, 0x40 | id, 0x7F);
    if (blend) {
        p_glEnablei(GL_BLEND, 0);
        p_glEnablei(GL_BLEND, 2);
    }
    if (fog && !(p->attr >> 11 & 1)) p_glColorMaski(1, 0, 0, 0, 0);   /* as thick as what is behind it */
    p_glUniform1i(KEPT(prog, "u_pass"), 2);
    glDrawArrays(GL_TRIANGLES, b->first, b->count);
    glDisable(GL_BLEND);
    p_glColorMaski(1, 1, 1, 1, 1);
}

/* ------------------------------------------------------------- the rain */

/* Rings on water lie flat, on the squares of one unit that the ground is made
 * of; small crowns on the ground face the camera, as people do. */
#define CELL 16
static void splash_texture(void) {
    static const char *const k_crown[R3D_SPLASH_FRAMES][6] = {   /* the last row is on the ground */
        { "       ", "       ", "       ", "   o   ", "  o#o  ", "  o#o  " },
        { "       ", "   o   ", " o   o ", " #   # ", "  # #  ", "  o#o  " },
        { "o     o", "   .   ", "#     #", "       ", " o   o ", "  . .  " },
        { "       ", ".     .", "       ", "o     o", "       ", " .   . " },
    };
    static uint32_t px[CELL][CELL * 2 * R3D_SPLASH_FRAMES];
    for (int f = 0; f < R3D_SPLASH_FRAMES; f++) {
        for (int y = 0; y < 6; y++) {
            for (int x = 0; x < 7; x++) {
                char c = k_crown[f][y][x];
                px[CELL - 7 + y][f * CELL + 4 + x] = c == '#' ? 0xFFFFFFFF : c == 'o' ? 0xA0A0A0A0 : c == '.' ? 0x60606060 : 0;
            }
        }
        static const float k_ring[R3D_SPLASH_FRAMES][2] = { { 0.9f, 1.1f }, { 1.9f, 2.3f }, { 3.55f, 4.2f }, { 5.6f, 6.1f } };   /* thin ones without gaps, but the last */
        const uint32_t strong = 0xE0 - 0x2C * (uint32_t)f;
        for (int y = 1; y < CELL - 1; y++) {
            for (int x = 1; x < CELL - 1; x++) {
                float d = sqrtf((float)((x - 7) * (x - 7) + (y - 7) * (y - 7)));
                px[y][(R3D_SPLASH_FRAMES + f) * CELL + x] = d >= k_ring[f][0] && d < k_ring[f][1] ? strong * 0x01010101u : 0;
            }
        }
    }
    glGenTextures(1, &s_splash_tex);
    plain_texture(s_splash_tex, GL_RGBA8, CELL * 2 * R3D_SPLASH_FRAMES, CELL, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, CELL * 2 * R3D_SPLASH_FRAMES, CELL, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

/* Behind all other vertices; where they start. */
static int add_splashes(const R3dFrame *f) {
    const int first = s_vertex_count;
    if (s_vertex_count + 6 * s_weather.splashes > s_vertex_room) {
        s_vertex_room = s_vertex_count + 6 * s_weather.splashes + 32768;
        s_vertices = realloc(s_vertices, sizeof *s_vertices * (size_t)s_vertex_room);
        if (s_vertices == NULL) pc_fatal("out of memory (graphics)");
    }
    for (int i = 0; i < s_weather.splashes; i++) {
        const R3dSplash *s = &s_weather.splash[i];
        Vertex v[4];
        for (int k = 0; k < 4; k++) {
            const float x = (float)(k & 1), y = (float)(k >> 1);
            float at[3] = { s->pos[0], s->pos[1] + 0.3f, s->pos[2] }, eye[4] = { 0, 0, 0, 1 };
            if (s->ring) {
                at[0] += x * CELL - 7.5f;
                at[2] += y * CELL - 7.5f;
            }
            for (int c = 0; c < 3; c++) {
                eye[c] = at[0] * f->scene.view[0][c] + at[1] * f->scene.view[1][c] + at[2] * f->scene.view[2][c] + f->scene.view[3][c];
            }
            if (!s->ring) {
                eye[0] += x * CELL - 7.5f;
                eye[1] += (1 - y) * CELL - 1;
            }
            memset(&v[k], 0, sizeof v[k]);
            for (int c = 0; c < 4; c++) {
                for (int j = 0; j < 4; j++) v[k].clip[c] += eye[j] * f->scene.proj[j][c];
            }
            memcpy(v[k].world, at, sizeof at);
            v[k].color[0] = 0.92f, v[k].color[1] = 0.97f, v[k].color[2] = 1;
            v[k].uv[0] = ((float)s->frame + (s->ring ? R3D_SPLASH_FRAMES : 0) + x) * CELL;
            v[k].uv[1] = y * CELL;
        }
        static const int k_order[6] = { 0, 1, 2, 2, 1, 3 };
        for (int k = 0; k < 6; k++) s_vertices[s_vertex_count++] = v[k_order[k]];
    }
    return first;
}

/* After the scene: people and houses in front hide them. */
static void draw_splashes(int first, int end) {
    if (end == first) return;
    const GLuint prog = s_scene_prog;
    if (s_splash_tex == 0) splash_texture();
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_splash_tex);
    float wide = 256 + 2 * s_side;
    p_glUniform4f(U(prog, "u_view"), 256 / wide, 1, 0, 0);
    p_glUniform2f(U(prog, "u_size"), CELL * 2 * R3D_SPLASH_FRAMES, CELL);
    p_glUniform1i(U(prog, "u_mode"), 0);
    p_glUniform1i(U(prog, "u_pass"), 2);
    p_glUniform1i(U(prog, "u_fog"), 0);
    p_glUniform1f(U(prog, "u_alpha"), s_weather.splash_alpha);
    p_glUniform1f(U(prog, "u_ref"), -1);
    p_glUniform1f(U(prog, "u_sun"), 0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -4.0f);
    p_glEnablei(GL_BLEND, 0);
    p_glEnablei(GL_BLEND, 2);
    p_glColorMaski(1, 0, 0, 0, 0);
    glDrawArrays(GL_TRIANGLES, first, end - first);
    p_glColorMaski(1, 1, 1, 1, 1);
    glDisable(GL_BLEND);
    glDisable(GL_POLYGON_OFFSET_FILL);
}

/* ------------------------------------------------- light, air and depth */

/* Where the trees of the map are: leaves are over the ground around them. A square
 * of tiles around what the camera looks at, that moves in whole tiles. */
#define TREES 64
static void draw_trees(const R3dFrame *f) {
    static float sum[TREES][TREES], soft[TREES][TREES];
    static uint8_t px[TREES][TREES];
    const float x0 = floorf(f->scene.target[0] / 16 - TREES / 2) * 16, z0 = floorf(f->scene.target[2] / 16 - TREES / 2) * 16;
    memset(sum, 0, sizeof sum);
    for (int i = 0; i < f->count; i++) {
        const R3dPoly *p = &f->polys[i];
        if (p->kind != R3D_MAP || p->n != 4 || !(p->attr & R3D_TREE)) continue;
        float a[3], b[3];
        to_world(&f->scene, p->v[0].pos, a);
        to_world(&f->scene, p->v[2].pos, b);
        const float wide = fabsf(a[0] - b[0]), high = fabsf(a[1] - b[1]);
        if (high < 10) continue;
        const int z = (int)floorf(((a[1] < b[1] ? a[2] : b[2]) - z0) / 16);
        const int first = (int)floorf((fminf(a[0], b[0]) - x0) / 16), last = (int)floorf((fminf(a[0], b[0]) + wide - 1 - x0) / 16);
        for (int x = first; x <= last; x++) {
            if (x >= 0 && z >= 0 && x < TREES && z < TREES) sum[z][x] = 1;
        }
    }
    for (int z = 0; z < TREES; z++) {
        for (int x = 0; x < TREES; x++) {
            float all = 0;
            for (int j = -3; j <= 3; j++) {
                for (int i = -3; i <= 3; i++) {
                    if (z + j < 0 || x + i < 0 || z + j >= TREES || x + i >= TREES) continue;
                    all += sum[z + j][x + i] / (float)(3 + i * i + j * j);
                }
            }
            soft[z][x] = all;
            px[z][x] = (uint8_t)(all > 1.4f ? 255 : all * 182);
        }
    }
    p_glActiveTexture(GL_TEXTURE2);
    if (s_tree_tex == 0) {
        glGenTextures(1, &s_tree_tex);
        plain_texture(s_tree_tex, GL_R8, TREES, TREES, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, s_tree_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, TREES, TREES, GL_RED, GL_UNSIGNED_BYTE, px);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    s_tree_at[0] = x0;
    s_tree_at[1] = z0;
    s_tree_at[2] = 1.0f / (16 * TREES);
}

static float moving_time(void) {
    return (float)(s_clock % 3600000u) / 1000.0f;
}

static float part_of(uint32_t n, uint32_t k) {
    uint32_t h = (n * 0x9E3779B1u) ^ ((k + 0x7F4A7C15u) * 0x85EBCA6Bu);
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    h = (h ^ h >> 12) * 0x297A2D39u;
    return (float)((h ^ h >> 15) >> 8) / 16777216.0f;
}

/* Small things in the air: leaves and dust by day, fireflies at night. Each is one
 * pixel of the world, turned to the camera. */
#define MOTES 110
static void add_motes(const R3dFrame *f, float strength, bool night) {
    const float t = moving_time(), wide = 340, deep = 280;
    if (s_vertex_count + 6 * MOTES > s_vertex_room) {
        s_vertex_room = s_vertex_count + 6 * MOTES + 32768;
        s_vertices = realloc(s_vertices, sizeof *s_vertices * (size_t)s_vertex_room);
        if (s_vertices == NULL) pc_fatal("out of memory (graphics)");
    }
    static const float k_leaf[5][3] = { { 0.62f, 0.80f, 0.42f }, { 0.93f, 0.90f, 0.62f }, { 0.90f, 0.62f, 0.32f }, { 0.96f, 0.96f, 0.90f }, { 0.75f, 0.86f, 0.55f } };
    for (uint32_t i = 0; i < MOTES; i++) {
        const float life = 7 + 5 * part_of(i, 1), now = t / life + part_of(i, 2), age = now - floorf(now);
        const uint32_t turn = i * 131 + (uint32_t)floorf(now) * 7919;
        float x = part_of(turn, 3) * wide + age * (night ? 14 : 46), z = part_of(turn, 4) * deep + age * (night ? 6 : 14);
        float at[3], eye[4] = { 0, 0, 0, 1 };
        /* the same place of the world while the camera moves */
        x += floorf((f->scene.target[0] - x) / wide + 0.5f) * wide;
        z += floorf((f->scene.target[2] - z) / deep + 0.5f) * deep;
        at[0] = x + 5 * sinf(t * 0.9f + (float)i);
        at[1] = f->scene.target[1] + (night ? 8 + 16 * part_of(turn, 5) + 4 * sinf(t * 1.3f + (float)i) : 44 * (1 - age) + 4 + 3 * sinf(t * 1.7f + (float)i));
        at[2] = z;
        /* leaves only fall where trees are; a few bits of dust are everywhere */
        const int cx = (int)((x - s_tree_at[0]) / 16), cz = (int)((z - s_tree_at[1]) / 16);
        (void)cx, (void)cz;
        float alpha = strength * fminf(1, 6 * fminf(age, 1 - age));
        if (night) {
            alpha *= fmaxf(0, sinf(t * 1.6f + (float)i * 2.1f));
            if (i > 40) continue;
        }
        if (alpha < 0.05f) continue;
        for (int c = 0; c < 3; c++) eye[c] = at[0] * f->scene.view[0][c] + at[1] * f->scene.view[1][c] + at[2] * f->scene.view[2][c] + f->scene.view[3][c];
        if (eye[2] > -95) continue;      /* too near: it would be a large square */
        const float size = 0.55f + 0.5f * part_of(i, 6), tall = size * (night ? 1 : 0.55f + 0.5f * fabsf(sinf(t * 2.2f + (float)i)));
        Vertex v[4];
        for (int k = 0; k < 4; k++) {
            float e[4] = { eye[0] + (k & 1 ? size : -size), eye[1] + (k >> 1 ? tall : -tall), eye[2], 1 };
            memset(&v[k], 0, sizeof v[k]);
            for (int c = 0; c < 4; c++) {
                for (int j = 0; j < 4; j++) v[k].clip[c] += e[j] * f->scene.proj[j][c];
            }
            memcpy(v[k].world, at, sizeof at);
            const float *leaf = k_leaf[(int)(part_of(i, 7) * 4.99f)];
            for (int c = 0; c < 3; c++) v[k].color[c] = night ? (c == 0 ? 0.92f : c == 1 ? 1.0f : 0.45f) : leaf[c];
            if (alpha < 0.98f) {      /* no alpha of its own: smaller at both ends of its life */
                for (int c = 0; c < 2; c++) v[k].clip[c] += (1 - alpha) * (eye[c] * f->scene.proj[c][c] - v[k].clip[c]);
            }
        }
        static const int k_order[6] = { 0, 1, 2, 2, 1, 3 };
        for (int k = 0; k < 6; k++) s_vertices[s_vertex_count++] = v[k_order[k]];
    }
}

static void draw_motes(int first) {
    if (s_vertex_count == first) return;
    const GLuint prog = s_scene_prog;
    p_glUniform4f(U(prog, "u_view"), 256 / (256 + 2 * s_side), 1, 0, 0);
    p_glUniform2f(U(prog, "u_size"), 0, 0);
    p_glUniform1i(U(prog, "u_mode"), 0);
    p_glUniform1i(U(prog, "u_what"), 0);
    p_glUniform1i(U(prog, "u_pass"), 0);
    p_glUniform1i(U(prog, "u_fog"), 0);
    p_glUniform1f(U(prog, "u_alpha"), 1);
    p_glUniform1f(U(prog, "u_ref"), -1);
    p_glUniform1f(U(prog, "u_sun"), 0);
    p_glUniform3f(U(prog, "u_cut"), 0, 0, 0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glDrawArrays(GL_TRIANGLES, first, s_vertex_count - first);
}

/* The colours of the sky: above, and at the horizon. */
static void sky_of(const R3dScene *scene, float out[2][3]) {
    static const struct { float hour, up[3], low[3]; } k_sky[] = {
        { 0, { 0.05f, 0.08f, 0.20f }, { 0.12f, 0.17f, 0.32f } },     { 4.5f, { 0.07f, 0.11f, 0.26f }, { 0.20f, 0.23f, 0.40f } },
        { 6, { 0.42f, 0.55f, 0.80f }, { 0.98f, 0.76f, 0.60f } },     { 8, { 0.40f, 0.68f, 0.94f }, { 0.84f, 0.93f, 0.96f } },
        { 16, { 0.38f, 0.66f, 0.93f }, { 0.86f, 0.93f, 0.93f } },    { 18, { 0.48f, 0.48f, 0.74f }, { 1.00f, 0.68f, 0.44f } },
        { 19.5f, { 0.14f, 0.16f, 0.36f }, { 0.42f, 0.32f, 0.46f } }, { 21, { 0.05f, 0.08f, 0.20f }, { 0.12f, 0.17f, 0.32f } },
        { 24, { 0.05f, 0.08f, 0.20f }, { 0.12f, 0.17f, 0.32f } },
    };
    int i = 0;
    while (i < (int)SDL_arraysize(k_sky) - 2 && scene->hour >= k_sky[i + 1].hour) i++;
    const float t = ramp(scene->hour, k_sky[i].hour, k_sky[i + 1].hour);
    for (int c = 0; c < 3; c++) {
        out[0][c] = k_sky[i].up[c] + (k_sky[i + 1].up[c] - k_sky[i].up[c]) * t;
        out[1][c] = k_sky[i].low[c] + (k_sky[i + 1].low[c] - k_sky[i].low[c]) * t;
    }
    if (scene->sun < 0.9f) {     /* clouds: grey */
        const float grey = (out[0][0] + out[0][1] + out[0][2]) / 3 * 0.9f;
        for (int c = 0; c < 3; c++) {
            out[0][c] += (grey - out[0][c]) * 0.7f;
            out[1][c] += (grey * 1.1f - out[1][c]) * 0.7f;
        }
    }
}

static void blur(int to, GLuint from, GLuint far, int kind, float dx, float dy, const float focus[4], float night) {
    const int by = to < 2 ? 2 : 8, w = s_w / by + 1, h = s_h / by + 1;
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_small_fbo[to]);
    glViewport(0, 0, w, h);
    p_glUseProgram(s_blur_prog);
    p_glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, far);
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, from);
    p_glUniform1i(U(s_blur_prog, "u_from"), 0);
    p_glUniform1i(U(s_blur_prog, "u_far"), 1);
    p_glUniform1i(U(s_blur_prog, "u_kind"), kind);
    p_glUniform1f(U(s_blur_prog, "u_night"), night);
    p_glUniform2f(U(s_blur_prog, "u_step"), dx / (float)w, dy / (float)h);
    p_glUniform4f(U(s_blur_prog, "u_focus"), focus[0], focus[1], focus[2], focus[3]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* s_color[which] becomes s_look[which]. */
static void draw_look(int which, const R3dFrame *f, const BattleWorldView *view) {
    const R3dScene *scene = &f->scene;
    s_has_look[which] = scene->field > 0 && (s_light || view != NULL);
    if (!s_has_look[which]) return;
    const bool outside = scene->field > 1.5f;
    float day = ramp(scene->hour, 4.5f, 6.5f) * (1 - ramp(scene->hour, 17.5f, 19.5f));
    float eye[3], focus[4], middle = 0;
    const float origin[3] = { 0, 0, 0 };
    to_world(scene, origin, eye);
    for (int i = 0; i < 3; i++) middle += (scene->target[i] - eye[i]) * -scene->view[i][2];
    if (view != NULL) {
        float ends[2] = { 0, 0 };
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < 3; i++) ends[k] += (view->feet[k][i] - eye[i]) * -scene->view[i][2];
        }
        const float t = view->cut > 0 ? 1 : 0;
        focus[0] = ends[1] * 0.45f, focus[1] = ends[1] * 0.8f;
        focus[2] = ends[0] * 1.15f, focus[3] = ends[0] * (t > 0 ? 2.4f : 4.0f);
    } else {
        /* one looks down at it: a band in the middle is sharp */
        focus[0] = middle * 0.80f, focus[1] = middle * 0.915f, focus[2] = middle * 1.10f, focus[3] = middle * 1.32f;
    }
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    p_glBindVertexArray(s_empty_vao);
    const float pixel = (float)s_h / 720;
    const float night = outside ? 1 - day : 0;
    blur(0, s_color[which], s_far[which], 1, 0.9f * pixel, 0, focus, night);
    blur(1, s_small[0], s_far[which], 0, 0, 0.9f * pixel, focus, night);
    blur(2, s_color[which], s_far[which], 2, 1.0f, 0, focus, night);
    blur(3, s_small[2], s_far[which], 0, 0, 1.0f, focus, night);
    float sky[2][3];
    sky_of(scene, sky);
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_look_fbo[which]);
    glViewport(0, 0, s_w, s_h);
    const GLuint prog = s_look_prog, textures[4] = { s_color[which], s_far[which], s_small[1], s_small[3] };
    static const char *const k_names[4] = { "u_scene", "u_far", "u_soft", "u_glow" };
    p_glUseProgram(prog);
    for (int i = 3; i >= 0; i--) {
        p_glActiveTexture(GL_TEXTURE0 + (GLenum)i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        p_glUniform1i(U(prog, k_names[i]), i);
    }
    p_glUniform4f(U(prog, "u_focus"), focus[0], focus[1], focus[2], focus[3]);
    p_glUniform3fv(U(prog, "u_sky"), 2, sky[0]);
    p_glUniform1f(U(prog, "u_sky_on"), view != NULL && outside);
    p_glUniform1f(U(prog, "u_horizon"), 0.5f - 0.5f * scene->view[1][2] / (scene->view[1][1] > 0.1f ? scene->view[1][1] : 0.1f) * -scene->proj[1][1]);
    p_glUniform1f(U(prog, "u_glow_by"), 0.42f + 0.5f * night);
    p_glUniform1f(U(prog, "u_night"), night);
    p_glUniform1f(U(prog, "u_dull"), view != NULL && outside && scene->sun < 0.9f);   /* over the field weather_pc.c does it */
    p_glUniform1f(U(prog, "u_rays"), outside && scene->sun > 0.9f ? (view != NULL ? 0.20f : 0.26f) * day : 0);
    p_glUniform1f(U(prog, "u_time"), moving_time());
    p_glUniform1f(U(prog, "u_strong"), outside ? 1 : 0.7f);
    p_glUniform2f(U(prog, "u_shape"), (float)s_w / (float)s_h, 1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    p_glBindVertexArray(0);
}

/* Water and leaves move, also when all else stands still: 30 times a second. */
static bool look_old(const R3dFrame *f) {
    return s_light && f != NULL && f->scene.field > 1.5f && SDL_GetTicks() - s_clock >= 32;
}

/* They change with the scene, 30 times a second; alone only when it stands still. */
static bool splashes_old(void) {
    return s_weather.step - s_drawn_step > 2;
}

static void draw(const R3dFrame *f, int which, const BattleWorldView *view);

static void draw_scene(void) {
    const R3dFrame *f = s_frame;
    s_version++;
    bool other = compare_memory(f->tex_img, s_img, IMG_SIZE, IMG_PAGE, s_img_version);
    other = compare_memory(f->tex_pal, s_pal, PAL_SIZE, PAL_PAGE, s_pal_version) || other;
    if (!other && f->serial != 0 && !splashes_old() && !look_old(f) && memcmp(f, &s_drawn, sizeof *f) == 0) {
        return;   /* most scenes change 30 times a second, not 60 */
    }
    s_drawn = *f;
    s_drawn_step = s_weather.step;
    draw(f, GAME, NULL);
}

/* The world behind a battle, as its camera sees it now. */
static bool draw_kept_world(BattleWorldView *view) {
    const R3dFrame *f = pc_battle_world_scene(view);
    if (f == NULL || s_kept_count == 0) return false;
    s_use_kept = true;
    draw(f, WORLD, view);
    s_use_kept = false;
    return true;
}

static void draw(const R3dFrame *f, int which, const BattleWorldView *view) {
    const bool outside = s_light && f->scene.field > 1.5f;
    s_clock = SDL_GetTicks();

    /* what casts shadows, seen or not; then what is seen, in order */
    Sun sun = { .strength = 0 };
    s_vertex_count = s_batch_count = 0;
    if (f->scene.sun > 0) {
        find_sun(&f->scene, &sun);
        for (int i = 0; i < f->count; i++) {
            if (casts(&f->polys[i]) && !decal(f, &f->polys[i])) add_poly(f, i, true);
        }
    }
    int casters = s_batch_count;
    s_batch_count = casters;
    int first_visible = casters;
    for (int i = 0; i < f->visible; i++) {
        add_poly(f, f->order[i], i != 0 && i != f->opaque);
    }
    int first_splash = view == NULL ? add_splashes(f) : s_vertex_count, first_mote = s_vertex_count;
    if (outside) {
        draw_trees(f);
        const bool night = f->scene.hour < 5 || f->scene.hour >= 19;
        if (f->scene.sun > 0.9f) add_motes(f, 1, night);
    }
    p_glBindVertexArray(s_vao);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(Vertex) * (size_t)s_vertex_count), s_vertices, GL_STREAM_DRAW);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    if (casters > 0) {
        int all = s_batch_count;
        s_batch_count = casters;
        draw_sun_map(f, &sun);
        s_batch_count = all;
    }

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_ms_fbo);
    glViewport(0, 0, s_w, s_h);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    glEnable(GL_CLIP_DISTANCE0);
    glEnable(GL_CLIP_DISTANCE1);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    p_glBlendEquationSeparate(GL_FUNC_ADD, GL_MAX);
    glLineWidth(1.0f);
    float c[3], a = (float)(f->clear_color >> 16 & 31) / 31;
    rgb(f->clear_color, c);
    float near_w = f->wbuffer ? f->near_w * 0.95f : 0;
    float depth = f->wbuffer ? 1 - near_w / (f->clear_depth > near_w ? f->clear_depth : near_w) : f->clear_depth * 0.5f + 0.5f;
    glColorMask(1, 1, 1, 1);
    glDepthMask(GL_TRUE);
    glStencilMask(0xFF);
    glClearColor(c[0] * a, c[1] * a, c[2] * a, a);
    glClearDepth(depth);
    glClearStencil(f->clear_color >> 24 & 63);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glClearStencil(0);
    s_shadow_drawn = false;
    float toon[32][3], table[32];
    for (int i = 0; i < 32; i++) {
        rgb(f->toon[i], toon[i]);
        table[i] = (float)(f->fog_table[i] & 127) / 127;
    }
    int step = 0x400 >> (f->disp3dcnt >> 8 & 15);
    float far_away[4] = { 0, 0, 0, 0 };
    if ((f->disp3dcnt >> 7 & 1) && (f->clear_color >> 15 & 1)) {
        float z = f->wbuffer ? f->clear_depth * 64 : depth * 32767, i = (z - (float)f->fog_offset) / (float)(step > 0 ? step : 1);
        far_away[0] = table[i < 0 ? 0 : i > 31 ? 31 : (int)i];
    }
    p_glClearBufferfv(GL_COLOR, 1, far_away);
    const float covered[4] = { a, 0, 0, 0 };
    p_glClearBufferfv(GL_COLOR, 2, covered);
    const float farthest[4] = { 60000, 0, 0, 0 };
    p_glClearBufferfv(GL_COLOR, 3, farthest);

    const GLuint prog = s_scene_prog;
    p_glUseProgram(prog);
    p_glUniform1i(U(prog, "u_tex"), 0);
    p_glUniform1i(U(prog, "u_sunmap"), 1);
    p_glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, s_sun_map);
    p_glUniform1f(U(prog, "u_near"), near_w);
    p_glUniform1i(U(prog, "u_wbuffer"), f->wbuffer);
    p_glUniform1i(U(prog, "u_highlight"), f->disp3dcnt >> 1 & 1);
    p_glUniform1f(U(prog, "u_ref"), f->disp3dcnt >> 2 & 1 ? ((float)f->alpha_ref + 0.01f) / 31 : -1);
    p_glUniform3fv(U(prog, "u_toon"), 32, toon[0]);
    p_glUniform1fv(U(prog, "u_fog_table"), 32, table);
    p_glUniform2f(U(prog, "u_fog_at"), f->fog_offset, (float)(step > 0 ? step : 1));
    if (sun.strength > 0) {
        const float origin[3] = { 0, 0, 0 };
        float eye[3];
        to_world(&f->scene, origin, eye);
        p_glUniformMatrix4fv(U(prog, "u_light"), 1, GL_FALSE, sun.light);
        p_glUniform3fv(U(prog, "u_to_sun"), 1, sun.to_sun);
        p_glUniform3fv(U(prog, "u_eye"), 1, eye);
        p_glUniform3fv(U(prog, "u_lit"), 1, sun.lit);
        p_glUniform3fv(U(prog, "u_shade"), 1, sun.shade);
    }
    p_glUniform1i(U(prog, "u_trees"), 2);
    p_glUniform1i(U(prog, "u_battlers"), 3);
    p_glUniform1f(U(prog, "u_time"), moving_time());
    p_glUniform1i(U(prog, "u_outside"), outside);
    p_glUniform3f(U(prog, "u_trees_at"), s_tree_at[0], s_tree_at[1], s_tree_at[2]);
    p_glUniform3f(U(prog, "u_cut"), 0, 0, 0);
    p_glUniform1f(U(prog, "u_battle"), view != NULL ? view->shadows : 0);
    p_glUniform4f(U(prog, "u_haze"), 0, 0, 0, 0);
    if (view != NULL) {
        float sky[2][3], cast[3] = { 0.30f, 1.0f, -0.55f };
        sky_of(&f->scene, sky);
        if (outside) p_glUniform4f(U(prog, "u_haze"), sky[1][0], sky[1][1], sky[1][2], 1.0f / 620);
        if (sun.strength > 0) memcpy(cast, sun.to_sun, sizeof cast);
        p_glUniform1f(U(prog, "u_haze_from"), view->haze);
        p_glUniform3fv(U(prog, "u_cast"), 1, cast);
        p_glUniform3fv(U(prog, "u_feet"), 2, view->feet[0]);
        p_glUniform3fv(U(prog, "u_ahead"), 1, view->ahead);
        p_glUniformMatrix4fv(U(prog, "u_to_clip"), 1, GL_FALSE, view->to_clip);
        p_glUniform1i(U(prog, "u_triple"), view->triple);
        p_glUniform1f(U(prog, "u_widen"), 256 / (256 + 2 * s_side));
        p_glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, s_color[GAME]);
    }
    p_glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, s_tree_tex);
    for (int i = first_visible; i < s_batch_count; i++) {
        draw_batch(f, &s_batches[i], &sun, view);
    }
    draw_splashes(first_splash, first_mote);
    draw_motes(first_mote);

    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_CLIP_DISTANCE0);
    glDisable(GL_CLIP_DISTANCE1);
    p_glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDepthMask(GL_TRUE);
    glStencilMask(0xFF);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo[which]);
    p_glUseProgram(s_join_prog);
    static const char *const k_names[4] = { "u_scene", "u_fog", "u_cover", "u_far" };
    for (int i = 3; i >= 0; i--) {
        p_glActiveTexture(GL_TEXTURE0 + (GLenum)i);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, s_ms_tex[i]);
        p_glUniform1i(U(s_join_prog, k_names[i]), i);
    }
    rgb(f->fog_color, c);
    p_glUniform1i(U(s_join_prog, "u_samples"), s_samples);
    p_glUniform4f(U(s_join_prog, "u_fog_color"), c[0], c[1], c[2], (float)(f->fog_color >> 16 & 31) / 31);
    p_glUniform1i(U(s_join_prog, "u_fog_alpha"), f->disp3dcnt >> 6 & 1);
    p_glBindVertexArray(s_empty_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    p_glBindVertexArray(0);
    draw_look(which, f, view);
}

/* ----------------------------------------------------------- interface */

void r3d_submit(const R3dFrame *frame, const R3dLayers *layers, R3dDecode decode) {
    s_frame = frame;
    s_layers = layers;
    s_decode = decode;
    s_new_scene = s_new_layers = true;
}

void r3d_set_weather(bool (*ask)(const R3dScene *scene, float side, R3dWeather *out)) {
    s_ask_weather = ask;
}

void r3d_cancel(void) {
    s_frame = NULL;
    s_layers = NULL;
}

int r3d_screen(void) {
    return r3d_on() && s_frame != NULL ? s_layers->screen : -1;
}

bool r3d_faded(void) {
    return r3d_screen() < 0 || (s_layers->bright != 0 && s_layers->bright_by > 0) || (s_layers->over[96][R3D_SIDE + 128] >> 24) < 200;
}

const R3dFrame *r3d_shown(void) {
    return r3d_on() ? s_frame : NULL;
}

bool r3d_draw_world(int w, int h) {
    BattleWorldView view;
    GLint at[4];
    if (!r3d_on()) return false;
    glGetIntegerv(GL_VIEWPORT, at);
    if (!targets(w, h) || !draw_kept_world(&view)) return false;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(at[0], at[1], w, h);
    const GLuint prog = s_final_prog;
    p_glUseProgram(prog);
    p_glUniform1i(U(prog, "u_world"), 4);
    p_glUniform1i(U(prog, "u_alone"), 1);
    p_glUniform1f(U(prog, "u_flash_white"), view.flash);
    p_glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, s_look[WORLD]);
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindVertexArray(s_empty_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    p_glUniform1i(U(prog, "u_alone"), 0);
    p_glBindVertexArray(0);
    return true;
}

/* In the framebuffer `target`, in the rectangle x, y, w, h. */
static void draw_to(GLuint target, int x, int y, int w, int h, int filter, const int *part) {
    if (r3d_screen() < 0) return;
    if (!targets(w, h)) {
        pc_warn("remastered graphics: no room for %dx%d", w, h);
        s_ready = false;
        return;
    }
    s_weather.air = NULL;
    if (s_ask_weather == NULL || s_frame->scene.field <= 0 || !s_ask_weather(&s_frame->scene, s_side, &s_weather)) {
        memset(&s_weather, 0, sizeof s_weather);
    }
    if (s_new_scene || splashes_old() || look_old(s_frame)) {
        draw_scene();
        s_new_scene = false;
    }
    BattleWorldView view;
    const bool behind = s_layers->has_world && pc_battle_world_behind() && draw_kept_world(&view);
    if (s_new_layers) {
        const void *px[2] = { s_layers->over, s_layers->rest };
        p_glActiveTexture(GL_TEXTURE0);
        for (int i = 0; i < 2; i++) {
            glBindTexture(GL_TEXTURE_2D, s_layer_tex[i]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, R3D_LAYER_W, 192, GL_RGBA, GL_UNSIGNED_BYTE, px[i]);
        }
        if (s_layers->has_world) {
            glBindTexture(GL_TEXTURE_2D, s_layer_tex[3]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, R3D_LAYER_W, 192, GL_RGBA, GL_UNSIGNED_BYTE, s_layers->world);
        }
        s_new_layers = false;
    }
    if (s_weather.air != NULL) {
        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_layer_tex[2]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, R3D_LAYER_W, 192, GL_RGBA, GL_UNSIGNED_BYTE, s_weather.air);
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(x, y, w, h);
    const GLuint prog = s_final_prog, textures[7] = { s_has_look[GAME] ? s_look[GAME] : s_color[GAME], s_layer_tex[0], s_layer_tex[1], s_layer_tex[2], s_look[WORLD], s_layer_tex[3], s_far[WORLD] };
    p_glUseProgram(prog);
    static const char *const k_names[7] = { "u_scene", "u_over", "u_rest", "u_air", "u_world", "u_much", "u_world_far" };
    for (int i = 6; i >= 0; i--) {
        p_glActiveTexture(GL_TEXTURE0 + (GLenum)i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        p_glUniform1i(U(prog, k_names[i]), i);
    }
    p_glUniform1i(U(prog, "u_weather"), s_weather.air != NULL);
    p_glUniform1i(U(prog, "u_behind"), behind);
    if (behind) {
        p_glUniform3fv(U(prog, "u_world_by"), 1, view.by);
        p_glUniform3fv(U(prog, "u_world_plus"), 1, view.plus);
        p_glUniform2f(U(prog, "u_feet_far"), view.feet_far[0], view.feet_far[1]);
        p_glUniform1i(U(prog, "u_triple"), view.triple);
    }
    p_glUniform3fv(U(prog, "u_tint"), 1, s_weather.tint);
    p_glUniform1f(U(prog, "u_grey"), s_weather.grey);
    p_glUniform1f(U(prog, "u_flash"), s_weather.flash);
    p_glUniform1fv(U(prog, "u_hofs"), 192, s_layers->hofs);
    p_glUniform1i(U(prog, "u_bright"), s_layers->bright);
    p_glUniform1f(U(prog, "u_bright_by"), s_layers->bright_by);
    p_glUniform1i(U(prog, "u_filter"), filter);
    p_glUniform1f(U(prog, "u_scale"), (float)h / 192);
    p_glUniform1f(U(prog, "u_side"), s_side);
    p_glBindVertexArray(s_empty_vao);
    if (part != NULL) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(part[0], part[1], part[2], part[3]);
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_SCISSOR_TEST);
}

void r3d_draw(int w, int h, int filter) {
    r3d_draw_part(w, h, filter, NULL);
}

void r3d_draw_part(int w, int h, int filter, const int *part) {
    GLint view[4];
    glGetIntegerv(GL_VIEWPORT, view);
    draw_to(0, view[0], view[1], w, h, filter, part);
}

uint32_t *r3d_picture(int w, int h) {
    uint32_t *px = malloc((size_t)w * (size_t)h * 4);
    if (px == NULL || r3d_screen() < 0) {
        free(px);
        return NULL;
    }
    GLuint fbo, tex;
    glGenTextures(1, &tex);
    p_glActiveTexture(GL_TEXTURE0);
    plain_texture(tex, GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
    p_glGenFramebuffers(1, &fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    draw_to(fbo, 0, 0, w, h, PC_FILTER_SHARP, NULL);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &tex);
    for (int y = 0; y < h / 2; y++) {   /* OpenGL's rows start at the bottom */
        for (int x = 0; x < w; x++) {
            uint32_t *a = &px[y * w + x], *b = &px[(h - 1 - y) * w + x], t = *a;
            *a = *b;
            *b = t;
        }
    }
    return px;
}
