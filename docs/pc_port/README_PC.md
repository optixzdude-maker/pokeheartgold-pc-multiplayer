Pokémon Or HeartGold / Argent SoulSilver — portage PC natif / native PC port
============================================================================

(English below)

FRANÇAIS
--------

Ce programme fait tourner Pokémon Or HeartGold nativement sur PC, à partir du
code source décompilé du jeu. Il ne contient AUCUNE donnée du jeu : vous devez
fournir la ROM de VOTRE PROPRE cartouche.

### Installation

1. Décompressez ce dossier où vous voulez.
2. Copiez la ROM de votre cartouche Pokémon Or HeartGold (fichier `.nds`) dans
   ce dossier, à côté de `pokeheartgold.exe`.
3. Lancez `pokeheartgold.exe`. Au premier lancement, les fichiers du jeu sont
   extraits dans `pc_data/<langue>` (quelques secondes). La langue suit votre
   ROM (française, anglaise…). Vous pouvez ensuite retirer la ROM.

Votre partie est enregistrée dans `save.bin` (même format que la mémoire de
sauvegarde de la cartouche, 512 Kio).

**Argent SoulSilver** : c'est un jeu à part, avec son propre exécutable
(`pokesoulsilver.exe`, paquet `PokemonSoulSilver-PC-…`) et la ROM de votre
cartouche SoulSilver. Ses fichiers sont séparés : `pc_data_ss/`, `mods_ss/`,
`save_ss.bin`. Les deux jeux peuvent partager un dossier, ROM comprises :
chacun prend la sienne (code de jeu IPK… pour HeartGold, IPG… pour SoulSilver).

**Dossier de ROM commun** : si vous rangez toutes vos ROM dans un même dossier,
indiquez-le dans `config.ini`, section `[options]` :
`rom_dir = D:\Jeux\roms` (ou lancez avec `--rom-dir DOSSIER`). Quand aucune
ROM n'est à côté du jeu et que les données ne sont pas encore extraites, le
jeu y cherche sa ROM d'après son en-tête (code de jeu), quel que soit le nom du
fichier ; les autres ROM du dossier sont ignorées.

### Langue

Le jeu prend la langue de votre ROM. Pour jouer dans l'autre langue
(anglais avec une ROM française), réglez `language = en` dans `config.ini`
(section `[options]`), ou lancez avec `--lang en` : les textes anglais viennent
du code source du jeu (`pc_data/en`), le reste de votre ROM. Le logo du titre
et quelques images restent dans la langue de la ROM.

### Commandes par défaut

| DS | Clavier | Manette |
|---|---|---|
| Croix | Flèches | Croix / stick gauche |
| A / B / X / Y | X / Z / S / A | positions Nintendo (droite = A, bas = B) |
| L / R | Q / W | gâchettes hautes |
| Start / Select | Entrée / Maj droite ou Retour arrière | Start / Back |
| Écran tactile | souris (clic gauche) | — |

Raccourcis : **Tab** avance rapide (maintenue), **F8** avance rapide on/off,
**M** couper le son, **F12** capture d'écran (dossier `screenshots`), **F9**
disposition des écrans, **F10** fermer/ouvrir le couvercle (veille), **F11**
plein écran ; fermez la fenêtre pour quitter. Réinitialisation : L+R+Start+Select, comme
sur la console.

**Édition plein écran** : `Pokemon HeartGold Fullscreen` (ou `Pokemon SoulSilver
Fullscreen`), à côté du jeu, lance le même jeu toujours en une seule image, sans
jamais montrer les deux écrans de la DS. Sauvegarde, mods et réglages communs.

**Zone de réglages** (Échap, à la souris) : volume, vitesse des
dialogues (`Fast` par défaut), Exp. All (toute l'équipe gagne de l'expérience,
activé par défaut), plein écran, liste des touches, jeu en ligne. Les choix sont
gardés dans `config.ini`.

