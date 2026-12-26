/*
 * characters.c - see characters.h.
 *
 * Every pose of the player (walking, cycling, fishing...) is a model file of
 * the ROM holding small pictures, all of 32 x 32, always in the same order.
 * Ours are copies of Ethan's files with other pictures and colours, made when
 * the game asks for them. So everything that moves them works as it is.
 */
#include "characters.h"

#include "global.h"

#include "constants/global_fieldmap.h"
#include "constants/mmodel.h"
#include "constants/sprites.h"
#include "constants/trainer_class.h"

#include "field/map_object_render.h"

#include "battle/battle_system.h"
#include "communication_player_state.h"
#include "constants/battle.h"
#include "field_system.h"
#include "filesystem.h"
#include "map_object.h"
#include "player_avatar.h"
#include "player_data.h"

#include "mp/mp_client.h"
#include "mp/mp_link.h"
#include "platform_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIRST_SPRITE  0x2800   /* + 16 for each character + pose; SPRITE_CAMERA_FOCUS is 0x2000 */
#define TILE          32
#define FRAME_BYTES   (TILE * TILE / 2)
#define RED_BACKPIC   17       /* after those of the ROM */
#define BACK_FRAMES   8
#define BACK_SIZE     80

/* The files, each a row or a column of pictures. */
enum { F_WALK, F_RUN, F_BIKE, F_SURF, F_BALL, F_WATER, F_FISH, F_PHONE, F_SAVE, F_HEAL, F_BACK, FILES };
static const char *const k_files[FILES] = { "walk", "run", "bike", "surf", "ball", "water", "fish", "phone", "save", "heal", "back" };
/* pictures in each: from Platinum, as many as the game's; Red's were drawn for another game */
static const u8 k_count[2][FILES] = {
    { 32, 0, 24, 4, 4, 7, 16, 12, 2, 12, 0 },
    { 9, 9, 9, 3, 4, 6, 12, 0, 0, 0, 5 },
};

enum { P_WALK, P_BIKE, P_SURF, P_BALL, P_WATER, P_FISH, P_PHONE, P_SAVE, P_HEAL, P_LADDER, P_SHAKE, P_SPORT, POSES };
static const struct { u16 boy, girl, model; u8 frames; } k_poses[POSES] = {
    [P_WALK] = { SPRITE_HERO, SPRITE_HEROINE, MMODEL_HERO, 32 },
    [P_BIKE] = { SPRITE_CYCLEHERO, SPRITE_CYCLEHEROINE, MMODEL_CYCLEHERO, 24 },
    [P_SURF] = { SPRITE_SWIMHERO, SPRITE_SWIMHEROINE, MMODEL_SWIMHERO, 4 },
    [P_BALL] = { SPRITE_SPHERO, SPRITE_SPHEROINE, MMODEL_SPHERO, 4 },
    [P_WATER] = { SPRITE_WATERHERO, SPRITE_WATERHEROINE, MMODEL_WATERHERO, 7 },
    [P_FISH] = { SPRITE_FISHINGHERO, SPRITE_FISH_HEROINE, MMODEL_FISHINGHERO, 16 },
    [P_PHONE] = { SPRITE_POKEHERO, SPRITE_POKEHEROINE, MMODEL_POKEHERO, 12 },
    [P_SAVE] = { SPRITE_SAVEHERO, SPRITE_SAVEHEROINE, MMODEL_SAVEHERO, 2 },
    [P_HEAL] = { SPRITE_BANZAIHERO, SPRITE_BANZAIHEROINE, MMODEL_BANZAIHERO, 12 },
    [P_LADDER] = { SPRITE_LADDERHERO, SPRITE_LADDERHEROINE, MMODEL_LADDERHERO, 6 },
    [P_SHAKE] = { SPRITE_SHAKEHERO, SPRITE_SHAKEHEROINE, MMODEL_SHAKEHERO, 8 },
    [P_SPORT] = { SPRITE_PKTHHERO, SPRITE_PKTHHEROINE, MMODEL_PKTHHERO, 32 },
};

