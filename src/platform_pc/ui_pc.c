/* ui_pc.c - see ui_pc.h. The Online tab is in mp/mp_ui.c. */
#include "ui_pc.h"
#include "battle_world.h"
#include "characters.h"
#include "mp/mp_font.h"
#include "mp/mp_ui.h"
#include "platform_pc.h"
#include "render3d.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TAB_SETTINGS, TAB_CONTROLS, TAB_ONLINE, TAB_PLAYER, TAB_COUNT };
static const char *const k_tabs[TAB_COUNT] = { "SETTINGS", "CONTROLS", "ONLINE", "PLAYER" };
#define TAB_H 21

static int  s_tab;
static bool s_open;         /* over the top screen */
static bool s_pressed;      /* the left button went down in the area */
static bool s_on_slider;
static int  s_mouse_x = -1, s_mouse_y = -1;   /* in the area, or -1 */

/* -------------------------------------------------------------- drawing */

bool ui_inside(const UiRect *r, int x, int y) {
    return x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h;
}

void ui_fill(uint32_t *fb, int x0, int y0, int w, int h, uint32_t c) {
    for (int y = y0 < 0 ? 0 : y0; y < y0 + h && y < PC_SCREEN_H; y++) {
        for (int x = x0 < 0 ? 0 : x0; x < x0 + w && x < PC_SCREEN_W; x++) {
            fb[y * PC_SCREEN_W + x] = c;
        }
    }
}

/* The font of the game's menus, member 0 of a/0/1/6: glyphs of 2x2 tiles with
 * 2 bits per pixel (1: ink, 2: shadow), then their widths. */
static const uint8_t *game_font(uint32_t *widths, uint32_t *count) {
    static uint8_t *s_font;
    static uint32_t s_size, s_header[3];
    static bool s_tried;
    if (!s_tried && pc_fs_root_count() > 0) {
        PcNarc narc;
        s_tried = true;
        if (pc_narc_open(&narc, "a/0/1/6")) {
            s_font = pc_narc_load_member(&narc, 0, &s_size);
            pc_narc_close(&narc);
        }
        if (s_font != NULL) {
            memcpy(s_header, s_font, s_size < sizeof s_header ? 0 : sizeof s_header);
            if (s_header[0] < 16 || s_size < s_header[0] || s_header[2] > (s_size - s_header[0]) / 65
                || s_header[1] > s_size - s_header[2]) {
                pc_os_free(s_font);
                s_font = NULL;
            }
        }
    }
    if (s_font == NULL) {
        return NULL;
    }
    *widths = s_header[1];
    *count = s_header[2];
    return s_font;
}

/* ASCII to the glyphs of the game (charmap.txt, less 1). */
static uint32_t glyph_of(char c) {
    static const char signs[] = " !?,./'\"()+-*#=&~:;@%$_";
    static const uint16_t codes[] = { 0x1DE, 0x1AB, 0x1AC, 0x1AD, 0x1AE, 0x1B1, 0x1B3, 0x1B4, 0x1B9, 0x1BA, 0x1BD, 0x1BE,
        0x1BF, 0x1C0, 0x1C1, 0x1C2, 0x1C3, 0x1C4, 0x1C5, 0x1D0, 0x1D2, 0x1A8, 0x1E9 };
    _Static_assert(sizeof signs - 1 == sizeof codes / sizeof codes[0], "one code per character");
    if (c >= 'A' && c <= 'Z') return 0x12A + (uint32_t)(c - 'A');
    if (c >= 'a' && c <= 'z') return 0x144 + (uint32_t)(c - 'a');
    if (c >= '0' && c <= '9') return 0x120 + (uint32_t)(c - '0');
    const char *p = c != '\0' ? strchr(signs, c) : NULL;
    return (p != NULL ? codes[p - signs] : 0x1AC) - 1u;
}

static void dot(uint32_t *fb, int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < PC_SCREEN_W && y < PC_SCREEN_H) {
        fb[y * PC_SCREEN_W + x] = c;
    }
}

