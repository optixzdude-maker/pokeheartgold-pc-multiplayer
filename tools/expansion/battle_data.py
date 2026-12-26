"""Moves of generations 5 to 9 for expansion.pak: their data, texts, effect
scripts and animations, from hg-engine. Used by build_pack.py.

hg-engine's battle scripts run in this game as they are: the numbers of the
commands, variables and messages are the same up to those of the ROM. Commands
that only hg-engine has get 1000 added to their number and are run by
src/platform_pc/new_moves.c. What hg-engine does in its own C code after a move
is written here as a script where one can do it (OWN_EFFECTS).
"""
import concurrent.futures
import pathlib
import re
import shutil
import struct
import subprocess
import tempfile

LAST_OLD_MOVE, FIRST_EFFECT, FIRST_SUBSCRIPT, FIRST_SUBANIM = 467, 277, 297, 50
FIRST_POINTER, OWN_SUBSCRIPT = 145, 900
HIT = "CalcCrit\nCalcDamage\nEnd"
FAIL = "UpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_MOVE_STATUS_FLAGS, MOVE_STATUS_FAILED\nEnd"


def indirect(flags, then=HIT):
    return f"UpdateVar OPCODE_SET, BSCRIPT_VAR_SIDE_EFFECT_FLAGS_INDIRECT, {flags}\n{then}"


def direct(flags):
    return f"UpdateVar OPCODE_SET, BSCRIPT_VAR_SIDE_EFFECT_FLAGS_DIRECT, {flags}\nEnd"


FOE, SELF, ON_HIT = "MOVE_SIDE_EFFECT_TO_DEFENDER", "MOVE_SIDE_EFFECT_TO_ATTACKER", "MOVE_SIDE_EFFECT_ON_HIT"
P = "MOVE_SUBSCRIPT_PTR_"

# subscripts of ours; they follow hg-engine's in the list of side effects

UPDATE_HP = "UpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_BATTLE_STATUS, BATTLE_STATUS_NO_BLINK\nCall BATTLE_SUBSCRIPT_UPDATE_HP\nEnd"
OWN_SUBSCRIPTS = {
    "OWN_FORCE_SWITCH": "CompareMonDataToValue OPCODE_EQU, BATTLER_CATEGORY_DEFENDER, BMON_DATA_HP, 0, _x\n"
                        "GoToSubscript BATTLE_SUBSCRIPT_FORCE_TARGET_TO_SWITCH_OR_FLEE\n_x:\nEnd",
    "OWN_RECOIL_HALF_HP": "GoToSubscript BATTLE_SUBSCRIPT_RECOIL_HALF_MAX_HP",
    "OWN_MEAN_LOOK_IF_ALIVE": "CompareMonDataToValue OPCODE_EQU, BATTLER_CATEGORY_DEFENDER, BMON_DATA_HP, 0, _x\n"
                              "GoToSubscript BATTLE_SUBSCRIPT_MEAN_LOOK\n_x:\nEnd",
    # the user goes back after the effect; hg-engine does the end of these in its own code
    "OWN_PARTING_SHOT": "Call BATTLE_SUBSCRIPT_ATK_SP_ATK_DOWN\n"
                        "UpdateVarFromVar OPCODE_SET, BSCRIPT_VAR_MSG_BATTLER_TEMP, BSCRIPT_VAR_BATTLER_ATTACKER\n"
                        "GoToSubscript BATTLE_SUBSCRIPT_HANDLE_PARTING_SHOT",
    "OWN_SHED_TAIL": lambda hge: shed_tail(hge),
    "OWN_CHILLY_RECEPTION": "UpdateVarFromVar OPCODE_SET, BSCRIPT_VAR_MSG_BATTLER_TEMP, BSCRIPT_VAR_BATTLER_ATTACKER\n"
                            "GoToSubscript BATTLE_SUBSCRIPT_HANDLE_PARTING_SHOT",
    # these four are run by src/platform_pc/new_abilities.c, by number: OWN_SUBSCRIPT + place in this list
    "OWN_CURSED_BODY": "PrintMessage 1339, TAG_NICKNAME_MOVE, BATTLER_CATEGORY_ATTACKER, BATTLER_CATEGORY_ATTACKER\nWait\nWaitButtonABTime 30\nEnd",
    "OWN_TOXIC_DEBRIS": "PrintMessage 1063, TAG_NONE_SIDE, BATTLER_CATEGORY_ATTACKER\nWait\nWaitButtonABTime 30\nEnd",
    "OWN_SWAP_ABILITIES": "PrintMessage 559, TAG_NICKNAME, BATTLER_CATEGORY_DEFENDER\nWait\nWaitButtonABTime 30\nEnd",
    "OWN_STRONG_WINDS": "PrintMessage 1449, TAG_NONE\nWait\nWaitButtonABTime 30\nEnd",
    # and these by more_moves.c
    "OWN_SAY": "PrintBufferedMessage\nWait\nWaitButtonABTime 30\nEnd",
    "OWN_SAY_HP": "PrintBufferedMessage\nWait\nWaitButtonABTime 30\n" + UPDATE_HP,
    "OWN_GO_BACK": "GoToSubscript BATTLE_SUBSCRIPT_HANDLE_PARTING_SHOT",
    "OWN_IMPOSTER": "UpdateVar OPCODE_SET, BSCRIPT_VAR_MSG_MOVE_TEMP, MOVE_TRANSFORM\nPlayMoveAnimationOnMons BATTLER_CATEGORY_MSG_TEMP, BATTLER_CATEGORY_ATTACKER, BATTLER_CATEGORY_DEFENDER\n"
                    "Wait\nTransform\nPrintMessage 345, TAG_NICKNAME_POKE, BATTLER_CATEGORY_ATTACKER, BATTLER_CATEGORY_DEFENDER\nWait\nWaitButtonABTime 30\nEnd",
    "OWN_UNMASK": "Call BATTLE_SUBSCRIPT_FORM_CHANGE\nHealthbarSlideIn BATTLER_CATEGORY_MSG_TEMP\nWait\nEnd",
}
# a move that src/platform_pc/more_moves.c does: command 1500 jumps if it fails
OWN_MOVE = ("PrintAttackMessage\nWait\nWaitButtonABTime 30\n.long 1500\n.long (((_fail - .) / 4) - 1)\nPlayMoveAnimation BATTLER_CATEGORY_ATTACKER\nWait\n"
            "PrintBufferedMessage\nWait\nWaitButtonABTime 30\n")
