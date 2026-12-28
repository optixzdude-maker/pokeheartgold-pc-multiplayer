# Generations 5 to 9 and Mega Evolution

The game stays the original until a file named `expansion.pak` sits next to the
executable. With it:

- **the Pokemon of generations 5 to 9**: pictures, icons, followers, stats, types,
  cries, moves, evolutions, Pokedex pages. Regional forms too.
- **in the wild**: 25 of 100 encounters are new ones (`config.ini`, `[options]`,
  `new_pokemon = 25`; 0 turns wild ones and those of trainers off). Each area has
  5 to 8 species that lived in such a place in their original games, always the
  same ones (summary below). The stronger ones show themselves only where the
  level fits.
- **trainers**: everybody but Red has new Pokemon. Rivals, Gym Leaders, the
  Elite Four, Lance, Team Rocket's executives, Eusine, the Kimono Girls and the
  partners have some chosen by hand next to the ones they are known for
  (`tools/expansion/teams/*.txt`; `tools/expansion/boss_teams.py` checks them and
  writes `src/platform_pc/boss_teams.inc`). An ordinary trainer has at least one
  of like strength, about half of all their Pokemon. Levels stay the same. The
  important ones, and 1 in 4 of the others, have a Mega Stone for a Pokemon of
  level 30 or more that can use one. Kept as they were: Red, the rival's
  starter in all his battles (the very first one too), and Lance's Dragonite in the Rocket hideout.
- **legendary Pokemon**: 88, each at home on one map that fits it (table below). There, 1 in 50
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
Shiny ones twinkle, as does a shiny Pokemon that follows you or a friend.

## Habitats

`tools/expansion/habitats.txt` says who lives where, by area, on land and on the
water, and where the legendary ones are. After a change, run

    python3 tools/expansion/habitats.py hg-engine expansion.pak

It writes `src/platform_pc/habitats.inc`, or says what is wrong: every species must
live somewhere or evolve from one that does, and every map with wild Pokemon needs at
least 3 for each of its levels. `--show` prints all maps. `expansion.pak` stays the
same. Of the 489 species and forms, 299 live in the wild, the others evolve from
those or from older ones. Starters, fossils and the lines of the strongest dragons are rare (`~`).

| Area | Some who live there |
|---|---|
| Routes 29 to 31, 46 | Lillipup, Patrat, Fletchling, Lechonk, Pidove, Rookidee, Pikipek |
| Sprout, Burned and Bell Tower | Litwick, Honedge, Sinistea, Greavard, Yamask, Hisuian Zorua |
| Dark Cave, Union Cave, Mt. Mortar | Roggenrola, Woobat, Drilbur, Timburr, Noibat, Axew |
| Ruins of Alph | Golett, Yamask, Sandile, Elgyem |
| Ilex and Viridian Forest | Sewaddle, Venipede, Phantump, Morelull; Pansage, Pansear, Panpour |
| Routes 34 and 35, around Goldenrod | Gothita, Solosis, Minccino, Trubbish, Munna |
| National Park | Flabebe, Cutiefly, Petilil, Cottonee |
| Ice Path, Seafoam Islands | Cubchoo, Bergmite, Vanillite, Alolan Vulpix, Cetoddle |
| Route 28, Mt. Silver | the forms of Hisui, Cryogonal, Frosmoth, Frigibax |
| Route 10, Rock Tunnel | Klink, Joltik, Hisuian Voltorb, Tynamo |
| Lakes and rivers | Tympole, Ducklett, Chewtle, Dewpider, Basculin |
| The sea, Whirl Islands | Frillish, Mareanie, Skrelp, Clauncher, Finizen |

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

On Routes 40 and 41, Cinnabar Island, the Lake of Rage and in the Dragon's Den
they are on the water.

