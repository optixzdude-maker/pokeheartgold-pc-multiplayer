/* mp_ui.c - see mp_ui.h. */
#include "mp_ui.h"
#include "mp_client.h"
#include "platform_pc.h"
#include "ui_pc.h"

#include <stdio.h>
#include <string.h>

#define LINE       15
#define MAX_TOASTS 3
#define TOAST_MS   6000
#define TOAST_W    228   /* pixels of text in a line */

enum { F_NAME, F_ADDRESS, F_PASSWORD, F_COUNT };
static const char *const k_labels[F_COUNT] = { "YOUR NAME", "SERVER", "PASSWORD" };
static const size_t k_max[F_COUNT] = { 16, 120, 63 };   /* characters */

static char s_field[F_COUNT][128];
static bool s_fields_ready;
static int  s_focus = F_ADDRESS;
static bool s_typing;

static struct { char text[200]; uint64_t until; } s_toast[MAX_TOASTS];
static int s_toasts;

/* ------------------------------------------------------------- messages */

void pc_notice(const char *text, int ms) {
    if (s_toasts == MAX_TOASTS) {
        memmove(s_toast, s_toast + 1, sizeof s_toast[0] * --s_toasts);
    }
    snprintf(s_toast[s_toasts].text, sizeof s_toast[0].text, "%s", text);
    s_toast[s_toasts++].until = pc_os_ms() + (uint64_t)ms;
}

void pc_mp_toast(const char *text) {
    pc_log("mp: %s", text);
    pc_notice(text, TOAST_MS);
}

bool mp_ui_update(void) {
    MpEvent ev;
    while (mp_client_poll(&ev)) {
        char text[200];
        switch (ev.type) {
        case MP_EVENT_CONNECTED:
            snprintf(text, sizeof text, "Connected as %s", ev.text);
            pc_mp_toast(text);
            /* the ones who were already there */
            MpPlayer players[MP_CLIENT_PLAYERS];
            int me = mp_client_players(players);
            int n = 0;
            for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
                if (players[i].online && i != me) {
                    n += snprintf(text + n, sizeof text - (size_t)n, "%s%s", n == 0 ? "Already here: " : ", ",
                                  players[i].name);
                }
            }
            if (n > 0) {
                pc_mp_toast(text);
            }
            mp_ui_set_typing(false);
            break;
        case MP_EVENT_JOINED:
            snprintf(text, sizeof text, "Player joined: %s", ev.text);
            pc_mp_toast(text);
            break;
        case MP_EVENT_LEFT:
            snprintf(text, sizeof text, "Player left: %s", ev.text);
            pc_mp_toast(text);
            break;
        case MP_EVENT_DISCONNECTED:
            pc_mp_toast(ev.text);
            break;
        }
    }
    mp_client_check_field();
    uint64_t now = pc_os_ms();
    for (int i = s_toasts - 1; i >= 0; i--) {
        if (now >= s_toast[i].until) {
            memmove(s_toast + i, s_toast + i + 1, sizeof s_toast[0] * (size_t)(--s_toasts - i));
        }
    }
    return s_toasts > 0;
}

/* ----------------------------------------------------------- connection */

static void load_fields(void) {
    if (s_fields_ready) {
        return;
    }
    s_fields_ready = true;
    const PcConfig *cfg = pc_config();
    snprintf(s_field[F_NAME], sizeof s_field[0], "%s", cfg->mpName);
    snprintf(s_field[F_ADDRESS], sizeof s_field[0], "%s", cfg->mpAddress);
    snprintf(s_field[F_PASSWORD], sizeof s_field[0], "%s", cfg->mpPassword);
}

static void start_connection(void) {
    if (s_field[F_ADDRESS][0] == '\0' || s_field[F_PASSWORD][0] == '\0') {
        pc_mp_toast(s_field[F_ADDRESS][0] == '\0' ? "Type the server address first." : "Type the password first.");
        return;
    }
    if (!mp_client_connect(s_field[F_ADDRESS], s_field[F_PASSWORD], s_field[F_NAME])) {
        pc_mp_toast("The last connection is still closing. Try again in a moment.");
    }
}

void pc_mp_start(const char *address, const char *password, const char *name) {
    load_fields();
    const char *given[F_COUNT] = { name, address, password };
    for (int i = 0; i < F_COUNT; i++) {
        if (given[i] != NULL) {
            snprintf(s_field[i], k_max[i] + 1, "%s", given[i]);
        }
    }
    if (address != NULL) {
        start_connection();
    }
}