OWN_MOVE_FAILS = "\n_fail:\nUpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_MOVE_STATUS_FLAGS, MOVE_STATUS_FAILED\nEnd"
OWN_EFFECTS = {
    430: OWN_MOVE + "End" + OWN_MOVE_FAILS,
    431: OWN_MOVE + "SetHealthbarStatus BATTLER_CATEGORY_DEFENDER, 0\n" + UPDATE_HP + OWN_MOVE_FAILS,
    307: HIT, 308: HIT, 374: FAIL, 375: FAIL, 391: FAIL, 392: HIT, 398: FAIL, 407: FAIL,
    337: direct(f"{FOE}|{P}SP_ATTACK_DOWN_2_STAGES"),
    351: indirect(f"{ON_HIT}|OWN_MEAN_LOOK_IF_ALIVE"), 352: indirect(f"{ON_HIT}|OWN_MEAN_LOOK_IF_ALIVE"),
    353: "UpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_SIDE_CONDITION_TARGET, SIDE_CONDITION_STEALTH_ROCKS\n" + HIT,
    354: "TrySpikes _x\n_x:\n" + HIT,
    360: indirect(f"{SELF}|{ON_HIT}|{P}SP_ATTACK_DOWN_1_STAGE"),
    372: HIT, 387: "UpdateTerrainOverlay TRUE, _x\n_x:\n" + HIT, 390: indirect(f"{ON_HIT}|{P}CLEAR_SMOG"),
    393: indirect(f"{ON_HIT}|{P}REMOVE_USER_FIRE_TYPE"), 394: indirect(f"{ON_HIT}|{P}REMOVE_USER_ELECTRIC_TYPE"),
    395: indirect(f"{ON_HIT}|OWN_FORCE_SWITCH"),
    397: direct(f"{SELF}|{P}DEFENSE_UP_2_STAGES"), 401: HIT,
    402: "UpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_BATTLE_STATUS, BATTLE_STATUS_IGNORE_TYPE_EFFECTIVENESS\n"
         "UpdateMonDataFromVar OPCODE_GET, BATTLER_CATEGORY_ATTACKER, BMON_DATA_HP, BSCRIPT_VAR_DAMAGE\n"
         "UpdateVar OPCODE_MUL, BSCRIPT_VAR_DAMAGE, -1\n"
         "UpdateVar OPCODE_SET, BSCRIPT_VAR_CALC_TEMP, 0x10000000\n"
         "UpdateVarFromVar OPCODE_LEFT_SHIFT, BSCRIPT_VAR_CALC_TEMP, BSCRIPT_VAR_BATTLER_ATTACKER\n"
         "UpdateVarFromVar OPCODE_FLAG_ON, BSCRIPT_VAR_BATTLE_STATUS, BSCRIPT_VAR_CALC_TEMP\n"
         "UpdateMonData OPCODE_SET, BATTLER_CATEGORY_ATTACKER, BMON_DATA_HP, 0\n"
         "UpdateVar OPCODE_SET, BSCRIPT_VAR_HP_CALC, 32767\nUpdateHealthBar BATTLER_CATEGORY_ATTACKER\nEnd",
    403: indirect(f"{ON_HIT}|OWN_RECOIL_HALF_HP"), 408: indirect(f"{ON_HIT}|OWN_RECOIL_HALF_HP"),
    409: direct(f"{FOE}|MOVE_SIDE_EFFECT_CHECK_HP|{P}MEAN_LOOK"),
    410: indirect(f"{FOE}|{P}SPEED_DOWN_1_STAGE"),
    304: direct(f"{ON_HIT}|OWN_SHED_TAIL"),
    389: direct(f"{FOE}|OWN_PARTING_SHOT"),
    422: "PrintAttackMessage\nWait\nWaitButtonABTime 30\nPlayMoveAnimation BATTLER_CATEGORY_ATTACKER\nWait\n"
         "Call BATTLE_SUBSCRIPT_HANDLE_HAIL_TEMPORARY\n" + direct(f"{SELF}|OWN_CHILLY_RECEPTION"),
    420: direct(f"{FOE}|{P}SP_ATTACK_DOWN_1_STAGE"), 421: direct(f"{SELF}|{P}SP_DEFENSE_UP_1_STAGE"),
}
SHED_TAIL_END = """
    UpdateVarFromVar OPCODE_SET, BSCRIPT_VAR_BATTLER_SWITCH, BSCRIPT_VAR_BATTLER_ATTACKER
    TryRestoreStatusOnSwitch BATTLER_CATEGORY_ATTACKER, _111
    UpdateMonData OPCODE_SET, BATTLER_CATEGORY_ATTACKER, BMON_DATA_STATUS, STATUS_NONE

_111:
    DeletePokemon BATTLER_CATEGORY_ATTACKER
    Wait
    HealthbarSlideOut BATTLER_CATEGORY_ATTACKER
    Wait
    UpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_BATTLE_STATUS_2, BATTLE_STATUS2_UTURN
    UpdateVar OPCODE_FLAG_OFF, BSCRIPT_VAR_BATTLE_STATUS, BATTLE_STATUS_SYNCRONIZE
    UpdateVar OPCODE_SET, BSCRIPT_VAR_SIDE_EFFECT_MON_SELF_TURN_STATUS_FLAGS, SELF_TURN_FLAG_CLEAR
    GoToSubscript BATTLE_SUBSCRIPT_SHOW_PARTY_LIST

"""
# what is said while a move is charged; the game's own scripts start the charge like this
SAME_MESSAGE = {619: 799, 695: 804, 698: 807, 701: 810}       # rain, sand, sun, hail
CHARGE_MESSAGE = {318: 1436, 324: 1477, 325: 1477, 363: 1533, 364: 1536}
# moves hg-engine has without an effect, with the nearest one
MORE_MOVES = ("WONDER_ROOM MAGIC_ROOM ION_DELUGE FAIRY_LOCK COURT_CHANGE TRICK_OR_TREAT FORESTS_CURSE REFLECT_TYPE POWDER ELECTRIFY TELEKINESIS TOPSY_TURVY INSTRUCT "
              "TEATIME CORROSIVE_GAS DOODLE REVIVAL_BLESSING WIDE_GUARD QUICK_GUARD MAT_BLOCK CRAFTY_SHIELD").split()
