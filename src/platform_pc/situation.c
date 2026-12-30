/* situation.c - what the game is showing on its two screens (situation.h). */
#include "situation.h"

#include <stdlib.h>

#include "platform_pc.h"

static const char *const k_names[PC_AT_COUNT] = {
    [PC_AT_OTHER] = "OTHER",
    [PC_AT_FIELD] = "FIELD",
    [PC_AT_FIELD_MENU] = "FIELD_MENU",
    [PC_AT_FIELD_TALK] = "FIELD_TALK",
    [PC_AT_FIELD_BUSY] = "FIELD_BUSY",
    [PC_AT_FIELD_CHOICE] = "FIELD_CHOICE",
    [PC_AT_FIELD_TOOL] = "FIELD_TOOL",
    [PC_AT_SHOP] = "SHOP",
    [PC_AT_SAVE] = "SAVE",
    [PC_AT_BATTLE_WATCH] = "BATTLE_WATCH",
    [PC_AT_BATTLE_COMMAND] = "BATTLE_COMMAND",
    [PC_AT_BATTLE_MOVES] = "BATTLE_MOVES",
    [PC_AT_BATTLE_TARGET] = "BATTLE_TARGET",
    [PC_AT_BATTLE_BAG] = "BATTLE_BAG",
    [PC_AT_BATTLE_PARTY] = "BATTLE_PARTY",
    [PC_AT_BATTLE_YESNO] = "BATTLE_YESNO",
    [PC_AT_BATTLE_REPLAY] = "BATTLE_REPLAY",
    [PC_AT_BAG] = "BAG",
    [PC_AT_PARTY] = "PARTY",
    [PC_AT_SUMMARY] = "SUMMARY",
    [PC_AT_POKEDEX] = "POKEDEX",
    [PC_AT_POKEGEAR] = "POKEGEAR",
    [PC_AT_FLY_MAP] = "FLY_MAP",
    [PC_AT_BOX] = "BOX",
    [PC_AT_TRAINER_CARD] = "TRAINER_CARD",
    [PC_AT_OPTIONS] = "OPTIONS",
    [PC_AT_NAMING] = "NAMING",
    [PC_AT_EVOLUTION] = "EVOLUTION",
    [PC_AT_HATCH] = "HATCH",
    [PC_AT_TRADE] = "TRADE",
    [PC_AT_TITLE] = "TITLE",
    [PC_AT_OAK] = "OAK",
    [PC_AT_STARTER] = "STARTER",
    [PC_AT_MAIL] = "MAIL",
    [PC_AT_RELEARNER] = "RELEARNER",
    [PC_AT_APRICORN] = "APRICORN",
    [PC_AT_ALBUM] = "ALBUM",
    [PC_AT_UNOWN] = "UNOWN",
    [PC_AT_VOLTORB_FLIP] = "VOLTORB_FLIP",
    [PC_AT_CUTSCENE] = "CUTSCENE",
};

/* The applications that run inside each other this frame, outermost first. */
#define MAX_DEPTH 8
static struct { int situation, page; } s_stack[MAX_DEPTH];
static int s_depth;

/* The last one that ran: PC_AT_FIELD and PC_AT_BATTLE_WATCH stand for the
 * whole field and the whole battle, the marks below say more. */
static int s_app = PC_AT_TITLE, s_app_page;

static struct { int menu, textbox, task, app, page; } s_field;
static struct { int situation, page, over, over_page; } s_battle = { PC_AT_BATTLE_WATCH, 0, 0, 0 };

static int s_palettes[2];     /* of the backgrounds of both engines: how far they are from their colours */

void pc_situation_frame(void) {
    s_depth = 0;   /* also after a soft reset, which leaves in the middle */
}

void pc_situation_run(int situation, int page, int starting) {
    if (situation == PC_AT_UNKNOWN) {
        int outer = s_depth > 0 && s_depth <= MAX_DEPTH ? s_stack[s_depth - 1].situation : PC_AT_TITLE;
        if (outer == PC_AT_HOLD || outer == PC_AT_FIELD) {
            situation = PC_AT_OTHER;
        } else {       /* a part of the one around it; the first of all are the start-up screens */
            situation = outer;
            page = s_depth > 0 && s_depth <= MAX_DEPTH ? s_stack[s_depth - 1].page : 0;
        }
    }
    if (s_depth < MAX_DEPTH) {
        s_stack[s_depth].situation = situation;
        s_stack[s_depth].page = page;
    }
    s_depth++;
    if (situation == PC_AT_HOLD) {
        return;
    }
    if (starting && situation == PC_AT_FIELD) {
        s_field.menu = s_field.textbox = s_field.page = 0;
        s_field.task = 1;
    }
    if (starting && situation == PC_AT_BATTLE_WATCH) {
        s_battle.situation = PC_AT_BATTLE_WATCH;
        s_battle.page = s_battle.over = s_battle.over_page = 0;
    }
    if (starting && s_app != situation) {
        s_palettes[0] = s_palettes[1] = 0;   /* of the one before, which may go on later */
    }
    s_app = situation;
    s_app_page = page;
}