/* Draws when fb is not NULL. Without the game's font, the one of the port. */
static int put_text(uint32_t *fb, int x, int y, const char *s, size_t n, uint32_t c) {
    uint32_t widths = 0, count = 0;
    const uint8_t *font = game_font(&widths, &count);
    for (size_t i = 0; i < n && s[i] != '\0'; i++) {
        uint32_t g = glyph_of(s[i]);
        if (font == NULL || g >= count) {
            const uint8_t *rows = k_mp_font[s[i] >= 0x20 && s[i] <= 0x7E ? s[i] - 0x20 : '?' - 0x20];
            for (int k = 0; fb != NULL && k < 64; k++) {
                if (rows[k / 8] >> k % 8 & 1) dot(fb, x + k % 8, y + 4 + k / 8, c);
            }
            x += 8;
            continue;
        }
        const uint8_t *tiles = font + 16 + g * 64;
        for (int k = 0; fb != NULL && k < 256; k++) {
            int px = k % 16, py = k / 16;
            const uint8_t *row = tiles + (py / 8 * 2 + px / 8) * 16 + py % 8 * 2;
            int v = (row[0] | row[1] << 8) >> (14 - px % 8 * 2) & 3;
            if (v == 1 || v == 2) dot(fb, x + px, y + py, v == 1 ? c : UI_SHADOW);
        }
        x += font[widths + g];
    }
    return x;
}

uint16_t ui_character(char c) {
    return (uint16_t)(glyph_of(c) + 1);
}

int ui_glyph(uint32_t *fb, int width, int height, int x, int y, uint16_t character, uint32_t ink, uint32_t shadow) {
    uint32_t widths = 0, count = 0;
    const uint8_t *font = game_font(&widths, &count);
    uint32_t g = character - 1u;
    if (font == NULL) {
        return 6;
    }
    if (g >= count) {
        g = glyph_of('?');
    }
    const uint8_t *tiles = font + 16 + g * 64;
    for (int k = 0; fb != NULL && k < 256; k++) {
        int px = k % 16, py = k / 16;
        const uint8_t *row = tiles + (py / 8 * 2 + px / 8) * 16 + py % 8 * 2;
        int v = (row[0] | row[1] << 8) >> (14 - px % 8 * 2) & 3;
        if ((v == 1 || v == 2) && x + px >= 0 && x + px < width && y + py >= 0 && y + py < height) {
            uint32_t *to = &fb[(y + py) * width + x + px];
            if (v == 1 || (*to != ink && shadow != 0)) {   /* letters may stand close */
                *to = v == 1 ? ink : shadow;
            }
        }
    }
    return font[widths + g];
}

int ui_print(uint32_t *fb, int x, int y, const char *s, size_t n, uint32_t c) {
    return put_text(fb, x, y, s, n, c);
}

int ui_text_width(const char *s, size_t n) {
    return put_text(NULL, 0, 0, s, n, 0);
}

bool ui_hover(int x, int y, int w, int h) {
    const UiRect r = { x, y, w, h };
    return ui_inside(&r, s_mouse_x, s_mouse_y);
}

void ui_red_frame(uint32_t *fb, int x, int y, int w, int h) {
    ui_fill(fb, x + 1, y, w - 2, 3, UI_RED);
    ui_fill(fb, x + 1, y + h - 3, w - 2, 3, UI_RED);
    ui_fill(fb, x, y + 1, 3, h - 2, UI_RED);
    ui_fill(fb, x + w - 3, y + 1, 3, h - 2, UI_RED);
}

void ui_row(uint32_t *fb, int x, int y, int w, int h, int n, bool split) {
    const uint32_t light = UI_RGB(74, 165, 239), middle = UI_RGB(57, 148, 214), dark = UI_RGB(49, 123, 181);
    ui_fill(fb, x, y, w, h, UI_LINE);
    ui_fill(fb, x + 1, y + 1, w - 2, h - 1, n % 2 == 0 ? (split ? light : middle) : (split ? middle : dark));
    if (split) {
        ui_fill(fb, x + 1, y + 1, UI_LABEL - x - 1, h - 1, n % 2 == 0 ? middle : dark);
        ui_fill(fb, UI_LABEL - 2, y + 1, 2, h - 1, n % 2 == 0 ? UI_RGB(66, 156, 231) : UI_RGB(57, 132, 198));
    }
}