# their messages (bank 197, as in more_moves.c): three each, ours, a wild one, the foe's
MORE_TEXTS = [" changed its type!", "\nwas hurled into the air!", "\nhad its stat changes reversed!", "\nis full of electricity!", "\nis covered in powder!", "\nis back in the fight!",
              "\nlost its item to the gas!", "\ncopied the Ability!", "\nprotected its team!", "\njoined in the dance!", "\nfollowed the instructions!", "\nwas cured!",
              "\nchewed its Berry again!", "\nfilled its cheeks!", "\nspat out its catch!", "\nharvested its {}!", "\nshared its {}!", "\nis not what it seemed!",
              "\nis ready for more!", "\nwas hit by the exploding powder!", "\nlost all its stat changes!", "\nwas hurt!", "\nate its Berry!", "\nstole the {}!"]
MORE_PLAIN_TEXTS = ["Defense and Sp. Def\nhave changed places!", "The strange room is gone!", "Items cannot do anything now!", "Electricity rains down\non the battlefield!",
                    "Nobody can leave\nduring the next turn!", "The two sides have\nchanged places!"]
NEAREST_EFFECT = {"PURIFY": 431, **{n: 430 for n in MORE_MOVES}, "ROTOTILLER": 295, "FLOWER_SHIELD": 11, "MAGNETIC_FLUX": 206, "GEAR_UP": 295, "FLORAL_HEALING": 379, "TAR_SHOT": 20, "NO_RETREAT": 344,
                  "JUNGLE_HEALING": 383, "LUNAR_BLESSING": 383, "CHILLY_RECEPTION": 422, "DRAGON_CHEER": 47, "EERIE_IMPULSE": 337, "CONFIDE": 420, "AROMATIC_MIST": 421, "HYPERSPACE_HOLE": 0, "EXTREME_EVOBOOST": 344}
