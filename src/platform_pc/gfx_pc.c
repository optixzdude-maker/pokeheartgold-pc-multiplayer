/*
 * gfx_pc.c - window, OpenGL context and dual-screen presentation.
 *
 * Milestone 1: an SDL2 window with an OpenGL 3.3 core context presenting two
 * 256x192 RGBA framebuffers (top / bottom screen), aspect-correct, nearest
 * filtered, resizable, stacked / side by side / large top screen (F9),
 * optionally stretched to the whole window, fullscreen (F11).
 *
 * Later milestones render into these framebuffers:
 *   - ppu2d_pc.c  : software renderer of engine A/B (BG0-3 text/affine/
 *                   bitmap, OAM sprites, windows, blending, mosaic, master
 *                   brightness) reading the virtual VRAM/OAM/palette.
 *   - gpu3d_pc.c  : G3_* / GX FIFO command decoder -> OpenGL draw calls into
 *                   an FBO, composited as BG0 of engine A.
 */
#include "platform_pc.h"
#include "mp/mp_ui.h"
#include "battle_wide.h"
#include "battle_world.h"
#include "one_screen.h"
#include "render3d.h"
#include "situation.h"
#include "ui_pc.h"
#include "wide_ui.h"

#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include <SDL_opengl.h>

/* --- minimal GL 2.0+/3.0 loader (GL 1.1 symbols come from SDL_opengl.h) */
#define PC_GL_FUNCS(X)                                                         \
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
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                             \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                             \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)                   \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer)                             \
    X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap)                               \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)                             \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)                             \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)                       \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture)

#define PC_GL_DECLARE(type, name) static type p_##name;
PC_GL_FUNCS(PC_GL_DECLARE)

static SDL_Window   *s_window;
static SDL_GLContext s_gl;
static GLuint        s_tex[3];     /* top, bottom, settings area */
static GLuint        s_prog;
static GLuint        s_vao;
static PcLayout      s_layout = PC_LAYOUT_STACKED;
static bool          s_stretch;   /* fill the window, ignoring the aspect ratio */
static uint32_t      s_fb[2][PC_SCREEN_W * PC_SCREEN_H];

/* Screen rectangles in *window* coordinates (for touch mapping). */
typedef struct { int x, y, w, h; } Rect;
static Rect s_rect[3];   /* top, bottom, settings area (w 0: no room for it) */

static const char *k_vs =
    "#version 330 core\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    v_uv = vec2(p.x, 1.0 - p.y);\n"          /* row 0 = top of screen */
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

/* Picture filters (config.ini [display] filter, F7 cycles them). The texture
 * is sampled bilinearly; u_scale = window pixels per DS pixel.
 *   nearest   : blocky pixels (texel centres)
 *   sharp     : sharp bilinear - crisp pixels, smoothed only on texel
 *               borders, clean at any scale (default)
 *   smooth    : plain bilinear
 *   scanlines : sharp + darker lines between DS pixel rows (CRT look)
 *   lcd       : sharp + faint grid between pixels (DS LCD look) */
static const char *k_fs =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_screen;\n"
    "uniform int u_mode;\n"
    "uniform float u_scale;\n"
    "const vec2 size = vec2(256.0, 192.0);\n"
    "vec2 sharp(vec2 texel) {\n"
    "    vec2 c = fract(texel) - 0.5;\n"
    "    float r = 0.5 - 0.5 / max(u_scale, 1.0);\n"
    "    vec2 f = (c - clamp(c, -r, r)) * max(u_scale, 1.0) + 0.5;\n"
    "    return (floor(texel) + f) / size;\n"
    "}\n"
    "void main() {\n"
    "    vec2 texel = v_uv * size;\n"
    "    vec3 col;\n"
    "    if (u_mode == 0) col = texture(u_screen, (floor(texel) + 0.5) / size).rgb;\n"
    "    else if (u_mode == 2) col = texture(u_screen, v_uv).rgb;\n"
    "    else col = texture(u_screen, sharp(texel)).rgb;\n"
    "    if (u_mode == 3 && u_scale >= 1.5) {\n"
    "        col *= (0.72 + 0.28 * sin(3.14159 * fract(texel.y))) * 1.12;\n"
    "    } else if (u_mode == 4 && u_scale >= 2.5) {\n"
    "        vec2 g = fract(texel);\n"
    "        float e = 1.0 / u_scale;\n"
    "        if (g.x < e || g.y < e) col *= 0.82;\n"
    "    }\n"
    "    o_color = vec4(min(col, vec3(1.0)), texture(u_screen, (floor(texel) + 0.5) / size).a);\n"
    "}\n";

/* One wide picture: a part of a screen, with round corners. */
static const char *k_piece_vs =
    "#version 330 core\n"
    "uniform vec4 u_from;\n"                   /* the part, in DS pixels: x, y, w, h */
    "uniform vec4 u_at;\n"                     /* where, -1..1: left, top, width, height */
    "uniform vec2 u_px;\n"                     /* size in the window */
    "out vec2 v_texel, v_px;\n"
    "void main() {\n"
    "    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    v_texel = u_from.xy + p * u_from.zw;\n"
    "    v_px = p * u_px;\n"
    "    gl_Position = vec4(u_at.x + p.x * u_at.z, u_at.y - p.y * u_at.w, 0.0, 1.0);\n"
    "}\n";