void ui_button(uint32_t *fb, const UiRect *r, const char *label, UiButton style) {
    static const uint32_t k_shades[3][3] = {   /* upper half, middle, lower half */
        { UI_RGB(132, 173, 189), UI_RGB(115, 156, 165), UI_RGB(99, 132, 140) },
        { UI_WHITE, UI_WHITE, UI_WHITE },
        { UI_RGB(33, 123, 231), UI_RGB(24, 90, 214), UI_RGB(24, 66, 189) },
    };
    const uint32_t *shade = k_shades[style];
    uint32_t edge = style == UI_BUTTON_BLUE ? UI_RGB(57, 57, 57) : UI_LINE;
    int x = r->x, y = r->y, w = r->w, h = r->h, half = (h - 4) / 2;
    ui_fill(fb, x + 1, y, w - 2, h, edge);
    ui_fill(fb, x, y + 1, w, h - 2, edge);
    ui_fill(fb, x + 2, y + 2, w - 4, half - 1, shade[0]);
    ui_fill(fb, x + 2, y + 1 + half, w - 4, 2, shade[1]);
    ui_fill(fb, x + 2, y + 3 + half, w - 4, h - 5 - half, shade[2]);
    for (int i = 0; i < 4; i++) {   /* rounded inside too */
        dot(fb, i % 2 ? x + w - 3 : x + 2, i / 2 ? y + h - 3 : y + 2, style == UI_BUTTON_CHOSEN ? UI_SHADOW : shade[1]);
    }
    if (style == UI_BUTTON_CHOSEN) {   /* the arrow of the chosen button */
        int cy = y + h / 2;
        for (int i = 0; i < 6; i++) ui_fill(fb, x - 6 + i, cy - 7 + i, 1, 13 - 2 * i, UI_LINE);
        for (int i = 0; i < 5; i++) ui_fill(fb, x - 5 + i, cy - 5 + i, 1, 9 - 2 * i, UI_WHITE);
    } else if (ui_hover(x, y, w, h)) {
        ui_fill(fb, x + 2, y + 2, w - 4, 1, UI_WHITE);
    }
    ui_print(fb, x + (w - ui_text_width(label, 99) + 1) / 2, y + (h - 16) / 2, label, 99,
             style == UI_BUTTON_CHOSEN ? UI_INK : UI_WHITE);
}

/* ------------------------------------------------------------- settings */

enum { ROW_VOLUME, ROW_SPEED, ROW_EXP, ROW_AUTOSAVE, ROW_CALLS, ROW_WILD, ROW_GRAPHICS, ROW_LIVE, ROW_FULL, ROW_COUNT };
static const char *const k_rows[ROW_COUNT] = { "VOLUME", "DIALOGUE", "EXP. ALL", "AUTOSAVE", "TRAINER CALLS", "VISIBLE WILDS", "GRAPHICS", "LIVE BATTLES", "FULL SCREEN" };
#define ROW_H    16   /* nine of them */
#define ROW_Y(n) (UI_TOP + (n) * ROW_H + 1)
static const UiRect k_slider = { 113, ROW_Y(ROW_VOLUME) + 1, 106, 15 };
static const UiRect k_speed[3] = { { 112, ROW_Y(ROW_SPEED) + 1, 44, 15 }, { 162, ROW_Y(ROW_SPEED) + 1, 31, 15 },
                                   { 200, ROW_Y(ROW_SPEED) + 1, 51, 15 } };
static const char *const k_speed_names[3] = { "NORMAL", "FAST", "INSTANT" };
static const char *const k_speed_values[3] = { "original", "fast", "instant" };
/* ON and OFF of a row */
static const UiRect k_switch[2] = { { 112, 1, 38, 15 }, { 160, 1, 38, 15 } };
static const UiRect k_graphics[2] = { { 112, ROW_Y(ROW_GRAPHICS) + 1, 55, 15 }, { 173, ROW_Y(ROW_GRAPHICS) + 1, 77, 15 } };
static const char *const k_graphics_names[2] = { "ORIGINAL", "REMASTERED" };
static const char *const k_graphics_values[2] = { "original", "remastered" };

static bool on_switch(int row, int i, int x, int y) {
    return ui_inside(&k_switch[i], x, y - ROW_Y(row));
}

static void save_volume(int volume) {
    char text[8];
    snprintf(text, sizeof text, "%d", volume);
    pc_config_set("options", "volume", text);
}

static int s_volume = -1;   /* while dragging; the file is written at the end */

static void drag_volume(int x) {
    s_volume = (x - k_slider.x) * 100 / (k_slider.w - 1);
    s_volume = s_volume < 0 ? 0 : s_volume > 100 ? 100 : s_volume;
    pc_audio_set_volume(s_volume);
    pc_audio_set_muted(false);
}

static const UiRect k_quit = { 190, 171, 60, 20 };

