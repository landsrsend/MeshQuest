#pragma once
// Bandit Camp: knock down randomly built bandit camps with a catapult.
// Pure game logic (no drawing), integer physics so a camp plays the same way
// every time from the same seed. Before a camp is offered, a solver plays it
// to make sure it can be cleared, and the player gets that many shots plus two.

#include <stdint.h>
#include <string.h>

#define BC_COLS        10
#define BC_ROWS        15
#define BC_CELL         6
#define BC_X0          64          // left edge of the camp area
#define BC_GROUND     118          // screen y of the ground
#define BC_SLING_X     14
#define BC_SLING_Y    106
#define BC_ANGLES      15          // 10..80 degrees in 5 degree steps
#define BC_POWERS      12
#define BC_GRAVITY     12          // 1/256 px per step per step (a step is 20 ms)
#define BC_MAX_STEPS  400
#define BC_SPARE_SHOTS  2
#define BC_MAKE_TRIES  20
#define BC_TIERS        5
#define BC_HARD_HIT   650          // impact speed (|vx|+|vy|, 1/256 px per step) for 2 points
#define BC_HARDER_HIT 900          // ...and for 3
#define BC_PIERCE       3          // blocks a stone can break through in one shot

enum BCType : uint8_t { BC_EMPTY = 0, BC_WOOD, BC_STONE, BC_IRON, BC_BANDIT, BC_WARLORD };

struct BCCell {
  uint8_t type;
  uint8_t hp;
  uint8_t fall;     // cells fallen without stopping
};

// cos and sin * 1024 for 10, 15 ... 80 degrees
static const int16_t BC_COS[BC_ANGLES] = { 1008, 989, 962, 928, 887, 839, 784, 724, 658, 587, 512, 433, 350, 265, 178 };
static const int16_t BC_SIN[BC_ANGLES] = {  178, 265, 350, 433, 512, 587, 658, 724, 784, 839, 887, 928, 962, 989, 1008 };

static const char* const BC_TIER_NAMES[BC_TIERS]  = { "Hideout", "Outpost", "Stronghold", "Fortress", "Citadel" };
static const char* const BC_TIER_PLURAL[BC_TIERS] = { "Hideouts", "Outposts", "Strongholds", "Fortresses", "Citadels" };
static const char* const BC_WARLORDS[8] = { "Grimgar", "Vex", "Morrow", "Brakka", "Sable", "Korr", "Ulric", "Dreda" };

class BanditCamp {
public:
  BCCell   g[BC_ROWS][BC_COLS];   // row 0 sits on the ground
  uint8_t  tier;
  uint32_t seed;
  uint8_t  shots_left, shots_total;
  uint8_t  bandits;               // left standing (the warlord counts as one)
  uint8_t  warlord;               // index into BC_WARLORDS
  bool     has_warlord;
  // the stone in flight
  bool     flying;
  int32_t  px, py, vx, vy;        // 1/256 px and 1/256 px per step
  uint8_t  pierce;
  uint16_t steps;
  uint16_t damage;                // hit points knocked off this shot

  BanditCamp() { memset(this, 0, sizeof(*this)); }

  static int32_t launchSpeed(uint8_t power) { return 280 + 36 * power; }   // power 1..12

  void launch(uint8_t angle_i, uint8_t power) {
    px = BC_SLING_X * 256; py = BC_SLING_Y * 256;
    int32_t v = launchSpeed(power);
    vx = v * BC_COS[angle_i] / 1024;
    vy = -v * BC_SIN[angle_i] / 1024;
    flying = true; pierce = 0; steps = 0; damage = 0;
  }

  // the first part of the arc, for aiming
  int aimPath(uint8_t angle_i, uint8_t power, int16_t* xs, int16_t* ys, int max_pts, int every) const {
    int32_t x = BC_SLING_X * 256, y = BC_SLING_Y * 256;
    int32_t v = launchSpeed(power);
    int32_t dx = v * BC_COS[angle_i] / 1024, dy = -v * BC_SIN[angle_i] / 1024;
    int n = 0;
    for (int s = 1; n < max_pts && s < 200; s++) {
      dy += BC_GRAVITY; x += dx; y += dy;
      if (y / 256 >= BC_GROUND || x / 256 >= BC_X0 - 4) break;
      if (s % every == 0) { xs[n] = x / 256; ys[n] = y / 256; n++; }
    }
    return n;
  }

