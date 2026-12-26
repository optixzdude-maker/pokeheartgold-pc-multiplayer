#!/usr/bin/env python3
"""Builds expansion.pak: the Pokemon of generations 5 and 6 and the Mega
Evolutions, from a checkout of hg-engine (https://github.com/BluRosie/hg-engine).

Usage: build_pack.py HG_ENGINE_DIR OUT.pak [--cc clang]   (or the path of zig)
Players run get_pack.py, which finds everything by itself.

Nothing of hg-engine is kept in this repository; its terms are in its README:
free to reuse with credit, never for money. The numbers of species, items,
moves and abilities are hg-engine's. The game reads the pack through
src/platform_pc/expansion.c: a sorted list of (archive, member) entries, which
are looked up before the archives of the ROM.
"""
import argparse
import contextlib
import importlib.util
import io
import json
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import wave

from PIL import Image, ImageDraw

import battle_data

ROOT = pathlib.Path(__file__).resolve().parents[2]

# archives: the game's own numbers (include/filesystem_files_def.h), then ours
PERSONAL, POKEGRA, HEIGHT, ICON, MODEL, FOLLOWER, ANIM = 2, 4, 5, 20, 81, 141, 180
ITEM_ICON, BATTLE_GRAPHICS = 18, 8
TEXT, FORMS, ICON_PALETTE, BASE_FORM, CRY, BABY, WEIGHT = 0xF001, 0xF002, 0xF003, 0xF004, 0xF005, 0xF006, 0xF007
MEGA, RETYPED, WILD, LEARNSET, EVO, ABILITIES, ITEM, SIDE_EFFECTS, COMMAND_SIZES, LEGENDS, MOVE_KIND, HIDDEN = range(0xF008, 0xF014)
OFFSET, ANIM_BASE = 2000, 0x10000   # as EXPANSION_OFFSET in expansion.h
FIRST_MODEL = 297                    # Bulbasaur's in the archive of models
WATER, FAIRY, FAIRY_ICON = 11, 9, 236           # the unused "???" type and its icon
BANK_SPECIES, BANK_ABILITY, BANK_ABILITY_TEXT = 237, 720, 722
BANK_BATTLE, BANK_ITEM_TEXT, BANK_ITEM, BANK_AN_ITEM, BANK_ITEMS = 197, 221, 222, 223, 224
BANK_DEX, BANK_DEX_NAME, BANK_DEX_KIND = 803, 817, 816
BANK_DEX_WEIGHT, BANK_DEX_HEIGHT = (812, 813), (814, 815)
# as in powers.c: the same for each type of a Terastallized Pokemon, and so on
MESSAGE_TERASTAL, MESSAGE_DYNAMAX, MESSAGE_DYNAMAX_END, MESSAGE_Z_MOVE = 3003, 3057, 3060, 3063
TYPES = "Normal Fighting Flying Poison Ground Rock Bug Ghost Steel Fairy Fire Water Grass Electric Psychic Ice Dragon Dark".split()
Z_TYPES = "Normal Fire Water Electric Grass Ice Fighting Poison Ground Flying Psychic Bug Rock Ghost Dragon Dark Steel Fairy".split()
FIRST_Z_CRYSTAL, DYNAMAX_BAND, TERA_ORB = 776, 1077, 1833
MESSAGE_MEGA = 3000                # as in mega.c: ours, a wild one, the foe's
BATTLE = {"MOVE_SCRIPT": 0, "SUBSCRIPT": 1, "MOVE_DATA": 11, "MOVE_ANIM": 10, "PARTICLES": 29, "EFFECT_SCRIPT": 30, "SUB_ANIM": 61, "TEXT": TEXT,
          "SIDE_EFFECTS": SIDE_EFFECTS, "COMMAND_SIZES": COMMAND_SIZES, "MOVE_KIND": MOVE_KIND, "BANK_USED": 3, "BANK_MOVE_TEXT": 749, "BANK_MOVE": 750, "BANK_MOVE_CAPS": 751,
          "BANK_BATTLE": BANK_BATTLE}

FIRST, LAST = 544, 1075           # Victini to Pecharunt
MEGA_FIRST, MEGA_CRY = 1076, 1076  # hg-engine: CRY_SPECIES_BASE_VENUSAUR
LAST_ITEM, LAST_ABILITY = 536, 319
LAST_MOVE = 922
RED_ORB, BLUE_ORB = 534, 535       # key items of the ROM: ours are copies that can be held
HELD_RED_ORB, HELD_BLUE_ORB = 3000, 3001
NOT_FORMS = re.compile("GIGANTAMAX|_LARGE$|TOTEM|ETERNAMAX|TERASTAL|STELLAR")

# legendary ones that are weak because they still evolve
BY_GENDER = {"SPECIES_UNFEZANT": 127, "SPECIES_FRILLISH": 127, "SPECIES_JELLICENT": 127, "SPECIES_PYROAR": 223, "SPECIES_MEOWSTIC": 127,
             "SPECIES_INDEEDEE": 127, "SPECIES_BASCULEGION": 127, "SPECIES_OINKOLOGNE": 127}
SMALL_LEGENDS = {"SPECIES_COSMOG", "SPECIES_POIPOLE", "SPECIES_MELTAN", "SPECIES_KUBFU", "SPECIES_TERAPAGOS"}