static void click_settings(int x, int y) {
    if (ui_inside(&k_quit, x, y)) {
        SDL_Event quit = { .type = SDL_QUIT };
        SDL_PushEvent(&quit);
    }
    if (ui_inside(&k_slider, x, y)) {
        s_on_slider = true;
        drag_volume(x);
    }
    for (int i = 0; i < 3; i++) {
        if (ui_inside(&k_speed[i], x, y)) pc_config_set("options", "text_speed", k_speed_values[i]);
    }
    for (int i = 0; i < 2; i++) {
        if (ui_inside(&k_graphics[i], x, y)) pc_config_set("display", "graphics", k_graphics_values[i]);
        if (on_switch(ROW_EXP, i, x, y)) pc_config_set("options", "exp_all", i == 0 ? "1" : "0");
        if (on_switch(ROW_AUTOSAVE, i, x, y)) pc_config_set("options", "autosave", i == 0 ? "1" : "0");
        if (on_switch(ROW_CALLS, i, x, y)) pc_config_set("options", "trainer_calls", i == 0 ? "1" : "0");
        if (on_switch(ROW_WILD, i, x, y)) pc_config_set("options", "visible_encounters", i == 0 ? "1" : "0");
        if (on_switch(ROW_LIVE, i, x, y)) pc_config_set("display", "battles", i == 0 ? "world" : "classic");
        if (on_switch(ROW_FULL, i, x, y) && pc_gfx_fullscreen() != (i == 0)) {
            pc_gfx_toggle_fullscreen();
            pc_config_set("display", "fullscreen", i == 0 ? "1" : "0");
        }
    }
}

static bool s_pack;

void ui_set_pack(bool installed) {
    s_pack = installed;
}

static void draw_switch(uint32_t *fb, int row, bool on) {
    for (int i = 1; i >= 0; i--) {
        const UiRect r = { k_switch[i].x, ROW_Y(row) + k_switch[i].y, k_switch[i].w, k_switch[i].h };
        ui_button(fb, &r, i == 0 ? "ON" : "OFF", on == (i == 0) ? UI_BUTTON_CHOSEN : UI_BUTTON_GREY);
    }
}

static void draw_settings(uint32_t *fb) {
    const PcConfig *cfg = pc_config();
    char text[24];
    int volume = s_volume >= 0 ? s_volume : cfg->volume;
    for (int i = 0; i < ROW_COUNT; i++) {
        ui_row(fb, 3, ROW_Y(i), 250, ROW_H, i, true);
        ui_print(fb, 12, ROW_Y(i) + 1, k_rows[i], 99, UI_WHITE);
    }
    int knob = k_slider.x + volume * (k_slider.w - 1) / 100, y = k_slider.y;
    ui_fill(fb, k_slider.x - 2, y + 4, k_slider.w + 4, 8, UI_LINE);
    ui_fill(fb, k_slider.x, y + 6, k_slider.w, 4, UI_RGB(99, 132, 140));
    ui_fill(fb, k_slider.x, y + 6, knob - k_slider.x, 4, pc_audio_muted() ? UI_SHADOW : UI_WHITE);
    const UiRect grip = { knob - 5, y, 11, 15 };
    ui_button(fb, &grip, "", UI_BUTTON_GREY);
    if (pc_audio_muted()) {
        snprintf(text, sizeof text, "OFF");   /* by its shortcut; the slider turns it on again */
    } else {
        snprintf(text, sizeof text, "%d", volume);
    }
    ui_print(fb, 248 - ui_text_width(text, 99), ROW_Y(ROW_VOLUME) + 1, text, 99, UI_WHITE);
    for (int i = 0; i < 3; i++) {
        ui_button(fb, &k_speed[i], k_speed_names[i], cfg->textSpeed == i ? UI_BUTTON_CHOSEN : UI_BUTTON_GREY);
    }
    draw_switch(fb, ROW_EXP, cfg->expAll);
    draw_switch(fb, ROW_AUTOSAVE, cfg->autosave);
    draw_switch(fb, ROW_CALLS, cfg->trainerCalls);
    draw_switch(fb, ROW_WILD, cfg->visibleEncounters);
    draw_switch(fb, ROW_LIVE, pc_battle_world_wanted());
    draw_switch(fb, ROW_FULL, pc_gfx_fullscreen());
    for (int i = 0; i < 2; i++) {
        ui_button(fb, &k_graphics[i], k_graphics_names[i], r3d_on() == (i == 1) ? UI_BUTTON_CHOSEN : UI_BUTTON_GREY);
    }
    ui_print(fb, 8, 173, s_pack ? "Expansion pack: installed" : "New Pokemon: get-expansion", 99, UI_WHITE);
    ui_button(fb, &k_quit, "QUIT", UI_BUTTON_GREY);
    for (int i = 0; i < ROW_COUNT; i++) {
        if (ui_hover(0, ROW_Y(i), PC_SCREEN_W, ROW_H)) ui_red_frame(fb, 0, ROW_Y(i) - 2, PC_SCREEN_W, ROW_H + 4);
    }
}

/* ------------------------------------------------------------- controls */