typedef struct {
    u8 *pixels;      /* colour numbers, one picture below the other */
    int size;        /* of a picture, 32 or 64 */
    u16 colours[16];
} Sheet;

/* One picture: file, number in it, and what to change. */
typedef struct {
    u8 file, index;
    BOOL flip, lower;   /* seen from the other side; crouching a little */
    int dx, dy;
} Frame;

static Sheet s_sheet[PC_CHARACTERS][FILES];
static bool s_exists[PC_CHARACTERS];
static struct { u8 *data; u32 size; } s_made[PC_CHARACTERS][POSES], s_back[5];

/* ---------------------------------------------------------- the pictures */

static bool LoadSheet(int character, int file) {
    Sheet *s = &s_sheet[character][file];
    char path[1200];
    int w, h, size = file == F_BACK ? 64 : TILE, count = k_count[character == PC_CHARACTER_RED][file];
    u32 rgb[256];
    snprintf(path, sizeof path, "%s/characters/%s/%s.png", pc_install_base_dir(), pc_character_name(character), k_files[file]);
    u8 *in = pc_read_png(path, &w, &h, rgb);
    if (in == NULL) {
        return false;
    }
    bool row = w > h, fits = row ? h == size && w >= size * count : w == size && h >= size * count;
    for (int i = 0; i < w * h && fits; i++) {
        fits = in[i] < 16;
    }
    s->pixels = fits ? malloc((size_t)(size * size * count)) : NULL;
    if (s->pixels == NULL) {
        pc_warn("characters: %s is not the picture expected", path);
        free(in);
        return false;
    }
    for (int k = 0; k < count; k++) {
        for (int y = 0; y < size; y++) {
            memcpy(s->pixels + (k * size + y) * size, in + (row ? y * w + k * size : (k * size + y) * w), (size_t)size);
        }
    }
    for (int i = 0; i < 16; i++) {
        s->colours[i] = (u16)((rgb[i] & 0xFF) >> 3 | (rgb[i] >> 8 & 0xFF) >> 3 << 5 | (rgb[i] >> 16 & 0xFF) >> 3 << 10);
    }
    s->size = size;
    free(in);
    return true;
}

void pc_characters_load(void) {
    for (int c = PC_CHARACTER_RED; c < PC_CHARACTERS; c++) {
        s_exists[c] = true;
        for (int f = 0; f < FILES && s_exists[c]; f++) {
            s_exists[c] = k_count[c == PC_CHARACTER_RED][f] == 0 || LoadSheet(c, f);
        }
        if (s_exists[c]) {
            pc_log("characters: %s", pc_character_name(c));
        }
    }
}

bool pc_character_exists(int character) {
    return character > PC_CHARACTER_ORIGINAL && character < PC_CHARACTERS && s_exists[character];
}

int pc_character(void) {
    int c = pc_config()->character;
    return pc_character_exists(c) ? c : PC_CHARACTER_ORIGINAL;
}

/* Red's pictures come as down, up, left, then two steps of each. */
enum { DOWN, UP, LEFT };

static Frame RedStep(int file, int dir, int step) {   /* step: 0 and 2 stand */
    Frame f = { (u8)file, (u8)(step & 1 ? 3 + 2 * dir + (step >> 1) : dir) };
    f.dx = dir == LEFT ? 0 : -1;
    f.dy = file == F_BIKE ? -1 : 0;
    return f;
}

/* up, down, left, right as the game orders them */
static Frame RedFacing(int file, int way, int step) {
    static const u8 dirs[4] = { UP, DOWN, LEFT, LEFT };
    Frame f = RedStep(file, dirs[way], step);
    f.flip = way == 3;
    return f;
}