# where each legendary Pokemon lives: assigned in order, one per place (map number, name)
PLACES = [
    (33, "Route 29"), (35, "Route 31"), (36, "Route 32"), (37, "Route 33"),
    (38, "Route 34"), (39, "Route 35"), (40, "Route 36"), (41, "Route 37"),
    (42, "Route 38"), (43, "Route 39"), (44, "Route 42"), (45, "Route 43"),
    (46, "Route 44"), (47, "Route 45"), (48, "Route 46"), (151, "Route 47"),
    (152, "Route 48"), (30, "Route 26"), (31, "Route 27"), (32, "Route 28"),
    (88, "Lake of Rage"), (117, "Ilex Forest"), (96, "National Park"), (113, "Ruins of Alph"),
    (154, "Union Cave (lowest floor)"), (181, "Slowpoke Well (lower floor)"), (217, "Burned Tower (basement)"), (251, "Mount Mortar (upper floor)"),
    (239, "Ice Path (lowest floor)"), (242, "Whirl Islands (basement)"), (253, "Dragon's Den"), (339, "Bell Tower (9F)"),
    (342, "Cliff Cave"), (126, "Tohjo Falls"), (179, "Victory Road (3F)"), (464, "Mount Silver Cave (3F)"),
    (9, "Route 1"), (10, "Route 2"), (11, "Route 3"), (15, "Route 7"),
    (16, "Route 8"), (18, "Route 10"), (19, "Route 11"), (23, "Route 15"),
    (29, "Route 25"), (147, "Viridian Forest"), (452, "Rock Tunnel (lower floor)"), (456, "Seafoam Islands (lowest floor)"),
    (451, "Cerulean Cave (basement)"),
]


class Pack:
    def __init__(self):
        self.entries = {}

    def add(self, archive, member, data):
        self.entries[archive, member] = bytes(data)

    def write(self, path):
        keys = sorted(self.entries)
        out, body = bytearray(struct.pack("<4sIII", b"PHGX", 2, len(keys), 0)), bytearray()
        start = 16 + 16 * len(keys)
        for k in keys:
            d = self.entries[k]
            out += struct.pack("<IIII", k[0], k[1], start + len(body), len(d))
            body += d + bytes(-len(d) % 4)
        path.write_bytes(out + body)
        print(f"{path}: {len(keys)} entries, {(len(out) + len(body)) / 1e6:.1f} MB")


def constants(hge, header, prefix):
    names = sorted(set(re.findall(rf"#define ({prefix}_\w+)\s", (hge / "include/constants" / header).read_text())))
    return names


def c_values(hge, cc, header, names):
    code = f'#include <stdio.h>\n#include "include/config.h"\n#include "include/constants/{header}"\nint main(void){{\n'
    code += "".join(f'#ifdef {n}\nprintf("{n} %ld\\n",(long)({n}));\n#endif\n' for n in names if not n.endswith("_H"))
    return {l.split()[0]: int(l.split()[1]) for l in run_c(hge, cc, code + "return 0;}").decode().splitlines()}


# there, the output would be changed as text
WINDOWS = """
#ifdef _WIN32
int _setmode(int, int);
__attribute__((constructor)) static void binary(void) { _setmode(1, 0x8000); }
#endif
"""


def run_c(hge, cc, code):
    with tempfile.TemporaryDirectory() as t:
        src, exe = pathlib.Path(t) / "x.c", pathlib.Path(t) / "x.exe"
        src.write_text(code + WINDOWS)
        r = subprocess.run([*battle_data.clang(cc, "cc"), *(["-mno-ms-bitfields"] if sys.platform == "win32" else []), "-w", "-O0", "-fms-extensions", f"-I{hge}", f"-I{hge}/include", f"-I{hge}/data", "-o", str(exe), str(src)],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr[:3000])
        return subprocess.run([str(exe)], capture_output=True, check=True).stdout


def species_rows(hge, cc):
    """One line of tab-separated values per species."""
    code = r"""
#include <stdio.h>
#include "include/config.h"
#include "data/Species.c"
#define T(f) (e->textData.f && *e->textData.f ? e->textData.f : "-")
int main(void){ for (int i = 0; i <= MAX_SPECIES_INCLUDING_FORMS; i++) { const SpeciesDataEntry *e = &sSpeciesData[i]; const SpeciesData *d = &e->speciesData;
printf("%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%s\t%s\t%s\t%s\n", i,
 d->baseStats.hp, d->baseStats.attack, d->baseStats.defense, d->baseStats.speed, d->baseStats.spAttack, d->baseStats.spDefense,
 d->types[0], d->types[1], d->catchRate, d->evYields.hp, d->evYields.attack, d->evYields.defense, d->evYields.speed, d->evYields.spAttack, d->evYields.spDefense,
 d->wildHeldItems.common, d->wildHeldItems.rare, d->genderRatio, d->hatchCycles, d->baseFriendship, d->expRate, d->eggGroups[0], d->eggGroups[1],
 d->abilities[0], d->abilities[1], d->safariFleeRate, d->bodyColor, d->flipSprite, e->metricsData.weightHectograms, T(name), T(pokedexEntry), T(classification), T(height), T(weight)); } return 0; }"""
    rows = {}
    for l in run_c(hge, cc, code).decode("utf-8").splitlines():
        f = l.split("\t")
        rows[int(f[0])] = [int(x) for x in f[1:30]] + f[30:35]
    return rows


def raw_table(hge, cc, name, symbol):
    code = f"""
#include "include/config.h"
#include "data/{name}.c"
int putchar(int c);   /* their types.h has a sprintf of its own: no stdio.h */
int main(void) {{ for (unsigned i = 0; i < sizeof {symbol}; i++) putchar(((const unsigned char *){symbol})[i]); return 0; }}"""
    return run_c(hge, cc, code)


class Charmap:
    def __init__(self):
        self.map = {}
        here = pathlib.Path(__file__).resolve().parent / "charmap.txt"   # in the download of the game
        for line in (here if here.exists() else ROOT / "charmap.txt").read_text(encoding="utf-8").splitlines():
            m = re.match(r"\s*([0-9A-Fa-f]{4})=(.)$", line.split("//")[0] if not line.strip().startswith("/") else "")
            if m:
                self.map.setdefault(m[2], int(m[1], 16))
        self.map["\n"] = 0xE000

    def encode(self, text):
        out = []
        for c in text:
            if c not in self.map:
                sys.exit(f"no character for {c!r} in {text!r}")
            out.append(self.map[c])
        return struct.pack(f"<{len(out) + 1}H", *out, 0xFFFF)