/* The first key bound, short enough for the list. */
static void key_name(int32_t key, char *out, size_t n) {
    const char *name = key != 0 ? SDL_GetKeyName(key) : "-";
    static const char *const shorter[][2] = {
        { "Return", "Enter" }, { "Right Shift", "RShift" }, { "Left Shift", "LShift" }, { "Right Ctrl", "RCtrl" },
        { "Left Ctrl", "LCtrl" }, { "Escape", "Esc" }, { "Backspace", "Bksp" },
    };
    for (size_t i = 0; i < SDL_arraysize(shorter); i++) {
        if (strcmp(name, shorter[i][0]) == 0) name = shorter[i][1];
    }
    snprintf(out, n, "%.7s", name);
    for (; *out != '\0'; out++) {
        if (*out >= 'a' && *out <= 'z') *out -= 'a' - 'A';
    }
}

typedef struct { const char *label; bool hotkey; int index; } Control;
static const Control k_controls[2][12] = {
    { { "A", false, 0 }, { "B", false, 1 }, { "X", false, 10 }, { "Y", false, 11 }, { "L", false, 9 }, { "R", false, 8 },
      { "START", false, 3 }, { "SELECT", false, 2 }, { "UP", false, 6 }, { "DOWN", false, 7 }, { "LEFT", false, 5 },
      { "RIGHT", false, 4 } },
    { { "SPEED UP", true, PC_HOTKEY_FAST_FORWARD }, { "STAY FAST", true, PC_HOTKEY_FAST_FORWARD_TOGGLE },
      { "MUTE", true, PC_HOTKEY_MUTE }, { "ONLINE", true, PC_HOTKEY_MULTIPLAYER }, { "FILTER", true, PC_HOTKEY_FILTER },
      { "SWAP SCREENS", true, PC_HOTKEY_SWAP_SCREENS }, { "FULL SCREEN", true, PC_HOTKEY_FULLSCREEN },
      { "PICTURE", true, PC_HOTKEY_SCREENSHOT } },
};
static const int k_control_count[2] = { 12, 8 };
static const UiRect k_columns[2] = { { 3, UI_TOP, 122, 12 * 12 }, { 128, UI_TOP, 125, 8 * 12 } };
static const UiRect k_pages[2] = { { 8, 171, 72, 20 }, { 88, 171, 84, 20 } };
static const char *const k_page_names[2] = { "KEYBOARD", "CONTROLLER" };
static int s_page;   /* 1: the buttons of a gamepad */
static const UiRect k_reset = { 188, 171, 60, 20 };
static bool shown(void);
static const Control *s_waiting;   /* the next key pressed is for this one */
static bool s_refused;

static void click_controls(int x, int y) {
    const Control *was = s_waiting;
    s_waiting = NULL;
    s_refused = false;
    for (int i = 0; i < 2; i++) {
        if (ui_inside(&k_pages[i], x, y)) s_page = i;
    }
    for (int c = 0; c < 2; c++) {
        if (ui_inside(&k_columns[c], x, y)) {
            const Control *k = &k_controls[c][(y - k_columns[c].y) / 12];
            s_waiting = k != was ? k : NULL;
        }
    }
    if (ui_inside(&k_reset, x, y)) {
        pc_config_reset_controls();
    }
}

/* True when the event was the key waited for. */
static bool control_event(const SDL_Event *ev) {
    int pad = -1;
    switch (ev->type) {
    case SDL_KEYDOWN:
        if (ev->key.repeat) {
            return true;
        }
        if (s_page == 1) {   /* Esc: changed their mind, Delete: no button; other keys play on */
            if (ev->key.keysym.sym == SDLK_DELETE) pc_config_bind_pad(s_waiting->hotkey, s_waiting->index, -1);
            else if (ev->key.keysym.sym != SDLK_ESCAPE) return false;
            s_waiting = NULL;
            return true;
        }
        if (ev->key.keysym.sym != SDLK_ESCAPE && !pc_config_bind_key(s_waiting->hotkey, s_waiting->index, ev->key.keysym.sym)) {
            s_refused = true;
            return true;
        }
        s_waiting = NULL;
        return true;
    case SDL_CONTROLLERBUTTONDOWN:
        pad = ev->cbutton.button;
        break;
    case SDL_CONTROLLERAXISMOTION:
        if (ev->caxis.value > 16000 && ev->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) pad = PC_PAD_TRIGGER_LEFT;
        if (ev->caxis.value > 16000 && ev->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) pad = PC_PAD_TRIGGER_RIGHT;
        break;
    default:
        break;
    }
    if (pad < 0 || s_page != 1) {
        return false;
    }
    pc_config_bind_pad(s_waiting->hotkey, s_waiting->index, pad);
    pc_input_ignore_pads();   /* this press is not for the game */
    s_waiting = NULL;
    return true;
}