static Frame RedFrame(int pose, int n) {
    Frame f = { 0 };
    switch (pose) {
    case P_BIKE:
        if (n < 16) {
            return RedFacing(F_BIKE, n / 4, n % 4);
        }
        if (n < 20) {   /* the front wheel goes up */
            f = RedFacing(F_BIKE, n < 18 ? 2 : 3, 0);
            f.dy -= n & 1;
            return f;
        }
        return RedFacing(F_BIKE, n - 20, 0);
    case P_SURF:
        f = RedFacing(F_SURF, n, 0);
        f.dy = n == 1 ? 3 : n >= 2 ? 1 : 0;
        return f;
    case P_BALL:
        return (Frame) { F_BALL, (u8)n, FALSE, FALSE, -1, 0 };
    case P_WATER:
        return (Frame) { F_WATER, (u8)(2 + ((n & 1) || n == 6)), FALSE, FALSE, -1, 0 };
    case P_FISH: {
        static const u8 first[4] = { 4, 8, 0, 0 };
        return (Frame) { F_FISH, (u8)(first[n / 4] + n % 4), n >= 12, FALSE, n < 4 ? -1 : 0, 0 };
    }
    case P_PHONE:
        if (n / 3 != 1) {
            return RedFacing(F_WALK, n / 3, 0);
        }
        return (Frame) { F_BALL, (u8)(n > 3), FALSE, FALSE, -1, 0 };
    case P_SAVE:
        return (Frame) { F_BALL, (u8)n, FALSE, FALSE, -1, 0 };
    case P_HEAL:
        return RedFacing(F_WALK, n < 2 || n == 9 || n == 10 ? 3 : 0, 0);
    default:   /* walking, then running */
        return RedFacing(n < 16 ? F_WALK : F_RUN, n % 16 / 4, n % 4);
    }
}

static Frame FrameOf(int character, int pose, int n) {
    Frame f;
    BOOL lower = FALSE;
    if (pose == P_SPORT) {
        pose = P_WALK;
    } else if (pose == P_LADDER) {
        static const u8 steps[6] = { 1, 0, 3, 5, 4, 7 };
        pose = P_WALK;
        n = steps[n];
    } else if (pose == P_SHAKE) {
        lower = n & 1;
        pose = P_WALK;
        n = n / 2 * 4;
    }
    if (character == PC_CHARACTER_RED) {
        f = RedFrame(pose, n);
    } else {
        static const u8 files[] = { F_WALK, F_BIKE, F_SURF, F_BALL, F_WATER, F_FISH, F_PHONE, F_SAVE, F_HEAL };
        f = (Frame) { files[pose], (u8)n };
    }
    f.lower = lower;
    return f;
}

static int PixelOf(const Sheet *s, const Frame *f, int x, int y) {
    x -= f->dx;
    y -= f->dy;
    if (f->lower && y < 21) {
        y--;   /* the head comes down, the feet stay */
    }
    if (x < 0 || y < 0 || x >= TILE || y >= TILE) {
        return 0;
    }
    return s->pixels[(f->index * TILE + y) * TILE + (f->flip ? TILE - 1 - x : x)];
}

/* -------------------------------------------------------- the model files */

static u16 Get16(const u8 *p) {
    return (u16)(p[0] | p[1] << 8);
}

static u32 Get32(const u8 *p) {
    return Get16(p) | (u32)Get16(p + 2) << 16;
}

static u8 *ReadRom(int narcId, int member, u32 *size) {
    *size = GetNarcMemberSizeByIdPair(narcId, member);
    u8 *data = malloc(*size);
    if (data != NULL) {
        ReadWholeNarcMemberByIdPair(data, narcId, member);
    }
    return data;
}

/* The pictures and the colours in a texture file (NSBTX) of 32 x 32 pictures. */
typedef struct {
    u8 *start, *names, *info, *texels, *colours;
    int count;
} Textures;

static Textures OpenTextures(u8 *file) {
    Textures t;
    t.start = file + Get32(file + 16);
    u8 *dict = t.start + Get16(t.start + 0x0E), *data = dict + Get16(dict + 6), *palettes = t.start + Get16(t.start + 0x34);
    t.count = dict[1];
    t.info = data + 4;
    t.names = data + Get16(data + 2);
    t.texels = t.start + Get32(t.start + 0x14);
    t.colours = t.start + Get32(t.start + 0x38) + Get16(palettes + Get16(palettes + 6) + 4) * 8;
    return t;
}