static const char *k_piece_fs =
    "#version 330 core\n"
    "in vec2 v_texel, v_px;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_screen;\n"
    "uniform vec4 u_from;\n"
    "uniform vec2 u_px, u_scale, u_size;\n"
    "uniform int u_mode;\n"                    /* 0 nearest, 1 sharp, 2 smooth, 5 a shadow, 6 a blurred picture */
    "uniform float u_round, u_alpha, u_soft;\n"
    "uniform vec3 u_colour;\n"
    "void main() {\n"
    "    vec2 h = u_px * 0.5, d = abs(v_px - h) - (h - u_round - u_soft);\n"
    "    float out_by = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - u_round;\n"
    "    float a = u_alpha * (u_soft > 0.0 ? 1.0 - smoothstep(0.0, u_soft, out_by) : clamp(0.5 - out_by, 0.0, 1.0));\n"
    "    if (u_mode == 5) { o_color = vec4(u_colour, a); return; }\n"
    "    if (u_mode == 7) { o_color = vec4(texture(u_screen, v_texel).rgb, a); return; }\n"
    "    if (u_mode == 6) {\n"
    "        vec3 sum = vec3(0.0);\n"
    "        for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++)\n"
    "            sum += textureLod(u_screen, v_texel + vec2(x, y) * u_scale, 3.0).rgb;\n"
    "        o_color = vec4(sum / 25.0 * u_alpha, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec2 to = u_from.xy + u_from.zw, t = clamp(v_texel, min(u_from.xy, to) + 0.5, max(u_from.xy, to) - 0.5);\n"   /* sw < 0: mirrored */
    "    if (u_mode == 0) t = floor(t) + 0.5;\n"
    "    else if (u_mode != 2) {\n"
    "        vec2 k = max(u_scale, vec2(1.0)), c = fract(t) - 0.5, r = 0.5 - 0.5 / k;\n"
    "        t = floor(t) + (c - clamp(c, -r, r)) * k + 0.5;\n"
    "    }\n"
    "    vec4 c = texture(u_screen, t / u_size);\n"
    "    o_color = vec4(c.rgb, c.a * a);\n"
    "}\n";

static GLuint s_piece_prog, s_behind, s_behind_fbo;   /* the last world seen, small: behind the menus */
#define BEHIND_W 512
#define BEHIND_H 288
static bool      s_behind_known;
static void    (*s_one_screen)(float width, PcPicture *out);
static PcPicture s_picture;
static float     s_wide = 256, s_unit = 1, s_left, s_above;   /* units, window pixels per unit, the picture's corner */
static int       s_held = -1;     /* the piece where the finger went down */
static int       s_held_zone;     /* on the canvas: where */
static GLuint    s_canvas_tex;
static GLuint    s_kept;          /* the last picture that was complete, as large as the window */
static int       s_kept_w, s_kept_h;

static int s_filter = PC_FILTER_SHARP;
static const char *const k_filter_names[PC_FILTER_COUNT] = { "nearest", "sharp", "smooth", "scanlines", "lcd" };

void pc_gfx_set_filter(int filter) {
    s_filter = filter >= 0 && filter < PC_FILTER_COUNT ? filter : PC_FILTER_SHARP;
}

int pc_gfx_filter(void) {
    return s_filter;
}

const char *pc_gfx_filter_name(int filter) {
    return filter >= 0 && filter < PC_FILTER_COUNT ? k_filter_names[filter] : "?";
}

float pc_gfx_picture_width(void) {
    return s_wide;
}

static bool load_gl(void) {
#define PC_GL_LOAD(type, name)                                                     \
    p_##name = (type)SDL_GL_GetProcAddress(#name);                                 \
    if (p_##name == NULL) {                                                        \
        pc_warn("OpenGL function %s missing", #name);                              \
        return false;                                                              \
    }
    PC_GL_FUNCS(PC_GL_LOAD)
#undef PC_GL_LOAD
    return true;
}

static GLuint compile(GLenum type, const char *src) {
    GLuint s = p_glCreateShader(type);
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    GLint ok = 0;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetShaderInfoLog(s, sizeof log, NULL, log);
        pc_warn("shader compile error: %s", log);
        p_glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link_program(const char *vertex, const char *fragment) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertex);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment);
    if (!vs || !fs) {
        return 0;
    }
    GLuint prog = p_glCreateProgram();
    p_glAttachShader(prog, vs);
    p_glAttachShader(prog, fs);
    p_glLinkProgram(prog);
    p_glDeleteShader(vs);
    p_glDeleteShader(fs);
    GLint ok = 0;
    p_glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetProgramInfoLog(prog, sizeof log, NULL, log);
        pc_warn("shader link error: %s", log);
        return 0;
    }
    return prog;
}