bool ui_waiting_for_control(void) {
    return s_waiting != NULL && shown() && s_tab == TAB_CONTROLS;
}

static const char *pad_button_name(int button) {
    static const char *const names[] = { "A", "B", "X", "Y", "BACK", "GUIDE", "START", "L3", "R3", "LB", "RB",
                                         "UP", "DOWN", "LEFT", "RIGHT" };
    return button == PC_PAD_TRIGGER_LEFT ? "LT" : button == PC_PAD_TRIGGER_RIGHT ? "RT"
         : button >= 0 && button < (int)SDL_arraysize(names) ? names[button] : button >= 0 ? "EXTRA" : "-";
}

static void draw_controls(uint32_t *fb) {
    const PcConfig *cfg = pc_config();
    char name[8];
    ui_row(fb, 128, UI_TOP, 125, 144, 0, false);   /* free part of the right column */
    for (int c = 0; c < 2; c++) {
        const UiRect *r = &k_columns[c];
        ui_row(fb, r->x, r->y, r->w, r->h, 0, false);
        for (int i = 0; i < k_control_count[c]; i += 2) {
            ui_fill(fb, r->x + 1, r->y + i * 12 + (i == 0), r->w - 2, 12 - (i == 0), UI_RGB(49, 123, 181));
        }
    }
    for (int c = 0; c < 2; c++) {   /* below the texts: the lines are narrow */
        const UiRect *r = &k_columns[c];
        for (int i = 0; i < k_control_count[c]; i++) {
            if (&k_controls[c][i] == s_waiting || (s_waiting == NULL && ui_hover(r->x, r->y + i * 12, r->w, 12))) {
                ui_red_frame(fb, r->x - 2, r->y + i * 12 - 3, r->w + 4, 18);
            }
        }
    }
    for (int c = 0; c < 2; c++) {
        const UiRect *r = &k_columns[c];
        for (int i = 0; i < k_control_count[c]; i++) {
            const Control *k = &k_controls[c][i];
            int y = r->y + i * 12 - 2;
            if (k == s_waiting) {
                snprintf(name, sizeof name, "?");
            } else if (s_page == 1) {
                snprintf(name, sizeof name, "%s", pad_button_name(k->hotkey ? cfg->padHotkeys[k->index][0] : cfg->pad[k->index][0]));
            } else {
                key_name(k->hotkey ? cfg->hotkeys[k->index][0] : cfg->keys[k->index][0], name, sizeof name);
            }
            ui_print(fb, r->x + 5, y, k->label, 99, UI_WHITE);
            ui_print(fb, r->x + r->w - 5 - ui_text_width(name, 99), y, name, 99, UI_WHITE);
        }
    }
    const char *line[3] = { "Click a line to", "change it.", "" };
    if (s_waiting != NULL) {
        line[0] = s_refused ? "That key is taken:" : s_page == 1 ? "Press a button" : "Press a key";
        line[1] = s_refused ? "press another one." : "(Esc: stop).";
        line[2] = s_page == 1 ? "(Delete: none)." : "";
    } else if (s_page == 1) {
        const char *pad = pc_input_pad_name();
        line[2] = pad != NULL ? pad : "NO CONTROLLER";
    }
    size_t n = strlen(line[2]);
    while (n > 0 && ui_text_width(line[2], n) > 114) n--;
    for (int i = 0; i < 3; i++) ui_print(fb, 134, 121 + i * 15, line[i], i == 2 ? n : 99, UI_WHITE);
    for (int i = 0; i < 2; i++) ui_button(fb, &k_pages[i], k_page_names[i], s_page == i ? UI_BUTTON_CHOSEN : UI_BUTTON_GREY);
    ui_button(fb, &k_reset, "RESET", UI_BUTTON_BLUE);
}

/* --------------------------------------------------------------- player */

#define CARD(n) { 5 + (n) * 62, UI_TOP + 26, 60, 92 }
static const UiRect k_cards[PC_CHARACTERS] = { CARD(0), CARD(1), CARD(2), CARD(3) };
static const char *const k_card_names[PC_CHARACTERS] = { "ORIGINAL", "RED", "LUCAS", "DAWN" };

static bool (*s_character_exists)(int);
static bool (*s_portrait)(int, bool, int, uint32_t *);

void ui_set_characters(bool (*exists)(int), bool (*portrait)(int, bool, int, uint32_t *)) {
    s_character_exists = exists;
    s_portrait = portrait;
}

static bool can_choose(int character) {
    return character == PC_CHARACTER_ORIGINAL || (s_character_exists != NULL && s_character_exists(character));
}