/* Its number is in the name: "hero.12". */
static int NumberOf(const Textures *t, int i) {
    char name[17] = { 0 };
    memcpy(name, t->names + 16 * i, 16);
    const char *dot = strchr(name, '.');
    return dot != NULL ? atoi(dot + 1) - 1 : -1;
}

static u8 *TexelsOf(const Textures *t, int i) {
    return t->texels + Get16(t->info + 8 * i) * 8;
}

static void MakeModel(int character, int pose) {
    u32 size;
    u8 *file = ReadRom(NARC_data_mmodel_mmodel, k_poses[pose].model, &size);
    if (file == NULL) {
        return;
    }
    Textures t = OpenTextures(file);
    for (int i = 0; i < t.count; i++) {
        int n = NumberOf(&t, i);
        u8 *to = TexelsOf(&t, i);
        if (n < 0 || n >= k_poses[pose].frames || to + FRAME_BYTES > file + size) {
            continue;
        }
        Frame f = FrameOf(character, pose, n);
        const Sheet *s = &s_sheet[character][f.file];
        for (int k = 0; k < TILE * TILE; k += 2) {
            to[k / 2] = (u8)(PixelOf(s, &f, k % TILE, k / TILE) | PixelOf(s, &f, k % TILE + 1, k / TILE) << 4);
        }
        memcpy(t.colours, s->colours, sizeof s->colours);   /* those of one character are the same in all files */
    }
    s_made[character][pose].data = file;
    s_made[character][pose].size = size;
}

/* ------------------------------------------------------ Red's back picture */

static int BackPixel(int frame, int x, int y) {
    static const u8 frames[BACK_FRAMES] = { 0, 1, 2, 3, 3, 4, 4, 4 };
    const Sheet *s = &s_sheet[PC_CHARACTER_RED][F_BACK];
    x -= (BACK_SIZE - s->size) / 2;
    y -= BACK_SIZE - s->size;
    return x < 0 || y < 0 || x >= s->size ? 0 : s->pixels[(frames[frame] * s->size + y) * s->size + x];
}

/* Tiles, colours, cells, animation, and the first frame as a plain picture:
 * the five files of a back picture, from those of Lucas. */
static void MakeBack(int part) {
    static const struct { u8 x, y, w, h; } parts[] = { { 0, 0, 64, 64 }, { 64, 0, 16, 32 }, { 64, 32, 16, 32 }, { 0, 64, 32, 16 }, { 32, 64, 32, 16 }, { 64, 64, 16, 16 } };
    u32 size;
    u8 *file = ReadRom(NARC_a_0_0_6, TRAINER_BACKPIC_LUCAS_PT * 5 + part, &size), *to = file + 48;
    if (file == NULL) {
        return;
    }
    if (part == 0 && size >= 48 + BACK_FRAMES * BACK_SIZE * BACK_SIZE / 2) {
        for (int frame = 0; frame < BACK_FRAMES; frame++) {
            for (unsigned p = 0; p < sizeof parts / sizeof parts[0]; p++) {
                for (int tile = 0; tile < parts[p].w * parts[p].h / 64; tile++) {
                    int x = parts[p].x + tile % (parts[p].w / 8) * 8, y = parts[p].y + tile / (parts[p].w / 8) * 8;
                    for (int k = 0; k < 64; k += 2) {
                        *to++ = (u8)(BackPixel(frame, x + k % 8, y + k / 8) | BackPixel(frame, x + k % 8 + 1, y + k / 8) << 4);
                    }
                }
            }
        }
    } else if (part == 1) {
        memcpy(file + 40, s_sheet[PC_CHARACTER_RED][F_BACK].colours, 32);
    } else if (part == 4 && size >= 48 + BACK_SIZE * BACK_SIZE) {   /* two frames side by side, enciphered as the pictures of the Pokemon */
        u32 seed = 0;
        for (int i = 0; i < BACK_SIZE * BACK_SIZE / 2; i++) {
            int x = i * 4 % (2 * BACK_SIZE), y = i * 4 / (2 * BACK_SIZE);
            u16 v = 0;
            for (int k = 0; k < 4; k++) {
                v |= BackPixel(0, (x + k) % BACK_SIZE, y) << (4 * k);
            }
            v ^= (u16)seed;
            seed = seed * 1103515245 + 24691;
            *to++ = (u8)v;
            *to++ = (u8)(v >> 8);
        }
    }
    s_back[part].data = file;
    s_back[part].size = size;
}

