#!/bin/sh
# MeshQuest host tests. Run from this folder: ./run_tests.sh
# (or pass the path to the MeshCore source: ./run_tests.sh /path/to/MeshCore)
# Copies the game sources in, builds each test with g++, and runs it.
set -e
SRC="${1:-../..}/src"
UI="$SRC/helpers/ui/companion-new"
for f in MeshQuest.cpp MeshQuest.h MeshQuestConfig.h MeshQuestText.h Compose.h BanditCamp.h; do cp "$UI/$f" .; done
mkdir -p out
FLAGS="-std=gnu++17 -funsigned-char -w -Istubs -I. -I$SRC -DMESHQUEST=1 -DNRF52_PLATFORM -DMQ_BACKUP"
echo "== game (test values)";  g++ $FLAGS -include test_values.h test_mq.cpp MeshQuest.cpp -o t_mq && ./t_mq | tail -1
echo "== ranger (real values)"; g++ $FLAGS test_ranger.cpp MeshQuest.cpp -o t_ranger && ./t_ranger
echo "== messages";             g++ $FLAGS test_compose.cpp -o t_compose && ./t_compose | tail -1
echo "== bandit camp";          g++ $FLAGS test_camp.cpp -o t_camp && ./t_camp | tail -1
