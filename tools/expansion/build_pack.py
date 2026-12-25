#!/usr/bin/env python3
"""Builds expansion.pak: the Pokemon of generations 5 and 6 and the Mega
Evolutions, from a checkout of hg-engine (https://github.com/BluRosie/hg-engine).

Usage: build_pack.py HG_ENGINE_DIR OUT.pak [--cc clang]

Nothing of hg-engine is kept in this repository; its terms are in its README:
free to reuse with credit, never for money. The numbers of species, items,
moves and abilities are hg-engine's. The game reads the pack through
src/platform_pc/expansion.c: a sorted list of (archive, member) entries, which
are looked up before the archives of the ROM.
"""
import argparse
import contextlib
import importlib.util
import json
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import wave

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[2]

# archives: the game's own numbers (include/filesystem_files_def.h), then ours
PERSONAL, POKEGRA, HEIGHT, ICON, LEARNSET, EVO, MODEL, FOLLOWER, ANIM = 2, 4, 5, 20, 33, 34, 81, 141, 180
ITEM_ICON, BATTLE_GRAPHICS = 18, 8
TEXT, FORMS, ICON_PALETTE, BASE_FORM, CRY, BABY, WEIGHT, MEGA, RETYPED, WILD = 0xF001, 0xF002, 0xF003, 0xF004, 0xF005, 0xF006, 0xF007, 0xF008, 0xF009, 0xF00A
OFFSET, ANIM_BASE = 2000, 0x10000   # as EXPANSION_OFFSET in expansion.h
FIRST_MODEL = 297                    # Bulbasaur's in the archive of models
WATER, FAIRY, FAIRY_ICON = 11, 9, 236           # the unused "???" type and its icon
BANK_SPECIES, BANK_ABILITY, BANK_ABILITY_TEXT = 237, 720, 722
BANK_BATTLE, BANK_ITEM_TEXT, BANK_ITEM, BANK_ITEMS = 197, 221, 222, 223
MESSAGE_MEGA = 1300                # as in mega.c: ours, a wild one, the foe's

FIRST, LAST = 544, 771            # Victini to Volcanion
MEGA_FIRST, MEGA_LAST = 1076, 1125  # with the Primal Reversions
MEGA_CRY = 1076                   # hg-engine: CRY_SPECIES_BASE_VENUSAUR
LAST_ITEM, LAST_MOVE = 536, 467    # what the game knows so far
LAST_STONE = 770                   # Beedrillite, the last of generation 6
LATER = re.compile("ALOLAN|GALARIAN|HISUI|PALDEA|GIGANTAMAX|_LARGE|MEGA_|TOTEM|ETERNAMAX")


class Pack:
    def __init__(self):
        self.entries = {}

    def add(self, archive, member, data):
        self.entries[archive, member] = bytes(data)

    def write(self, path):
        keys = sorted(self.entries)
        out, body = bytearray(struct.pack("<4sIII", b"PHGX", 1, len(keys), 0)), bytearray()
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