const void *pc_character_member(int narcId, int32_t member, uint32_t *size) {
    if (narcId == NARC_data_mmodel_mmodel && member >= FIRST_SPRITE) {
        int c = (member - FIRST_SPRITE) / 16, pose = (member - FIRST_SPRITE) % 16;
        if (!pc_character_exists(c) || pose >= POSES) {
            return NULL;
        }
        if (s_made[c][pose].data == NULL) {
            MakeModel(c, pose);
        }
        if (size != NULL) {
            *size = s_made[c][pose].size;
        }
        return s_made[c][pose].data;
    }
    if (narcId == NARC_a_0_0_6 && member >= RED_BACKPIC * 5 && member < RED_BACKPIC * 5 + 5 && pc_character_exists(PC_CHARACTER_RED)) {
        int part = member - RED_BACKPIC * 5;
        if (s_back[part].data == NULL) {
            MakeBack(part);
        }
        if (size != NULL) {
            *size = s_back[part].size;
        }
        return s_back[part].data;
    }
    return NULL;
}

/* --------------------------------------------------------------- numbers */

uint32_t pc_character_sprite(int character, uint32_t sprite) {
    if (!pc_character_exists(character)) {
        return sprite;
    }
    for (int p = 0; p < POSES; p++) {
        if (sprite == k_poses[p].boy || sprite == k_poses[p].girl) {
            return FIRST_SPRITE + (uint32_t)(character * 16 + p);
        }
    }
    return sprite;   /* Team Rocket's uniform: a disguise hides who is in it */
}

int pc_character_of_sprite(uint32_t sprite) {
    if (sprite < FIRST_SPRITE + 16 || sprite >= FIRST_SPRITE + 16 * PC_CHARACTERS || (sprite - FIRST_SPRITE) % 16 >= POSES) {
        return PC_CHARACTER_ORIGINAL;
    }
    return (int)(sprite - FIRST_SPRITE) / 16;
}

uint32_t pc_character_base_sprite(uint32_t sprite) {
    return pc_character_of_sprite(sprite) != PC_CHARACTER_ORIGINAL ? k_poses[(sprite - FIRST_SPRITE) % 16].boy : sprite;
}

int pc_character_model(uint32_t sprite) {
    return pc_character_exists(pc_character_of_sprite(sprite)) ? (int)sprite : k_poses[(sprite - FIRST_SPRITE) % 16].model;
}

int pc_character_class(int character, int trainerClass) {
    static const u8 classes[PC_CHARACTERS] = { 0, TRAINERCLASS_PKMN_TRAINER_RED, TRAINERCLASS_PKMN_TRAINER_LUCAS_PT, TRAINERCLASS_PKMN_TRAINER_DAWN_PT };
    if (!pc_character_exists(character) || (trainerClass != TRAINERCLASS_PKMN_TRAINER_ETHAN && trainerClass != TRAINERCLASS_PKMN_TRAINER_LYRA)) {
        return trainerClass;
    }
    return classes[character];
}

int pc_character_backpic(int trainerClass) {
    return trainerClass == TRAINERCLASS_PKMN_TRAINER_RED && pc_character_exists(PC_CHARACTER_RED) ? RED_BACKPIC : -1;
}

