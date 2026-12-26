#!/bin/sh
# Puts the pictures of Red, Lucas and Dawn in the folder "characters" next to
# the game (less than 100 KB). Needs curl.
set -e
cd "$(dirname "$0")"
platinum=https://raw.githubusercontent.com/pret/pokeplatinum/53a3daa83a339dfc24df91c96593765b8e658c1a/res/graphics/field_sprites/player/player_
red=https://raw.githubusercontent.com/Slawter666/pokeemerald/7f82213934f9a831a5517766e89612e26c45cd97/graphics
rm -rf characters.tmp
trap 'rm -rf characters.tmp' EXIT
mkdir -p characters.tmp/lucas characters.tmp/dawn characters.tmp/red
get() { curl -L --fail --retry 3 -s -S -o "characters.tmp/$1.png" "$2.png"; }
echo "Downloading Lucas and Dawn..."
for who in "lucas m" "dawn f"; do
    set -- $who
    get "$1/walk" "${platinum}$2"
    for pose in "bike bike" "surf surf" "ball holding_pokeball" "water sprayduck" "fish fishing" "phone poketch" "save save" "heal pokecenter_heal"; do
        get "$1/${pose% *}" "${platinum}$2_${pose#* }"
    done
done
echo "Downloading Red..."
for pose in "walk walking" "run running" "bike bike" "surf surfing" "ball field_move" "water watering" "fish fishing"; do
    get "red/${pose% *}" "$red/event_objects/pics/people/red/${pose#* }"
done
get red/back "$red/trainers/back_pics/red_back_pic"
cat > characters.tmp/credits.txt <<'T'
Lucas and Dawn: Pokemon Platinum, from https://github.com/pret/pokeplatinum
Red: Pokemon HeartGold; running, cycling, fishing and the like by tebited15,
from https://github.com/Slawter666/pokeemerald (branch costume)
Red's back in battle: Pokemon FireRed, from the same place
For playing, not for selling.
T
rm -rf characters
mv characters.tmp characters
echo "Done. Start the game: they are in the Player tab."