  // one 20 ms step of flight; false once the stone has stopped
  bool stepFlight() {
    if (!flying) return false;
    vy += BC_GRAVITY; px += vx; py += vy; steps++;
    int x = px / 256, y = py / 256;
    if (y >= BC_GROUND || x >= 128 || x < 0 || steps > BC_MAX_STEPS) { flying = false; return false; }
    if (x < BC_X0 || y < 0) return true;
    int col = (x - BC_X0) / BC_CELL;
    int row = (BC_GROUND - 1 - y) / BC_CELL;
    if (col < 0 || col >= BC_COLS || row < 0 || row >= BC_ROWS) return true;
    BCCell& c = g[row][col];
    if (c.type == BC_EMPTY) return true;
    // a faster stone hits harder: 1 to 3 points
    int32_t spd = (vx < 0 ? -vx : vx) + (vy < 0 ? -vy : vy);
    uint8_t dmg = 1 + (spd > BC_HARD_HIT) + (spd > BC_HARDER_HIT);
    uint8_t taken = dmg < c.hp ? dmg : c.hp;
    c.hp -= taken; damage += taken;
    if (c.hp > 0) { flying = false; return false; }                // the block holds: the shot stops
    if (c.type == BC_BANDIT || c.type == BC_WARLORD) bandits--;
    c.type = BC_EMPTY; c.fall = 0;
    if (++pierce > BC_PIERCE) { flying = false; return false; }   // broke through: carries on, slowed
    vx = vx * 3 / 5; vy = vy * 3 / 5;
    return true;
  }

  // one collapse step; true while anything is still falling
  bool stepSettle() {
    bool moved_any = false;
    bool moved[BC_ROWS][BC_COLS];
    memset(moved, 0, sizeof(moved));
    for (int c = 0; c < BC_COLS; c++) {
      for (int r = 1; r < BC_ROWS; r++) {
        BCCell& cur = g[r][c];
        if (cur.type == BC_EMPTY) continue;
        BCCell& below = g[r - 1][c];
        bool falling_block = cur.fall > 0 && cur.type != BC_BANDIT && cur.type != BC_WARLORD;
        if (below.type == BC_EMPTY) {
          below = cur; below.fall = cur.fall + 1;
          cur.type = BC_EMPTY; cur.hp = 0; cur.fall = 0;
          moved[r - 1][c] = true; moved_any = true;
        } else if (falling_block && (below.type == BC_BANDIT || below.type == BC_WARLORD) && !moved[r - 1][c]) {
          bandits--;                                             // crushed by a falling block
          below = cur; below.fall = cur.fall + 1;
          cur.type = BC_EMPTY; cur.hp = 0; cur.fall = 0;
          moved[r - 1][c] = true; moved_any = true;
        }
      }
    }
    for (int r = 0; r < BC_ROWS; r++) {
      for (int c = 0; c < BC_COLS; c++) {
        BCCell& cur = g[r][c];
        if (cur.type == BC_EMPTY || moved[r][c]) continue;
        if ((cur.type == BC_BANDIT || cur.type == BC_WARLORD) && cur.fall >= 3) {   // a hard landing
          cur.type = BC_EMPTY; cur.hp = 0; bandits--;
          moved_any = true;
          continue;
        }
        cur.fall = 0;
      }
    }
    return moved_any;
  }

  // a whole shot at once: fly, then let everything fall
  void playShot(uint8_t angle_i, uint8_t power) {
    launch(angle_i, power);
    while (stepFlight()) { }
    for (int i = 0; i < 40 && stepSettle(); i++) { }
  }

  bool won() const { return bandits == 0; }

  // ---- building a camp ----------------------------------------------------
  uint32_t _rng;
  uint32_t rnd(uint32_t n = 0) {
    _rng ^= _rng << 13; _rng ^= _rng >> 17; _rng ^= _rng << 5;
    return n ? _rng % n : 0;
  }