Tout se change dans `config.ini` (touches, manette, raccourcis, vitesse de
l'avance rapide, plein écran, disposition `one` (une seule image large) / `large_top` / `stacked` /
`side_by_side`, étirement, taille de fenêtre, filtre d'image).

### Options de lancement

`pokeheartgold.exe [--lang fr|en] [--save FICHIER] [--scale N] [--rom-dir DOSSIER] [--data DOSSIER]`

### Limites

Les fonctions sans fil et en ligne (échanges et combats sans fil, Wi-Fi,
GTS, Pokéwalker infrarouge) ne sont pas disponibles.

### Mods

Voir `docs/pc_port/MODDING.md` dans le dépôt source. En bref : un fichier
placé dans `mods/` (ou `mods/<langue>/`) au même chemin que dans la ROM
remplace l'original.


ENGLISH
-------

This program runs Pokémon HeartGold natively on PC, built from the game's
decompiled source code. It contains NO game data: you must provide the ROM
dumped from YOUR OWN cartridge.

### Setup

1. Unzip this folder anywhere.
2. Copy your HeartGold cartridge ROM (`.nds` file) into this folder, next to
   `pokeheartgold.exe`.
3. Run `pokeheartgold.exe`. On first run the game files are extracted to
   `pc_data/<language>` (a few seconds); the language follows your ROM. You
   can remove the ROM afterwards.

Your game is saved in `save.bin` (same format as the cartridge's 512 KiB
backup memory).

**SoulSilver** is a separate game with its own executable (`pokesoulsilver.exe`,
package `PokemonSoulSilver-PC-…`) and your SoulSilver cartridge ROM. Its files
are kept apart: `pc_data_ss/`, `mods_ss/`, `save_ss.bin`. Both games can share
one folder, ROMs included: each picks its own (game code IPK… for HeartGold,
IPG… for SoulSilver).

**Shared ROM folder**: if you keep all your ROMs in one folder, name it in
`config.ini`, section `[options]`: `rom_dir = D:\Games\roms` (or start with
`--rom-dir DIR`). When no ROM sits next to the game and the data is not
extracted yet, the game looks there for its ROM by its header (game code),
whatever the file is called; the other ROMs in the folder are ignored.

### Language

The game uses your ROM's language. To play in the other one (English with a
French ROM), set `language = en` in `config.ini` (`[options]`) or start with
`--lang en`: English text comes from the game's source code (`pc_data/en`),
everything else from your ROM. The title logo and a few pictures keep the ROM's
language.

### Default controls

Arrows = D-pad, X/Z/S/A = A/B/X/Y, Q/W = L/R, Enter = Start, Right Shift or
Backspace = Select, mouse = touch screen. Gamepads use Nintendo positions
(east = A, south = B); **L3** (left stick pressed down) = fast-forward toggle,
**R3** (right stick pressed down) = screen layout. Hotkeys: Tab fast-forward (hold), F8 fast-forward
toggle, F6 multiplayer, M mute, F12 screenshot, F9 screen layout, Esc settings, F10 lid (sleep), F11
fullscreen; close the window to quit. Soft reset: L+R+Start+Select.

### Moves from the party

In the party, a Pokemon's menu has **MOVES**: it remembers any move of its level
and below in exchange for one it knows, as often as you like and for nothing.

### One wide picture

The game starts in full screen (F11) as **one picture**: the world fills the
screen and shows more to the left and right than the DS did, battles too, and
what the touch screen had opens over it when it is needed: the menu at the
right, the battle's buttons in a row at the bottom. The Bag, team, shops and
options are arranged for the whole picture (items three in a row, the chosen
Pokemon beside the team), and so are the summary, boxes, Pokedex, Pokegear, title,
Oak's speech, trades, move relearner, mail, Apricorn Box, Voltorb Flip and the Unown puzzles; the few
other screens are one sheet over the whole width (`wide_any.c`). Both screens of a menu
fade, open and close together. The buttons follow
what is on the screen, the mouse works everywhere; a **MENU** button appears at the top right while the mouse
moves. Any window shape from 4:3 to 21:9 is filled without stretching (narrower than about 14:9, the normal
game shows the DS screens as windows). **F9** goes through the
other layouts (`[display]`, `screens = one / stacked / side_by_side /
large_top`). The wider world needs the remastered graphics; with the original
ones the sides are dark. A room smaller than the picture has black around it.
`src/platform_pc/one_screen.c` says what goes where, `situation.c` what the
game is showing.

### Fullscreen edition

`Pokemon HeartGold Fullscreen` (`Pokemon SoulSilver Fullscreen`), next to the game,
starts the same game as a fullscreen game of its own: always the one picture,
whatever `screens` says in `config.ini`, and F9 does not leave it. On a screen
narrower than about 14:9 (4:3, 5:4, 3:2) it has black above and below, so that the wide menus
fit there too. The graphics are remastered at first; if you change that there, it is kept
as `fullscreen_graphics`. Saves, mods, `expansion.pak` and all other settings are
shared with the normal game. It only starts the game with `--fullscreen-edition`
(`src/platform_pc/launcher_pc.c`) and passes on its own options.

### Settings area

**Esc** opens and closes it (with `large_top` it is always at the bottom right),
with the mouse:

