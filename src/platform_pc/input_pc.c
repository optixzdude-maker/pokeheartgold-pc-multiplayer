/*
 * input_pc.c - keyboard / gamepad -> DS buttons, mouse -> touch panel,
 * hotkeys. Bindings come from config.ini (config_pc.c).
 *
 * The game's own PAD_Read()/TP_* code paths run unchanged: the Nitro layer
 * publishes pc_input_buttons() into the virtual KEYINPUT / X-Y registers
 * once per frame.
 *
 * Default layout (same as most DS emulators):
 *   D-pad  arrows      A  X       B  Z       X  S       Y  A
 *   L      Q           R  W       Start Enter  Select Right Shift / Backspace
 *   Tab fast-forward (held), F8 fast-forward on/off, M mute, F12 screenshot,
 *   F6 Online tab, F7 picture filter, F9 swap screen layout, F10 close/open lid, F11 fullscreen, close the window to quit.
 * Gamepads use the Nintendo *positional* layout (east = A, south = B), with
 * the left stick pressed down for fast-forward on/off, the right one for the layout.
 */
#include "platform_pc.h"
#include "render3d.h"
#include "ui_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL.h>

#if defined(_WIN32)
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir((p), 0755)
#endif

#define MAX_PADS 4

static uint16_t s_kbd_buttons;
static uint16_t s_pad_buttons;
static PcTouch  s_touch;
static bool     s_mouse_down;
static bool     s_lid_closed;
static bool     s_ff_held, s_ff_pad_held, s_ff_toggled;
static SDL_GameController *s_pads[MAX_PADS];
static bool s_ignore_pads;
static uint32_t s_hotkeys_down[MAX_PADS];   /* bits: PC_HOTKEY_* held on each gamepad */

static uint16_t key_to_buttons(SDL_Keycode k) {
    const PcConfig *cfg = pc_config();
    uint16_t b = 0;
    for (int i = 0; i < PC_BUTTON_COUNT; i++) {
        for (int j = 0; j < PC_MAX_BINDINGS; j++) {
            if (cfg->keys[i][j] != 0 && cfg->keys[i][j] == (int32_t)k) {
                b |= (uint16_t)(1u << i);
            }
        }
    }
    return b;
}

static int key_to_hotkey(SDL_Keycode k) {
    const PcConfig *cfg = pc_config();
    for (int h = 0; h < PC_HOTKEY_COUNT; h++) {
        for (int j = 0; j < PC_MAX_BINDINGS; j++) {
            if (cfg->hotkeys[h][j] != 0 && cfg->hotkeys[h][j] == (int32_t)k) {
                return h;
            }
        }
    }
    return -1;
}

static void open_pad(int device_index) {
    if (!SDL_IsGameController(device_index)) {
        return;
    }
    for (int i = 0; i < MAX_PADS; i++) {
        if (s_pads[i] == NULL) {
            s_pads[i] = SDL_GameControllerOpen(device_index);
            if (s_pads[i] != NULL) {
                pc_log("gamepad connected: %s", SDL_GameControllerName(s_pads[i]));
            }
            return;
        }
    }
}

static void close_pad(SDL_JoystickID id) {
    for (int i = 0; i < MAX_PADS; i++) {
        if (s_pads[i] != NULL && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pads[i])) == id) {
            SDL_GameControllerClose(s_pads[i]);
            s_pads[i] = NULL;
        }
    }
}

/* Test hook: PHG_TEST_PAD=FRAME:BUTTON,... a virtual gamepad whose buttons
 * (SDL numbers, 100 and 101 the triggers) are pressed for 6 frames from these frames. */
static void test_pad(void) {
    static const char *s_script;
    static SDL_Joystick *s_joy;
    static long s_frame = -1;
    if (++s_frame == 0 && (s_script = getenv("PHG_TEST_PAD")) != NULL) {
        s_joy = SDL_JoystickOpen(SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0));
        SDL_JoystickSetVirtualAxis(s_joy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_JOYSTICK_AXIS_MIN);
        SDL_JoystickSetVirtualAxis(s_joy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, SDL_JOYSTICK_AXIS_MIN);
    }
    if (s_joy == NULL) {
        return;
    }
    for (const char *p = s_script; p != NULL; p = strchr(p, ',') != NULL ? strchr(p, ',') + 1 : NULL) {
        long at;
        int button;
        if (sscanf(p, "%ld:%d", &at, &button) == 2 && (s_frame == at || s_frame == at + 6)) {
            if (button >= PC_PAD_TRIGGER_LEFT) {
                SDL_JoystickSetVirtualAxis(s_joy, SDL_CONTROLLER_AXIS_TRIGGERLEFT + button - PC_PAD_TRIGGER_LEFT,
                                           s_frame == at ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
            } else {
                SDL_JoystickSetVirtualButton(s_joy, button, s_frame == at);
            }
        }
    }
}

