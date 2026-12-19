#pragma once
// The host tests check exact Intel totals with simple, round point values, so
// they pin those here. The firmware uses its own values from MeshQuestConfig.h;
// the scoring logic is the same either way.
#define MQ_PTS_NODE_NEW        50
#define MQ_PTS_NODE_SECOND     25
#define MQ_PTS_NODE_LATER      10
#define MQ_PTS_SQUARE          20
#define MQ_RANGER_MIN_NODES     0   // the 10-node rule has its own test (test_ranger.cpp)
