#!/usr/bin/env python3
"""Where the new Pokemon live (habitats.txt), as numbers for the game:
src/platform_pc/habitats.inc.

    habitats.py HG_ENGINE EXPANSION_PAK [--check] [--show]

It stops, and writes nothing, if a species of the pack can neither be met nor
evolved, if a map with wild Pokemon has no list, or if a list has fewer than 3
for one of the map's levels. --check: write nothing. --show: a table of every
map; --legends: the table for docs/pc_port/EXPANSION.md.
"""
import argparse
import fnmatch
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
FORMS, WILD, EVO, LEGENDS = 0xF002, 0xF00A, 0xF00C, 0xF011
MOST_AREAS, MOST_LEGENDS, FEWEST = 4, 3, 3
NORMAL, RARE = 4, 1


def species_numbers(path):
    lines, out = re.findall(r"#define\s+(\w+)[ \t]+([^/\n]+)", path.read_text()), {}
    for _ in range(8):                                  # some are sums of others
        for name, value in lines:
            words = re.findall(r"\w+|[()+]", value)
            if name not in out and all(w.isdigit() or w in out or w in "()+" for w in words):
                out[name] = sum(int(w) if w.isdigit() else out[w] for w in words if w not in "()+")
    return {n[8:]: i for n, i in out.items() if n.startswith("SPECIES_") and not n.endswith("_START")}


def read_pack(path):
    data = path.read_bytes()
    if data[:4] != b"PHGX":
        sys.exit(f"{path}: no expansion.pak")
    out = {}
    for i in range(struct.unpack_from("<I", data, 8)[0]):
        archive, member, offset, size = struct.unpack_from("<4I", data, 16 + 16 * i)
        out[archive, member] = data[offset:offset + size]
    return out


def map_levels():
    """map name: (number, levels on land, levels on the water)"""
    numbers = {a: int(b) for a, b in re.findall(r"#define\s+MAP_(\w+)\s+(\d+)", (ROOT / "include/constants/maps.h").read_text())}
    tables = {e["map"]: e for e in json.loads((ROOT / "files/fielddata/encountdata/gs_enc_data.json").read_text())["encounters"]}

    def both(x, pick):                                  # HeartGold and SoulSilver may differ
        return pick(x.values()) if isinstance(x, dict) else x

    out = {}
    for m in re.finditer(r"\[MAP_(\w+)\] = \{(.*?)\n\s*\}", (ROOT / "src/data/map_headers.h").read_text(), re.S):
        bank = re.search(r"wildEncounterBank = ENCDATA_(\w+)", m[2])[1]
        if bank == "NA":
            continue
        e = next(e for k, e in tables.items() if bank == k or bank.endswith("_" + k))
        land, water = set(), set()
        if e["land"]["rate"]:
            for x in e["land"]["mons"]:
                land |= {both(x["level"], min), both(x["level"], max)}
        for t in (e["surf"], *e["fishing"].values()):
            for x in t["mons"] if t["rate"] else ():
                water |= set(range(both(x["level"]["min"], min), both(x["level"]["max"], max) + 1))
        out[m[1]] = numbers[m[1]], land, water
    return out