static bool pad_down(SDL_GameController *gc, int button, int threshold) {
    if (button == PC_PAD_TRIGGER_LEFT || button == PC_PAD_TRIGGER_RIGHT) {
        return SDL_GameControllerGetAxis(gc, button == PC_PAD_TRIGGER_LEFT ? SDL_CONTROLLER_AXIS_TRIGGERLEFT
                                                                          : SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > threshold;
    }
    return button >= 0 && SDL_GameControllerGetButton(gc, (SDL_GameControllerButton)button) != 0;
}

/* Gamepad state is re-read every frame (handles hot-plug + analog stick).
 * Shortcuts, as bits: `pressed` since the last frame, and `held`. */
static uint16_t sample_pads(uint32_t *pressed, uint32_t *held) {
    const PcConfig *cfg = pc_config();
    const int dead = 16000;
    uint16_t b = 0;
    bool any = false;
    *pressed = *held = 0;
    for (int p = 0; p < MAX_PADS; p++) {
        SDL_GameController *gc = s_pads[p];
        uint32_t hotkeys = 0;
        if (gc == NULL) {
            s_hotkeys_down[p] = 0;
            continue;
        }
        for (int j = 0; j < PC_MAX_BINDINGS; j++) {
            for (int i = 0; i < PC_BUTTON_COUNT; i++) {
                if (pad_down(gc, cfg->pad[i][j], dead)) b |= (uint16_t)(1u << i);
            }
            for (int h = 0; h < PC_HOTKEY_COUNT; h++) {   /* a trigger must go well back up to count again */
                if (pad_down(gc, cfg->padHotkeys[h][j], s_hotkeys_down[p] >> h & 1 ? dead / 2 : dead)) hotkeys |= 1u << h;
            }
        }
        *pressed |= hotkeys & ~s_hotkeys_down[p];
        *held |= hotkeys;
        s_hotkeys_down[p] = hotkeys;
        for (int i = 0; s_ignore_pads && i < SDL_CONTROLLER_BUTTON_MAX; i++) {
            any |= pad_down(gc, i, dead);
        }
        any |= hotkeys != 0 || pad_down(gc, PC_PAD_TRIGGER_LEFT, dead) || pad_down(gc, PC_PAD_TRIGGER_RIGHT, dead);
        if (cfg->analogDpad) {
            int lx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
            int ly = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
            if (lx < -dead) b |= PC_PAD_LEFT;
            if (lx >  dead) b |= PC_PAD_RIGHT;
            if (ly < -dead) b |= PC_PAD_UP;
            if (ly >  dead) b |= PC_PAD_DOWN;
        }
    }
    s_ignore_pads = s_ignore_pads && (any || b != 0);
    if (s_ignore_pads || ui_waiting_for_control()) {
        *pressed = *held = 0;
    }
    return s_ignore_pads ? 0 : b;
}

const char *pc_input_pad_name(void) {
    for (int p = 0; p < MAX_PADS; p++) {
        if (s_pads[p] != NULL) {
            const char *name = SDL_GameControllerName(s_pads[p]);
            return name != NULL ? name : "Controller";
        }
    }
    return NULL;
}

void pc_input_ignore_pads(void) {
    s_ignore_pads = true;
}

static void update_touch(int wx, int wy) {
    uint16_t tx, ty;
    if (s_mouse_down && pc_gfx_window_to_touch(wx, wy, &tx, &ty)) {
        s_touch.touching = true;
        s_touch.x = tx;
        s_touch.y = ty;
    } else {
        s_touch.touching = false;
    }
}

static void next_layout(void) {
    if (pc_fullscreen_edition()) {
        pc_notice("This is the fullscreen edition: for the two screens, start the normal game.", 5000);
        return;
    }
    static const char *const names[PC_LAYOUT_COUNT] = { "stacked", "side_by_side", "large_top", "one" };
    PcLayout layout = (PcLayout)((pc_gfx_layout() + 1) % PC_LAYOUT_COUNT);
    pc_gfx_set_layout(layout);
    pc_config_set("display", "screens", names[layout]);
}

static void toggle_fullscreen(void) {
    pc_gfx_toggle_fullscreen();
    pc_config_set("display", "fullscreen", pc_gfx_fullscreen() ? "1" : "0");
}

static void apply_speed(void) {
    int ff = pc_config()->fastForwardSpeed;
    pc_os_set_speed((s_ff_held || s_ff_pad_held || s_ff_toggled) ? ff : 1);
}

/* Both screens, top above bottom, in screenshots/ next to the working dir. At
 * four times the DS size with the remastered graphics. */
static void take_screenshot(void) {
    int shown = r3d_screen(), k = shown >= 0 ? 4 : 1;
    int w = PC_SCREEN_W * k, h = PC_SCREEN_H * k;
    uint32_t *both = malloc((size_t)w * h * 2 * 4), *remastered = shown >= 0 ? r3d_picture(w, h) : NULL;
    if (both == NULL) {
        free(remastered);
        return;
    }
    for (int i = 0; i < 2; i++) {
        const uint32_t *fb = pc_gfx_framebuffer(i == 0 ? PC_SCREEN_TOP : PC_SCREEN_BOTTOM);
        if (i == shown && remastered != NULL) {
            memcpy(both + (size_t)w * h * i, remastered, (size_t)w * h * 4);
            continue;
        }
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) both[(size_t)w * (h * i + y) + x] = fb[y / k * PC_SCREEN_W + x / k];
        }
    }
    make_dir("screenshots");
    char name[96];
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    snprintf(name, sizeof name, "screenshots/hgss_%04d%02d%02d_%02d%02d%02d.png", tm->tm_year + 1900, tm->tm_mon + 1,
             tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
    if (pc_write_png(name, both, w, h * 2)) {
        pc_log("screenshot: %s", name);
    }
    free(remastered);
    free(both);
}