# the colour of the field when a terrain starts (its picture is not changed)
TERRAIN_COLOR = {"GRASSY": "8, 31, 8", "MISTY": "31, 16, 31", "ELECTRIC": "31, 31, 8", "PSYCHIC": "20, 8, 31"}
# whole effects that the game already has under another number
SAME_EFFECT = {319: 164}


def clang(cc, kind):
    """The command: clang, or the one inside of zig (kind: cc or clang)."""
    return [cc, kind] if pathlib.Path(cc).stem == "zig" else [cc]


class Scripts:
    """Assembles battle scripts with clang."""

    def __init__(self, hge, cc):
        self.hge, self.cc, self.dir = hge, cc, pathlib.Path(tempfile.mkdtemp())
        inc = self.dir / "asm/include"
        inc.mkdir(parents=True)
        for p in (hge / "asm/include").glob("*.inc"):
            shutil.copy(p, inc)
        (inc / "interop_macros.inc").write_text(".equ FALSE, 0\n.equ TRUE, 1\n")
        text = (inc / "battle_commands.inc").read_text(errors="replace")
        self.sizes = {}
        out = []
        for part in re.split(r"(?m)^(?=\s*\.macro )", text):
            m = re.search(r"\.long (\d+)", part)
            if m and int(m[1]) >= 225:
                part = part[:m.start()] + f".long {int(m[1]) + 1000}" + part[m.end():]
                self.sizes[int(m[1]) + 1000] = part.count(".long")
            out.append(part)
        (inc / "battle_commands.inc").write_text("".join(out))
        # one that is written without its argument leaves out that word
        used = "\n".join(p.read_text(errors="replace") for p in (hge / "data/battle_scripts").glob("*/*.s"))
        for name, rest, n in re.findall(r"\.macro (\w+)([^\n]*)\n[^\n]*\.long (\d+)", "".join(out)):
            if int(n) in self.sizes and "=" not in rest and "arg_0" in rest and re.search(rf"^\s*{name}\s*(//.*)?$", used, re.M):
                self.sizes[int(n)] = 1

    def assemble(self, job):
        path, own = job
        name = self.dir / f"{abs(hash(str(job)))}.s"
        if own is None:
            text = (self.hge / path).read_text(errors="replace")
            m = re.search(r"effect_script_0(\d+)", path)
            # hg-engine changed these lines; the game has the words elsewhere
            text = re.sub(r"PrintMessage (\d+)(?=, TAG_NONE\b)", lambda p: f"PrintMessage {SAME_MESSAGE.get(int(p[1]), p[1])}", text)
            if "subscript_0469_" in path:             # hg-engine asks for the next one in its own code
                text = re.sub(r"(SELF_TURN_FLAG_CLEAR\n)", r"\1    GoToSubscript BATTLE_SUBSCRIPT_SHOW_PARTY_LIST\n", text)
            if m and int(m[1]) in CHARGE_MESSAGE:
                text = re.sub(r"(?=    UpdateVar OPCODE_FLAG_ON, BSCRIPT_VAR_BATTLE_STATUS, BATTLE_STATUS_CHARGE_TURN)",
                              f"    BufferMessage {CHARGE_MESSAGE[int(m[1])]}, TAG_NICKNAME, BATTLER_CATEGORY_ATTACKER\n"
                              "    UpdateVar OPCODE_SET, BSCRIPT_VAR_SIDE_EFFECT_FLAGS_DIRECT, MOVE_SIDE_EFFECT_TO_ATTACKER|MOVE_SUBSCRIPT_PTR_VANISH_CHARGE_TURN\n", text)
        else:
            text = '#include "constants/battle_constants.h"\n#include "own.h"\n.include "battle_commands.inc"\n.data\n_000:\n' + own + "\n"
        name.write_text(text)
        obj = name.with_suffix(".o")
        r = subprocess.run([*clang(self.cc, "clang"), "-target", "armv5te-none-eabi", "-c", "-x", "assembler-with-cpp", f"-I{self.dir}", f"-I{self.dir}/asm/include",
                            f"-I{self.hge}/include", f"-I{self.hge}", "-o", str(obj), str(name)], cwd=self.dir, capture_output=True, text=True)
        if r.returncode:
            return path, None, r.stderr[:300]
        elf = obj.read_bytes()
        table, count = struct.unpack_from("<I", elf, 32)[0], struct.unpack_from("<H", elf, 48)[0]
        if any(struct.unpack_from("<I", elf, table + 40 * i + 4)[0] in (4, 9) for i in range(count)):
            return path, None, "a name that is not known"
        return path, data_section(elf), None

    def all(self, jobs):
        with concurrent.futures.ThreadPoolExecutor() as pool:
            return list(pool.map(self.assemble, jobs))