def read_table(path):
    areas, legends, area = [], [], None
    for n, line in enumerate(path.read_text().splitlines(), 1):
        line = line.split("#")[0].strip()
        if line.startswith("["):
            area = {"name": line.strip("[]")}
            areas.append(area)
        elif line:
            key, _, value = line.partition(":")
            value = [x.strip() for x in value.split(",")]
            if area["name"] == "Legendary Pokemon":
                legends.append((n, key, value))
            elif key in ("maps", "land", "water") and key not in area:
                area[key] = value
            else:
                sys.exit(f"{path.name}:{n}: not understood")
    return [a for a in areas if "maps" in a], legends


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("hg_engine", type=Path)
    ap.add_argument("pack", type=Path)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--show", action="store_true")
    ap.add_argument("--legends", action="store_true")
    a = ap.parse_args()
    number = species_numbers(a.hg_engine / "include/constants/species.h")
    pack, maps, errors = read_pack(a.pack), map_levels(), []
    names = {}
    for name, i in number.items():
        names.setdefault(i, name)

    # as in the pack: species and form; the number of the form's own data
    def forms(s):
        d = pack.get((FORMS, s), b"")
        return struct.unpack(f"<{len(d) // 2}H", d)
    level, name_of = {}, {}
    for s, at, _, form in struct.iter_unpack("<HBBH", pack[WILD, 0]):
        level[s, form] = at
        name_of[s, form] = names[forms(s)[form - 1] if form else s]
    key_of = {n: k for k, n in name_of.items()}

    areas, legends = read_table(HERE / "habitats.txt")
    lists, where, homes, used = {}, defaultdict(list), [], set()
    for area in areas:
        found = []
        for pattern in area["maps"]:
            hits = [m for m in maps if fnmatch.fnmatchcase(m, pattern)]
            if not hits:
                errors.append(f"{area['name']}: no wild Pokemon on {pattern}")
            found += hits
        for kind in ("land", "water"):
            if kind not in area:
                continue
            row = []
            for x in area[kind]:
                key = key_of.get(x.lstrip("~"))
                if key is None:
                    errors.append(f"{area['name']}: {x} is not in the pack's list")
                    continue
                if key in [r[0] for r in row]:
                    errors.append(f"{area['name']}: {x} twice")
                row.append((key, RARE if x.startswith("~") else NORMAL))
                where[key].append(area["name"])
            if not 5 <= len(row) <= 8:
                errors.append(f"{area['name']}: {len(row)} species, not 5 to 8")
            first, levels = len(homes), set()
            homes += row
            for m in found:
                at = maps[m][1 if kind == "land" else 2]
                if not at:
                    if "*" not in "".join(area["maps"]) and len(area.keys() & {"land", "water"}) == 1:
                        errors.append(f"{area['name']}: {m} has no {kind}")
                    continue
                if (m, kind) in lists:
                    errors.append(f"{m}: two lists for {kind}")
                lists[m, kind] = first, len(row)
                levels |= at
                for v in sorted(at):
                    fit = sum(level[k] <= v for k, _ in row)
                    if fit < FEWEST:
                        errors.append(f"{area['name']}: only {fit} for level {v} on {m}, {kind}")
                        break
            for k, _ in row:
                if levels and level[k] > max(levels):
                    errors.append(f"{area['name']}: {name_of[k]} (level {level[k]}) never fits, highest level {max(levels)}")
                else:
                    used.add(k)
    for m, (_, land, water) in maps.items():
        for kind, at in (("land", land), ("water", water)):
            if at and (m, kind) not in lists:
                errors.append(f"{m}: no list for {kind}")
    for k, at in where.items():
        if len(set(at)) > MOST_AREAS:
            errors.append(f"{name_of[k]}: in {len(set(at))} areas: {', '.join(at)}")

    # everybody can be met, or evolves from one that can; the older ones are in the original game
    by_number = {(forms(s)[f - 1] if f else s): (s, f) for s, f in level}
    got = {n for n, k in by_number.items() if k in used} | set(range(1, 494))
    more = True
    while more:
        more = False
        for (archive, s), d in pack.items():
            if archive != EVO or s not in got:
                continue
            for _, _, target in struct.iter_unpack("<3H", d):
                t, f = target & 0x7FF, target >> 11
                t = forms(t)[f - 1] if f and f <= len(forms(t)) and forms(t)[f - 1] else t
                if t not in got:
                    got.add(t)
                    more = True
    for n, k in by_number.items():
        if n not in got:
            errors.append(f"{name_of[k]} (level {level[k]}) can not be obtained")

    # the legendary ones: the level stays that of the pack
    legend_level = {s: at for s, _, at in struct.iter_unpack("<3H", pack[LEGENDS, 0])}
    home = {}
    for n, m, row in legends:
        if m not in maps:
            errors.append(f"habitats.txt:{n}: no wild Pokemon on {m}")
            continue
        if len(row) > MOST_LEGENDS:
            errors.append(f"habitats.txt:{n}: more than {MOST_LEGENDS} on {m}")
        for x in row:
            s = number.get(x)
            if s not in legend_level or s in home:
                errors.append(f"habitats.txt:{n}: {x} is unknown or has a home already")
            home[s] = m
    errors += [f"{names[s]}: no home" for s in legend_level if s not in home]
    if len({m for _, m, _ in legends}) != len(legends):
        errors.append("the legendary ones: a map twice")
    if errors:
        sys.exit("\n".join(errors) + f"\n{len(errors)} errors")

    evolved = len(level) - len(used)
    print(f"{len(maps)} maps, {len(areas)} areas; {len(used)} of {len(level)} species and forms in the wild, {evolved} by evolution; {len(home)} legendary")
    if a.show:
        for m, (i, land, water) in sorted(maps.items(), key=lambda x: x[1][0]):
            for kind, at in (("land", land), ("water", water)):
                if at:
                    first, count = lists[m, kind]
                    print(f"{i:3} {m} {kind} {min(at)}-{max(at)}: " + ", ".join(f"{name_of[k]}{'~' if w == RARE else ''}" + (f"({level[k]})" if level[k] > min(at) else "")
                          for k, w in homes[first:first + count] if level[k] <= max(at)))
    if a.legends:
        print("| Pokemon | Place | Level |\n|---|---|---|")
        for s, at in legend_level.items():
            print(f"| {names[s]} | {home[s]} | {at} |")
    if a.check:
        return
    out = ["/* made by tools/expansion/habitats.py from habitats.txt */", "static const Home sHomes[] = { /* species, form, weight */"]
    out += [f"    {{ {k[0]}, {k[1]}, {w} }}, /* {name_of[k]} */" for k, w in homes]
    out += ["};", "", "static const Habitat sHabitats[] = { /* map, on the water, first home, homes */"]
    out += [f"    {{ {maps[m][0]}, {int(kind == 'water')}, {first}, {count} }}, /* {m} */"
            for (m, kind), (first, count) in sorted(lists.items(), key=lambda x: (maps[x[0][0]][0], x[0][1]))]
    out += ["};", "", "static const u16 sLegendHomes[][2] = { /* species, map */"]
    out += [f"    {{ {s}, {maps[m][0]} }}, /* {names[s]}: {m} */" for s, m in home.items()]
    out += ["};", ""]
    (ROOT / "src/platform_pc/habitats.inc").write_text("\n".join(out))


if __name__ == "__main__":
    main()