void pc_situation_ran(void) {
    if (s_depth > 0) {
        s_depth--;
    }
}

void pc_situation_page_now(int page) {
    s_app_page = page;
}

void pc_situation_show(PcSituation situation) {
    s_app = situation;
    s_app_page = 0;
}

bool pc_situation_textbox(void) {
    return s_field.textbox != 0;
}

void pc_situation_field(int menu, int textbox, int task) {
    s_field.menu = menu;
    s_field.textbox = textbox;
    s_field.task = task;
}

void pc_situation_field_app(int bottomScreenAppId) {
    if (bottomScreenAppId != s_field.app) {
        s_field.app = bottomScreenAppId;
        s_field.page = 0;
    }
}

void pc_situation_field_page(int page) {
    s_field.page = page;
}

void pc_situation_battle(PcSituation situation, int page) {
    s_battle.situation = situation;
    s_battle.page = page;
}

void pc_situation_battle_over(PcSituation situation, int page) {
    s_battle.over = situation;
    s_battle.over_page = page;
}

static PcSituation at_field(int *page) {
    switch (s_field.app) {   /* enum BottomScreenAppId */
    case 1:
        return PC_AT_SAVE;
    case 2:
        *page = s_field.page;
        return PC_AT_SHOP;
    case 3:
        if (s_field.page != 0) {
            *page = s_field.page;
            return PC_AT_FIELD_CHOICE;
        }
        *page = 1;
        break;
    case 4:
        if (s_field.menu || s_field.textbox) {
            break;
        }
        *page = 1;
        return PC_AT_FIELD_TOOL;
    case 5:
        *page = 2;
        return PC_AT_FIELD_TOOL;
    case 6:
    case 7:
    case 8:
        *page = 3;
        return PC_AT_FIELD_TOOL;
    case 100:
        *page = 4;
        return PC_AT_FIELD_TOOL;
    }
    return s_field.textbox ? PC_AT_FIELD_TALK
         : s_field.menu    ? PC_AT_FIELD_MENU
         : s_field.task    ? PC_AT_FIELD_BUSY
                           : PC_AT_FIELD;
}

static PcSituation now(int *page) {
    *page = 0;
    if (s_app == PC_AT_FIELD) {
        return at_field(page);
    }
    if (s_app == PC_AT_BATTLE_WATCH) {
        *page = s_battle.over ? s_battle.over_page : s_battle.page;
        return (PcSituation)(s_battle.over ? s_battle.over : s_battle.situation);
    }
    *page = s_app_page;
    return (PcSituation)s_app;
}

void pc_situation_palettes(int buffer, unsigned palettes, int by, unsigned rgb) {
    int many = 0;
    for (int i = 0; i < 16; i++) {
        many += palettes >> i & 1;
    }
    if (buffer < 0) {
        s_palettes[0] = s_palettes[1] = 0;
    } else if (buffer < 2 && many >= 12) {   /* fewer: something blinks */
        s_palettes[buffer] = rgb == 0 ? -by : rgb == 0x7FFF ? by : 0;
    }
}

int pc_situation_palettes_faded(int engine) {
    return s_palettes[engine & 1];
}

const char *pc_situation_name(PcSituation situation) {
    return (unsigned)situation < PC_AT_COUNT ? k_names[situation] : "?";
}

PcSituation pc_situation(void) {
    int page;
    return now(&page);
}

int pc_situation_page(void) {
    int page;
    now(&page);
    return page;
}

/* PHG_TEST_SITUATION: called for each frame the game shows. */
void pc_situation_log(unsigned frame) {
    static int on = -1, last = -1;
    int page, s;
    if (on < 0) {
        on = getenv("PHG_TEST_SITUATION") != NULL;
    }
    if (on && (s = now(&page)) * 100 + page != last) {
        last = s * 100 + page;
        pc_log("situation: frame %u %s %d", frame, k_names[s], page);
    }
}
