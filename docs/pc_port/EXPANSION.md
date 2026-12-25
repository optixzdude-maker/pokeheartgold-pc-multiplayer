# Generations 5 and 6 and Mega Evolution

The game stays the original until a file named `expansion.pak` sits next to the
executable. With it:

- the 228 Pokemon of generations 5 and 6: pictures, icons, followers, stats,
  types, cries, level-up moves, evolutions. 207 of them can be met in the wild:
  25 of 100 wild encounters, a few species per map, always the same ones
  (`config.ini`, `[options]`, `new_pokemon = 25`; 0 turns them off). The
  legendary ones cannot be met yet.
- the Fairy type, also for the older Pokemon and moves that changed to it.
- 47 Mega Stones, 9800 each at the battle counters of the department stores
  (Goldenrod 3F, Celadon 5F). Give the stone to the Pokemon and press **START**
  (Enter) in the move menu before you choose the move. Once per trainer and
  battle; it also works against friends and in fights together.

Players who are connected need the same `expansion.pak`, or none.
A save with new Pokemon needs the file: without it the game says so and stops,
the save is not touched.

## Not there yet

- moves of generations 5 and 6: the new Pokemon learn the ones the game knows
- pages in the Pokedex
- many of their abilities: name and text are there, the effect is not. Working:
  Sheer Force, Defeatist, Sand Rush, Magic Bounce, Prankster, Sand Force,
  Turboblaze, Teravolt, Fur Coat, Refrigerate, Strong Jaw, Mega Launcher, Tough
  Claws, Pixilate, Aerilate, Parental Bond (one stronger hit instead of two),
  Dark Aura, Fairy Aura, Aura Break
- Mega Rayquaza, Primal Kyogre and Groudon; Mega Evolution by computer trainers
- evolutions that need a new item or method are simplified; Boldore and Gurdurr
  do not evolve, Eevee does not become Sylveon

## Building the file

    git clone https://github.com/BluRosie/hg-engine
    python3 tools/expansion/build_pack.py hg-engine expansion.pak

It needs clang and Pillow (`pip install pillow`). The pictures, sounds and data
come from hg-engine by BluRosie and its contributors (their list: CREDITS.md of
that repository). It may be reused with credit and **never for money**. The file
is not part of this repository or its downloads.
