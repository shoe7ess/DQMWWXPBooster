#!/bin/sh
# Builds the DLL and the release zip. Needs zig (pip install ziglang) and zip.
set -e
cd "$(dirname "$0")/DQMWWExpBooster"
python3 -m ziglang cc -target x86_64-windows-gnu -O2 -s -shared -Wall -o native/DQMWWExpBooster.dll native/DQMWWExpBooster.c
rm -f native/*.lib native/*.pdb
T=$(mktemp -d); D=$T/DragonQuestMonsters4/Binaries/Win64/ue4ss/Mods/DQMWWExpBooster
mkdir -p $D/Scripts $D/native
cp Scripts/main.lua $D/Scripts/; cp native/DQMWWExpBooster.dll $D/native/; echo 1 > $D/enabled.txt; cp README.txt $D/
OUTZIP="$(cd ../.. && pwd)/DQMWWExpBooster-1.0.0.zip"
(cd $T && zip -qr "$OUTZIP" DragonQuestMonsters4); rm -rf "${T:?}"
