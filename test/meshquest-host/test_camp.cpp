#include <cstdio>
#include <ctime>
#include "BanditCamp.h"
int fails = 0, passes = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } else passes++; } while (0)
static void show(const BanditCamp& b) {
  for (int r = BC_ROWS - 1; r >= 0; r--) {
    bool any = false; for (int c = 0; c < BC_COLS; c++) if (b.g[r][c].type) any = true;
    if (!any) continue;
    for (int c = 0; c < BC_COLS; c++) putchar(".WSIBK"[b.g[r][c].type]);
    putchar('\n');
  }
}
int main() {
  for (int t = 0; t < BC_TIERS; t++) {
    int ok = 0, shots_sum = 0, shots_max = 0; double worst = 0;
    for (int i = 0; i < 60; i++) {
      BanditCamp b; clock_t t0 = clock();
      bool made = b.make(t, 1000 + i * 31 + t * 100000);
      double ms = (clock() - t0) * 1000.0 / CLOCKS_PER_SEC; if (ms > worst) worst = ms;
      if (!made) continue;
      ok++; shots_sum += b.shots_total; if (b.shots_total > shots_max) shots_max = b.shots_total;
      // the same camp plays the same way: the solver's plan clears a rebuilt copy
      BanditCamp c = b; c.rebuild(); CHECK(c.bandits == b.bandits);
      CHECK(c.solve() == b.shots_total - BC_SPARE_SHOTS);
      if (i == 0) { printf("%s (%d bandits, %d shots):\n", BC_TIER_NAMES[t], b.bandits, b.shots_total); show(b); }
    }
    printf("%s: %d/60 made, avg shots %.1f, max %d, slowest build %.0f ms on this PC\n", BC_TIER_NAMES[t], ok, ok ? shots_sum / (double)ok : 0, shots_max, worst);
    CHECK(ok >= 55);
  }
  // physics: a stone through a wooden wall, a bandit crushed when his column drops
  BanditCamp b; b.build(0, 1); memset(b.g, 0, sizeof(b.g)); b.bandits = 1;
  b.g[0][5] = { BC_WOOD, 1, 0 }; b.g[1][5] = { BC_BANDIT, 1, 0 }; b.g[2][5] = { BC_STONE, 2, 0 };
  b.g[0][5].type = BC_EMPTY;  // knock out the base
  for (int i = 0; i < 10 && b.stepSettle(); i++) { }
  CHECK(b.bandits == 0); CHECK(b.g[0][5].type == BC_STONE);
  // a bandit falling three or more rows is out
  memset(b.g, 0, sizeof(b.g)); b.bandits = 1; b.g[4][2] = { BC_BANDIT, 1, 0 };
  for (int i = 0; i < 10 && b.stepSettle(); i++) { }
  CHECK(b.bandits == 0);
  memset(b.g, 0, sizeof(b.g)); b.bandits = 1; b.g[2][2] = { BC_BANDIT, 1, 0 };
  for (int i = 0; i < 10 && b.stepSettle(); i++) { }
  CHECK(b.bandits == 1);                                     // two rows: he gets up
  printf("%d passed, %d failed\n", passes, fails);
  return fails != 0;
}
