#!/bin/sh
# Makes expansion.pak (the new Pokemon) next to the game. Needs python3 (3.11 or
# later) with venv; the rest goes in a temporary folder, deleted at the end.
set -e
game=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
echo "This downloads about 200 MB and takes a few minutes."
python3 -m venv "$work/python"
"$work/python/bin/pip" install --quiet --disable-pip-version-check --only-binary :all: -r "$game/expansion/requirements.txt"
"$work/python/bin/python" "$game/expansion/get_pack.py" "$game/expansion.pak" "$work/work"
echo "Start the game: the new Pokemon are in."
