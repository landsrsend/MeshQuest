MeshQuest host tests
====================
These run the game code on a computer (Linux, macOS, or Windows with WSL/MSYS2 and g++),
no radio needed.

  ./run_tests.sh        (from test/meshquest-host)

The script copies the game sources out of MeshCore/src/helpers/ui/companion-new,
builds each test and prints "N passed, M failed" for each.

test_values.h pins simple, round point values (a new node = 50 Intel and so on) for
test_mq.cpp, so its exact Intel totals stay easy to read. The firmware itself uses the
values in MeshQuestConfig.h; test_ranger.cpp is built with those real values.
Screen pictures (as text) land in out/.
