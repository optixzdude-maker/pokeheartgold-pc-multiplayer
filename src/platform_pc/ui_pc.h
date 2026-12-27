/* ui_pc.h - the settings area: below the touch screen with the large_top
 * layout, over the top screen (F6) with the others. Used with the mouse. */
#ifndef PHG_UI_PC_H
#define PHG_UI_PC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL.h>

/* The area is a picture of the size of a DS screen, in the same format. */

/* The looks of the game's options screen: its colours, its buttons, its font. */
#define UI_RGB(r, g, b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | 0xFF000000u)
#define UI_WHITE  UI_RGB(255, 255, 255)
#define UI_SHADOW UI_RGB(173, 189, 189)
#define UI_INK    UI_RGB(90, 90, 82)      /* text on white */
#define UI_PANEL  UI_RGB(66, 66, 66)
#define UI_STRIP  UI_RGB(115, 140, 156)
#define UI_LINE   UI_RGB(74, 99, 90)      /* around rows and buttons */
#define UI_GOLD   UI_RGB(247, 181, 57)
#define UI_RED    UI_RGB(255, 24, 41)
#define UI_TOP    24                      /* first row, below the tabs */
#define UI_ROW    24
#define UI_LABEL  104                     /* the darker part of a row ends here */

typedef struct { int x, y, w, h; } UiRect;
typedef enum { UI_BUTTON_GREY, UI_BUTTON_CHOSEN, UI_BUTTON_BLUE } UiButton;

bool ui_inside(const UiRect *r, int x, int y);
void ui_fill(uint32_t *fb, int x0, int y0, int w, int h, uint32_t c);
/* The game's font (16 pixels high, capitals in 3-12), at most n characters.
 * Returns the x after the text. */
int  ui_print(uint32_t *fb, int x, int y, const char *s, size_t n, uint32_t c);
int  ui_text_width(const char *s, size_t n);
/* One letter of the game's font (its own character code) in a picture of
 * width x height, or none (NULL). Returns how wide it is. */
int  ui_glyph(uint32_t *fb, int width, int height, int x, int y, uint16_t character, uint32_t ink, uint32_t shadow);
uint16_t ui_character(char c);
/* The n-th row; `split`: a darker part for the label at the left. */
void ui_row(uint32_t *fb, int x, int y, int w, int h, int n, bool split);
void ui_red_frame(uint32_t *fb, int x, int y, int w, int h);
void ui_button(uint32_t *fb, const UiRect *r, const char *label, UiButton style);
/* The mouse is over this part of the area. */
bool ui_hover(int x, int y, int w, int h);

/* True when the area used the event: the game must not see it. */
bool ui_event(const SDL_Event *ev);
/* F6: goes to the Online tab, ready to type; again: back to the game. */
void ui_toggle_online(void);
/* Esc: the area over the game, where it is not always shown. */
void ui_open(void);
/* The area must be drawn over the top screen (layouts without room for it). */
bool ui_over_top(void);
void ui_draw(uint32_t *fb);
/* The Controls tab waits for a key or a button: shortcuts must not act. */
bool ui_waiting_for_control(void);
/* Whether expansion.pak was found, for the Settings tab. */
void ui_set_pack(bool installed);
/* The functions of characters.h, for the Player tab (the tools have none). */
void ui_set_characters(bool (*exists)(int character), bool (*portrait)(int character, bool girl, int step, uint32_t out[32 * 32]));

#endif /* PHG_UI_PC_H */