/* ----------------------------------------------------------- online tab */

#define FIELD(n) { 78, UI_TOP + (n) * UI_ROW + 3, 172, 20 }
static const UiRect k_fields[F_COUNT] = { FIELD(0), FIELD(1), FIELD(2) };
static const UiRect k_connect = { 152, 171, 98, 20 };

/* The keyboard types in the fields instead of playing. */
void mp_ui_set_typing(bool typing) {
    load_fields();
    if (typing && !s_typing) {
        SDL_StartTextInput();
    } else if (!typing && s_typing) {
        SDL_StopTextInput();
    }
    s_typing = typing;
}

bool mp_ui_typing(void) {
    return s_typing;
}

/* Connect, cancel or disconnect, whatever the button says. */
static void press_connect(void) {
    if (mp_client_state() != MP_OFFLINE) {
        mp_client_disconnect();
        return;
    }
    load_fields();
    start_connection();
    /* found again next time; not the password: that file is plain text */
    pc_config_set("multiplayer", "name", s_field[F_NAME]);
    pc_config_set("multiplayer", "address", s_field[F_ADDRESS]);
}

void mp_ui_click(int x, int y) {
    bool typing = false;
    if (ui_inside(&k_connect, x, y)) {
        press_connect();
    } else if (mp_client_state() == MP_OFFLINE) {
        for (int i = 0; i < F_COUNT; i++) {
            if (y >= k_fields[i].y && y < k_fields[i].y + k_fields[i].h) {
                s_focus = i;
                typing = true;
            }
        }
    }
    mp_ui_set_typing(typing);
}

static void type_text(const char *text) {
    char *f = s_field[s_focus];
    size_t n = strlen(f);
    for (; *text != '\0' && n < k_max[s_focus]; text++) {
        if (*text >= 0x20 && *text <= 0x7E) {
            f[n++] = *text;
        }
    }
    f[n] = '\0';
}

bool mp_ui_event(const SDL_Event *ev) {
    bool offline = mp_client_state() == MP_OFFLINE;
    if (ev->type == SDL_TEXTINPUT) {
        if (offline) {
            type_text(ev->text.text);
        }
        return true;
    }
    if (ev->type != SDL_KEYDOWN) {
        return false;
    }
    SDL_Keycode k = ev->key.keysym.sym;
    if (k >= SDLK_F1 && k <= SDLK_F12) {
        return false;   /* the hotkeys keep working */
    }
    switch (k) {
    case SDLK_ESCAPE:
        mp_ui_set_typing(false);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (ev->key.repeat) {
            break;
        }
        press_connect();
        break;
    case SDLK_TAB:
    case SDLK_DOWN:
        s_focus = (s_focus + 1) % F_COUNT;
        break;
    case SDLK_UP:
        s_focus = (s_focus + F_COUNT - 1) % F_COUNT;
        break;
    case SDLK_BACKSPACE:
        if (offline && s_field[s_focus][0] != '\0') {
            s_field[s_focus][strlen(s_field[s_focus]) - 1] = '\0';
        }
        break;
    case SDLK_v:
        if (offline && (ev->key.keysym.mod & (KMOD_CTRL | KMOD_GUI))) {
            char *clip = SDL_GetClipboardText();
            if (clip != NULL) {
                type_text(clip);
                SDL_free(clip);
            }
        }
        break;
    default:
        break;
    }
    return true;
}

/* ------------------------------------------------------------- messages */

/* Length of the next line of at most TOAST_W pixels, cut at a space. */
static size_t next_line(const char *s) {
    size_t n = strlen(s);
    while (n > 1 && ui_text_width(s, n) > TOAST_W) {
        n--;
    }
    if (s[n] == '\0') {
        return n;
    }
    size_t cut = n;
    while (cut > 0 && s[cut] != ' ') {
        cut--;
    }
    return cut > 0 ? cut : n;
}