static void click_player(int x, int y) {
    for (int i = 0; i < PC_CHARACTERS; i++) {
        if (ui_inside(&k_cards[i], x, y) && can_choose(i)) {
            pc_config_set("options", "character", pc_character_name(i));
        }
    }
}

static void draw_portrait(uint32_t *fb, int x0, int y0, int scale, int character, bool girl, int step) {
    uint32_t picture[32 * 32];
    if (s_portrait == NULL || !s_portrait(character, girl, step, picture)) {
        return;
    }
    for (int y = 0; y < 32 * scale; y++) {
        for (int x = 0; x < 32 * scale; x++) {
            uint32_t c = picture[y / scale * 32 + x / scale];
            if (c != 0) {
                ui_fill(fb, x0 + x, y0 + y, 1, 1, c);
            }
        }
    }
}

static void draw_player(uint32_t *fb) {
    bool all = true;
    int current = can_choose(pc_config()->character) ? pc_config()->character : PC_CHARACTER_ORIGINAL;
    ui_row(fb, 3, UI_TOP, 250, UI_ROW, 0, false);
    ui_print(fb, 12, UI_TOP + 5, "Who do you want to be?", 99, UI_WHITE);
    for (int i = 0; i < PC_CHARACTERS; i++) {
        const UiRect *r = &k_cards[i];
        bool chosen = current == i, over = can_choose(i) && ui_hover(r->x, r->y, r->w, r->h);
        int step = chosen || over ? (int)(pc_os_ms() / 200 & 3) : 0;   /* walks */
        const UiRect name = { r->x, r->y + r->h - 20, r->w, 20 };
        ui_fill(fb, r->x, r->y, r->w, r->h, UI_LINE);
        ui_fill(fb, r->x + 2, r->y + 2, r->w - 4, r->h - 4, can_choose(i) ? UI_RGB(198, 222, 198) : UI_STRIP);
        if (i == PC_CHARACTER_ORIGINAL) {
            draw_portrait(fb, r->x - 1, r->y + 20, 1, i, false, step);
            draw_portrait(fb, r->x + 28, r->y + 20, 1, i, true, step);
        } else {
            draw_portrait(fb, r->x - 2, r->y + 3, 2, i, false, step);
        }
        ui_button(fb, &name, k_card_names[i], chosen ? UI_BUTTON_CHOSEN : UI_BUTTON_GREY);
        if (over) {
            ui_red_frame(fb, r->x - 2, r->y - 2, r->w + 4, r->h + 4);
        }
        all = all && can_choose(i);
    }
    ui_print(fb, 8, 173, all ? "Friends online see it too." : "Red, Lucas, Dawn: run get-characters", 99, UI_WHITE);
}

/* ----------------------------------------------------------------- area */

static bool shown(void) {
    return s_open || pc_gfx_layout() == PC_LAYOUT_LARGE_TOP;
}

bool ui_over_top(void) {
    return s_open && pc_gfx_layout() != PC_LAYOUT_LARGE_TOP;
}

void ui_toggle_online(void) {
    bool here = shown() && s_tab == TAB_ONLINE && (s_open || mp_ui_typing());
    s_open = !here && pc_gfx_layout() != PC_LAYOUT_LARGE_TOP;
    mp_ui_set_typing(!here);
    if (!here) {
        s_tab = TAB_ONLINE;
    }
}

void ui_open(void) {
    s_open = pc_gfx_layout() != PC_LAYOUT_LARGE_TOP;
}

static void press(int x, int y) {
    if (y < TAB_H) {
        s_waiting = NULL;
        s_tab = x * TAB_COUNT / PC_SCREEN_W;
        mp_ui_set_typing(false);
        return;
    }
    switch (s_tab) {
    case TAB_SETTINGS: click_settings(x, y); break;
    case TAB_CONTROLS: click_controls(x, y); break;
    case TAB_ONLINE:   mp_ui_click(x, y); break;
    case TAB_PLAYER:   click_player(x, y); break;
    default:           break;
    }
}

static void release(void) {
    s_pressed = false;
    if (s_on_slider) {
        s_on_slider = false;
        save_volume(s_volume);
        s_volume = -1;
    }
}