  void build(uint8_t t, uint32_t s) {
    memset(g, 0, sizeof(g));
    tier = t < BC_TIERS ? t : BC_TIERS - 1; seed = s;
    _rng = s * 2654435761UL + 0x9E3779B9UL; if (!_rng) _rng = 1;
    rnd(); rnd();
    static const uint8_t W_MIN[BC_TIERS] = { 3, 4, 6, 8, 9 }, W_MAX[BC_TIERS] = { 4, 6, 8, 10, 10 };
    static const uint8_t H_MIN[BC_TIERS] = { 2, 3, 4, 5, 5 },  H_MAX[BC_TIERS] = { 4, 6, 8, 8, 8 };
    static const uint8_t N_MIN[BC_TIERS] = { 1, 2, 3, 4, 5 },  N_MAX[BC_TIERS] = { 2, 3, 4, 5, 6 };
    int w = W_MIN[tier] + rnd(W_MAX[tier] - W_MIN[tier] + 1);
    int c0 = BC_COLS - w;
    uint8_t h[BC_COLS] = { 0 };
    for (int c = c0; c < BC_COLS; c++) {
      int hc = H_MIN[tier] + rnd(H_MAX[tier] - H_MIN[tier] + 1);
      if (tier >= 3 && (c == c0 || c == BC_COLS - 1)) hc += 2;          // corner towers
      if (tier == 4 && (c == c0 + w / 2 || c == c0 + w / 2 - 1)) hc += 3;   // the keep
      if (hc > BC_ROWS - 2) hc = BC_ROWS - 2;
      h[c] = hc;
      for (int r = 0; r < hc; r++) {
        uint8_t m = material();
        if (tier >= 2 && r == 0) m = m == BC_WOOD ? BC_STONE : m;        // stone footings
        g[r][c].type = m; g[r][c].hp = m == BC_WOOD ? 1 : (m == BC_STONE ? 2 : 3);
      }
    }
    int n = N_MIN[tier] + rnd(N_MAX[tier] - N_MIN[tier] + 1);
    bandits = 0;
    for (int tries = 0; bandits < n && tries < 200; tries++) {
      int c = c0 + rnd(w);
      int r;
      if (rnd(3) == 0 && h[c] < BC_ROWS - 1) { r = h[c]; h[c]++; }       // standing on top
      else {                                                            // tucked inside, near the top
        int deep = tier >= 2 ? (h[c] < 3 ? h[c] : 3) : h[c];
        r = h[c] - 1 - rnd(deep);
      }
      if (g[r][c].type == BC_BANDIT) continue;
      g[r][c].type = BC_BANDIT; g[r][c].hp = 1; g[r][c].fall = 0;
      bandits++;
    }
    has_warlord = tier == 4;
    if (has_warlord) {                                                  // on top of the keep
      int c = c0 + w / 2;
      if (h[c] < BC_ROWS) {
        g[h[c]][c].type = BC_WARLORD; g[h[c]][c].hp = 2; g[h[c]][c].fall = 0;
        h[c]++; bandits++;
      }
      warlord = rnd(8);
    }
    flying = false;
  }

  uint8_t material() {
    static const uint8_t WOOD[BC_TIERS] = { 100, 70, 30, 10, 0 }, STONE[BC_TIERS] = { 0, 30, 70, 60, 50 };
    uint32_t p = rnd(100);
    if (p < WOOD[tier]) return BC_WOOD;
    if (p < WOOD[tier] + STONE[tier]) return BC_STONE;
    return BC_IRON;
  }

  // One shot of the greedy solver on a working copy: it takes the shot that
  // knocks out the most bandits, then does the most damage. False if nothing helps.
  bool solverShot() {
    int best_kill = -1, best_dmg = -1, ba = 0, bp = 0;
    for (int a = 0; a < BC_ANGLES; a++) {
      for (int p = 1; p <= BC_POWERS; p++) {
        static BanditCamp t;            // scratch copy kept off the small stack
        t = *this;
        t.playShot(a, p);
        int kill = bandits - t.bandits, dmg = t.damage + t.fallen(*this);
        if (kill > best_kill || (kill == best_kill && dmg > best_dmg)) { best_kill = kill; best_dmg = dmg; ba = a; bp = p; }
      }
    }
    if (best_kill <= 0 && best_dmg <= 0) return false;
    playShot(ba, bp);
    return true;
  }

  static uint8_t mostShots(uint8_t t) {      // a fair number of shots for each tier
    static const uint8_t MOST[BC_TIERS] = { 5, 7, 9, 12, 14 };
    return MOST[t < BC_TIERS ? t : BC_TIERS - 1];
  }

  // shots the solver needs, or -1 if it gets stuck or needs too many
  int solve() const {
    BanditCamp work = *this;
    int shots = 0;
    while (!work.won()) {
      if (shots >= mostShots(tier) || !work.solverShot()) return -1;
      shots++;
    }
    return shots;
  }

  // how many cells changed compared with an earlier state (rough measure of a collapse)
  int fallen(const BanditCamp& before) const {
    int n = 0;
    for (int r = 0; r < BC_ROWS; r++)
      for (int c = 0; c < BC_COLS; c++)
        if (g[r][c].type != before.g[r][c].type) n++;
    return n;
  }

  // Build a camp the player can clear, all at once (the device does this a step at a time).
  bool make(uint8_t t, uint32_t s) {
    for (int tries = 0; tries < BC_MAKE_TRIES; tries++) {
      build(t, s + tries * 7919);
      int need = solve();
      if (need > 0) {
        shots_total = shots_left = need + BC_SPARE_SHOTS;
        return true;
      }
    }
    return false;
  }

  // the same camp again
  void rebuild() { uint8_t total = shots_total; build(tier, seed); shots_total = shots_left = total; }
};