# entries that are one sentence too long for the Pokedex, by species number, in our own words
DEX_TEXT = {
    951: "Ursaluna owes its strong body and its power over peat to the swamps of Hisui.",
    953: "Few can stand up to Sneasler in the highlands. Its strength and its poison are both feared.",
    958: "It misleads its foes, then blows up the flower bombs it has stuck to them.",
    963: "Quaxwell studies the moves of people and Pokemon from many regions and makes them part of its own.",
    967: "Its body is wrapped in a ball of threads so springy that even a Scyther’s scythes bounce off.",
    972: "Pawmo punches with its front paws and sends electricity out of its paw pads.",
    989: "Its real eyes are small. The big round ones let out the electricity it makes in its belly.",
    992: "Its jaws can crush boulders, and its thick fat protects it very well.",
    995: "Each Grafaiai has a pattern of its own and paints it again and again all its life.",
    1001: "Sunlight makes the spicy substances in its body stronger, and its moves with them.",
    1014: "It looks like an ordinary Finizen until its friends are in danger. Then it changes and grows strong.",
    1023: "It seems to tie its neck into a knot to keep the energy in its belly from leaking out.",
    1025: "The horn on its upper jaw gets so cold that everything around it freezes.",
    1029: "It once grew so angry that it broke through the limits of its body.",
    1031: "The hard head on its tail works as a helmet when Farigiraf swings its long neck to headbutt.",
    1032: "It fills its long, narrow lungs and blows the air out in one blast to drive enemies from its nest.",
    1037: "It looks like the ghostly pterosaur of a paranormal magazine, but little is known about it.",
    1045: "It looks like the Tyranitar from the far future that a dubious magazine once wrote about.",
    1055: "A dubious magazine links it to something that happens in one certain place.",
    1062: "It looks like a regional form of Sinistea, but the two turned out not to be related.",
    1073: "It looks like the sharp weapon, shaped like a leaf, of a story in a paranormal magazine.",
}


def dex_text(entry, wide=232):
    """Three lines that fit the Pokedex; whole sentences go if there are too many."""
    size = {"i": 3, " ": 4, "l": 4, "f": 5, "j": 5, ".": 5, ",": 5, "'": 5}
    width = lambda line: sum(size.get(c, 6) for c in line)
    lines = re.split(r"\\[nr]|\n", entry)
    if len(lines) <= 3 and max(map(width, lines)) <= wide:
        return "\n".join(lines)
    sentences = re.split(r"(?<=[.!?]) +", " ".join(x.strip() for x in lines))
    while True:
        lines = [""]
        for word in " ".join(sentences).split():
            if lines[-1] and width(lines[-1] + " " + word) > wide:
                lines.append(word)
            else:
                lines[-1] = (lines[-1] + " " + word).strip()
        if len(lines) <= 3:
            return "\n".join(lines)
        if len(sentences) == 1:
            return "\n".join(lines[:3])
        sentences.pop()


def ncgr(block, version, tiles_h, tiles_w, mapping, scanned):
    char = struct.pack("<4sIHHIIIII", b"RAHC", 0x20 + len(block), tiles_h, tiles_w, 3, mapping, scanned, len(block), 0x18) + block
    return struct.pack("<4sHHIHH", b"RGCN", 0xFEFF, version, 16 + len(char), 16, 1) + char


def picture(path):
    """A 160 x 80 picture, two frames, 4 bits per pixel, scrambled as in the ROM."""
    im = Image.open(path)
    if im.mode != "P" or im.size != (160, 80):
        sys.exit(f"{path}: {im.mode} {im.size}")
    px = im.tobytes()
    raw = bytes((px[i] & 15) | (px[i + 1] & 15) << 4 for i in range(0, len(px), 2))
    # The game takes the key from the first word, which becomes 0: the first four pixels are always blank.
    words, seed, out = struct.unpack("<3200H", raw), 0, []
    for i, w in enumerate(words):
        out.append((w ^ seed) & 0xFFFF)
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
    out[0] = 0
    return ncgr(struct.pack("<3200H", *out), 0x0100, 10, 20, 0, 1)


def palette(path):
    p = (Image.open(path).getpalette() + [0] * 48)[:48]
    colors = [(p[i] >> 3) | (p[i + 1] >> 3) << 5 | (p[i + 2] >> 3) << 10 for i in range(0, 48, 3)]
    pltt = struct.pack("<4sIIIII", b"TTLP", 0x38, 4, 0, 32, 16) + struct.pack("<16H", *colors)
    return struct.pack("<4sHHIHH", b"RLCN", 0xFEFF, 0x0100, 16 + len(pltt), 16, 1) + pltt


def icon(path):
    im = Image.open(path)
    if im.mode != "P" or im.size != (32, 64):
        sys.exit(f"{path}: {im.mode} {im.size}")
    px, out = im.load(), bytearray()
    for ty in range(8):
        for tx in range(4):
            for y in range(8):
                for x in range(0, 8, 2):
                    out.append((px[tx * 8 + x, ty * 8 + y] & 15) | (px[tx * 8 + x + 1, ty * 8 + y] & 15) << 4)
    return ncgr(bytes(out), 0x0101, 0xFFFF, 0xFFFF, 0x10, 0)


# in the colours of the Psychic type's palette: 9 light, C pink, B dark, F white, E shadow
FAIRY_PICTURE = """
................................
.999999999999999999999999999999.
9CCCCCCCCCCCCCCCCCCCCCCCCCCCCCC9
CCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCC
CCCFFFFECCFFECCFFFECFFFECCFECFEC
CCCFEEEECFEEFECEFEECFEEFECFECFEC
CCCFECCCCFECFECCFECCFECFECFECFEC
CCCFFFECCFFFFECCFECCFFFEECEFFEEC
CCCFEEECCFEEFECCFECCFEFECCCFEECC
CCCFECCCCFECFECCFECCFEEFECCFECCC
CCCFECCCCFECFECFFFECFECFECCFECCC
CCCEECCCCEECEECEEEECEECEECCEECCC
CCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCC
BCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCB
.BBBBBBBBBBBBBBBBBBBBBBBBBBBBBB.
................................
""".split()