def shed_tail(hge):
    """hg-engine's script, with the end that Baton Pass has in the game."""
    text = next((hge / "data/battle_scripts/subscripts").glob("subscript_0355_*.s")).read_text()
    text = text[text.index("_000:") + 5:]
    return text[:text.index("_111:")] + SHED_TAIL_END + text[text.index("_137:"):]


def data_section(elf):
    table, = struct.unpack_from("<I", elf, 32)
    count, names = struct.unpack_from("<HH", elf, 48)
    s = [struct.unpack_from("<10I", elf, table + 40 * i) for i in range(count)]
    for h in s:
        if elf[s[names][4] + h[0]:].split(b"\0")[0] == b".data":
            return elf[h[4]:h[4] + h[5]]
    return b""


class Animations:
    """Assembles the armips sources of the move animations: words only."""

    def __init__(self, hge):
        self.names, self.macros = {}, {}
        for f in ("constants.s", "animscriptcmd.s", "movemacros.s"):
            p = hge / "armips/include" / f
            if p.exists():
                self.scan(p.read_text(errors="replace"))
        for f in sorted((hge / "include/constants").glob("*.h")):
            for n, v in re.findall(r"(?m)^#define\s+(\w+)\s+\(?\s*(\d+|0x[0-9A-Fa-f]+)\s*\)?\s*(?://.*)?$", open(f, errors="replace").read()):
                self.names.setdefault(n, int(v, 0))

    def scan(self, text):
        macro = None
        for line in text.splitlines():
            line = re.sub(r"(//|;).*", "", line).strip()
            m = re.match(r"\.macro\s+(\w+)\s*,?\s*(.*)$", line)
            if m:
                macro = [a.strip() for a in m[2].split(",") if a.strip()], []
                self.macros[m[1]] = macro
            elif line == ".endmacro":
                macro = None
            elif macro is not None:
                macro[1].append(line)
            else:
                m = re.match(r"(?:\.definelabel\s+)?(\w+)\s*(?:equ|,)\s*(.+)$", line)
                if m:
                    try:
                        self.names[m[1]] = eval(m[2], {}, self.names)
                    except Exception:
                        pass

    def value(self, text, env, here):
        text = text.strip()
        text = re.sub(r"(?<![\w.)])\.(?!\w)", str(here), text)
        return eval(re.sub("/+", "//", text).replace("&&", " and ").replace("||", " or "), {}, env)

    def expand(self, lines, env, out, labels):
        skip = []
        for line in lines:
            line = re.sub(r"(//|;).*", "", line).strip()
            if not line:
                continue
            m = re.match(r"\.(if|else|endif|ifdef|ifndef)\b\s*(.*)", line)
            if m:
                if m[1] == "if":
                    skip.append(not (all(not s for s in skip) and self.value(m[2], {**self.names, **env}, 0)))
                elif m[1] in ("ifdef", "ifndef"):
                    skip.append((m[2] in self.names) == (m[1] == "ifndef"))
                elif m[1] == "else":
                    skip[-1] = not skip[-1]
                else:
                    skip.pop()
                continue
            if any(skip):
                continue
            m = re.match(r"(\w+)\s+equ\s+(.+)", line)
            if m:
                env[m[1]] = self.value(m[2], {**self.names, **env}, 0)
                continue
            m = re.match(r"(\w+):\s*(.*)", line)
            if m:
                labels[m[1]] = len(out) * 4
                line = m[2]
                if not line:
                    continue
            if line.startswith((".nds", ".thumb", ".include", ".create", ".close", ".align")):
                continue
            if line.startswith(".word"):
                for w in line[5:].split(","):
                    out.append((w, dict(env)))
                continue
            name, _, rest = line.partition(" ")
            if name not in self.macros:
                raise ValueError(f"unknown {name}")
            params, body = self.macros[name]
            args = [a.strip() for a in rest.split(",")] if rest.strip() else []
            inner = {}
            for p, a in zip(params, args):
                try:
                    inner[p] = self.value(a, {**self.names, **env}, 0)
                except NameError:
                    inner[p] = env.get(a, Label(a))
            self.expand(body, inner, out, labels)

    def assemble(self, text):
        out, labels = [], {}
        text = re.sub(r"changepermanentbg BATTLE_BG_(\w+)_TERRAIN.*", lambda m: f"flashscreencolor {TERRAIN_COLOR[m[1]]}\n    waitstate", text)
        self.expand(re.sub(r"/\*.*?\*/", "", text, flags=re.S).splitlines(), {}, out, labels)
        words = []
        for i, (w, env) in enumerate(out):
            env = {k: labels[v] if isinstance(v, Label) else v for k, v in env.items()}
            words.append(int(self.value(w, {**self.names, **labels, **env}, i * 4)) & 0xFFFFFFFF)
        return struct.pack(f"<{len(words)}I", *words)