def run_c(hge, cc, code):
    with tempfile.TemporaryDirectory() as t:
        src, exe = pathlib.Path(t) / "x.c", pathlib.Path(t) / "x"
        src.write_text(code)
        r = subprocess.run([cc, "-w", "-O0", "-fms-extensions", f"-I{hge}", f"-I{hge}/include", f"-I{hge}/data", "-o", str(exe), str(src)],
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
int main(void){ for (int i = 0; i <= MAX_SPECIES_INCLUDING_FORMS; i++) { const SpeciesDataEntry *e = &sSpeciesData[i]; const SpeciesData *d = &e->speciesData;
printf("%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n", i,
 d->baseStats.hp, d->baseStats.attack, d->baseStats.defense, d->baseStats.speed, d->baseStats.spAttack, d->baseStats.spDefense,
 d->types[0], d->types[1], d->catchRate, d->evYields.hp, d->evYields.attack, d->evYields.defense, d->evYields.speed, d->evYields.spAttack, d->evYields.spDefense,
 d->wildHeldItems.common, d->wildHeldItems.rare, d->genderRatio, d->hatchCycles, d->baseFriendship, d->expRate, d->eggGroups[0], d->eggGroups[1],
 d->abilities[0], d->abilities[1], d->safariFleeRate, d->bodyColor, d->flipSprite, e->metricsData.weightHectograms, e->textData.name ? e->textData.name : "-"); } return 0; }"""
    rows = {}
    for l in run_c(hge, cc, code).decode("utf-8").splitlines():
        f = l.split("\t")
        rows[int(f[0])] = [int(x) for x in f[1:30]] + [f[30]]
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
        for line in (ROOT / "charmap.txt").read_text(encoding="utf-8").splitlines():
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

    # forms: a list of species numbers per species; the megas are forms too
    table = raw_table(hge, cc, "PokeFormDataTbl", "PokeFormDataTbl")
    wanted = set(range(FIRST, LAST + 1)) | set(range(MEGA_FIRST, MEGA_LAST + 1))
    base = {}
    for s in range(len(table) // 64):
        forms = [f & 0x7FFF for f in struct.unpack_from("<32H", table, s * 64)]
        if s > LAST or not any(forms):
            continue
        keep = [f if f <= 507 or MEGA_FIRST <= f <= MEGA_LAST or not LATER.search(by_id.get(f, "MEGA_")) else 0 for f in forms]
        while keep and not keep[-1]:
            keep.pop()
        if s > 507 or any(f > 507 for f in keep):
            pack.add(FORMS, s, struct.pack(f"<{len(keep)}H", *keep))
        for f in keep:
            if f > 507:
                wanted.add(f)
                base[f] = s
    for f, s in base.items():
        pack.add(BASE_FORM, f, struct.pack("<H", s))

    heights = raw_table(hge, cc, "HeightTable", "__data")
    anims = raw_table(hge, cc, "SpriteOffsets", "__data")
    icons = raw_table(hge, cc, "IconPaletteTable", "gIconPalTable")
    evos = raw_table(hge, cc, "Evolutions", "__data")
    evo_size = 9 * 6 + 2
    learn = json.loads((hge / "data/learnsets/learnsets.json").read_text())
    machines = re.findall(r"^\s*(MOVE_\w+)", (hge / "data/MachineMoves.c").read_text().split("sMachineMoves[]")[1], re.M)[:100]

    # which folder holds the pictures of a species
    folder = {}
    for s, d in re.findall(r"pokemonpic/(\d+)-03\.NCGR: data/graphics/sprites/(\S+?)/male/front\.png", (hge / "data/graphics/pokegra.mk").read_text()):
        folder[int(s)] = hge / "data/graphics/sprites" / d

    followers = raw_table(hge, cc, "FollowerProperties", "FollowerProperties")
    babies = struct.unpack("<%dH" % (len(raw := raw_table(hge, cc, "BabyMons", "sBabyMons")) // 2), raw)
    model = model_builder(hge)

    simplified, no_picture = set(), []
    for s in sorted(wanted):
        r = rows[s]
        name = by_id[s]
        # base stats
        hp, atk, df, spe, spa, spd, t1, t2, catch, *ev = r[:15]
        item1, item2, gender, hatch, friend, rate, egg1, egg2, ab1, ab2, flee, color, flip = r[15:28]
        yields = ev[0] | ev[1] << 2 | ev[2] << 4 | ev[3] << 6 | ev[4] << 8 | ev[5] << 10
        exp = struct.unpack_from("<H", EXP, s * 2)[0] if s * 2 < len(EXP) else 0
        bits = 0
        moveset = learn.get(name) or learn.get(by_id.get(base.get(s), ""), {})
        for m in moveset.get("MachineMoves", []) or []:
            if m in machines:
                bits |= 1 << machines.index(m)
        pack.add(PERSONAL, s, struct.pack("<6B2BBBH2HBBBB2B2BBBxx4I", hp, atk, df, spe, spa, spd, t1, t2, catch, min(255, exp), yields,
                                          item1 if item1 <= LAST_ITEM else 0, item2 if item2 <= LAST_ITEM else 0, gender, hatch, friend, rate,
                                          egg1, egg2, min(ab1, 255), min(ab2, 255), flee, color | flip << 7,
                                          *[bits >> 32 * i & 0xFFFFFFFF for i in range(4)]))
        # moves learned by level: only those of the game so far
        level = [(m["Level"], moves[m["Move"]]) for m in moveset.get("LevelMoves", []) if moves.get(m["Move"], 9999) <= LAST_MOVE]
        level = [(max(1, l), m) for l, m in level][:20] or [(1, moves["MOVE_TACKLE"])]
        if min(l for l, _ in level) > 1:
            level.insert(0, (1, moves["MOVE_TACKLE"]))
        level = sorted(level, key=lambda x: x[0])[:20]
        data = struct.pack(f"<{len(level) + 1}H", *[l << 9 | m for l, m in level], 0xFFFF)
        pack.add(LEARNSET, s, data + bytes(-len(data) % 4))
        # evolutions
        out = []
        for i in range(9):
            method, param, target = struct.unpack_from("<3H", evos, s * evo_size + i * 6)
            form, target = target >> 11, target & 0x7FF
            if method == 0 or form or not (target <= 493 or FIRST <= target <= LAST):
                continue
            if method in (27, 28, 29, 30, 32):      # time of day, rain, a Dark type in the party: by level alone
                method = 4
                simplified.add(name)
            elif method == 33 or method == 6 and param > LAST_ITEM:   # a certain partner or item: any trade
                method, param = 5, 0
                simplified.add(name)
            elif method > 26 or method in (7, 16, 17, 18, 19) and param > LAST_ITEM:
                simplified.add(name + " (none)")
                continue
            out.append((method, param, target))
        out = (out + [(0, 0, 0)] * 7)[:7]
        pack.add(EVO, s, b"".join(struct.pack("<3H", *e) for e in out) + bytes(2))
        # names
        if s <= LAST:
            pack.add(TEXT, BANK_SPECIES << 16 | s, text.encode(r[29].upper()))
            pack.add(WEIGHT, s, struct.pack("<I", r[28]))
            if s < len(babies) and babies[s]:
                pack.add(BABY, s, struct.pack("<H", babies[s]))
        # the Megas' cries have numbers of their own
        number = s - MEGA_FIRST + MEGA_CRY if MEGA_FIRST <= s <= MEGA_LAST else s if s <= LAST else 0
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
        if s <= LAST and usable(d / "overworld.png"):
            pack.add(MODEL, FIRST_MODEL + OFFSET + s, model(d / "overworld.png"))
            pack.add(FOLLOWER, OFFSET + s, followers[s * 4:s * 4 + 4])

    names = (hge / "data/text/720.txt").read_text(encoding="utf-8").splitlines()
    for i in range(124, 192):
        pack.add(TEXT, BANK_ABILITY << 16 | i, text.encode(names[i]))
    texts = (hge / f"data/text/{BANK_ABILITY_TEXT}.txt").read_text(encoding="utf-8").splitlines()
    for i in range(124, 192):
        pack.add(TEXT, BANK_ABILITY_TEXT << 16 | i, text.encode(texts[i].replace("\\n", "\n")))
    # who can be met in the wild, and from which level: no legendary ones (they have no eggs)
    lowest, before = {}, {}
    for s in range(FIRST, LAST + 1):
        for i in range(7):
            method, param, target = struct.unpack_from("<3H", pack.entries[EVO, s], i * 6)
            if method and target:
                before[target] = s, param if method in (4, 8, 9, 10, 11, 12, 13, 14, 23, 24) else 0
    wild = []
    for s in range(FIRST, LAST + 1):
        r = rows[s]
        if r[21] == 15 or sum(r[:6]) >= 570:
            continue
        level = 0 if sum(r[:6]) < 380 else 20 if sum(r[:6]) < 460 else 30
        if s in before:
            p, at = before[s]
            level = max(level, at or (36 if p in before else 28))
        wild.append((s, level, WATER in r[6:8]))
    pack.add(WILD, 0, b"".join(struct.pack("<HBB", *w) for w in wild))
    print(len(wild), "species in the wild")
    # the Mega Stones: who, stone, form before, form after
    items = c_values(hge, cc, "item.h", constants(hge, "item.h", "ITEM"))
    icons_mk = (hge / "data/graphics/itemgra.mk").read_text()
    pairs, stones = [], set()
    source = (hge / "src/battle/mega.c").read_text().split("sMegaTable[]")[1].split("};")[0]
    for who, stone, after, before in re.findall(r"monindex = (\w+),\s*\.itemindex = (\w+),\s*\.targetForm = (\d+),\s*\.baseForm = (\d+)", source):
        mega = struct.unpack_from("<32H", table, species[who] * 64)[int(after) - 1] & 0x7FFF
        if items[stone] <= LAST_STONE and MEGA_FIRST <= mega <= MEGA_LAST and (species[who], items[stone]) not in [p[:2] for p in pairs]:
            pairs.append((species[who], items[stone], int(before), int(after)))
            stones.add(stone)
    pack.add(MEGA, 0, b"".join(struct.pack("<4H", *p) for p in sorted(pairs)))
    names_of_items = (hge / "data/text/222.txt").read_text(encoding="utf-8").splitlines()
    for stone in sorted(stones, key=items.get):
        i = items[stone]
        who = next(rows[p[0]][29] for p in pairs if p[1] == i)
        pack.add(TEXT, BANK_ITEM_TEXT << 16 | i, text.encode(f"A Mega Stone. Have {who}\nhold it, and it will be able to\nMega Evolve in battle."))
        pack.add(TEXT, BANK_ITEM << 16 | i, text.encode(names_of_items[i]))
        pack.add(TEXT, BANK_ITEMS << 16 | i, text.encode(names_of_items[i] + "s"))
        png = hge / "data/graphics/item" / re.search(r"/(\w+)\.png", icons_mk[icons_mk.index("/" + stone[5:].lower() + ".png"):])[0][1:]
        pack.add(ITEM_ICON, OFFSET + 2 * i, item_icon(png))
        pack.add(ITEM_ICON, OFFSET + 2 * i + 1, palette(png))
    # the older Pokemon that became Fairies, and the type's icon
    pack.add(RETYPED, 0, b"".join(struct.pack("<3H", s, *rows[s][6:8]) for s in range(1, 494) if FAIRY in rows[s][6:8]))
    pack.add(BATTLE_GRAPHICS, FAIRY_ICON, fairy_icon())
    nickname = struct.pack("<5H", 0xFFFE, 0x0101, 2, 0, 0)
    for i, who in enumerate(("", "The wild ", "The foe\u2019s ")):
        pack.add(TEXT, BANK_BATTLE << 16 | MESSAGE_MEGA + i, text.encode(who)[:-2] + nickname + text.encode("\nMega Evolved!"))
    print(len(stones), "Mega Stones,", len(pairs), "pairs")
    if no_picture:
        print("no picture:", " ".join(no_picture))
    print("simplified evolutions:", " ".join(sorted(simplified)))
    print(len(wanted), "species and forms")
    pack.write(a.out)


if __name__ == "__main__":
    EXP = b""
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        EXP = raw_table(pathlib.Path(sys.argv[1]).resolve(), "clang", "BaseExperienceTable", "BaseExperienceTable")
    main()