/* All but the one that is held down. False: close the game. */
static bool run_hotkey(int h) {
    switch (h) {
    case PC_HOTKEY_QUIT:          return false;
    case PC_HOTKEY_SWAP_SCREENS:  next_layout(); break;
    case PC_HOTKEY_LID:           s_lid_closed = !s_lid_closed; break;
    case PC_HOTKEY_FULLSCREEN:    toggle_fullscreen(); break;
    case PC_HOTKEY_FAST_FORWARD_TOGGLE:
        s_ff_toggled = !s_ff_toggled;
        apply_speed();
        pc_log("fast-forward %s", s_ff_toggled ? "on" : "off");
        break;
    case PC_HOTKEY_MUTE:
        pc_audio_set_muted(!pc_audio_muted());
        pc_log("sound %s", pc_audio_muted() ? "muted" : "on");
        break;
    case PC_HOTKEY_SCREENSHOT:    take_screenshot(); break;
    case PC_HOTKEY_FILTER:
        pc_gfx_set_filter((pc_gfx_filter() + 1) % PC_FILTER_COUNT);
        pc_log("filter: %s", pc_gfx_filter_name(pc_gfx_filter()));
        {   /* or one wonders why all is blurred */
            char text[64];
            snprintf(text, sizeof text, "Picture filter: %s%s", pc_gfx_filter_name(pc_gfx_filter()), pc_gfx_filter() == PC_FILTER_SMOOTH ? " (blurred)" : "");
            pc_notice(text, 3000);
        }
        break;
    case PC_HOTKEY_MULTIPLAYER:
        ui_toggle_online();
        s_kbd_buttons = 0;   /* the tab takes the keyboard */
        break;
    default:
        break;
    }
    return true;
}

bool pc_input_init(void) {
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        pc_warn("gamepad support unavailable: %s", SDL_GetError());
    }
    memset(s_pads, 0, sizeof s_pads);
    s_kbd_buttons = s_pad_buttons = 0;
    memset(&s_touch, 0, sizeof s_touch);
    pc_config_load();
    return true;
}