class Label(str):
    pass


def moves(hge, cc, run_c, last):
    """(effect...unk bytes, name, description) by number."""
    rows = run_c(hge, cc, r"""
#include <stdio.h>
#include "include/config.h"
#include "data/Moves.c"
int main(void) { for (int i = 1; i <= %d; i++) { const MoveSourceEntry *m = &sMoveSource[i]; const unsigned char *d = (const unsigned char *)&m->data;
printf("%%d\t%%d\t%%d\t%%d\t%%d\t%%d\t%%d\t%%d\t%%d\t%%d\t%%d\t%%s\t%%s\n", i, m->data.effect, m->data.split, m->data.power, m->data.type, m->data.accuracy, m->data.pp,
 m->data.effectChance, m->battle.target, m->battle.priority, m->battle.flags, m->names.name ? m->names.name : "-", m->description ? m->description : ""); } return 0; }""" % last)
    out = {}
    for line in rows.decode("utf-8").splitlines():
        f = line.split("\t")
        out[int(f[0])] = [int(x) for x in f[1:11]] + f[11:13]
    return out


def message(text, encode):
    """hg-engine's text with its {STRVAR_1 kind, number, 0} marks, or None."""
    out = b""
    for part in re.split(r"(\{[^}]*\}|\\[nrf])", text):
        m = re.match(r"\{STRVAR_1 (\d+), (\d+), (\d+)\}", part)
        if m:
            out += struct.pack("<5H", 0xFFFE, 0x100 | int(m[1]), 2, int(m[2]), int(m[3]))
        elif part in ("\\n", "\\r", "\\f"):
            out += struct.pack("<H", {"\\n": 0xE000, "\\r": 0x25BC, "\\f": 0x25BD}[part])
        elif part.startswith(("{", "\\")):
            return None
        elif part:
            out += encode(part)[:-2]
    return out + b"\xff\xff"


