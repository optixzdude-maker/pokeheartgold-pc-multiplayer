#!/usr/bin/env python3
"""The teams of the important trainers with new Pokemon (teams/*.txt) as numbers
for the game: src/platform_pc/boss_teams.inc.

    boss_teams.py HG_ENGINE [--check FILE]

A line:   trainer slot SPECIES: MOVE, MOVE, MOVE, MOVE
          trainer +level SPECIES: ...        one more at the end of the team
Trainer: number in files/poketool/trainer/trainers.json. Slot: 0 is the first.
The level stays that of the one it takes the place of. # starts a comment.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent


STARTERS = {"SPECIES_" + s for s in ("CHIKORITA", "BAYLEEF", "MEGANIUM", "CYNDAQUIL", "QUILAVA", "TYPHLOSION",
                                     "TOTODILE", "CROCONAW", "FERALIGATR")}


def numbers(path, prefix):
    return {a: int(b) for a, b in re.findall(r"#define\s+(" + prefix + r"\w+)\s+\(?(\d+)\)?", Path(path).read_text())}


def moves_of(entry):
    out = {}
    def walk(x, level=0):
        if isinstance(x, dict):
            name = x.get("move") or x.get("Move")
            if name:
                out[name] = min(out.get(name, 101), int(x.get("level", x.get("Level", 0)) or 0))
            else:
                for v in x.values():
                    walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)
        elif isinstance(x, str) and x.startswith("MOVE_"):
            out[x] = 0
    walk(entry)
    return out


def main():
    hge = Path(sys.argv[1])
    files = [Path(sys.argv[3])] if len(sys.argv) > 3 else sorted((HERE / "teams").glob("*.txt"))
    species = numbers(hge / "include/constants/species.h", "SPECIES_")
    moves = numbers(ROOT / "include/constants/moves.h", "MOVE_")
    moves.update(numbers(ROOT / "src/platform_pc/expansion_ids.h", "MOVE_"))
    learn = json.loads((hge / "data/learnsets/learnsets.json").read_text())
    trainers = json.loads((ROOT / "files/poketool/trainer/trainers.json").read_text())["trainers"]
    rows, errors, seen = [], [], set()
    for file in files:
        for n, line in enumerate(file.read_text().splitlines(), 1):
            line = line.split("#")[0].strip()
            if not line:
                continue
            def bad(text):
                errors.append(f"{file.name}:{n}: {text}   [{line}]")
            m = re.match(r"(\d+)\s+(\+?)(\d+)\s+(\w+)\s*:\s*(.+)$", line)
            if not m:
                bad("not understood")
                continue
            t, more, at, name = int(m[1]), bool(m[2]), int(m[3]), "SPECIES_" + m[4]
            party = trainers[t]["party"]
            number = species.get(name, 0)
            if not 494 <= number <= 1075:
                bad("no new species of that name")
                continue
            if trainers[t]["class"].endswith("_RED"):
                bad("Red keeps his team")
            if trainers[t]["class"].endswith("_RIVAL") and not more and at < len(party) and party[at]["species"] in STARTERS:
                bad("the rival keeps his starter")
            if not more and at >= len(party):
                bad(f"the team has only {len(party)}")
                continue
            if (t, more, at) in seen and not more:
                bad("twice the same place")
            seen.add((t, more, at))
            level = at if more else party[at]["level"]
            known, four = moves_of(learn.get(name, {})), []
            for x in m[5].split(","):
                move = "MOVE_" + x.strip()
                if move not in moves:
                    bad(f"no move {move}")
                elif move not in known:
                    bad(f"{name} does not learn {move}")
                elif known[move] > level:
                    bad(f"{name} learns {move} at level {known[move]}, it is {level}")
                four.append(moves.get(move, 0))
            if len(four) > 4 or len(set(four)) != len(four):
                bad("up to four different moves")
            four = (four + [0] * 4)[:4]
            rows.append((t, 6 if more else at, level if more else 0, number, four, m[4], trainers[t]["name"].replace("{TRNAME}", "")))
    print("\n".join(errors) or f"{len(rows)} Pokemon, all good")
    if errors:
        return 1
    if len(sys.argv) <= 2:
        rows.sort(key=lambda r: r[:2])
        out = ["/* Made by tools/expansion/boss_teams.py from tools/expansion/teams: trainer, place", " * (6: one more), its level, species, moves. */"]
        out += ["{ %d, %d, %d, %d, { %d, %d, %d, %d } }, /* %s: %s */" % (*r[:4], *r[4], r[6], r[5].capitalize()) for r in rows]
        (ROOT / "src/platform_pc/boss_teams.inc").write_text("\n".join(out) + "\n", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