| Pokemon | Place | Level |
|---|---|---|
| Victini | Route 21 | 50 |
| Cobalion | Mount Mortar (2F) | 50 |
| Terrakion | Victory Road (1F) | 50 |
| Virizion | Viridian Forest | 50 |
| Tornadus | Route 45 | 50 |
| Thundurus | Route 10 | 50 |
| Reshiram | Bell Tower (10F) | 50 |
| Zekrom | Dragon's Den | 50 |
| Landorus | Route 48 | 50 |
| Kyurem | Ice Path (B3F) | 50 |
| Keldeo | Lake of Rage | 50 |
| Meloetta | Route 34 | 50 |
| Genesect | Route 11 | 50 |
| Xerneas | Ilex Forest | 50 |
| Yveltal | Dark Cave (Route 45 side) | 50 |
| Zygarde | Union Cave (B2F) | 50 |
| Diancie | Mount Moon | 50 |
| Hoopa | Ruins of Alph | 50 |
| Volcanion | Cinnabar Island | 50 |
| Type: Null | Route 7 | 50 |
| Tapu Koko | Route 40 | 50 |
| Tapu Lele | Route 41 | 50 |
| Tapu Bulu | Route 21 | 50 |
| Tapu Fini | Whirl Islands (B2F) | 50 |
| Cosmog | Mount Moon | 50 |
| Nihilego | Diglett's Cave | 50 |
| Buzzwole | Route 25 | 50 |
| Pheromosa | Slowpoke Well (B2F) | 50 |
| Xurkitree | Route 10 | 50 |
| Celesteela | Route 47 | 50 |
| Kartana | Route 43 | 50 |
| Guzzlord | Cerulean Cave (1F) | 50 |
| Necrozma | Cliff Cave | 50 |
| Magearna | Route 35 | 50 |
| Marshadow | Bell Tower (9F) | 50 |
| Poipole | Cerulean Cave (2F) | 50 |
| Stakataka | Rock Tunnel (1F) | 50 |
| Blacefalon | Burned Tower (B1F) | 50 |
| Zeraora | Route 10 | 50 |
| Meltan | Route 9 | 50 |
| Melmetal | Route 9 | 50 |
| Dracozolt | Ruins of Alph | 50 |
| Arctozolt | Seafoam Islands (B1F) | 50 |
| Dracovish | Lake of Rage | 50 |
| Arctovish | Seafoam Islands (B4F) | 50 |
| Zacian | Ilex Forest | 50 |
| Zamazenta | Viridian Forest | 50 |
| Eternatus | Victory Road (3F) | 50 |
| Kubfu | Mount Mortar (2F) | 50 |
| Zarude | Viridian Forest | 65 |
| Regieleki | Rock Tunnel (B1F) | 65 |
| Regidrago | Dragon's Den | 65 |
| Glastrier | Seafoam Islands (B4F) | 65 |
| Spectrier | Route 8 | 65 |
| Calyrex | Mount Silver | 65 |
| Enamorus | National Park | 65 |
| Great Tusk | Victory Road (1F) | 65 |
| ScreamTail | Route 48 | 65 |
| BruteBonet | Union Cave (B2F) | 65 |
| FluttrMane | Mount Moon | 65 |
| SlithrWing | Mount Silver Cave (1F) | 65 |
| SandyShock | Diglett's Cave | 65 |
| IronTreads | Rock Tunnel (1F) | 65 |
| IronBundle | Mount Silver Cave (3F) | 65 |
| Iron Hands | Cerulean Cave (1F) | 65 |
| Iron Neck | Victory Road (2F) | 65 |
| Iron Moth | Mount Silver Cave (1F) | 65 |
| IronThorns | Rock Tunnel (B1F) | 65 |
| Wo-Chien | Route 44 | 65 |
| Chien-Pao | Ice Path (B3F) | 65 |
| Ting-Lu | Dark Cave (Route 45 side) | 65 |
| Chi-Yu | Burned Tower (B1F) | 65 |
| RoarinMoon | Victory Road (3F) | 65 |
| Iron Valor | Cliff Cave | 65 |
| Koraidon | Cerulean Cave (B1F) | 65 |
| Miraidon | Cerulean Cave (B1F) | 65 |
| WalkngWake | Whirl Islands (B2F) | 65 |
| IronLeaves | Ilex Forest | 65 |
| Okidogi | Route 38 | 65 |
| Munkidori | Slowpoke Well (B2F) | 65 |
| Fezanditi | Route 5 | 65 |
| Ogerpon | Route 37 | 65 |
| GouginFire | Mount Silver Cave (3F) | 65 |
| RagingBolt | Mount Silver | 65 |
| IronBolder | Mount Mortar (2F) | 65 |
| Iron Crown | Victory Road (2F) | 65 |
| Terapagos | Cerulean Cave (B1F) | 65 |
| Pecharunt | Cerulean Cave (2F) | 65 |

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