bool pc_character_portrait(int character, bool girl, int step, uint32_t out[32 * 32]) {
    static struct { u32 pixels[4][TILE * TILE]; bool ready; } s_original[2];
    step &= 3;
    if (character == PC_CHARACTER_ORIGINAL) {
        if (!s_original[girl].ready) {
            u32 size;
            u8 *file = ReadRom(NARC_data_mmodel_mmodel, girl ? MMODEL_HEROINE : MMODEL_HERO, &size);
            if (file == NULL) {
                return false;
            }
            Textures t = OpenTextures(file);
            for (int i = 0; i < t.count; i++) {
                int n = NumberOf(&t, i) - 4;
                for (int k = 0; k < TILE * TILE && n >= 0 && n < 4; k++) {
                    int v = TexelsOf(&t, i)[k / 2] >> (4 * (k & 1)) & 15, c = Get16(t.colours + 2 * v);
                    s_original[girl].pixels[n][k] = v == 0 ? 0 : 0xFF000000u | (c & 31) << 3 | (c >> 5 & 31) << 11 | (u32)(c >> 10 & 31) << 19;
                }
            }
            free(file);
            s_original[girl].ready = true;
        }
        memcpy(out, s_original[girl].pixels[step], sizeof s_original[0].pixels[0]);
        return true;
    }
    if (!pc_character_exists(character)) {
        return false;
    }
    Frame f = FrameOf(character, P_WALK, 4 + step);
    const Sheet *s = &s_sheet[character][f.file];
    for (int k = 0; k < TILE * TILE; k++) {
        int v = PixelOf(s, &f, k % TILE, k / TILE), c = s->colours[v];
        out[k] = v == 0 ? 0 : 0xFF000000u | (u32)(c & 31) << 3 | (u32)(c >> 5 & 31) << 11 | (u32)(c >> 10 & 31) << 19;
    }
    return true;
}

/* ----------------------------------------------------------- in the game */

/* Another choice in the Player tab shows at once on the map. */
void PcCharacter_Update(FieldSystem *fieldSystem) {
    PlayerAvatar *avatar = fieldSystem->playerAvatar;
    if (!fieldSystem->runningFieldMap || avatar == NULL || fieldSystem->mapObjectManager == NULL || !FieldSystem_IsPlayerMovementAllowed(fieldSystem)) {
        return;
    }
    LocalMapObject *object = PlayerAvatar_GetMapObject(avatar);
    int state = PlayerAvatar_GetState(avatar);
    if (object == NULL || (state != PLAYER_STATE_WALKING && state != PLAYER_STATE_CYCLING)) {
        return;   /* on the water: when back on land */
    }
    u32 sprite = PlayerAvatar_GetSpriteByStateAndGender(state, PlayerAvatar_GetGender(avatar)), shown = MapObject_GetSpriteID(object);
    if (sprite != shown && pc_character_of_sprite(sprite) != pc_character_of_sprite(shown)) {
        MapObject_ChangeBillboardSprite(object, sprite);
    }
}

/* Who fights here: ours, or in a battle between games the one of its player. */
int PcCharacter_InBattle(BattleSystem *battleSystem, int battlerId) {
    u32 type = BattleSystem_GetBattleType(battleSystem);
    if (!(type & BATTLE_TYPE_LINK)) {
        return battlerId == 0 || (battlerId == 2 && !(type & (BATTLE_TYPE_MULTI | BATTLE_TYPE_TAG))) ? pc_character() : PC_CHARACTER_ORIGINAL;
    }
    PlayerProfile *who = BattleSystem_GetPlayerProfile(battleSystem, battlerId);
    for (int aid = 0; aid < mp_link_count() && who != NULL; aid++) {
        PlayerProfile *profile = CommPlayerInfo_GetProfile(aid);
        MpPosition p;
        int player = mp_link_player(aid);
        if (profile == NULL || PlayerProfile_GetTrainerID(profile) != PlayerProfile_GetTrainerID(who)) {
            continue;
        }
        if (player == mp_link_me()) {
            return pc_character();
        }
        return mp_client_last_position(player, &p) && pc_character_exists(p.character) ? p.character : PC_CHARACTER_ORIGINAL;
    }
    return PC_CHARACTER_ORIGINAL;
}