static bool create_pipeline(void) {
    s_prog = link_program(k_vs, k_fs);
    s_piece_prog = link_program(k_piece_vs, k_piece_fs);
    if (!s_prog || !s_piece_prog) {
        return false;
    }
    p_glUseProgram(s_piece_prog);
    p_glUniform1i(p_glGetUniformLocation(s_piece_prog, "u_screen"), 0);
    glGenTextures(1, &s_behind);
    glBindTexture(GL_TEXTURE_2D, s_behind);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, BEHIND_W, BEHIND_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    p_glGenFramebuffers(1, &s_behind_fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_behind_fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_behind, 0);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glUseProgram(s_prog);
    p_glUniform1i(p_glGetUniformLocation(s_prog, "u_screen"), 0);
    p_glGenVertexArrays(1, &s_vao);

    glGenTextures(3, s_tex);
    for (int i = 0; i < 3; i++) {
        glBindTexture(GL_TEXTURE_2D, s_tex[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, PC_SCREEN_W, PC_SCREEN_H, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, i < 2 ? s_fb[i] : NULL);
    }
    return true;
}

/*
 * Each layout places the two screens in a "content" area (in DS pixels),
 * which is then scaled into the window: uniformly (black bars, no
 * distortion) or, with stretch on, to fill the whole window.
 *   stacked      top above bottom, like the console     (256x384, 2:3)
 *   side by side                                         (512x192, 8:3)
 *   large top    top screen twice as large, touch screen at its right in the
 *                top corner, settings area below it      (768x384, 2:1)
 */
static void compute_layout(void) {
    const int W = PC_SCREEN_W, H = PC_SCREEN_H;
    int ww, wh;
    SDL_GetWindowSize(s_window, &ww, &wh);
    Rect c[3] = { { 0 } };
    int cw, ch;
    if (s_layout == PC_LAYOUT_ONE) {
        s_wide = wh > 0 ? (float)ww * H / (float)wh : W;
        const float least = pc_fullscreen_edition() ? WIDE_LEAST : W;   /* narrower: black above and below */
        s_wide = s_wide < least ? least : s_wide > R3D_LAYER_W ? R3D_LAYER_W : s_wide;
        s_unit = (float)ww / s_wide < (float)wh / H ? (float)ww / s_wide : (float)wh / H;
        s_left = ((float)ww - s_wide * s_unit) / 2;
        s_above = ((float)wh - H * s_unit) / 2;
        float h = 180 * s_unit, w = h * W / H;   /* the settings, when they are open */
        s_rect[0] = s_rect[1] = (Rect){ 0 };
        s_rect[2] = (Rect){ (int)(((float)ww - w) / 2), (int)(((float)wh - h) / 2), (int)w, (int)h };
        return;
    }
    r3d_set_side(0);
    switch (s_layout) {
    case PC_LAYOUT_SIDE_BY_SIDE:
        cw = 2 * W, ch = H;
        c[0] = (Rect){ 0, 0, W, H };
        c[1] = (Rect){ W, 0, W, H };
        break;
    case PC_LAYOUT_LARGE_TOP:
        cw = 3 * W, ch = 2 * H;
        c[0] = (Rect){ 0, 0, 2 * W, 2 * H };
        c[1] = (Rect){ 2 * W, 0, W, H };
        c[2] = (Rect){ 2 * W, H, W, H };
        break;
    default:
        cw = W, ch = 2 * H;
        c[0] = (Rect){ 0, 0, W, H };
        c[1] = (Rect){ 0, H, W, H };
        break;
    }
    double sx = (double)ww / cw, sy = (double)wh / ch;
    if (!s_stretch) {
        sx = sy = sx < sy ? sx : sy;
    }
    int ox = (ww - (int)(cw * sx)) / 2, oy = (wh - (int)(ch * sy)) / 2;
    for (int i = 0; i < 3; i++) {
        int x0 = (int)(c[i].x * sx), x1 = (int)((c[i].x + c[i].w) * sx);
        int y0 = (int)(c[i].y * sy), y1 = (int)((c[i].y + c[i].h) * sy);
        s_rect[i] = (Rect){ ox + x0, oy + y0, x1 - x0, y1 - y0 };
    }
}

/* Resizes a windowed window to the current layout's shape: the DS screens at
 * `scale` (large top: the touch screen at 3/4 of it, the top one at 1.5x),
 * shrunk to fit the desktop. */
void pc_gfx_fit_window(int scale) {
    if (s_window == NULL || (SDL_GetWindowFlags(s_window) & SDL_WINDOW_FULLSCREEN_DESKTOP)) {
        return;
    }
    if (scale < 1) {
        scale = 1;
    }
    int w, h;
    switch (s_layout) {
    case PC_LAYOUT_SIDE_BY_SIDE: w = 2 * PC_SCREEN_W * scale, h = PC_SCREEN_H * scale; break;
    case PC_LAYOUT_ONE:          w = 448 * scale, h = 252 * scale; break;   /* 16:9 */
    case PC_LAYOUT_LARGE_TOP:    w = 9 * PC_SCREEN_W * scale / 4, h = 3 * PC_SCREEN_H * scale / 2; break;
    default:                     w = PC_SCREEN_W * scale, h = 2 * PC_SCREEN_H * scale; break;
    }
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(s_window), &usable) == 0) {
        int maxw = usable.w * 9 / 10, maxh = usable.h * 9 / 10;   /* room for borders */
        if (w > maxw || h > maxh) {
            double k = (double)maxw / w < (double)maxh / h ? (double)maxw / w : (double)maxh / h;
            w = (int)(w * k), h = (int)(h * k);
        }
    }
    SDL_SetWindowSize(s_window, w, h);
    SDL_SetWindowPosition(s_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    compute_layout();
}