def fairy_icon():
    rows = [[int(c, 16) if c != "." else 0 for c in r] for r in FAIRY_PICTURE]
    out = bytearray()
    for t in range(8):
        for y in range(8):
            for x in range(0, 8, 2):
                a, b = (rows[t // 4 * 8 + y][t % 4 * 8 + x + i] for i in (0, 1))
                out.append(a | b << 4)
    raw = ncgr(bytes(out), 0x0101, 2, 4, 0x10, 0)
    # the game expects it compressed; literals only
    return struct.pack("<I", len(raw) << 8 | 0x10) + b"".join(b"\0" + raw[i:i + 8] for i in range(0, len(raw), 8))


def item_icon(path):
    im = Image.open(path)
    if im.mode != "P" or im.size != (32, 32):
        sys.exit(f"{path}: {im.mode} {im.size}")
    px, out = im.load(), bytearray()
    for t in range(16):
        for y in range(8):
            for x in range(0, 8, 2):
                a, b = (px[t % 4 * 8 + x + i, t // 4 * 8 + y] & 15 for i in (0, 1))
                out.append(a | b << 4)
    return ncgr(bytes(out), 0x0101, 4, 4, 0x10, 0)


TYPE_COLOURS = {"Normal": 0xB8B0A0, "Fire": 0xF07030, "Water": 0x5088F0, "Electric": 0xF8D030, "Grass": 0x60C048, "Ice": 0x88D8E0, "Fighting": 0xC84030,
                "Poison": 0xA848B0, "Ground": 0xD8B058, "Flying": 0xA8A0F8, "Psychic": 0xF86090, "Bug": 0xA8B828, "Rock": 0xA89040, "Ghost": 0x705898,
                "Dragon": 0x7040F0, "Dark": 0x605048, "Steel": 0xA8A8C8, "Fairy": 0xF0A0C0}


def own_icon(kind, colour=0xF04880):
    """hg-engine has question marks for these: a crystal, a band, an orb."""
    im = Image.new("P", (32, 32), 0)
    c = [colour >> 16, colour >> 8 & 255, colour & 255]
    light, dark = [(x + 255) // 2 for x in c], [x * 5 // 8 for x in c]
    im.putpalette([0, 255, 0] + [40, 40, 56] + c + light + dark + [255, 255, 255] + [88, 88, 104] + [152, 152, 168])
    d = ImageDraw.Draw(im)
    if kind == "z":
        d.polygon([(16, 4), (24, 10), (24, 22), (16, 28), (8, 22), (8, 10)], 2, 1)
        d.polygon([(16, 5), (23, 10), (16, 14), (9, 10)], 3)
        d.polygon([(23, 11), (23, 21), (16, 27), (16, 15)], 4)
        d.line([(13, 14), (18, 14), (13, 20), (18, 20)], 5)
    elif kind == "band":
        d.ellipse((5, 9, 27, 26), 6, 1)
        d.ellipse((9, 11, 23, 21), 0, 1)
        d.ellipse((10, 16, 22, 28), 7, 1)
        d.polygon([(16, 17), (18, 21), (21, 22), (18, 24), (16, 27), (14, 24), (11, 22), (14, 21)], 2)
    else:
        d.ellipse((5, 5, 27, 27), 6, 1)
        d.ellipse((8, 8, 24, 24), 2, 1)
        d.polygon([(16, 9), (22, 14), (16, 23), (10, 14)], 3)
        d.polygon([(16, 14), (22, 14), (16, 23)], 5)
        d.line([(10, 14), (16, 14), (16, 23)], 4)
    out = io.BytesIO()
    im.save(out, "PNG")
    return out


def model_builder(hge):
    """hg-engine's own tool for the walking sprites, with its converter replaced by ours."""
    spec = importlib.util.spec_from_file_location("btx", hge / "tools/overworld-btx.py")
    btx = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(btx)

    def convert(args, **_):
        src, dst = pathlib.Path(args[1]), pathlib.Path(args[2])
        if src.suffix == ".png":
            px = Image.open(src).tobytes()
            dst.write_bytes(bytes((px[i] & 15) | (px[i + 1] & 15) << 4 for i in range(0, len(px), 2)))
        else:
            rgb = [[int(x) for x in l.split()] for l in src.read_text().splitlines()[3:19] if l.strip()]
            rgb = (rgb + [[0, 0, 0]] * 16)[:16]
            dst.write_bytes(struct.pack("<16H", *[r >> 3 | g >> 3 << 5 | b >> 3 << 10 for r, g, b in rgb]))

    btx.subprocess = type("converter", (), {"run": staticmethod(convert)})

    def build(png):
        with tempfile.TemporaryDirectory() as t, contextlib.chdir(t):
            btx.pngFilename, btx.btxFilename = str(png), "out.btx0"
            btx.build_btx_from_png_and_mappings()
            return pathlib.Path("out.btx0").read_bytes()

    return build


BY_LEVEL = {4, 8, 9, 10, 11, 12, 13, 14, 23, 24, 27, 28, 29, 32, 34, 35}
BY_ITEM = {6, 7, 16, 17, 18, 19, 41}
COUNT, HOLD, RAIN = 40, 41, 42    # ours, as in new_evolutions.c
FIRST_SWEET = 1109
# methods this game has no way to follow: level instead
AS_LEVEL = {37: 34}
LAST_OLD_MOVE = 467


def learnset(moveset, moves, above):
    """Pairs of level and move, by level."""
    out = []
    for m in moveset.get("LevelMoves", []):
        n = moves.get(m["Move"], 0)
        if above < n <= LAST_MOVE and (max(1, m["Level"]), n) not in out:
            out.append((max(1, m["Level"]), n))
    out.sort(key=lambda x: x[0])
    return b"".join(struct.pack("<2H", *x) for x in out[:40])


def evolutions(evos, s, name, only_above, moves, simplified):
    """Triples of method, parameter and target (form << 11 | species)."""
    out = []
    for i in range(9):
        method, param, target = struct.unpack_from("<3H", evos, s * 56 + i * 6)
        t, form = target & 0x7FF, target >> 11
        if method == 0 or not (t <= 493 or FIRST <= t <= LAST) or t < only_above and not (form and s > 507):
            continue
        if method == 47:                      # so many uses of a move, so many Bisharp beaten
            method = COUNT
            if name == "SPECIES_BISHARP":     # they are rare here: or a level
                out.append((4, 52, target))
            elif name not in ("SPECIES_PRIMEAPE", "SPECIES_STANTLER"):      # coins, damage
                method, param = 4, 40
                simplified.add(name)
        elif method == 48:                    # so many steps as the first of the team
            method, param = COUNT, 1000
        elif method == 36:                    # critical hits in one battle
            method = COUNT
        elif method == 30:                    # in the rain
            method = RAIN
        elif 38 <= method <= 46 and name == "SPECIES_MILCERY":
            continue                          # by turning around: below
        elif method in AS_LEVEL:
            method, param = 4, AS_LEVEL[method]
            simplified.add(name)
        elif method == 24 and s > 507:        # in a place this game has not got: as in the newer games, the Thunderstone
            method, param = 7, 83
            simplified.add(name)
        elif method == 33:                    # for one certain partner
            method, param = 5, 0
        elif method > 35:
            continue
        out.append((method, param, target))
    if name == "SPECIES_MILCERY":             # level up with a sweet: each gives another cream
        out = [(HOLD, FIRST_SWEET + i, (s + 1) | i << 11) for i in range(7)]
    if name == "SPECIES_FRILLISH":            # hg-engine has the females as a form of their own
        out.append((23, 40, (s + 1) | 1 << 11))
    out.sort(key=lambda e: e[0] not in (27, 28, 29, 31))      # the narrower ones first
    return b"".join(struct.pack("<3H", *e) for e in out)


def usable(path):
    return path.exists() and path.stat().st_size > 0


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("hge", type=pathlib.Path)
    ap.add_argument("out", type=pathlib.Path)
    ap.add_argument("--cc", default="clang")
    a = ap.parse_args()
    hge, cc, pack, text = a.hge.resolve(), a.cc, Pack(), Charmap()

    species = c_values(hge, cc, "species.h", constants(hge, "species.h", "SPECIES"))
    moves = c_values(hge, cc, "moves.h", constants(hge, "moves.h", "MOVE"))
    by_id = {}
    for n, i in species.items():
        if not re.search(r"_START$|_MAX_|MAX_MON", n):
            by_id.setdefault(i, n)
    rows = species_rows(hge, cc)

    # the Megas: who, stone, form before, form after
    items = c_values(hge, cc, "item.h", constants(hge, "item.h", "ITEM"))
    source = (hge / "src/battle/mega.c").read_text().split("sMegaTable[]")[1].split("};")[0]
    mega_rows = [(species[w], items[i], int(b), int(a)) for w, i, a, b in
                 re.findall(r"monindex = (\w+),\s*\.itemindex = (\w+),\s*\.targetForm = (\d+),\s*\.baseForm = (\d+)", source)]
    primal = [(species["SPECIES_GROUDON"], HELD_RED_ORB, 0, 1), (species["SPECIES_KYOGRE"], HELD_BLUE_ORB, 0, 1)]

    # which folder holds the pictures of a species
    folder = {}
    for s, d in re.findall(r"pokemonpic/(\d+)-03\.NCGR: data/graphics/sprites/(\S+?)/male/front\.png", (hge / "data/graphics/pokegra.mk").read_text()):
        folder[int(s)] = hge / "data/graphics/sprites" / d

    # hg-engine has no pictures of the other creams, but of the sweets: with each sweet its own form
    for i, sweet in enumerate(("love", "berry", "clover", "flower", "star", "ribbon")):
        folder[species["SPECIES_ALCREMIE_RUBY_CREAM"] + i] = hge / "data/graphics/sprites" / f"alcremie_{sweet}_sweet"

    def drawn(s):
        return s in folder and any(usable(folder[s] / x / "front.png") for x in ("male", "female"))

    # forms: a list of species numbers per species; the megas are forms too
    table = raw_table(hge, cc, "PokeFormDataTbl", "PokeFormDataTbl")
    wanted, base, form_of = {s for s in range(FIRST, LAST + 1) if drawn(s)}, {}, {}
    for s in range(len(table) // 64):
        forms = [f & 0x7FFF for f in struct.unpack_from("<32H", table, s * 64)]
        if s > LAST or not any(forms):
            continue
        keep = [f if f <= 507 or drawn(f) and not NOT_FORMS.search(by_id.get(f, "")) else 0 for f in forms]
        while keep and not keep[-1]:
            keep.pop()
        if s > 507 or any(f > 507 for f in keep):
            pack.add(FORMS, s, struct.pack(f"<{len(keep)}H", *keep))
        for n, f in enumerate(keep):
            if f > 507:
                wanted.add(f)
                base[f], form_of[f] = s, n + 1
    for f, s in base.items():
        pack.add(BASE_FORM, f, struct.pack("<HH", s, form_of[f]))

    heights = raw_table(hge, cc, "HeightTable", "__data")
    anims = raw_table(hge, cc, "SpriteOffsets", "__data")
    icons = raw_table(hge, cc, "IconPaletteTable", "gIconPalTable")
    hidden = raw_table(hge, cc, "HiddenAbilityTable", "HiddenAbilityTable")
    evos = raw_table(hge, cc, "Evolutions", "__data")
    evo_size = 9 * 6 + 2
    learn = json.loads((hge / "data/learnsets/learnsets.json").read_text())
    machines = re.findall(r"^\s*(MOVE_\w+)", (hge / "data/MachineMoves.c").read_text().split("sMachineMoves[]")[1], re.M)[:100]

    followers = raw_table(hge, cc, "FollowerProperties", "FollowerProperties")
    babies = struct.unpack("<%dH" % (len(raw := raw_table(hge, cc, "BabyMons", "sBabyMons")) // 2), raw)
    model = model_builder(hge)

    simplified, no_picture = set(), []
    for s in sorted(wanted):
        r = rows[s]
        name = by_id.get(s, f"SPECIES_{by_id.get(base.get(s), s)}_FORM")
        # base stats
        hp, atk, df, spe, spa, spd, t1, t2, catch, *ev = r[:15]
        item1, item2, gender, hatch, friend, rate, egg1, egg2, ab1, ab2, flee, color, flip = r[15:28]
        if name.removesuffix("_FEMALE") in BY_GENDER:      # hg-engine has the females as a form of their own
            gender = BY_GENDER[name.removesuffix("_FEMALE")]
        if ab1 == 0 and s in base:
            ab1, ab2 = rows[base[s]][23:25]
        if name == "SPECIES_ZYGARDE":
            ab2 = 211                                        # Power Construct
        yields = ev[0] | ev[1] << 2 | ev[2] << 4 | ev[3] << 6 | ev[4] << 8 | ev[5] << 10
        exp = struct.unpack_from("<H", EXP, s * 2)[0] if s * 2 < len(EXP) else 0
        bits = 0
        moveset = learn.get(name) or learn.get(by_id.get(base.get(s), ""), {})
        for m in moveset.get("MachineMoves", []) or []:
            if m in machines:
                bits |= 1 << machines.index(m)
        pack.add(PERSONAL, s, struct.pack("<6B2BBBH2HBBBB2B2BBBxx4I", hp, atk, df, spe, spa, spd, t1, t2, catch, min(255, exp), yields,
                                          item1 if item1 <= LAST_ITEM else 0, item2 if item2 <= LAST_ITEM else 0, gender, hatch, friend, rate,
                                          egg1, egg2, ab1 & 255, ab2 & 255, flee, color | flip << 7,
                                          *[bits >> 32 * i & 0xFFFFFFFF for i in range(4)]))
        pack.add(LEARNSET, s, learnset(moveset, moves, 0) or struct.pack("<2H", 1, moves["MOVE_TACKLE"]))
        pack.add(EVO, s, evolutions(evos, s, name, 0, moves, simplified))
        # names
        if max(ab1, ab2) > 255:
            pack.add(ABILITIES, s, struct.pack("<2H", ab1, ab2))
        if s <= LAST:
            label = text.encode(r[29].upper())
            for bank in (BANK_SPECIES, BANK_DEX_NAME):
                pack.add(TEXT, bank << 16 | s, label)
            pack.add(TEXT, BANK_DEX << 16 | s, text.encode(dex_text(DEX_TEXT.get(s, r[30]).replace("Pokemon", "Pok\u00e9mon"))))
            pack.add(TEXT, BANK_DEX_KIND << 16 | s, text.encode(r[31]))
            for bank in BANK_DEX_HEIGHT:
                pack.add(TEXT, bank << 16 | s, text.encode(r[32]))
            for bank in BANK_DEX_WEIGHT:
                pack.add(TEXT, bank << 16 | s, text.encode(r[33]))
            feet = re.findall(r"\d+", r[32])
            pack.add(WEIGHT, s, struct.pack("<2I", r[28], round((int(feet[0]) * 12 + int(feet[1])) * 0.254) if len(feet) == 2 else 10))
            if s < len(babies) and babies[s]:
                pack.add(BABY, s, struct.pack("<H", babies[s]))
        # the Megas' cries have numbers of their own
        number = s - MEGA_FIRST + MEGA_CRY if s >= MEGA_FIRST and "MEGA" in name or "PRIMAL" in name else s if s <= LAST else 0
        cry = hge / f"sound/cries/{number:03}.wav"
        if cry.exists():
            with wave.open(str(cry)) as w:
                if w.getnchannels() != 1 or w.getsampwidth() != 2:
                    sys.exit(f"{cry}: not 16-bit mono")
                data = w.readframes(w.getnframes())
                data += bytes(-len(data) % 4)
                # as in a wave archive: 16-bit, no loop, rate, timer, loop start, length in words
                pack.add(CRY, s, struct.pack("<BBHHHI", 1, 0, w.getframerate(), 16756991 // w.getframerate(), 0, len(data) // 4) + data)
        # pictures: female back, male back, female front, male front, two palettes
        d = folder.get(s)
        files = {}
        for sex in ("female", "male"):
            for side in ("back", "front"):
                p = d / sex / f"{side}.png" if d else None
                if p and usable(p):
                    files[sex, side] = p
        if not any(side == "front" for _, side in files):
            no_picture.append(name)
            continue
        other = {"female": "male", "male": "female"}
        h = struct.unpack_from("<4b", heights, s * 4)
        for i, (sex, side) in enumerate((("female", "back"), ("male", "back"), ("female", "front"), ("male", "front"))):
            p = files.get((sex, side)) or files.get((other[sex], side)) or files.get((sex, "front")) or files[other[sex], "front"]
            pack.add(POKEGRA, s * 6 + i, picture(p))
            pack.add(HEIGHT, s * 4 + i, struct.pack("B", max(0, h[i] if h[i] >= 0 else h[i ^ 1])))
        front = files.get(("male", "front")) or files["female", "front"]
        back = files.get(("male", "back")) or files.get(("female", "back")) or front
        pack.add(POKEGRA, s * 6 + 4, palette(front))
        pack.add(POKEGRA, s * 6 + 5, palette(back))      # the back picture holds the shiny colours
        pack.add(ANIM, ANIM_BASE + s, anims[s * 89:s * 89 + 89])
        if usable(d / "icon.png"):
            pack.add(ICON, OFFSET + s, icon(d / "icon.png"))
            pack.add(ICON_PALETTE, s, icons[s:s + 1])
        if usable(d / "overworld.png"):
            pack.add(MODEL, FIRST_MODEL + OFFSET + s, model(d / "overworld.png"))
            pack.add(FOLLOWER, OFFSET + s, followers[s * 4:s * 4 + 4])

    names = (hge / "data/text/720.txt").read_text(encoding="utf-8").splitlines()
    for i in range(124, LAST_ABILITY + 1):
        pack.add(TEXT, BANK_ABILITY << 16 | i, text.encode(names[i]))
    texts = (hge / f"data/text/{BANK_ABILITY_TEXT}.txt").read_text(encoding="utf-8").splitlines()
    for i in range(124, LAST_ABILITY + 1):
        pack.add(TEXT, BANK_ABILITY_TEXT << 16 | i, text.encode(texts[i].replace("\\n", "\n")))
    # the older species: the new moves they learn and their new evolutions
    for s in range(1, 508):
        if s in (494, 495):
            continue
        data = learnset(learn.get(by_id[s], {}) if by_id[s] in learn else {}, moves, LAST_OLD_MOVE)
        if data:
            pack.add(LEARNSET, s, data)
        data = evolutions(evos, s, by_id[s], 508, moves, simplified) if s <= 493 else b""
        if data:
            pack.add(EVO, s, data)

    listed = list(struct.unpack(f"<{len(hidden) // 2}H", hidden))
    pack.add(HIDDEN, 0, struct.pack(f"<{len(listed)}H", *[x if x <= LAST_ABILITY else 0 for x in listed]))

    battle_data.add_to(pack, hge, cc, run_c, text.encode, LAST_MOVE, BATTLE)

    # who can be met in the wild, and from which level; the legendary ones (they have no eggs) apart
    before, regional = {}, []
    for s in sorted(wanted):
        d = pack.entries[EVO, s]
        for i in range(len(d) // 6):
            method, param, target = struct.unpack_from("<3H", d, i * 6)
            t = target & 0x7FF
            if target >> 11 and t in range(1, LAST + 1):
                listed = struct.unpack(f"<{len(pack.entries[FORMS, t]) // 2}H", pack.entries[FORMS, t]) if (FORMS, t) in pack.entries else ()
                t = listed[(target >> 11) - 1] if target >> 11 <= len(listed) and listed[(target >> 11) - 1] else t
            before.setdefault(t, (s, param if method in BY_LEVEL else 0))
    wild, legends = [], []
    for s in sorted(wanted):
        r, name = rows[s], by_id.get(s, "")
        if s > LAST and not re.search("_(ALOLAN|GALARIAN|HISUIAN|PALDEAN|WHITE_STRIPED)$", name):
            continue
        total = sum(r[:6])
        if s not in before and (r[21] == 15 and total >= 500 or total >= 570 or name in SMALL_LEGENDS):
            if s <= LAST:
                legends.append(s)
            continue
        if r[21] == 15 and name != "SPECIES_GIMMIGHOUL":     # babies; it is no baby but has no eggs
            continue
        level = 0 if total < 380 else 20 if total < 460 else 30
        if s in before:
            p, at = before[s]
            level = max(level, at or (36 if p in before else 28))
        wild.append((base.get(s, s), min(level, 100), WATER in r[6:8], form_of.get(s, 0)))
    pack.add(WILD, 0, b"".join(struct.pack("<HBBH", *w) for w in wild))
    if len(legends) > 2 * len(PLACES):
        sys.exit(f"{len(legends)} legendary Pokemon for {len(PLACES)} places")
    homes = [(s, PLACES[i % len(PLACES)][0], 50 if i < len(PLACES) else 65) for i, s in enumerate(legends)]
    pack.add(LEGENDS, 0, b"".join(struct.pack("<3H", *h) for h in homes))
    print(len(wild), "species in the wild,", len(legends), "legendary")
    lines = [f"| {rows[s][29]} | {PLACES[i % len(PLACES)][1]} | {homes[i][2]} |" for i, s in enumerate(legends)]
    a.out.with_name("legendary.md").write_text("| Pokemon | Place | Level |\n|---|---|---|\n" + "\n".join(lines) + "\n")

    # items: Mega Stones, what the new evolutions need, the two orbs
    icons_mk = (hge / "data/graphics/itemgra.mk").read_text()
    itemdata = raw_table(hge, cc, "itemdata/itemdata", "__data")
    item_name = {}
    for n, i in items.items():
        item_name.setdefault(i, n)
    pairs = []
    for w, i, b, t in mega_rows + primal:
        listed = struct.unpack(f"<{len(pack.entries[FORMS, w]) // 2}H", pack.entries[FORMS, w]) if (FORMS, w) in pack.entries else ()
        if t <= len(listed) and listed[t - 1] and (w, i, b) not in [p[:3] for p in pairs]:
            pairs.append((w, i, b, t))
    pairs.append((species["SPECIES_RAYQUAZA"], 0xFFFF, 0, 1))     # needs no stone
    pack.add(MEGA, 0, b"".join(struct.pack("<4H", *p) for p in sorted(pairs)))
    names_of_items = (hge / "data/text/222.txt").read_text(encoding="utf-8").splitlines()
    kinds = {i: "mega" for _, i, _, _ in pairs if i != 0xFFFF}
    for (archive, s), d in list(pack.entries.items()):
        if archive == EVO:
            for k in range(len(d) // 6):
                method, param, _ = struct.unpack_from("<3H", d, k * 6)
                if method in BY_ITEM and param > LAST_ITEM:
                    kinds.setdefault(param, "stone" if method in (7, 16, 17) else "held")
    # powers.c: what a trainer needs for the other powers
    kinds.update({FIRST_Z_CRYSTAL + i: "z" for i in range(18)})
    kinds.update({DYNAMAX_BAND: "band", TERA_ORB: "orb"})
    kinds.update({904 + i: "memory" for i in range(17)})       # Silvally's, as in more_moves.c
    price = {"mega": 9800, "z": 5000, "band": 9800, "orb": 9800}        # the shop has room for four digits
    for i, kind in sorted(kinds.items()):
        old = {HELD_RED_ORB: RED_ORB, HELD_BLUE_ORB: BLUE_ORB}.get(i, i)
        label = names_of_items[old]
        who = rows[next(p[0] for p in pairs if p[1] == i)][29] if kind == "mega" else ""
        data = bytearray(itemdata[old * 36:old * 36 + 36])
        struct.pack_into("<HB", data, 0, price.get(kind, 3000), 0)
        flags = struct.unpack_from("<H", data, 8)[0]
        struct.pack_into("<H", data, 8, 31 | (0 if kind != "stone" else flags & 0x40) )    # Items pocket, may be held, not usable in battle
        if kind != "stone":
            data[10:] = bytes(26)
        pack.add(ITEM, i, data)
        pack.add(TEXT, BANK_ITEM_TEXT << 16 | i, text.encode(
            f"An orb of old power. Have {who}\nhold it, and it will regain its\nprimal form in battle." if old in (RED_ORB, BLUE_ORB) else
            f"A Mega Stone. Have {who}\nhold it, and it will be able to\nMega Evolve in battle." if kind == "mega" else
            f"A crystal full of Z-Power. Its\nholder can use a {Z_TYPES[i - FIRST_Z_CRYSTAL]} move as a\nZ-Move, once in a battle." if kind == "z" else
            "A band with a Wishing Star. With it\nin the Bag, a Pokémon can Dynamax\nin battle for three turns." if kind == "band" else
            f"A disc for Silvally to hold. It gives\nit the type in its name." if kind == "memory" else
            "An orb full of light. With it in the\nBag, a Pokémon can Terastallize\nin battle." if kind == "orb" else
            "A peculiar item that makes certain\nspecies of Pokémon evolve." if kind == "stone" else
            "An item to be held by a Pokémon.\nSome species evolve with it."))
        pack.add(TEXT, BANK_ITEM << 16 | i, text.encode(label))
        pack.add(TEXT, BANK_AN_ITEM << 16 | i, text.encode(("an " if label[0] in "AEIOU" else "a ") + label))
        pack.add(TEXT, BANK_ITEMS << 16 | i, text.encode(label + "s"))
        key = item_name[old][5:].lower()
        m = re.search(rf"/(\w+)\.png", icons_mk[icons_mk.index(f"/{old + 2:04}-00.NCGR:"):] if f"/{old + 2:04}-00.NCGR:" in icons_mk else "")
        png = hge / "data/graphics/item" / f"{key}.png"
        if not png.exists() and m:
            png = hge / "data/graphics/item" / f"{m[1]}.png"
        if kind in ("z", "band", "orb"):
            png = own_icon(kind, TYPE_COLOURS[Z_TYPES[i - FIRST_Z_CRYSTAL]]) if kind == "z" else own_icon(kind, 0xE83060 if kind == "band" else 0x48A8E8)
        elif not png.exists():
            png = None
        if png:
            pack.add(ITEM_ICON, OFFSET + 2 * i, item_icon(png))
            pack.add(ITEM_ICON, OFFSET + 2 * i + 1, palette(png))
        elif old != i:
            pass                                    # the ROM's own icon
        else:
            print("no icon:", label)
    # the older Pokemon that became Fairies, and the type's icon
    pack.add(RETYPED, 0, b"".join(struct.pack("<3H", s, *rows[s][6:8]) for s in range(1, 494) if FAIRY in rows[s][6:8]))
    pack.add(BATTLE_GRAPHICS, FAIRY_ICON, fairy_icon())
    nickname = struct.pack("<5H", 0xFFFE, 0x0101, 2, 0, 0)
    for i, who in enumerate(("", "The wild ", "The foe\u2019s ")):
        pack.add(TEXT, BANK_BATTLE << 16 | MESSAGE_MEGA + i, text.encode(who)[:-2] + nickname + text.encode("\nMega Evolved!"))
        for t, kind in enumerate(TYPES):
            pack.add(TEXT, BANK_BATTLE << 16 | MESSAGE_TERASTAL + t * 3 + i,
                     text.encode(who)[:-2] + nickname + text.encode(f"\nTerastallized: {kind} type!"))
        for m, line in ((MESSAGE_DYNAMAX, "\nDynamaxed!"), (MESSAGE_DYNAMAX_END, "\nis back to its normal size."), (MESSAGE_Z_MOVE, "\nis surrounded by its Z-Power!")):
            pack.add(TEXT, BANK_BATTLE << 16 | m + i, text.encode(who)[:-2] + nickname + text.encode(line))
    print(len(pairs), "Mega Evolutions,", len(kinds), "items")
    if no_picture:
        print("no picture:", " ".join(no_picture))
    print("simplified evolutions:", " ".join(sorted(simplified)))
    print(len(wanted), "species and forms")
    pack.write(a.out)


if __name__ == "__main__":
    EXP = b""
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        EXP = raw_table(pathlib.Path(sys.argv[1]).resolve(), sys.argv[sys.argv.index("--cc") + 1] if "--cc" in sys.argv else "clang", "BaseExperienceTable", "BaseExperienceTable")
    main()