- **Settings**: volume, sound, dialogue speed (**Fast** by default; **Normal** follows
  TEXT SPEED in the game's options), Exp. All, autosave (after every battle), trainer calls, visible wild Pokemon, graphics, full screen.
- **Player**: who you look like (see Red, Lucas and Dawn below).
- **Controls**: two pages, **Keyboard** and **Controller**. Click a line, then press
  the new key, or the new button on the gamepad (Esc cancels). One already in use
  changes places with the old one. The shortcuts at the right (speed up, stay fast,
  mute, online, filter, swap screens, full screen, picture) can go on any gamepad
  button too, L3, R3 and the triggers included; Delete takes the button away. In
  `config.ini` they are in `[gamepad]`, by their `[hotkeys]` name
  (`FastForwardToggle = leftstick`). An older file without them gets L3 and R3 as
  above, unless it uses these for something else. **Reset** brings the defaults back.
- **Online**: name, server, password, who is online.

**Exp. All** (on by default): each Pokemon that fought gets all the Exp. Points,
the rest of the team half of them. A held Exp. Share then adds nothing.

**Trainer calls** (on by default; `[options]`, `trainer_calls`): off, nobody in the
Pokegear rings just like that (trainers, Gym Leaders, Irwin, Buena, Ethan or
Lyra). Calls with a reason still come: Prof. Elm, Prof. Oak, Mom, Bill, the
Day-Care, the Bike Shop, Baoba and those of the story. The rematches and gifts that
trainers would have rung about are ready just as often: call them and they say so,
or go and see them. `src/field/gear_phone_calls.c`.

**HM moves**: with the HM in the Bag and its Badge, Cut, Surf, Strength, Rock Smash,
Whirlpool, Waterfall and Rock Climb work without a Pokemon that knows them. Fly and
Flash are in the menu of every Pokemon in the team.

Choices are kept in `config.ini`, where everything else can be set too. **F6** opens the Online tab.

The area, the Online tab and the messages look like the game's options screen and
use its font, read from your ROM.

### Remastered graphics

On by default (Settings tab, **Graphics**; `config.ini`, `[display]`, `graphics =
remastered` or `original`). The graphics card draws the 3D scenes at the size of
the window, with smooth edges, and in the open the sun casts shadows that follow
the clock of the computer: long in the morning and evening, faint at night and in
bad weather. Rain, snow and mist reach over the whole wide picture; rain splashes
on the ground, makes rings on water and darkens the day (`weather_pc.c`). Pictures
of people, Pokemon and menus stay as they are. Each player can choose; it changes
nothing in the game. Without a graphics card (OpenGL 3.3) the original graphics
are used. F12 then saves screenshots four times as large.

With them come (`config.ini`, `[display]`):

- `light = on` or `off`: sunlight through the leaves of trees, shadows of clouds,
  leaves in the air, fireflies and lit windows at night.
- `battles = world` or `classic`: battles take place where one stands. The camera
  flies down from above, the Pokemon stand on the ground of that place and have
  shadows there, and afterwards it flies back. Needs the one wide picture. Moves
  with a background of their own still show it. `classic` has the backgrounds of
  the DS. In the game: LIVE BATTLES in the settings.

In a triple battle (three players) the camera looks at your own Pokemon, goes to
whoever attacks or is attacked, and the name plates are small, without a box, as
in Black and White; also with the two screens and the original graphics.

If everything looks blurred: F7 goes through the picture filters and one of them
is `smooth`. Press it until it says `sharp`, and look for `filter = sharp` in
`config.ini`.

### Trainers

Every trainer has three Pokemon or more. Those who had fewer got others of a type
that fits, a little below their strongest one. All are one to three levels higher
than in the original game (not the first ones, up to level 6), none is born weak,
and they choose their moves better. Red's team is as it was.

### New Pokemon (expansion pack)

Generations 5 to 9 and Mega Evolution need the file `expansion.pak` next to the
game. Double-click **`get-expansion.bat`** (Linux: `./get-expansion.sh`, needs
Python 3.11 or later) and wait: it downloads the pictures, sounds and data from
the project hg-engine, makes the file (54 MB) and deletes the rest. Everybody gets
the same file, as playing together needs. Then start the game again; the Settings
tab says whether the pack is installed. Free to use with credit, never for money.

### Red, Lucas and Dawn

Double-click **`get-characters.bat`** (Linux: `./get-characters.sh`): it downloads
their pictures (less than 100 KB). Start the game and choose who you want to be in
the **Player** tab, at any time. Friends online see it if they have the pictures
too. Red's running, cycling and fishing pictures are by tebited15.

### Limitations

Wireless and online features (trades, wireless battles, Wi-Fi, GTS,
Pokéwalker) are not available. This fork has its own online multiplayer instead
(F6; trades, battles, trainer battles with a friend): see `MULTIPLAYER.txt` (`docs/pc_port/MULTIPLAYER.md` in the sources).