void pc_gfx_set_stretch(bool stretch) {
    s_stretch = stretch;
    if (s_window != NULL) {
        compute_layout();
    }
}

bool pc_gfx_stretch(void) {
    return s_stretch;
}

bool pc_gfx_init(const char *title, int scale) {
    /* Windows: without this, at a display scale of 125 % or more, it draws the game
     * smaller and then stretches it: everything is blurred. */
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        pc_warn("SDL video init failed: %s", SDL_GetError());
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);   /* needed by the 3D backend */

    if (scale < 1) {
        scale = 1;
    }
    /* Test hook (plateforme, mods/pkpc): PHG_HIDDEN_WINDOW=1 creates the
     * window hidden, so automated runs never show a window nor take focus.
     * The OpenGL context still works; PHG_DUMP_FRAMES reads the CPU
     * framebuffers, so captures are unchanged. */
    Uint32 window_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (getenv("PHG_HIDDEN_WINDOW") != NULL) {
        window_flags |= SDL_WINDOW_HIDDEN;
    }
    s_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                PC_SCREEN_W * scale, PC_SCREEN_H * 2 * scale, window_flags);
    if (s_window == NULL) {
        pc_warn("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }
    SDL_SetWindowMinimumSize(s_window, PC_SCREEN_W, PC_SCREEN_H);
    s_gl = SDL_GL_CreateContext(s_window);
    if (s_gl == NULL) {
        pc_warn("OpenGL 3.3 core context unavailable: %s", SDL_GetError());
        return false;
    }
    /* VSync off: pacing comes from pc_os_wait_vblank() at the DS rate
     * (59.83 Hz), which a 60/120/144 Hz monitor cannot match exactly. */
    SDL_GL_SetSwapInterval(0);
    if (!load_gl() || !create_pipeline()) {
        return false;
    }
    pc_log("gfx: %s / %s / %s", (const char *)glGetString(GL_VENDOR),
           (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
    compute_layout();
    if (!r3d_init()) {
        pc_warn("remastered graphics: not on this computer; the original ones are used");
    }
    return true;
}

void pc_gfx_shutdown(void) {
    if (s_gl != NULL) {
        r3d_shutdown();
        glDeleteTextures(3, s_tex);
        glDeleteTextures(1, &s_behind);
        p_glDeleteProgram(s_piece_prog);
        p_glDeleteVertexArrays(1, &s_vao);
        p_glDeleteProgram(s_prog);
        SDL_GL_DeleteContext(s_gl);
        s_gl = NULL;
    }
    if (s_window != NULL) {
        SDL_DestroyWindow(s_window);
        s_window = NULL;
    }
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

uint32_t *pc_gfx_framebuffer(PcScreen screen) {
    return s_fb[screen == PC_SCREEN_BOTTOM ? 1 : 0];
}

/* Test hook: PHG_DUMP_WINDOW=N saves the whole window (as presented, layout
 * and scaling included) to window.png at the N-th presented frame. */
static void dump_window(int dw, int dh) {
    static long s_at = -1, s_count;
    if (s_at == -1) {
        const char *e = getenv("PHG_DUMP_WINDOW");
        s_at = e != NULL ? strtol(e, NULL, 10) : 0;
    }
    if (s_at <= 0 || ++s_count != s_at) {
        return;
    }
    uint32_t *px = malloc((size_t)dw * dh * 4), *flip = malloc((size_t)dw * dh * 4);
    if (px != NULL && flip != NULL) {
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, dw, dh, GL_RGBA, GL_UNSIGNED_BYTE, px);
        for (int y = 0; y < dh; y++) {   /* GL rows are bottom-up */
            memcpy(flip + (size_t)y * dw, px + (size_t)(dh - 1 - y) * dw, (size_t)dw * 4);
        }
        if (pc_write_png("window.png", flip, dw, dh)) {
            pc_log("window dump: window.png (%dx%d)", dw, dh);
        }
    }
    free(px);
    free(flip);
}

/* A part of the texture that is bound, over what is there. x, y, w, h in units. */
static void draw_piece(const PcPiece *p, int mode, float soft, int dw, int dh, float ky) {
    float u = s_unit * ky, x = s_left * ky + p->x * u - soft, y = s_above * ky + p->y * u - soft;
    float w = p->w * u + 2 * soft, h = p->h * u + 2 * soft;
    p_glUniform1i(p_glGetUniformLocation(s_piece_prog, "u_mode"), mode);
    p_glUniform4f(p_glGetUniformLocation(s_piece_prog, "u_from"), p->sx, p->sy, p->sw, p->sh);
    p_glUniform4f(p_glGetUniformLocation(s_piece_prog, "u_at"), 2 * x / (float)dw - 1, 1 - 2 * y / (float)dh, 2 * w / (float)dw, 2 * h / (float)dh);
    p_glUniform2f(p_glGetUniformLocation(s_piece_prog, "u_px"), w, h);
    p_glUniform2f(p_glGetUniformLocation(s_piece_prog, "u_scale"), SDL_fabsf(p->w * u / p->sw), SDL_fabsf(p->h * u / p->sh));
    p_glUniform1f(p_glGetUniformLocation(s_piece_prog, "u_round"), p->round * u);
    p_glUniform1f(p_glGetUniformLocation(s_piece_prog, "u_soft"), soft);
    p_glUniform1f(p_glGetUniformLocation(s_piece_prog, "u_alpha"), p->alpha);
    float c[3] = { (float)(p->colour & 255) / 255, (float)(p->colour >> 8 & 255) / 255, (float)(p->colour >> 16 & 255) / 255 };
    p_glUniform3f(p_glGetUniformLocation(s_piece_prog, "u_colour"), c[0], c[1], c[2]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* The size of the texture that the next pieces are parts of. */
static void piece_size(float w, float h) {
    p_glUniform2f(p_glGetUniformLocation(s_piece_prog, "u_size"), w, h);
}

static void use_pieces(int dw, int dh) {
    glViewport(0, 0, dw, dh);
    p_glUseProgram(s_piece_prog);
    piece_size(PC_SCREEN_W, PC_SCREEN_H);
    p_glBindVertexArray(s_vao);
    p_glActiveTexture(GL_TEXTURE0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

/* The last world, blurred and dark, in the whole window. */
static void draw_behind(int dw, int dh, float light) {
    if (!s_behind_known || s_above >= 1) {   /* that stays black, as it is around the world */
        return;
    }
    glBindTexture(GL_TEXTURE_2D, s_behind);
    glDisable(GL_BLEND);
    p_glUniform1i(p_glGetUniformLocation(s_piece_prog, "u_mode"), 6);
    p_glUniform4f(p_glGetUniformLocation(s_piece_prog, "u_from"), 0, 1, 1, -1);
    p_glUniform4f(p_glGetUniformLocation(s_piece_prog, "u_at"), -1, 1, 2, 2);
    p_glUniform2f(p_glGetUniformLocation(s_piece_prog, "u_px"), (float)dw, (float)dh);
    p_glUniform2f(p_glGetUniformLocation(s_piece_prog, "u_scale"), 6.0f / BEHIND_W, 6.0f / BEHIND_H);
    p_glUniform1f(p_glGetUniformLocation(s_piece_prog, "u_round"), 0);
    p_glUniform1f(p_glGetUniformLocation(s_piece_prog, "u_soft"), 0);
    p_glUniform1f(p_glGetUniformLocation(s_piece_prog, "u_alpha"), light);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glEnable(GL_BLEND);
}

static void upload(int texture, const uint32_t *px) {
    glBindTexture(GL_TEXTURE_2D, s_tex[texture]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PC_SCREEN_W, PC_SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

/* The colour of a screen that has only one, as during a fade: 0 if not. */
static uint32_t one_colour(const uint32_t *px) {
    for (int i = 1; i < PC_SCREEN_W * PC_SCREEN_H; i += 7) {
        if (px[i] != px[0]) return 0;
    }
    return px[0] | 0xFF000000u;
}

void pc_gfx_set_one_screen(void (*choose)(float width, PcPicture *out)) {
    s_one_screen = choose;
}

bool pc_gfx_mouse_awake(void) {
    static int s_x = -1, s_y;
    static Uint32 s_when;
    int x, y;
    Uint32 now = SDL_GetTicks();
    if (SDL_GetMouseState(&x, &y) != 0 || (s_x >= 0 && (x != s_x || y != s_y))) {
        s_when = now;
    }
    s_x = x, s_y = y;
    return s_when != 0 && now - s_when < 3000;
}

static bool battle_or_field(void) {
    const PcSituation at = pc_situation();
    return at >= PC_AT_FIELD && at <= PC_AT_BATTLE_REPLAY;
}

static void present_one(int dw, int dh, float ky) {
    static uint32_t s_over[PC_SCREEN_W * PC_SCREEN_H];
    static int s_frame;
    const int mode = s_filter == PC_FILTER_NEAREST ? 0 : s_filter == PC_FILTER_SMOOTH ? 2 : 1;
    int remastered = r3d_screen();
    PcPicture *picture = &s_picture;
    compute_layout();
    if (s_one_screen != NULL) {
        s_one_screen(s_wide, picture);
    } else {
        *picture = (PcPicture){ .world = true };
    }
    pc_battle_world_frame(remastered == 0 && !r3d_faded() && pc_situation() < PC_AT_BATTLE_WATCH, !battle_or_field());
    bool alone = pc_battle_world_alone();
    if (alone) {       /* the camera is on its way into a battle or back */
        picture->count = 0;
        picture->world = true;
        picture->dim = 0;
        picture->kept = picture->good = false;
    }
    r3d_set_side_layers(picture->side_layers, picture->side_last);
    if (picture->world && picture->touch_world && remastered == 1) {
        remastered = 0;   /* the 3D picture of the touch screen is the world */
    }
    float side = (s_wide - PC_SCREEN_W) / 2;
    PcPiece all = { .sw = PC_SCREEN_W, .sh = PC_SCREEN_H, .x = side, .w = PC_SCREEN_W, .h = PC_SCREEN_H, .alpha = 1 };
    if (picture->world) {
        int x = (int)(s_left * ky + 0.5f), y = (int)(s_above * ky + 0.5f), w = dw - 2 * x, h = dh - 2 * y;
        r3d_set_side(side);
        glViewport(x, y, w, h);
        if (alone && r3d_draw_world(w, h)) {
            use_pieces(dw, dh);
        } else if (remastered == 0 && picture->beside > 0) {   /* its middle is further right: drawn wider, without its right end */
            const float by = side + picture->beside > R3D_SIDE ? R3D_SIDE - side : picture->beside;
            const int wider = (int)(2 * by * s_unit * ky + 0.5f), part[4] = { x, y, w, h };
            r3d_set_side(side + by);
            glDisable(GL_BLEND);
            glViewport(x, y, w + wider, h);
            r3d_draw_part(w + wider, h, s_filter, part);
            use_pieces(dw, dh);
        } else if (remastered == 0 || (remastered > 0 && picture->main_engine)) {
            glDisable(GL_BLEND);
            glViewport(x, y, w, h);
            r3d_draw(w, h, s_filter);
            use_pieces(dw, dh);
            if (++s_frame % 8 == 0 && !r3d_faded()) {
                p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_behind_fbo);
                p_glBlitFramebuffer(0, 0, dw, dh, 0, 0, BEHIND_W, BEHIND_H, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
                glBindTexture(GL_TEXTURE_2D, s_behind);
                p_glGenerateMipmap(GL_TEXTURE_2D);
                s_behind_known = true;
            }
        } else {
            /* a flat picture: itself, wider and dark, at the sides */
            upload(0, s_fb[0]);
            use_pieces(dw, dh);
            PcPiece wide = all;
            float cut = PC_SCREEN_H * (1 - PC_SCREEN_W / s_wide);
            wide.x = 0, wide.w = s_wide, wide.sy = cut / 2, wide.sh = PC_SCREEN_H - cut;
            if (picture->main_engine) {   /* its first and last column go on */
                wide = (PcPiece){ .sx = 0.5f, .sw = 0.01f, .sh = PC_SCREEN_H, .w = side + 1, .h = PC_SCREEN_H, .alpha = 1 };
                draw_piece(&wide, mode, 0, dw, dh, ky);
                wide.sx = PC_SCREEN_W - 0.5f, wide.x = side + PC_SCREEN_W - 1;
                draw_piece(&wide, mode, 0, dw, dh, ky);
            } else if (picture->side_layers & PC_WIDE_SPRITES) {   /* the way into a battle: it goes on mirrored */
                wide = (PcPiece){ .sx = side, .sw = -side - 1, .sh = PC_SCREEN_H, .w = side + 1, .h = PC_SCREEN_H, .alpha = 1 };
                draw_piece(&wide, mode, 0, dw, dh, ky);
                wide.sx = PC_SCREEN_W + 1, wide.x = side + PC_SCREEN_W - 1;
                draw_piece(&wide, mode, 0, dw, dh, ky);
            } else {
                draw_piece(&wide, 2, 0, dw, dh, ky);
            }
            if (one_colour(s_fb[0]) == 0 && !(picture->side_layers & PC_WIDE_SPRITES) && !picture->main_engine) {
                PcPiece dark = wide;
                dark.alpha = 0.8f;
                draw_piece(&dark, 5, 0, dw, dh, ky);
            }
            draw_piece(&all, mode, 0, dw, dh, ky);
        }
        if (picture->dim > 0) {
            PcPiece dark = { .sw = 1, .sh = 1, .w = s_wide, .h = PC_SCREEN_H, .alpha = picture->dim };
            draw_piece(&dark, 5, 0, dw, dh, ky);
        }
    } else {
        use_pieces(dw, dh);
        draw_behind(dw, dh, 1 - picture->dim);
        if (remastered != 0) {
            upload(0, s_fb[0]);
        }
    }
    if (picture->kept && s_kept_w == dw && s_kept_h == dh) {
        const float u = s_unit * ky;
        PcPiece again = { .sx = s_left * ky / (float)dw, .sy = 1 - s_above * ky / (float)dh, .sw = s_wide * u / (float)dw, .sh = -PC_SCREEN_H * u / (float)dh,
            .w = s_wide, .h = PC_SCREEN_H, .alpha = 1 };
        glBindTexture(GL_TEXTURE_2D, s_kept);
        draw_piece(&again, 7, 0, dw, dh, ky);
    }
    bool uploaded = false;
    for (int i = 0; i < picture->count; i++) {
        const PcPiece *p = &picture->piece[i];
        if (p->shadow) {
            PcPiece shade = *p;
            shade.y += 2;
            shade.colour = 0;
            shade.alpha *= 0.5f;
            draw_piece(&shade, 5, 5 * s_unit * ky, dw, dh, ky);
        }
        if (p->screen < 0) {
            draw_piece(p, 5, 0, dw, dh, ky);
            continue;
        }
        if (p->screen == PC_PIECE_CANVAS) {
            if (s_canvas_tex == 0) {
                glGenTextures(1, &s_canvas_tex);
                glBindTexture(GL_TEXTURE_2D, s_canvas_tex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, WIDE_W, WIDE_ROWS, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            }
            glBindTexture(GL_TEXTURE_2D, s_canvas_tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WIDE_W, WIDE_ROWS, GL_RGBA, GL_UNSIGNED_BYTE, wide_canvas());
            piece_size(WIDE_W, WIDE_ROWS);
            draw_piece(p, mode, 0, dw, dh, ky);
            piece_size(PC_SCREEN_W, PC_SCREEN_H);
            continue;
        }
        if (p->screen == 0 && picture->world) {   /* from the window, where it is already */
            static GLuint s_copy;
            float u = s_unit * ky;
            PcPiece copy = *p;
            if (s_copy == 0) {
                glGenTextures(1, &s_copy);
                glBindTexture(GL_TEXTURE_2D, s_copy);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            }
            glBindTexture(GL_TEXTURE_2D, s_copy);
            glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, (int)(s_left * ky + (side + p->sx) * u), dh - (int)(s_above * ky + (p->sy + p->sh) * u),
                             (int)(p->sw * u), (int)(p->sh * u), 0);
            copy.sx = 0, copy.sy = 1, copy.sw = 1, copy.sh = -1;
            draw_piece(&copy, 7, 0, dw, dh, ky);
            continue;
        }
        if (p->screen == remastered && !picture->world) {   /* all of it, of which the part is seen */
            float u = s_unit * ky, k = p->w * u / p->sw;
            int w = (int)(k * PC_SCREEN_W + 0.5f), h = (int)(k * PC_SCREEN_H + 0.5f);
            const int part[4] = { (int)(s_left * ky + p->x * u), dh - (int)(s_above * ky + p->y * u) - (int)(p->h * u + 0.5f), (int)(p->w * u + 0.5f), (int)(p->h * u + 0.5f) };
            r3d_set_side(0);
            glDisable(GL_BLEND);
            glViewport(part[0] - (int)(p->sx * k), part[1] + part[3] + (int)(p->sy * k) - h, w, h);
            r3d_draw_part(w, h, s_filter, part);
            use_pieces(dw, dh);
            continue;
        }
        if (p->screen == 1 && !uploaded) {
            upload(1, s_fb[1]);
            uploaded = true;
        }
        glBindTexture(GL_TEXTURE_2D, s_tex[p->screen]);
        draw_piece(p, mode, 0, dw, dh, ky);
    }
    if (picture->good && s_wide > PC_SCREEN_W) {
        if (s_kept == 0) {
            glGenTextures(1, &s_kept);
            glBindTexture(GL_TEXTURE_2D, s_kept);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        glBindTexture(GL_TEXTURE_2D, s_kept);
        if (s_kept_w != dw || s_kept_h != dh) {
            glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 0, 0, dw, dh, 0);
            s_kept_w = dw, s_kept_h = dh;
        } else {
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, dw, dh);
        }
    }
    if (mp_ui_update()) {
        memset(s_over, 0, sizeof s_over);
        mp_ui_draw_messages(s_over);
        upload(2, s_over);
        draw_piece(&all, mode, 0, dw, dh, ky);
    }
    if (ui_over_top()) {
        PcPiece dark = { .sw = 1, .sh = 1, .w = s_wide, .h = PC_SCREEN_H, .alpha = 0.6f };
        draw_piece(&dark, 5, 0, dw, dh, ky);
        ui_draw(s_over);
        upload(2, s_over);
        const Rect *r = &s_rect[2];
        PcPiece area = all;
        area.x = ((float)r->x - s_left) / s_unit, area.y = ((float)r->y - s_above) / s_unit;
        area.w = (float)r->w / s_unit, area.h = (float)r->h / s_unit, area.round = 3;
        draw_piece(&area, 1, 0, dw, dh, ky);
    }
    glDisable(GL_BLEND);
}

void pc_gfx_present(void) {
    int ww, wh, dw, dh;
    SDL_GetWindowSize(s_window, &ww, &wh);
    SDL_GL_GetDrawableSize(s_window, &dw, &dh);
    double kx = ww ? (double)dw / ww : 1.0, ky = wh ? (double)dh / wh : 1.0;

    glViewport(0, 0, dw, dh);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (s_layout == PC_LAYOUT_ONE) {
        (void)kx;
        present_one(dw, dh, (float)ky);
        dump_window(dw, dh);
        SDL_GL_SwapWindow(s_window);
        return;
    }

    p_glUseProgram(s_prog);
    p_glUniform1i(p_glGetUniformLocation(s_prog, "u_mode"), s_filter);
    p_glBindVertexArray(s_vao);
    p_glActiveTexture(GL_TEXTURE0);
    static uint32_t s_top[PC_SCREEN_W * PC_SCREEN_H];   /* top screen + multiplayer messages */
    static uint32_t s_area[PC_SCREEN_W * PC_SCREEN_H];
    const uint32_t *picture[3] = { s_fb[0], s_fb[1], s_area };
    bool messages = mp_ui_update();
    if (s_rect[2].w > 0 || ui_over_top()) {
        ui_draw(s_area);
        if (ui_over_top()) {
            picture[0] = s_area;
        }
    }
    int remastered = r3d_screen();
    if (picture[0] == s_area && remastered == 0) {
        remastered = -1;
    }
    if (messages) {
        if (remastered == 0) {
            memset(s_top, 0, sizeof s_top);   /* over the picture: clear around them */
        } else {
            memcpy(s_top, picture[0], sizeof s_top);
        }
        mp_ui_draw_messages(s_top);
        picture[0] = s_top;
    }
    for (int i = 0; i < 3; i++) {
        if (s_rect[i].w <= 0) {
            continue;
        }
        const Rect *r = &s_rect[i];
        int vx = (int)(r->x * kx), vw = (int)(r->w * kx);
        int vh = (int)(r->h * ky);
        int vy = dh - (int)((r->y + r->h) * ky);   /* GL origin = bottom-left */
        glViewport(vx, vy, vw, vh);
        if (i == remastered) {
            r3d_draw(vw, vh, s_filter);
            glViewport(vx, vy, vw, vh);
            p_glUseProgram(s_prog);
            p_glBindVertexArray(s_vao);
            p_glActiveTexture(GL_TEXTURE0);
            if (i != 0 || !messages) {
                continue;
            }
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        if (i == 2) {
            p_glUniform1i(p_glGetUniformLocation(s_prog, "u_mode"), PC_FILTER_SHARP);
        }
        glBindTexture(GL_TEXTURE_2D, s_tex[i]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PC_SCREEN_W, PC_SCREEN_H,
                        GL_RGBA, GL_UNSIGNED_BYTE, picture[i]);
        p_glUniform1f(p_glGetUniformLocation(s_prog, "u_scale"), (float)vh / PC_SCREEN_H);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisable(GL_BLEND);
    }
    dump_window(dw, dh);
    SDL_GL_SwapWindow(s_window);
}

void pc_gfx_set_layout(PcLayout layout) {
    s_layout = layout;
    compute_layout();
}

PcLayout pc_gfx_layout(void) {
    return s_layout;
}

void pc_gfx_toggle_fullscreen(void) {
    Uint32 flags = SDL_GetWindowFlags(s_window);
    SDL_SetWindowFullscreen(s_window, (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    compute_layout();
}

bool pc_gfx_fullscreen(void) {
    return (SDL_GetWindowFlags(s_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
}

void pc_gfx_set_title(const char *title) {
    SDL_SetWindowTitle(s_window, title);
}

void pc_gfx_on_resize(void) {
    compute_layout();
}

bool pc_gfx_window_to_touch(int wx, int wy, uint16_t *tx, uint16_t *ty) {
    if (s_layout == PC_LAYOUT_ONE) {
        float x = ((float)wx - s_left) / s_unit, y = ((float)wy - s_above) / s_unit;
        for (int i = s_picture.count - 1; i >= 0 && s_held < 0; i--) {
            const PcPiece *p = &s_picture.piece[i];
            if (x >= p->x && y >= p->y && x < p->x + p->w && y < p->y + p->h) {
                if (p->screen == PC_PIECE_CANVAS) {
                    s_held_zone = wide_zone_at(x, y);
                    if (s_held_zone < 0) {
                        continue;   /* it is clear there, or a picture */
                    }
                } else if (p->screen != 1) {
                    return false;
                }
                s_held = i;
            }
        }
        if (s_held >= 0 && s_held < s_picture.count && s_picture.piece[s_held].screen == PC_PIECE_CANVAS) {
            if (s_held_zone >= wide_zones()) {
                return false;       /* another menu came under the finger */
            }
            wide_zone_touch(s_held_zone, x, y, tx, ty);
            return true;
        }
        if (s_held < 0 || s_held >= s_picture.count || s_picture.piece[s_held].screen != 1) {
            return false;
        }
        const PcPiece *p = &s_picture.piece[s_held];
        float px = p->sx + (x - p->x) * p->sw / p->w, py = p->sy + (y - p->y) * p->sh / p->h;
        px = px < p->sx ? p->sx : px > p->sx + p->sw - 1 ? p->sx + p->sw - 1 : px;
        py = py < p->sy ? p->sy : py > p->sy + p->sh - 1 ? p->sy + p->sh - 1 : py;
        *tx = (uint16_t)px;
        *ty = (uint16_t)py;
        return true;
    }
    const Rect *r = &s_rect[1];
    if (r->w <= 0 || r->h <= 0 || wx < r->x || wy < r->y || wx >= r->x + r->w || wy >= r->y + r->h) {
        return false;
    }
    *tx = (uint16_t)((wx - r->x) * PC_SCREEN_W / r->w);
    *ty = (uint16_t)((wy - r->y) * PC_SCREEN_H / r->h);
    return true;
}

void pc_gfx_touch_end(void) {
    s_held = -1;
}

/* Settings area, in its own pixels. False (but still a position) outside. */
bool pc_gfx_window_to_ui(int wx, int wy, int *x, int *y) {
    const Rect *r = &s_rect[ui_over_top() && s_layout != PC_LAYOUT_ONE ? 0 : 2];
    if (r->w <= 0 || r->h <= 0) {
        *x = *y = 0;
        return false;
    }
    *x = (int)SDL_floor((double)(wx - r->x) * PC_SCREEN_W / r->w);
    *y = (int)SDL_floor((double)(wy - r->y) * PC_SCREEN_H / r->h);
    return *x >= 0 && *y >= 0 && *x < PC_SCREEN_W && *y < PC_SCREEN_H;
}