def pointers(hge, cc, run_c, names):
    """The subscript of each side effect from FIRST_POINTER on."""
    code = '#include <stdio.h>\n#include "include/config.h"\n#include "include/constants/battle_script_constants.h"\nint main(void){\n'
    return run_c(hge, cc, code + "".join(f'printf("%d\\n",(int)({n}));' for n in names) + "return 0;}").split()


def add_to(pack, hge, cc, run_c, encode, last_move, archives):
    a = archives
    table = re.search(r"MOVE_SUBSCRIPT_PTR_NONE\](.*?)\};", (hge / "src/moves.c").read_text(errors="replace"), re.S)[1]
    subs = re.findall(r"\[(MOVE_SUBSCRIPT_PTR_\w+)\]\s*=\s*(BATTLE_SUBSCRIPT_\w+)", table)
    keys = [int(x) for x in pointers(hge, cc, run_c, [k for k, _ in subs])]
    vals = [int(x) for x in pointers(hge, cc, run_c, [v for _, v in subs])]
    side = {k: v for k, v in zip(keys, vals) if k >= FIRST_POINTER}
    OWN_POINTERS = list(OWN_SUBSCRIPTS)
    first_own = max(side) + 1
    s = Scripts(hge, cc)
    (s.dir / "own.h").write_text("".join(f"#define {n} {first_own + i}\n" for i, n in enumerate(OWN_POINTERS)))
    for i, n in enumerate(OWN_POINTERS):
        side[first_own + i] = OWN_SUBSCRIPT + i
    listing = [side.get(i, 0) for i in range(FIRST_POINTER, max(side) + 1)]
    pack.add(a["SIDE_EFFECTS"], 0, struct.pack(f"<{len(listing)}H", *listing))
    s.sizes[1500] = 2
    pack.add(a["COMMAND_SIZES"], 0, struct.pack(f"<{max(s.sizes) - 1224}H", *[s.sizes.get(i, 1) for i in range(1225, max(s.sizes) + 1)]))

    jobs, where = [], {}
    for kind, archive, first in (("effects", a["EFFECT_SCRIPT"], FIRST_EFFECT), ("subscripts", a["SUBSCRIPT"], FIRST_SUBSCRIPT)):
        for p in sorted((hge / "data/battle_scripts" / kind).glob("*.s")):
            n = int(re.search(r"_(\d{4})_", p.name)[1])
            if n >= first and not (kind == "effects" and n in OWN_EFFECTS):
                job = str(p.relative_to(hge))
                jobs.append((job, None))
                where[job] = archive, n
    for n, text in OWN_EFFECTS.items():
        jobs.append((f"own effect {n}", text))
        where[f"own effect {n}"] = a["EFFECT_SCRIPT"], n
    for i, n in enumerate(OWN_POINTERS):
        jobs.append((n, OWN_SUBSCRIPTS[n](hge) if callable(OWN_SUBSCRIPTS[n]) else OWN_SUBSCRIPTS[n]))
        where[n] = a["SUBSCRIPT"], OWN_SUBSCRIPT + i
    missing = set()
    for path, data, error in s.all(jobs):
        if data is None:
            print("script left out:", path, error.splitlines()[0][-120:])
            missing.add(where[path])
            if where[path][0] == a["SUBSCRIPT"]:
                pack.add(*where[path], s.assemble(("end", "End"))[1])
        elif len(data) >= 1600:
            print("script too long:", path)
            missing.add(where[path])
        else:
            pack.add(*where[path], data)
    # which moves are sounds, punches and so on
    kinds = {}
    calc = (hge / "src/battle/other_battle_calculators.c").read_text(errors="replace") + (hge / "src/battle/battle_pokemon.c").read_text(errors="replace")
    for bit, table in enumerate(("SoundBasedMoveList", "PunchingMoveTable", "BitingMoveTable", "PulseMoveTable", "SlicingMoveTable", "PowderMoveList",
                                 "BallAndBombMoveList", "WindMoveTable", "TriageMovesList")):
        for name in re.findall(r"^\s*(MOVE_\w+)", re.search(rf"\b{table}\[\w*\] = \{{(.*?)\}};", calc, re.S)[1], re.M):
            kinds[name] = kinds.get(name, 0) | 1 << bit
    numbers = [int(x) for x in run_c(hge, cc, '#include <stdio.h>\n#include "include/config.h"\n#include "include/constants/moves.h"\nint main(void){'
                                     + "".join(f'printf("%d\\n",{n});' for n in kinds) + "return 0;}").split()]
    for n, bits in zip(numbers, kinds.values()):
        if 0 < n <= last_move:
            pack.add(a["MOVE_KIND"], n, struct.pack("<H", bits))
    # every move starts with "go to the effect's script"
    go = s.assemble(("go", "GoToEffectScript"))[1]

    table = moves(hge, cc, run_c, last_move)
    by_number = {int(v): k for k, v in re.findall(r"#define MOVE_(\w+)\s+\(?(\d+)", (hge / "include/constants/moves.h").read_text())}
    anims, particles = Animations(hge), hge / "rawdata/move_spa"
    for n in range(LAST_OLD_MOVE + 1, last_move + 1):
        effect, split, power, kind, acc, pp, chance, target, priority, flags, name, text = table[n]
        effect = NEAREST_EFFECT.get(by_number.get(n), SAME_EFFECT.get(effect, effect))
        if by_number.get(n) == "HARD_PRESS":
            power = 1                       # counted in new_moves.c
        if 760 <= n <= 777:                 # Max Moves: all in powers.c
            effect, chance = 0, 0
        if (a["EFFECT_SCRIPT"], effect) in missing:
            effect, chance = 0, 0
        if target == 8 | 16:                    # "everyone": the game cannot let the player choose that
            target = 16
        pack.add(a["MOVE_DATA"], n, struct.pack("<HBBBBBBHbBBBH", effect, split, power, kind, acc, pp, chance, target, priority, flags, 0, 0, 0))
        pack.add(a["MOVE_SCRIPT"], n, go)
        pack.add(a["TEXT"], a["BANK_MOVE"] << 16 | n, encode(name))
        pack.add(a["TEXT"], a["BANK_MOVE_CAPS"] << 16 | n, encode(name.upper()))
        pack.add(a["TEXT"], a["BANK_MOVE_TEXT"] << 16 | n, encode(re.sub(r"\\[nr]", "\n", text)))
        used = encode(" used\n" + name + "!")
        nick = struct.pack("<5H", 0xFFFE, 0x0101, 2, 0, 0)
        for i, who in enumerate(("", "The wild ", "The foe’s ")):
            pack.add(a["TEXT"], a["BANK_USED"] << 16 | n * 3 + i, encode(who)[:-2] + nick + used)
        p = hge / f"armips/move/move_anim/{n:03}.s"
        try:
            pack.add(a["MOVE_ANIM"], n, anims.assemble(p.read_text(errors="replace")))
        except Exception as e:
            print("animation left out:", name, repr(e)[:100])
    for p in sorted((hge / "armips/move/move_sub_anim").glob("*.s")):
        if int(p.stem) >= FIRST_SUBANIM:
            try:
                pack.add(a["SUB_ANIM"], int(p.stem), anims.assemble(p.read_text(errors="replace")))
            except Exception as e:
                print("animation left out:", p.name, repr(e)[:100])
    for p in particles.iterdir():
        pack.add(a["PARTICLES"], int(p.name.split("_")[1]), p.read_bytes())
    nick, thing = struct.pack("<5H", 0xFFFE, 0x0101, 2, 0, 0), struct.pack("<5H", 0xFFFE, 0x0108, 2, 1, 0)
    for k, words in enumerate(MORE_TEXTS):
        a1, _, a2 = words.partition("{}")
        for i, who in enumerate(("", "The wild ", "The foe’s ")):
            pack.add(a["TEXT"], a["BANK_BATTLE"] << 16 | 3100 + 3 * k + i,
                     encode(who)[:-2] + nick + encode(a1)[:-2] + (thing + encode(a2) if a2 else b"\xff\xff"))
    for k, words in enumerate(MORE_PLAIN_TEXTS):
        pack.add(a["TEXT"], a["BANK_BATTLE"] << 16 | 3180 + k, encode(words))
    lines = (hge / "data/text/197.txt").read_text(encoding="utf-8").splitlines()
    for i in range(1276, len(lines)):
        data = message(lines[i], encode)
        if data:
            pack.add(a["TEXT"], a["BANK_BATTLE"] << 16 | i, data)
    return table