bool ui_event(const SDL_Event *ev) {
    int x, y;
    if (s_tab == TAB_ONLINE && mp_ui_typing() && shown() && mp_ui_event(ev)) {
        return true;
    }
    if (s_waiting != NULL && shown() && s_tab == TAB_CONTROLS && control_event(ev)) {
        return true;
    }
    switch (ev->type) {
    case SDL_KEYDOWN:
        if (ui_over_top() && ev->key.keysym.sym == SDLK_ESCAPE) {
            s_open = false;
            return true;
        }
        return false;
    case SDL_MOUSEBUTTONDOWN:
        if (ev->button.button != SDL_BUTTON_LEFT) {
            return false;
        }
        if (!shown() || !pc_gfx_window_to_ui(ev->button.x, ev->button.y, &x, &y)) {
            mp_ui_set_typing(false);   /* back to the game */
            s_waiting = NULL;
            if (ui_over_top() && pc_gfx_layout() == PC_LAYOUT_ONE) {
                s_open = false;   /* that click only closes the area */
                return true;
            }
            return false;
        }
        s_pressed = true;
        press(x, y);
        return true;
    case SDL_MOUSEMOTION:
        if (!shown() || !pc_gfx_window_to_ui(ev->motion.x, ev->motion.y, &s_mouse_x, &s_mouse_y)) {
            s_mouse_x = s_mouse_y = -1;
        }
        if (s_on_slider) {
            pc_gfx_window_to_ui(ev->motion.x, ev->motion.y, &x, &y);   /* also outside of the area */
            drag_volume(x);
        }
        return s_pressed;
    case SDL_MOUSEBUTTONUP:
        if (ev->button.button != SDL_BUTTON_LEFT || !s_pressed) {
            return false;
        }
        release();
        return true;
    default:
        return false;
    }
}

/* Test hook: PHG_TEST_UI=FRAME:X:Y[:X2],... clicks in the area at these
 * displayed frames, and drags to X2 when given. */
static void test_clicks(void) {
    static const char *s_next;
    static long s_frame;
    if (s_frame++ == 0) {
        s_next = getenv("PHG_TEST_UI");
    }
    while (s_next != NULL && *s_next != '\0') {
        long frame;
        int x, y, x2, n = sscanf(s_next, "%ld:%d:%d:%d", &frame, &x, &y, &x2);
        if (n < 3 || frame > s_frame) {
            break;
        }
        s_mouse_x = x, s_mouse_y = y;
        press(x, y);
        if (n == 4 && s_on_slider) {
            drag_volume(x2);
        }
        release();
        s_next = strchr(s_next, ',');
        if (s_next != NULL) {
            s_next++;
        }
    }
}

/* Test hook: PHG_DUMP_UI=N saves the area to ui.png at the N-th drawing. */
static void dump_area(const uint32_t *fb) {
    static long s_at = -1, s_count;
    if (s_at == -1) {
        const char *e = getenv("PHG_DUMP_UI");
        s_at = e != NULL ? strtol(e, NULL, 10) : 0;
    }
    if (s_at > 0 && ++s_count == s_at) {
        pc_write_png("ui.png", fb, PC_SCREEN_W, PC_SCREEN_H);
    }
}

void ui_draw(uint32_t *fb) {
    test_clicks();
    ui_fill(fb, 0, 0, PC_SCREEN_W, TAB_H, UI_RGB(231, 239, 239));
    ui_fill(fb, 0, TAB_H, PC_SCREEN_W, UI_TOP + 6 * UI_ROW + 3 - TAB_H, UI_PANEL);
    ui_fill(fb, 0, UI_TOP + 6 * UI_ROW + 3, PC_SCREEN_W, PC_SCREEN_H, UI_STRIP);
    for (int i = 0; i < TAB_COUNT; i++) {
        int x0 = (i * PC_SCREEN_W + TAB_COUNT - 1) / TAB_COUNT, x1 = ((i + 1) * PC_SCREEN_W + TAB_COUNT - 1) / TAB_COUNT;
        int y0 = i == s_tab ? 1 : 4;
        uint32_t c = i == s_tab ? UI_PANEL : ui_hover(x0, 0, x1 - x0, TAB_H) ? UI_RGB(132, 157, 173) : UI_STRIP;
        for (int k = 0; k < 4; k++) {   /* cut corner, as the title of the options screen */
            ui_fill(fb, x0 + (i > 0), y0 + k, x1 - x0 - 4 + k - (i > 0), 1, c);
        }
        ui_fill(fb, x0 + (i > 0), y0 + 4, x1 - x0 - 1 - (i > 0), TAB_H - y0 - 4 + (i == s_tab), c);
        ui_print(fb, x0 + (x1 - x0 - ui_text_width(k_tabs[i], 99)) / 2, i == s_tab ? 4 : 5, k_tabs[i], 99, UI_WHITE);
    }
    switch (s_tab) {
    case TAB_SETTINGS: draw_settings(fb); break;
    case TAB_CONTROLS: draw_controls(fb); break;
    case TAB_PLAYER:   draw_player(fb); break;
    default:           mp_ui_draw_tab(fb); break;
    }
    dump_area(fb);
}
