# Generations 5 to 9 and Mega Evolution

The game stays the original until a file named `expansion.pak` sits next to the
executable. With it:

- **the Pokemon of generations 5 to 9**: pictures, icons, followers, stats, types,
  cries, moves, evolutions, Pokedex pages. Regional forms too.
- **in the wild**: 25 of 100 encounters are new ones, a few species for each map,
  always the same ones, fitting the level (`config.ini`, `[options]`,
  `new_pokemon = 25`; 0 turns wild ones and those of trainers off).
- **trainers**: everybody but Red has new Pokemon. Rivals, Gym Leaders, the
  Elite Four, Lance, Team Rocket's executives, Eusine, the Kimono Girls and the
  partners have some chosen by hand next to the ones they are known for
  (`tools/expansion/teams/*.txt`; `tools/expansion/boss_teams.py` checks them and
  writes `src/platform_pc/boss_teams.inc`). An ordinary trainer has at least one
  of like strength, about half of all their Pokemon. Levels stay the same. The
  important ones, and 1 in 4 of the others, have a Mega Stone for a Pokemon of
  level 30 or more that can use one. Kept as they were: Red, the very first
  battle with the rival, and Lance's Dragonite in the Rocket hideout.
- **legendary Pokemon**: 88, each at home on one map (table below). There, 1 in 50
  encounters is the legendary one, from 8 badges (level 50) or 16 badges (level
  65) on, until it is caught.
- **the moves of generations 5 to 9** (Z-Moves and Max Moves apart), about 400 of
  them with their animations; the older Pokemon learn those that they learn in
  later games, too.
- **the Fairy type**, also for the older Pokemon and moves that changed to it.
- **Mega Evolution**: Mega Stones, 9800 each, at the battle counters of the
  department stores (Goldenrod 3F, Celadon 5F), with the items for the new
  evolutions and the Red and Blue Orb. Give the stone to the Pokemon and press
  **START** (Enter) in the move menu before you choose the move. Once per
  trainer and battle. Rayquaza needs no stone but the move Dragon Ascent (Move
  Reminder). Kyogre with the Blue Orb and Groudon with the Red Orb change by
  themselves.
- **Sylveon**: Eevee with much friendship and a Fairy move (Baby-Doll Eyes, level 15).

Players who are connected need the same `expansion.pak`, or none, and the same
version of the game. A save with new Pokemon needs the file: without it the game
says so and stops, the save is not touched.

- **Hidden Abilities**: about 1 in 10 wild Pokemon has its own.
- **Terastal, Dynamax, Z-Moves**: START in the move menu goes through what is
  possible now. One power (Mega Evolution counts) per trainer and battle.
  Terastal needs the Tera Orb and Dynamax the Dynamax Band in the Bag; a Z-Move
  needs the Z-Crystal of the move's type in the hands of the Pokemon. They are
  sold with the Mega Stones. Gym Leaders and the like without a Mega Stone
  Terastallize their last Pokemon from level 30 on.
- **Evolutions with a condition**: Primeape uses Rage Fist 20 times; Pawmo,
  Bramblin and Rellor walk 1000 steps as the first of the team; Galarian
  Farfetch'd lands 3 critical hits in one battle; Sliggoo levels up in the rain
  (or right after a battle with rain); Milcery levels up holding a sweet;
  Bisharp beats 3 of its line, or reaches level 52.

## Wild Pokemon on the map

They walk about in the grass, in caves and on the water; touching one starts the
battle with it. Random encounters are off then. Players on the same map see the
same ones; who touches one fights alone and it is gone for the others. This works
without `expansion.pak` too. `config.ini`, `[options]`, `visible_encounters = 0`
or **Visible wilds** in the Settings area brings the original way back. Safari
Zone, Bug-Catching Contest, fishing, Headbutt and Rock Smash are as they were.
On the bicycle it is the same: they are there, and random encounters stay off.

## Simplified

- Dynamax halves the damage taken instead of doubling the HP; no Gigantamax.
- Charjabug (Thunderstone), Gimmighoul (level) and Galarian Yamask (level) evolve
  in a simpler way. Pokemon that evolve by trade still do.
- Parental Bond is one stronger hit. Revival Blessing takes the first one that
  fainted. Teatime is for berries that restore HP. Commander only raises stats.
- Terrain has its effects, the picture of the battlefield does not change.
- The numbers in the Pokedex go on after the last older one.

## Not there

- Ally Switch always fails. Ball Fetch, Tera Shell and Teraform Zero do nothing.

## Where the legendary ones are