/* Returns the y below the box. */
static int draw_toast(uint32_t *fb, int y, const char *text) {
    const char *line[8];
    size_t len[8];
    int lines = 0;
    int widest = 0;
    for (const char *s = text; *s != '\0' && lines < 8; lines++) {
        line[lines] = s;
        len[lines] = next_line(s);
        int w = ui_text_width(s, len[lines]);
        widest = w > widest ? w : widest;
        s += len[lines];
        while (*s == ' ') {
            s++;
        }
    }
    /* as the game's message box: dark edge, gold line, white inside */
    int h = lines * LINE + 10, w = widest + 18;
    ui_fill(fb, 5, y, w - 2, h, UI_PANEL);
    ui_fill(fb, 4, y + 1, w, h - 2, UI_PANEL);
    ui_fill(fb, 6, y + 2, w - 4, h - 4, UI_GOLD);
    ui_fill(fb, 7, y + 3, w - 6, h - 6, UI_PANEL);
    ui_fill(fb, 8, y + 4, w - 8, h - 8, UI_WHITE);
    for (int i = 0; i < lines; i++) {
        ui_print(fb, 13, y + 4 + i * LINE, line[i], len[i], UI_INK);
    }
    return y + h + 2;
}

void mp_ui_draw_tab(uint32_t *fb) {
    MpState state = mp_client_state();
    load_fields();
    if (state == MP_ONLINE) {
        MpPlayer players[MP_CLIENT_PLAYERS];
        int me = mp_client_players(players);
        int row = 0;
        for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
            if (players[i].online && row < 6) {
                int y = UI_TOP + row * UI_ROW;
                char text[40];
                snprintf(text, sizeof text, "PLAYER %d", row + 1);
                ui_row(fb, 3, y, 250, UI_ROW, row++, true);
                ui_print(fb, 12, y + 5, text, 99, UI_WHITE);
                snprintf(text, sizeof text, "%s%s", players[i].name, i == me ? " (you)" : "");
                ui_print(fb, 112, y + 5, text, 99, UI_WHITE);
            }
        }
        for (; row < 6; row++) {
            ui_row(fb, 3, UI_TOP + row * UI_ROW, 250, UI_ROW, row, true);
        }
    } else {
        for (int i = 0; i < F_COUNT; i++) {
            const UiRect *r = &k_fields[i];
            bool here = s_typing && i == s_focus && state == MP_OFFLINE;
            int y = UI_TOP + i * UI_ROW;
            char shown[130];
            snprintf(shown, sizeof shown, "%s", s_field[i]);
            if (i == F_PASSWORD) {
                memset(shown, '*', strlen(shown));
            }
            if (here) {
                strcat(shown, "_");   /* k_max leaves room */
            }
            const char *from = shown;   /* the end of a long text */
            while (ui_text_width(from, 200) > r->w - 12) {
                from++;
            }
            ui_row(fb, 3, y, 250, UI_ROW, i, false);
            ui_print(fb, 12, y + 5, k_labels[i], 99, UI_WHITE);
            ui_fill(fb, r->x + 1, r->y, r->w - 2, r->h, UI_LINE);
            ui_fill(fb, r->x, r->y + 1, r->w, r->h - 2, UI_LINE);
            ui_fill(fb, r->x + 2, r->y + 2, r->w - 4, r->h - 4, state == MP_OFFLINE ? UI_WHITE : UI_RGB(214, 222, 222));
            ui_print(fb, r->x + 6, r->y + 2, from, 200, UI_INK);
        }
        ui_row(fb, 3, UI_TOP + 3 * UI_ROW, 250, 3 * UI_ROW, 1, false);
        ui_print(fb, 12, 102, state == MP_CONNECTING ? "Connecting..."
                              : s_typing             ? "Enter: connect     Esc: stop typing"
                                                     : "Click a line to type in it.", 99, UI_WHITE);
        ui_print(fb, 12, 130, "Everyone needs this version:", 99, UI_WHITE);
        ui_print(fb, 12, 145, mp_client_version(), 38, UI_WHITE);
        for (int i = 0; i < F_COUNT; i++) {
            int y = UI_TOP + i * UI_ROW;
            if (s_typing ? i == s_focus : state == MP_OFFLINE && ui_hover(0, y, PC_SCREEN_W, UI_ROW)) {
                ui_red_frame(fb, 0, y - 2, PC_SCREEN_W, UI_ROW + 4);
            }
        }
    }
    ui_button(fb, &k_connect, state == MP_ONLINE ? "DISCONNECT" : state == MP_CONNECTING ? "CANCEL" : "CONNECT",
              UI_BUTTON_BLUE);
}

void mp_ui_draw_messages(uint32_t *fb) {
    int y = 4;
    for (int i = 0; i < s_toasts; i++) {
        y = draw_toast(fb, y, s_toast[i].text);
    }
}