void pc_input_shutdown(void) {
    for (int i = 0; i < MAX_PADS; i++) {
        if (s_pads[i] != NULL) {
            SDL_GameControllerClose(s_pads[i]);
            s_pads[i] = NULL;
        }
    }
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

bool pc_input_poll(void) {
    SDL_Event ev;
    bool keep_running = true;
    while (SDL_PollEvent(&ev)) {
        if (ui_event(&ev)) {
            if (ev.type == SDL_MOUSEBUTTONDOWN) {
                s_kbd_buttons = 0;   /* a field may take the keyboard: no stuck keys */
            }
            continue;   /* for the settings area */
        }
        switch (ev.type) {
        case SDL_QUIT:
            keep_running = false;
            break;
        case SDL_KEYDOWN: {
            if (ev.key.repeat) {
                break;
            }
            int h = key_to_hotkey(ev.key.keysym.sym);
            if (h == PC_HOTKEY_FAST_FORWARD) {
                s_ff_held = true;
                apply_speed();
            } else if (h >= 0) {
                keep_running &= run_hotkey(h);
            } else if (ev.key.keysym.sym == SDLK_ESCAPE && key_to_buttons(SDLK_ESCAPE) == 0) {
                ui_open();
                s_kbd_buttons = 0;
            }
            s_kbd_buttons |= key_to_buttons(ev.key.keysym.sym);
            break;
        }
        case SDL_KEYUP:
            if (key_to_hotkey(ev.key.keysym.sym) == PC_HOTKEY_FAST_FORWARD) {
                s_ff_held = false;
                apply_speed();
            }
            s_kbd_buttons &= (uint16_t)~key_to_buttons(ev.key.keysym.sym);
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (ev.button.button == SDL_BUTTON_LEFT) {
                s_mouse_down = true;
                update_touch(ev.button.x, ev.button.y);
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if (ev.button.button == SDL_BUTTON_LEFT) {
                s_mouse_down = false;
                s_touch.touching = false;
                pc_gfx_touch_end();
            }
            break;
        case SDL_MOUSEMOTION:
            if (s_mouse_down) {
                update_touch(ev.motion.x, ev.motion.y);
            }
            break;
        case SDL_CONTROLLERDEVICEADDED:
            open_pad(ev.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            close_pad(ev.cdevice.which);
            break;
        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                pc_gfx_on_resize();
            } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                s_kbd_buttons = 0;   /* avoid stuck keys after alt-tab */
                if (s_ff_held) {
                    s_ff_held = false;
                    apply_speed();
                }
            }
            break;
        default:
            break;
        }
    }
    test_pad();
    uint32_t pressed, held;
    s_pad_buttons = sample_pads(&pressed, &held);
    for (int h = 0; h < PC_HOTKEY_COUNT; h++) {
        if (pressed >> h & 1) keep_running &= run_hotkey(h);
    }
    bool fast = held >> PC_HOTKEY_FAST_FORWARD & 1;
    if (fast != s_ff_pad_held) {
        s_ff_pad_held = fast;
        apply_speed();
    }
    return keep_running;
}

uint16_t pc_input_buttons(void) {
    uint16_t b = s_kbd_buttons | s_pad_buttons;
    /* The DS cannot report opposite directions at once; neither should we. */
    if ((b & (PC_PAD_LEFT | PC_PAD_RIGHT)) == (PC_PAD_LEFT | PC_PAD_RIGHT)) {
        b &= (uint16_t)~(PC_PAD_LEFT | PC_PAD_RIGHT);
    }
    if ((b & (PC_PAD_UP | PC_PAD_DOWN)) == (PC_PAD_UP | PC_PAD_DOWN)) {
        b &= (uint16_t)~(PC_PAD_UP | PC_PAD_DOWN);
    }
    return b;
}

static PcTouch s_test_touch;   /* scripted touch (tests), wins over the mouse */

void pc_input_set_test_touch(bool touching, uint16_t x, uint16_t y) {
    s_test_touch.touching = touching;
    s_test_touch.x = x;
    s_test_touch.y = y;
}

PcTouch pc_input_touch(void) {
    return s_test_touch.touching ? s_test_touch : s_touch;
}

bool pc_input_lid_closed(void) {
    /* Test hook: PHG_TEST_LID=FROM:TO closes the lid between V-Blanks FROM
     * and TO (pc_os_vblank_count, which keeps counting while asleep). */
    static long s_test_from = -1, s_test_to;
    if (s_test_from == -1) {
        const char *e = getenv("PHG_TEST_LID");
        s_test_from = -2;
        if (e != NULL && sscanf(e, "%ld:%ld", &s_test_from, &s_test_to) != 2) {
            s_test_from = -2;
        }
    }
    if (s_test_from >= 0) {
        uint64_t v = pc_os_vblank_count();
        if (v >= (uint64_t)s_test_from && v < (uint64_t)s_test_to) {
            return true;
        }
    }
    return s_lid_closed;
}