| Pokemon | Place | Level |
|---|---|---|
| Victini | Route 29 | 50 |
| Cobalion | Route 31 | 50 |
| Terrakion | Route 32 | 50 |
| Virizion | Route 33 | 50 |
| Tornadus | Route 34 | 50 |
| Thundurus | Route 35 | 50 |
| Reshiram | Route 36 | 50 |
| Zekrom | Route 37 | 50 |
| Landorus | Route 38 | 50 |
| Kyurem | Route 39 | 50 |
| Keldeo | Route 42 | 50 |
| Meloetta | Route 43 | 50 |
| Genesect | Route 44 | 50 |
| Xerneas | Route 45 | 50 |
| Yveltal | Route 46 | 50 |
| Zygarde | Route 47 | 50 |
| Diancie | Route 48 | 50 |
| Hoopa | Route 26 | 50 |
| Volcanion | Route 27 | 50 |
| Type: Null | Route 28 | 50 |
| Tapu Koko | Lake of Rage | 50 |
| Tapu Lele | Ilex Forest | 50 |
| Tapu Bulu | National Park | 50 |
| Tapu Fini | Ruins of Alph | 50 |
| Cosmog | Union Cave (lowest floor) | 50 |
| Nihilego | Slowpoke Well (lower floor) | 50 |
| Buzzwole | Burned Tower (basement) | 50 |
| Pheromosa | Mount Mortar (upper floor) | 50 |
| Xurkitree | Ice Path (lowest floor) | 50 |
| Celesteela | Whirl Islands (basement) | 50 |
| Kartana | Dragon's Den | 50 |
| Guzzlord | Bell Tower (9F) | 50 |
| Necrozma | Cliff Cave | 50 |
| Magearna | Tohjo Falls | 50 |
| Marshadow | Victory Road (3F) | 50 |
| Poipole | Mount Silver Cave (3F) | 50 |
| Stakataka | Route 1 | 50 |
| Blacefalon | Route 2 | 50 |
| Zeraora | Route 3 | 50 |
| Meltan | Route 7 | 50 |
| Melmetal | Route 8 | 50 |
| Dracozolt | Route 10 | 50 |
| Arctozolt | Route 11 | 50 |
| Dracovish | Route 15 | 50 |
| Arctovish | Route 25 | 50 |
| Zacian | Viridian Forest | 50 |
| Zamazenta | Rock Tunnel (lower floor) | 50 |
| Eternatus | Seafoam Islands (lowest floor) | 50 |
| Kubfu | Cerulean Cave (basement) | 50 |
| Zarude | Route 29 | 65 |
| Regieleki | Route 31 | 65 |
| Regidrago | Route 32 | 65 |
| Glastrier | Route 33 | 65 |
| Spectrier | Route 34 | 65 |
| Calyrex | Route 35 | 65 |
| Enamorus | Route 36 | 65 |
| Great Tusk | Route 37 | 65 |
| ScreamTail | Route 38 | 65 |
| BruteBonet | Route 39 | 65 |
| FluttrMane | Route 42 | 65 |
| SlithrWing | Route 43 | 65 |
| SandyShock | Route 44 | 65 |
| IronTreads | Route 45 | 65 |
| IronBundle | Route 46 | 65 |
| Iron Hands | Route 47 | 65 |
| Iron Neck | Route 48 | 65 |
| Iron Moth | Route 26 | 65 |
| IronThorns | Route 27 | 65 |
| Wo-Chien | Route 28 | 65 |
| Chien-Pao | Lake of Rage | 65 |
| Ting-Lu | Ilex Forest | 65 |
| Chi-Yu | National Park | 65 |
| RoarinMoon | Ruins of Alph | 65 |
| Iron Valor | Union Cave (lowest floor) | 65 |
| Koraidon | Slowpoke Well (lower floor) | 65 |
| Miraidon | Burned Tower (basement) | 65 |
| WalkngWake | Mount Mortar (upper floor) | 65 |
| IronLeaves | Ice Path (lowest floor) | 65 |
| Okidogi | Whirl Islands (basement) | 65 |
| Munkidori | Dragon's Den | 65 |
| Fezanditi | Bell Tower (9F) | 65 |
| Ogerpon | Cliff Cave | 65 |
| GouginFire | Tohjo Falls | 65 |
| RagingBolt | Victory Road (3F) | 65 |
| IronBolder | Mount Silver Cave (3F) | 65 |
| Iron Crown | Route 1 | 65 |
| Terapagos | Route 2 | 65 |
| Pecharunt | Route 3 | 65 |

## Getting the file

Players: `get-expansion.bat` (Windows) or `get-expansion.sh` (Linux) in the
download of the game. They run `tools/expansion/get_pack.py`: hg-engine, always at
the same commit, a portable Python and compiler in a temporary folder, then
`build_pack.py`. The result must have the SHA-256 written in `get_pack.py`, so that
everybody has the same file. The workflow `expansion-pack.yml` checks this on
Windows and Linux, without keeping the file.

By hand, with clang and Pillow (`pip install pillow`):

    git clone https://github.com/BluRosie/hg-engine
    python3 tools/expansion/build_pack.py hg-engine expansion.pak

After a change of the builder, put the new SHA-256 in `get_pack.py`.

The pictures, sounds and data come from hg-engine by BluRosie and its
contributors (their list: CREDITS.md of that repository). It may be reused with
credit and **never for money**. The file is not part of this repository or its
downloads: it holds pictures and sounds of the Pokemon games.
