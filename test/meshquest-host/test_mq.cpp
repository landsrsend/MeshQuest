#define MESHQUEST 1
#include <Arduino.h>
#include <InternalFileSystem.h>
#include <map>
#include <deque>
#define private public
#define class struct
#include "MeshQuest.h"
#undef class
#define RAVEN_X 30
#define RAVEN_START 140
#define RAVEN_SPACING 60
static int ravenTowerX(int i, float scroll) { return RAVEN_START + i * RAVEN_SPACING - (int)scroll; }
#include <helpers/CompanionNodePrefs.h>
#include "UITask.h"
#include <helpers/AdvertDataHelpers.h>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

uint32_t g_millis = 1000;
MockFS InternalFS;
MockSerial Serial;
int UITask::listRepeaters(MQRepeater* out, int max, bool) { int n = nrpt < max ? nrpt : max; if (n) memcpy(out, rpts, n * sizeof(MQRepeater)); return n; }
ColorVal UIColor::window_bkg = 0, UIColor::title_bkg = 0, UIColor::title_txt = 1, UIColor::primary_txt = 1,
         UIColor::secondary_txt = 1, UIColor::warning_txt = 1, UIColor::popup_bkg = 0, UIColor::popup_txt = 1,
         UIColor::corp_blue = 1;

struct Clock : mesh::RTCClock { uint32_t t = 0; uint32_t getCurrentTime() override { return t; } };

// 128x128 framebuffer that records text for later rendering
extern int overflow;
struct FakeDisplay : DisplayDriver {
  uint8_t px[128][128]; ColorVal c = 1; int cx = 0, cy = 0;
  std::vector<std::string> texts;
  FakeDisplay() : DisplayDriver(128, 128) { memset(px, 0, sizeof(px)); }
  bool isOn() override { return true; } void turnOn() override {} void turnOff() override {}
  void clear() override { memset(px, 0, sizeof(px)); texts.clear(); }
  void startFrame(ColorVal) override { clear(); }
  void setTextSize(int) override {} void setColor(ColorVal v) override { c = v; }
  void setCursor(int x, int y) override { cx = x; cy = y; }
  void print(const char* s) override {
    if ((int)(cx + 6 * strlen(s)) > 128) { printf("OVERFLOW: '%s' at x=%d\n", s, cx); overflow++; }
    char b[200]; snprintf(b, sizeof(b), "%d %d %d %s", cx, cy, (int)c, s); texts.push_back(b); cx += 6 * strlen(s); }
  void printWordWrap(const char* s, int w) override {   // simple wrap at w/6 chars
    int per = w / 6; std::string str(s); int y = cy, x0 = cx;
    while (!str.empty()) {
      int n = (int)str.size() <= per ? (int)str.size() : per;
      if (n < (int)str.size()) { int sp = str.rfind(' ', n); if (sp > 0) n = sp; }
      setCursor(x0, y); print(str.substr(0, n).c_str()); str = str.substr(n); while (!str.empty() && str[0]==' ') str.erase(0,1); y += 10; }
  }
  void fillRect(int x, int y, int w, int h) override {
    for (int i = x; i < x + w; i++) for (int j = y; j < y + h; j++) if (i >= 0 && j >= 0 && i < 128 && j < 128) px[j][i] = c ? 1 : 0; }
  void drawRect(int x, int y, int w, int h) override {
    fillRect(x, y, w, 1); fillRect(x, y + h - 1, w, 1); fillRect(x, y, 1, h); fillRect(x + w - 1, y, 1, h); }
  void drawXbm(int, int, const uint8_t*, int, int) override {}
  uint16_t getTextWidth(const char* s) override { int n = strlen(s); return n * 6 > 126 ? 126 : n * 6; }
  void endFrame() override {}
  void dump(const char* path) {
    FILE* f = fopen(path, "w");
    for (int j = 0; j < 128; j++) { for (int i = 0; i < 128; i++) fputc(px[j][i] ? '#' : '.', f); fputc('\n', f); }
    for (auto& t : texts) fprintf(f, "T %s\n", t.c_str());
    fclose(f);
  }
};

static ContactInfo contact(uint8_t id, const char* name, uint8_t type = 1) {
  ContactInfo c; memset(&c, 0, sizeof(c)); c.id.pub_key[0] = id; c.id.pub_key[1] = 0xAB;
  strcpy(c.name, name); c.type = type; c.out_path_len = OUT_PATH_UNKNOWN; return c;
}

#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); fails++; } else passes++; } while (0)
int fails = 0, passes = 0;
int overflow = 0;

int main() {
  Clock clk; SensorManager sens; LocationProvider loc; sens.loc = &loc; NodePrefs prefs; prefs.tz_offset = -6;
  uint8_t self[32] = { 0x99, 0x99 };
  MeshQuest mq; InternalFS.files.clear(); mq.begin(&clk, &sens, &prefs, self);
  const uint32_t DAY = 86400, T0 = 1765000000; // Dec 2025

  // off by default: nothing scores
  clk.t = T0;
  ContactInfo a = contact(1, "Alpha");
  CHECK(!mq.isEnabled());
  mq.onAdvert(a, 0, 5); CHECK(mq.save().nodes_found == 0);

  mq.setEnabled(true);
  mq.onAdvert(a, 0, 5); CHECK(mq.save().nodes_found == 0);      // no class yet
  CHECK(mq.chooseClass(MQ_RANGER)); CHECK(!mq.chooseClass(MQ_MAGE));   // locked once chosen

  // clock not set: nothing scores
  clk.t = 1000; mq.onAdvert(a, 0, 5); CHECK(mq.getIntel() == 0);
  clk.t = T0;

  // node scoring 50 / once a day / 25 / 10 / 10
  mq.onAdvert(a, 0, 5); CHECK(mq.getIntel() == 50); CHECK(mq.save().nodes_found == 1);
  CHECK(mq.save().trophies & MQ_TROPHY_FIRST_CONTACT);
  mq.onAdvert(a, 0, 5); CHECK(mq.getIntel() == 50);
  clk.t += DAY; mq.onAdvert(a, 0, 5); CHECK(mq.getIntel() == 75);
  clk.t += DAY; mq.onAdvert(a, 0, 5); CHECK(mq.getIntel() == 85);
  clk.t += DAY; mq.onAdvert(a, 0, 5); CHECK(mq.getIntel() == 95);
  CHECK(mq.save().nodes_found == 1);
  ContactInfo me = contact(0x99, "Me"); me.id.pub_key[1] = 0x99; memcpy(me.id.pub_key, self, 5);
  mq.onAdvert(me, 0, 5); CHECK(mq.getIntel() == 95);              // own node never scores
  printf("last event: %s\n", mq.lastEvent());

  // daily check-in from a relayed packet
  mesh::Packet p; p.flood = true; p.path_len = 0;
  mq.onPacketHeard(&p); CHECK(mq.getIntel() == 95);               // zero-hop: not from a repeater
  p.path_len = 2; mq.onPacketHeard(&p); CHECK(mq.getIntel() == 100);
  mq.onPacketHeard(&p); CHECK(mq.getIntel() == 100);              // once a day
  CHECK(mq.repeaterFresh());

  // grid squares: Ranger gets +50% (30), needs a fresh repeater, revisits score nothing
  loc.valid = true; loc.lat = 32448700; loc.lon = -99733100;      // Abilene
  g_millis += 20000; mq.loop(); CHECK(mq.getIntel() == 130); CHECK(mq.save().squares_found == 1);
  CHECK(mq.weaponLevel() == 1);                                   // Ranger starter weapon
  g_millis += 20000; mq.loop(); CHECK(mq.getIntel() == 130);
  loc.lat += 5000; g_millis += 20000; mq.loop(); CHECK(mq.getIntel() == 160);   // ~0.35 mi north
  clk.t += MQ_REPEATER_FRESH_SECS + 5;
  loc.lat += 5000; g_millis += 20000; mq.loop(); CHECK(mq.getIntel() == 160);   // no repeater heard lately
  mq.onPacketHeard(&p);                                                        // repeater heard again (same day)
  g_millis += 20000; mq.loop(); CHECK(mq.getIntel() == 190);                    // same square now scores
  loc.lat -= 10000; g_millis += 20000; mq.loop(); CHECK(mq.getIntel() == 190);  // back to first square

  // messages: 10 + 5 per hop, 5 a day
  ContactInfo b = contact(2, "Bravo"); b.out_path_len = 2;
  for (int i = 0; i < 12; i++) mq.onMessageDelivered(b);
  CHECK(mq.save().msgs_scored == 5); CHECK(mq.getIntel() == 190 + 5 * 20);
  CHECK(mq.pendingCount(MQ_GAME_RAVEN) <= 5);
  mq.award(100, "test");                                              // keep later totals as before
  CHECK(mq.getIntel() == 390);

  // rank up to Scout at 500 (currently 390)
  for (int i = 0; i < 3; i++) { ContactInfo c = contact(10 + i, "N"); mq.onAdvert(c, 3, 0); }
  CHECK(mq.getIntel() == 540); CHECK(mq.getRank() == MQ_SCOUT);
  CHECK(mq.takeRankUp() == MQ_SCOUT + 1); CHECK(mq.takeRankUp() == 0);
  CHECK(mq.weaponLevel() == 2);
  CHECK(mq.nextRankAt() == MQ_RANK_ADEPT);

  // switching the game off stops everything
  mq.setEnabled(false);
  { ContactInfo c = contact(50, "Off"); mq.onAdvert(c, 0, 0); } CHECK(mq.getIntel() == 540);
  mq.setEnabled(true);

  // Rogue: night or weak-signal finds get +50%
  {
    MeshQuest r; InternalFS.files.clear(); r.begin(&clk, &sens, &prefs, self); r.setEnabled(true); r.chooseClass(MQ_ROGUE);
    clk.t = T0 - (T0 % DAY) + 18 * 3600;           // 18:00 UTC = 12:00 local (UTC-6): daytime
    ContactInfo c1 = contact(20, "Day"); r.onAdvert(c1, 1, 5.0f); CHECK(r.getIntel() == 50);
    ContactInfo c2 = contact(21, "Weak"); r.onAdvert(c2, 1, -9.0f); CHECK(r.getIntel() == 125);
    clk.t += 10 * 3600;                             // 22:00 local: night
    ContactInfo c3 = contact(22, "Night"); r.onAdvert(c3, 1, 5.0f); CHECK(r.getIntel() == 200);
  }
  // Mage: node heard directly from 10+ miles gets +50%
  {
    MeshQuest m; InternalFS.files.clear(); m.begin(&clk, &sens, &prefs, self); m.setEnabled(true); m.chooseClass(MQ_MAGE);
    loc.valid = true; loc.lat = 32448700; loc.lon = -99733100;
    ContactInfo nearby = contact(30, "Near"); nearby.gps_lat = 32500000; nearby.gps_lon = -99733100;  // ~3.5 mi
    ContactInfo far = contact(31, "Far");     far.gps_lat = 32700000;   far.gps_lon = -99733100;      // ~17 mi
    ContactInfo far_relayed = contact(32, "FarR"); far_relayed.gps_lat = 32700000; far_relayed.gps_lon = -99733100;
    m.onAdvert(nearby, 0, 0); CHECK(m.getIntel() == 50);
    m.onAdvert(far, 0, 0); CHECK(m.getIntel() == 125);
    m.onAdvert(far_relayed, 2, 0); CHECK(m.getIntel() == 175);    // relayed: no bonus
  }

  // Artificer: a route hash another repeater shares is not credited
  {
    clk.t = T0 + 30 * DAY;
    MeshQuest a; InternalFS.files.clear(); a.begin(&clk, &sens, &prefs, self); a.setEnabled(true); a.chooseClass(MQ_ARTIFICER);
    uint8_t rpt[6] = { 0x5A, 0x11, 0x22, 0x33, 0x44, 0x55 };
    a.toggleMyRepeater(rpt);
    mesh::Packet adv; adv.flood = true; adv.type = PAYLOAD_TYPE_ADVERT; adv.payload_len = 101; adv.path_len = 1; adv.path[0] = 0x10;
    memset(adv.payload, 0, sizeof(adv.payload)); adv.payload[0] = 0x5A; adv.payload[1] = 0x99; adv.payload[100] = ADV_TYPE_CHAT;
    a.onPacketHeard(&adv); CHECK(!a.hashClashes(rpt, 1));                 // a companion: no clash
    adv.payload[100] = ADV_TYPE_REPEATER; a.onPacketHeard(&adv);
    CHECK(a.hashClashes(rpt, 1)); CHECK(!a.hashClashes(rpt, 2));
    uint32_t base = a.getIntel();
    mesh::Packet q; q.flood = true; q.type = PAYLOAD_TYPE_TXT_MSG; q.payload_len = 10; q.payload[1] = 0x42;
    q.path_len = 1; q.path[0] = 0x5A; a.onPacketHeard(&q); CHECK(a.getIntel() == base);        // 1-byte hash shared: no credit
    q.path_len = 0x40 | 1; q.path[0] = 0x5A; q.path[1] = 0x11; a.onPacketHeard(&q); CHECK(a.getIntel() == base + 5);  // 2-byte: fine
    MeshQuest b; InternalFS.files.clear(); b.begin(&clk, &sens, &prefs, self); b.setEnabled(true); b.chooseClass(MQ_ARTIFICER);
    b.toggleMyRepeater(rpt);
    b.setClashCheck([](void*, const uint8_t* mine, const uint8_t* h, uint8_t sz) { return sz == 1 && h[0] == 0x5A; }, NULL);
    CHECK(b.hashClashes(rpt, 1)); CHECK(!b.hashClashes(rpt, 2));      // clash found in contacts
  }

  // Artificer: relay credit through the player's own repeater
  {
    clk.t = T0 + 30 * DAY;
    MeshQuest a; InternalFS.files.clear(); a.begin(&clk, &sens, &prefs, self); a.setEnabled(true); a.chooseClass(MQ_ARTIFICER);
    uint8_t rpt[6] = { 0x5A, 0x11, 0x22, 0x33, 0x44, 0x55 };
    CHECK(a.toggleMyRepeater(rpt) == 1); CHECK(a.isMyRepeater(rpt));
    mesh::Packet q; q.flood = true; q.type = PAYLOAD_TYPE_ADVERT; q.payload_len = 100;
    q.path_len = 2; q.path[0] = 0x10; q.path[1] = 0x20;                    // not via mine
    q.payload[0] = 0x77; a.onPacketHeard(&q); CHECK(a.getIntel() == 5);    // only the check-in
    q.path[1] = 0x5A; a.onPacketHeard(&q); CHECK(a.getIntel() == 10);      // via mine: +5
    CHECK(a.weaponLevel() == 1);
    a.onPacketHeard(&q); CHECK(a.getIntel() == 10);                        // same node again today
    q.type = PAYLOAD_TYPE_TXT_MSG; q.payload[1] = 0x42; a.onPacketHeard(&q); CHECK(a.getIntel() == 15);
    q.type = PAYLOAD_TYPE_GRP_TXT; q.payload[0] = 0x01; a.onPacketHeard(&q); CHECK(a.getIntel() == 15);  // sender unknown
    q.type = PAYLOAD_TYPE_ADVERT; memcpy(q.payload, rpt, 6); a.onPacketHeard(&q); CHECK(a.getIntel() == 15); // the repeater itself
    q.path_len = 0x40 | 2; q.path[0] = 0x5A; q.path[1] = 0x11; q.path[2] = 0x99; q.path[3] = 0x99;   // 2-byte hashes
    q.payload[0] = 0x31; a.onPacketHeard(&q); CHECK(a.getIntel() == 20);
    for (int i = 0; i < 40; i++) { q.payload[0] = 0x80 + i; a.onPacketHeard(&q); }
    CHECK(a.save().relay_count == MQ_RELAY_DAILY_CAP); CHECK(a.getIntel() == 5 + 5 * MQ_RELAY_DAILY_CAP);
    ContactInfo mine = contact(0x5A, "MyRpt", ADV_TYPE_REPEATER); memcpy(mine.id.pub_key, rpt, 6);
    uint32_t before = a.getIntel(); a.onAdvert(mine, 0, 0); CHECK(a.getIntel() == before);   // own repeater: no discovery
    CHECK(a.toggleMyRepeater(rpt) == 0); CHECK(!a.isMyRepeater(rpt));
    for (int i = 0; i < 4; i++) { uint8_t k[6] = { (uint8_t)i }; CHECK(a.toggleMyRepeater(k) == 1); }
    uint8_t k5[6] = { 9 }; CHECK(a.toggleMyRepeater(k5) == -1);
    // My repeaters screen
    UITask ui; MQRepeater list[3] = { { {0,0,0,0,0,0}, "Tower ABI" }, { {7}, "Hilltop" }, { {8}, "Barn" } };
    ui.rpts = list; ui.nrpt = 3;
    MeshQuestScreen ms(&ui, &a); for (int i = 0; i < 3; i++) ms.handleInput(KEY_DOWN); ms.handleInput(KEY_ENTER);
    ms.handleInput(KEY_DOWN); FakeDisplay rd; rd.clear(); ms.render(rd); rd.dump("out/repeaters.txt");
  }

  // Paladin: welcome a new find, get +50% of that find when the message is delivered
  {
    clk.t = T0 + 40 * DAY;
    MeshQuest pl; InternalFS.files.clear(); pl.begin(&clk, &sens, &prefs, self); pl.setEnabled(true); pl.chooseClass(MQ_PALADIN);
    ContactInfo nn = contact(60, "Newbie"); nn.out_path_len = 1;
    pl.onAdvert(nn, 1, 0); CHECK(pl.getIntel() == 50); CHECK(pl.weaponLevel() == 0);
    pl.onMessageDelivered(nn); CHECK(pl.getIntel() == 50 + 25 + 15); CHECK(pl.save().welcomes_scored == 1);
    CHECK(pl.weaponLevel() == 1);
    pl.onMessageDelivered(nn); CHECK(pl.getIntel() == 90 + 15);             // second message: no second welcome
    ContactInfo late = contact(61, "Late"); late.out_path_len = 0;
    pl.onAdvert(late, 1, 0); CHECK(pl.getIntel() == 155);
    clk.t += DAY + 60; pl.onMessageDelivered(late); CHECK(pl.getIntel() == 165);   // too late: message only
    ContactInfo old = contact(1, "Alpha2"); // a node heard before is not new: no welcome slot
    MeshQuest r2; InternalFS.files.clear(); r2.begin(&clk, &sens, &prefs, self); r2.setEnabled(true); r2.chooseClass(MQ_RANGER);
    ContactInfo nr = contact(62, "N"); nr.out_path_len = 0; r2.onAdvert(nr, 1, 0); r2.onMessageDelivered(nr);
    CHECK(r2.getIntel() == 60); CHECK(r2.save().welcomes_scored == 0);       // other classes: no welcome bonus
    (void)old;
    MeshQuestScreen st(nullptr, &pl); for (int i = 0; i < 4; i++) st.handleInput(KEY_DOWN); st.handleInput(KEY_ENTER);
    FakeDisplay sd; sd.clear(); st.render(sd); sd.dump("out/stats.txt");
  }

  // ---- persistence: a new instance loads what the last one saved ----
  {
    InternalFS.files.clear(); clk.t = T0 + 50 * DAY;
    MeshQuest a; a.begin(&clk, &sens, &prefs, self); a.setEnabled(true); a.chooseClass(MQ_HERALD);
    ContactInfo c = contact(70, "Saved"); a.onAdvert(c, 0, 0); a.saveNow();
    MeshQuest b; b.begin(&clk, &sens, &prefs, self);
    CHECK(b.isEnabled()); CHECK(b.getClass() == MQ_HERALD); CHECK(b.getIntel() == 50); CHECK(b.pendingCount() == 1);
    b.onAdvert(c, 0, 0); CHECK(b.getIntel() == 50);                        // node table was saved too
  }

  // ---- mini-games: 1x paid at once, game adds up to 2x more; expiry; Mage bonus; Perfect Lock ----
  {
    InternalFS.files.clear(); clk.t = T0 + 60 * DAY;
    MeshQuest g; g.begin(&clk, &sens, &prefs, self); g.setEnabled(true); g.chooseClass(MQ_MAGE);
    ContactInfo c1 = contact(80, "One"), c2 = contact(81, "Two");
    g.onAdvert(c1, 0, 6); clk.t += 10; g.onAdvert(c2, 3, -9);
    CHECK(g.getIntel() == 100); CHECK(g.pendingCount() == 2);
    MQPending p; CHECK(g.peekPending(p)); CHECK(strcmp(p.name, "One") == 0); CHECK(p.diff == 0);
    CHECK(g.takePending(p)); CHECK(g.pendingCount() == 1); CHECK(g.weaponLevel() == 1);   // Mage: first tuning game
    CHECK(MeshQuest::multiplierX10(0) == 10); CHECK(MeshQuest::multiplierX10(50) == 15); CHECK(MeshQuest::multiplierX10(100) == 20);
    uint32_t extra = g.finishGame(p, 100, true); CHECK(extra == 75);       // 1x more (2x in all), +50% Mage
    MQPending p2; CHECK(g.takePending(p2)); CHECK(p2.diff == 3);
    extra = g.finishGame(p2, 0, false); CHECK(extra == 0);
    CHECK(g.save().games_played == 2);
    g.onAdvert(contact(82, "Three"), 0, 0); CHECK(g.pendingCount() == 1);
    clk.t += MQ_GAME_WINDOW_SECS + 5; g_millis += 100; g.loop(); CHECK(g.pendingCount() == 0);   // expired, keeps 1x
    for (int i = 0; i < 20; i++) g.onAdvert(contact(100 + i, "Many"), 0, 0);
    CHECK(g.pendingCount() == MQ_MAX_PENDING);                              // oldest dropped when full
    InternalFS.files.clear();
    MeshQuest rg; rg.begin(&clk, &sens, &prefs, self); rg.setEnabled(true); rg.chooseClass(MQ_RANGER);
  }
  {
    InternalFS.files.clear(); clk.t = T0 + 70 * DAY;
    MeshQuest r; r.begin(&clk, &sens, &prefs, self); r.setEnabled(true); r.chooseClass(MQ_RANGER);
    mesh::Packet rp; rp.flood = true; rp.path_len = 1; r.onPacketHeard(&rp);
    loc.valid = true; loc.lat = 33000000; loc.lon = -98000000; loc.sats = 9;
    g_millis += 20000; r.loop(); CHECK(r.pendingCount() == 0); CHECK(r.save().lock_n == 1);   // 1 square: no game yet
    loc.lat += 5000; g_millis += 20000; r.loop(); CHECK(r.pendingCount() == 0);
    loc.lat += 5000; g_millis += 20000; r.loop(); CHECK(r.pendingCount() == 1); CHECK(r.save().lock_n == 0);   // 3rd square
    r._dirty_save = true; r.saveNow(); MeshQuest r2; r2.begin(&clk, &sens, &prefs, self); CHECK(r2.pendingCount() == 1);
    MQPending q; r.takePending(q); CHECK(q.game == MQ_GAME_LOCK); CHECK(q.diff == 9); CHECK(q.pts == 90);   // 3 x 30 (Ranger)
    CHECK(strcmp(q.name, "3 squares") == 0);
    uint32_t before = r.getIntel(); uint32_t ex = r.finishGame(q, 100, true);
    CHECK(ex == 90); CHECK(r.getIntel() == before + 90); CHECK(r.save().trophies & MQ_TROPHY_PERFECT_LOCK);
  }

  // ---- repeat sightings: capped at 100 a day; Intel sources tallied ----
  {
    InternalFS.files.clear(); clk.t = T0 + 75 * DAY;
    MeshQuest q; q.begin(&clk, &sens, &prefs, self); q.setEnabled(true); q.chooseClass(MQ_ARTIFICER);
    for (int i = 0; i < 20; i++) q.onAdvert(contact(150 + i, "N"), 0, 3);
    CHECK(q.getIntel() == 20 * MQ_PTS_NODE_NEW); CHECK(q.save().src[MQ_SRC_NEW_NODE] == 1000);
    clk.t += DAY;
    for (int i = 0; i < 20; i++) q.onAdvert(contact(150 + i, "N"), 0, 3);   // 20 x 25 would be 500
    CHECK(q.getIntel() == 1000 + MQ_REPEAT_DAILY_CAP); CHECK(q.save().today_repeat == MQ_REPEAT_DAILY_CAP);
    CHECK(q.save().src[MQ_SRC_REPEAT] == MQ_REPEAT_DAILY_CAP);
    q.onAdvert(contact(190, "Fresh"), 0, 3); CHECK(q.getIntel() == 1150);    // new finds are never capped
    clk.t += DAY;
    for (int i = 0; i < 20; i++) q.onAdvert(contact(150 + i, "N"), 0, 3);   // a new day: 100 more
    CHECK(q.getIntel() == 1250);
    CHECK(q._nodes[0].times == 3);                                           // capped sightings still count as heard
    { MQPending mp; memset(&mp, 0, sizeof(mp)); mp.game = MQ_GAME_TUNING; mp.pts = 50; q.finishGame(mp, 100, true); }   // mini-games tallied too
    CHECK(q.save().src[MQ_SRC_GAMES] == 50);
    UITask ui2; MeshQuestScreen ss(&ui2, &q); FakeDisplay sd;
    ss._mode = 0; ss._sel = 6; ss.handleInput(KEY_ENTER); CHECK(ss._mode == 2); CHECK(ss._stats_page == 0);
    ss.handleInput(KEY_RIGHT); CHECK(ss._stats_page == 1); CHECK(ss._mode == 2);
    sd.clear(); ss.render(sd); sd.dump("out/stats_sources.txt");
    ss.handleInput(KEY_LEFT); CHECK(ss._stats_page == 0); ss.handleInput(KEY_ENTER); CHECK(ss._mode == 0);
  }

  // ---- squares: 50 a day pay Intel, more still clear the map ----
  {
    InternalFS.files.clear(); clk.t = T0 + 77 * DAY;
    MeshQuest dq; dq.begin(&clk, &sens, &prefs, self); dq.setEnabled(true); dq.chooseClass(MQ_ARTIFICER);
    dq.setGameOn(MQ_GAME_LOCK, false);
    loc.valid = true; loc.lat = 32000000; loc.lon = -99000000; loc.sats = 9;
    for (int i = 0; i < 60; i++) {
      mesh::Packet rp; rp.flood = true; rp.path_len = 1; dq.onPacketHeard(&rp);
      loc.lat += 5000; g_millis += 20000; dq.loop();
    }
    printf("drove 60 squares: %u found, %u paid, %lu Intel\n", dq.save().squares_found, dq.save().today_squares, (unsigned long)dq.getIntel());
    CHECK(dq.save().squares_found == 60); CHECK(dq.save().today_squares == MQ_SQUARE_DAILY_CAP);
    CHECK(dq.save().src[MQ_SRC_SQUARE] == MQ_SQUARE_DAILY_CAP * MQ_PTS_SQUARE);
    clk.t += DAY;
    mesh::Packet rp; rp.flood = true; rp.path_len = 1; dq.onPacketHeard(&rp);
    loc.lat += 5000; g_millis += 20000; dq.loop();
    CHECK(dq.save().today_squares == 1);                                  // a new day pays again
    UITask ui3; MeshQuestScreen ss(&ui3, &dq); FakeDisplay sd; ss._mode = 2; ss._stats_page = 1; sd.clear(); ss.render(sd); sd.dump("out/stats_sources.txt");
  }

  // ---- tokens and class switching ----
  {
    InternalFS.files.clear(); clk.t = T0 + 80 * DAY;
    MeshQuest t; t.begin(&clk, &sens, &prefs, self); t.setEnabled(true); t.chooseClass(MQ_ROGUE);
    CHECK(!t.tokenUsable(MQ_TOKEN_NOVICE)); CHECK(!t.switchClass(MQ_MAGE, MQ_TOKEN_NOVICE));
    t.award(600, "test"); CHECK(t.getRank() == MQ_SCOUT);
    CHECK(t.save().tokens[MQ_TOKEN_NOVICE] == 1); CHECK(t.takeTokenUp() == MQ_TOKEN_NOVICE + 1);
    t.award(10, "test"); CHECK(t.save().tokens[MQ_TOKEN_NOVICE] == 1);     // only once per class
    CHECK(t.switchClass(MQ_MAGE, MQ_TOKEN_NOVICE)); CHECK(t.getClass() == MQ_MAGE);
    CHECK(t.getIntel() == 152); CHECK(t.save().tokens[MQ_TOKEN_NOVICE] == 0);   // 25% of 610
    CHECK(t.save().classes[MQ_ROGUE].intel == 610);                         // old class keeps its progress
    CHECK(!t.switchClass(MQ_ROGUE, MQ_TOKEN_NOVICE));                        // token used up
    t.award(5000, "test"); CHECK(t.getRank() == MQ_VETERAN);                 // Mage: Scout + Veteran tokens
    CHECK(t.save().tokens[MQ_TOKEN_NOVICE] == 1); CHECK(t.save().tokens[MQ_TOKEN_JOURNEY] == 1);
    CHECK(t.switchClass(MQ_ROGUE, MQ_TOKEN_JOURNEY)); CHECK(t.getIntel() == 2576);   // max(610, 50% of 5152)
    CHECK(!t.switchClass(MQ_ROGUE, MQ_TOKEN_NOVICE));                        // already that class
    t.award(13000, "test"); CHECK(t.getRank() == MQ_LEGEND); CHECK(t.save().tokens[MQ_TOKEN_MASTER] == 1);
    CHECK(t.tokenUsable(MQ_TOKEN_MASTER));
    CHECK(t.switchClass(MQ_HERALD, MQ_TOKEN_MASTER)); CHECK(t.getIntel() == 15576);   // keeps all
    CHECK(!t.tokenUsable(MQ_TOKEN_MASTER)); CHECK(t.masterReadyIn() > 6 * DAY);
    clk.t += 7 * DAY + 1; CHECK(t.tokenUsable(MQ_TOKEN_MASTER)); CHECK(t.save().tokens[MQ_TOKEN_MASTER] == 1);
    MeshQuest t2; t2.begin(&clk, &sens, &prefs, self); CHECK(t2.getClass() == MQ_HERALD); CHECK(t2.save().tokens[MQ_TOKEN_MASTER] == 1);
  }

  // ---- backup and restore over USB ----
  {
    InternalFS.files.clear(); clk.t = T0 + 90 * DAY;
    MeshQuest a; a.begin(&clk, &sens, &prefs, self); a.setEnabled(true); a.chooseClass(MQ_ARTIFICER);
    for (int i = 0; i < 5; i++) a.onAdvert(contact(150 + i, "Bk"), 0, 0);
    a.rememberCell(0x12345678); a.rememberCell(0x0BADF00D);
    Serial.out.clear(); Serial.connected = true;
    CHECK(a.sendBackup());
    std::string line = Serial.out;
    CHECK(line.rfind("MQB1:", 0) == 0); CHECK(line.back() == '\n');
    auto saved = InternalFS.files;
    printf("backup line: %zu chars\n", line.size());
    { FILE* f = fopen("out/backup.txt", "w"); fwrite(line.data(), 1, line.size(), f); fclose(f); }
    Serial.connected = false; CHECK(!a.sendBackup()); Serial.connected = true;

    // wipe everything, then restore onto a fresh device
    InternalFS.files.clear();
    MeshQuest b; b.begin(&clk, &sens, &prefs, self); CHECK(!b.isEnabled()); CHECK(b.getIntel() == 0);
    Serial.out.clear(); b.restoreBegin(); CHECK(Serial.out == "MQREADY\n");
    std::string noisy = "junk\r\nMQB1" + line.substr(0, 40);   // a false start
    for (char ch : std::string("garbage\n")) Serial.in.push_back(ch);
    for (size_t i = 0; i < line.size(); i++) { Serial.in.push_back(line[i]); if (i % 97 == 0) CHECK(b.restorePoll() == 0); }
    CHECK(b.restorePoll() == 1); CHECK(Serial.out.find("MQOK") != std::string::npos);
    CHECK(b.isEnabled()); CHECK(b.getClass() == MQ_ARTIFICER); CHECK(b.getIntel() == 250);
    CHECK(InternalFS.files["/mq_grid"] == saved["/mq_grid"]); CHECK(InternalFS.files["/mq_nodes"] == saved["/mq_nodes"]);
    CHECK(!InternalFS.exists("/mq_save.new"));
    b.onAdvert(contact(150, "Bk"), 0, 0); CHECK(b.getIntel() == 250);       // node list came back

    // a damaged line is refused and nothing changes
    std::string bad = line; bad[30] = bad[30] == 'a' ? 'b' : 'a';
    auto before = InternalFS.files;
    Serial.out.clear(); b.restoreBegin();
    for (char ch : bad) Serial.in.push_back(ch);
    CHECK(b.restorePoll() == -1); CHECK(Serial.out.find("MQERR") != std::string::npos);
    CHECK(InternalFS.files == before);
    Serial.in.clear();
    // cut short, then cancelled
    b.restoreBegin(); for (size_t i = 0; i < line.size() / 2; i++) Serial.in.push_back(line[i]);
    CHECK(b.restorePoll() == 0); b.restoreCancel(); CHECK(InternalFS.files == before); Serial.in.clear();
  }

  // ---- Adventure Journal and coverage log ----
  {
    InternalFS.files.clear(); clk.t = T0 + 95 * DAY; prefs.tz_offset = -6;
    MeshQuest j; j.begin(&clk, &sens, &prefs, self); j.setEnabled(true); j.chooseClass(MQ_RANGER);
    CHECK(j.journalCount() == 1);
    MQJournal e; CHECK(j.journalGet(0, e)); CHECK(strcmp(e.text, "Became a Ranger") == 0); CHECK(e.cls == MQ_RANGER);
    j.onAdvert(contact(160, "RoofTop-ABI"), 0, 5);
    MQJournal e1; CHECK(j.journalGet(0, e)); CHECK(j.journalGet(1, e1));
    CHECK(!strcmp(e.text, "Found RoofTop-ABI") || !strcmp(e1.text, "Found RoofTop-ABI"));
    CHECK(strstr(e.text, "Trophy: First Contact") || strstr(e1.text, "Trophy: First Contact"));   // trophies come along
    // squares: one line per day, written once the next day starts
    mesh::Packet rp; rp.flood = true; rp.path_len = 2;
    loc.valid = true; loc.lat = 32448700; loc.lon = -99733100;
    j.onPacketHeard(&rp, 0, -120);                                 // a repeater heard, before any GPS square
    g_millis += 20000; j.loop(); j.onPacketHeard(&rp, 6.5f, -88);
    loc.lat += 5000; g_millis += 20000; j.loop(); j.onPacketHeard(&rp, 2, -101);
    loc.lat += 5000; g_millis += 20000; j.loop();                  // a third square, nothing heard in it
    CHECK(j.squaresToday() == 3);
    int before = j.journalCount();
    clk.t += DAY; loc.lat += 5000; g_millis += 20000; j.loop(); j.onPacketHeard(&rp, 1, -110); g_millis += 20000; j.loop();
    CHECK(j.journalCount() >= before + 1); CHECK(j.squaresToday() == 1);
    bool found3 = false;
    for (int i = 0; i < j.journalCount(); i++) if (j.journalGet(i, e) && strcmp(e.text, "3 new squares") == 0) found3 = true;
    CHECK(found3);
    // rank up
    j.award(j.nextRankAt() - j.getIntel(), "t"); CHECK(j.journalGet(0, e)); CHECK(strncmp(e.text, "Reached", 7) == 0);
    // coverage: four squares, best signal kept, the silent one counted as weak
    j.saveNow();
    CHECK(j.coverageCount() == 4);
    auto& cov = InternalFS.files["/mq_cov"]; CHECK(cov.size() == 4 * sizeof(MQCovRec));
    MQCovRec r0; memcpy(&r0, cov.data(), sizeof(r0)); CHECK(r0.rssi == -88); CHECK(r0.snr_x4 == 26); CHECK(r0.count >= 1);
    MQCovRec r2; memcpy(&r2, cov.data() + 2 * sizeof(MQCovRec), sizeof(r2)); CHECK(r2.count == 0); CHECK(MeshQuest::covWeak(r2));
    CHECK(!MeshQuest::covWeak(r0));
    // revisiting merges instead of adding a row
    loc.lat -= 15000; g_millis += 20000; j.loop(); j.onPacketHeard(&rp, 8, -70); j.saveNow();
    CHECK(j.coverageCount() == 4); memcpy(&r0, cov.data(), sizeof(r0)); CHECK(r0.rssi == -70); CHECK(r0.snr_x4 == 32);
    // journal trims itself
    for (int i = 0; i < MQ_JOURNAL_MAX + 5; i++) j.journal(MQ_J_MILESTONE, "x%d", i);
    CHECK(j.journalCount() <= MQ_JOURNAL_MAX); CHECK(j.journalCount() >= MQ_JOURNAL_KEEP);
    CHECK(j.journalGet(0, e)); char want[16]; snprintf(want, sizeof(want), "x%d", MQ_JOURNAL_MAX + 4); CHECK(strcmp(e.text, want) == 0);
    // backups carry both; an old-style backup (no journal) clears the journal on restore
    Serial.out.clear(); Serial.connected = true; CHECK(j.sendBackup());
    std::string line = Serial.out; auto saved = InternalFS.files;
    { FILE* f = fopen("out/backup_cov.txt", "w"); fwrite(line.data(), 1, line.size(), f); fclose(f); }
    InternalFS.files.clear();
    MeshQuest k; k.begin(&clk, &sens, &prefs, self);
    Serial.out.clear(); k.restoreBegin(); for (char ch : line) Serial.in.push_back(ch);
    CHECK(k.restorePoll() == 1);
    CHECK(InternalFS.files["/mq_jrnl"] == saved["/mq_jrnl"]); CHECK(InternalFS.files["/mq_cov"] == saved["/mq_cov"]);
    // the screens
    UITask ui; MeshQuestScreen sc(&ui, &k); FakeDisplay fd;
    sc._mode = 0; sc._sel = 10; fd.clear(); sc.render(fd); fd.dump("out/menu_journal.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 21);
    fd.clear(); sc.render(fd); fd.dump("out/journal.txt");
    sc.handleInput(KEY_RIGHT); CHECK(sc._jsel == 5); sc.handleInput(KEY_ENTER); CHECK(sc._jdetail);
    fd.clear(); sc.render(fd); fd.dump("out/journal_entry.txt");
    sc.handleInput(KEY_CANCEL); CHECK(!sc._jdetail); sc.handleInput(KEY_CANCEL); CHECK(sc._mode == 0);
    sc._sel = 11; sc.handleInput(KEY_ENTER);                       // Back
    sc._mode = 0; sc._sel = 0; fd.clear(); sc.render(fd); fd.dump("out/menu_top.txt");
    // the map: visited squares filled, the silent one hollow
    k.setTool(MQ_TOOL_MAP, true); loc.lat -= 15000;
    sc._mode = 8; sc._tool_sel = 1; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 9);
    int weak = 0; for (unsigned i = 0; i < sizeof(sc._map_weak); i++) for (int b = 0; b < 8; b++) weak += (sc._map_weak[i] >> b) & 1;
    CHECK(weak >= 1);
    fd.clear(); sc.render(fd); fd.dump("out/map_weak.txt");
    // Start over clears the journal but keeps the coverage log
    k.startOver(); CHECK(k.journalCount() == 1); CHECK(k.journalGet(0, e)); CHECK(strcmp(e.text, "A fresh start") == 0);
    CHECK(k.coverageCount() == 4);
    loc.valid = false; Serial.in.clear();
  }

  // ---- mini-game screens, played through the screen with a simulated clock ----
  {
    InternalFS.files.clear(); clk.t = T0 + 100 * DAY;
    MeshQuest m; m.begin(&clk, &sens, &prefs, self); m.setEnabled(true); m.chooseClass(MQ_RANGER);
    m.onAdvert(contact(200, "Hilltop"), 0, -3);
    UITask ui; MeshQuestScreen sc(&ui, &m); FakeDisplay gd;
    sc.handleInput(KEY_DOWN); sc.handleInput(KEY_DOWN); sc.handleInput(KEY_ENTER);  // Mini-games
    CHECK(sc._mode == 16); CHECK(sc._gsel == 0); gd.clear(); sc.render(gd); gd.dump("out/minigames.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4); gd.clear(); sc.render(gd); gd.dump("out/game_intro.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._gstate == 1); CHECK(m.pendingCount() == 0);
    // a good player: steer toward the signal, one tap per 150 ms
    unsigned long t0 = g_millis;
    while (sc._gstate == 1 && g_millis - t0 < 20000) {
      g_millis += 50; sc.poll();
      if ((g_millis / 50) % 3 == 0) { if (sc._target > sc._cursor + 3) sc.handleInput(KEY_RIGHT); else if (sc._target < sc._cursor - 3) sc.handleInput(KEY_LEFT); }
      if (g_millis - t0 == 6000) { gd.clear(); sc.render(gd); gd.dump("out/game_tuning.txt"); }
    }
    CHECK(sc._gstate == 2); printf("tuning score %u extra %u\n", sc._score, sc._extra);
    CHECK(sc._score > 60);
    // game sounds: the tuner ticks like a Geiger counter, faster on the signal
    CHECK(ui.sounds > 20); CHECK(strcmp(ui.last_sound, MQ_SND_TICK) == 0);
    {
      MeshQuestScreen ts(&ui, &m); ts._mode = 4; ts._game.game = MQ_GAME_TUNING; ts._game.diff = 1; ts._game.at = 777; ts.startGame();
      int before = ui.sounds; unsigned long s0 = g_millis;
      while (g_millis - s0 < 2000) { g_millis += 20; ts._cursor = (int)ts._target; ts.poll(); }
      int close = ui.sounds - before; before = ui.sounds; s0 = g_millis;
      while (g_millis - s0 < 2000) { g_millis += 20; ts._cursor = ts._target > 64 ? 4 : 123; ts.poll(); }
      int far = ui.sounds - before;
      printf("Geiger ticks in 2 s: on the signal %d, far off %d\n", close, far); CHECK(close > far * 3); CHECK(far >= 2);
      m.setSound(false); before = ui.sounds; s0 = g_millis;
      while (g_millis - s0 < 1000) { g_millis += 20; ts.poll(); }
      CHECK(ui.sounds == before);                                 // switched off: silent
      m.setSound(true);
    }
    // the screen stays on while playing and while the orb is open
    { MeshQuestScreen ks(&ui, &m); ks._mode = 4; CHECK(ks.keepAwake()); ks._mode = 16; CHECK(!ks.keepAwake());
      ks._mode = 10; m.setTool(MQ_TOOL_FOX, false); CHECK(!ks.keepAwake());
      m._save.tools &= ~MQ_TOOL_SAVER; m.setTool(MQ_TOOL_FOX, true); CHECK(ks.keepAwake()); m.setTool(MQ_TOOL_FOX, false);
      ks._mode = 0; CHECK(!ks.keepAwake()); }
    // the switch lives in the Mini-games menu
    { MeshQuestScreen ms(&ui, &m); ms._mode = 16; ms._gsel = 7; ms.handleInput(KEY_ENTER); CHECK(!m.soundOn());
      gd.clear(); ms.render(gd); gd.dump("out/minigames_sound.txt");
      ms.handleInput(KEY_ENTER); CHECK(m.soundOn()); ms._gsel = 8; ms.handleInput(KEY_ENTER); CHECK(ms._mode == 0); }
    for (int dd = 0; dd < 4; dd++) {               // how a steady tapper (about 6.7 presses a second) does at each difficulty
      for (int tap_ms : {150, 300}) {
        MeshQuestScreen ts(&ui, &m); ts._mode = 4; ts._game.game = MQ_GAME_TUNING; ts._game.diff = dd; ts._game.pts = 50; ts._game.at = 12345 + dd;
        ts.startGame(); unsigned long s0 = g_millis; uint32_t samples = 0, inz = 0;
        while (g_millis - s0 < MQ_TUNING_MILLIS) {
          g_millis += 50; ts.poll(); if (ts._gstate != 1) break;
          if ((g_millis - s0) % tap_ms == 0) { if (ts._target > ts._cursor + 4) ts.handleInput(KEY_RIGHT); else if (ts._target < ts._cursor - 4) ts.handleInput(KEY_LEFT); }
          samples = ts._samples; inz = ts._inzone;
        }
        printf("difficulty %d, a press every %d ms: on signal %u%%\n", dd, tap_ms, samples ? inz * 100 / samples : 0);
      }
    }
    gd.clear(); sc.render(gd); gd.dump("out/game_result.txt");
    // Satellite Lock: press when the ping is in the box
    mesh::Packet rp; rp.flood = true; rp.path_len = 1; m.onPacketHeard(&rp);
    loc.valid = true; loc.lat = 34000000; loc.lon = -97000000; loc.sats = 6;
    for (int k = 0; k < 3; k++) { loc.lat += 5000; g_millis += 20000; m.loop(); }
    CHECK(m.pendingCount() == 1);
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 16);            // no more tuning games: back to the tabs
    sc._gsel = 1; sc.handleInput(KEY_ENTER); CHECK(sc._gstate == 0); CHECK(sc._game.game == MQ_GAME_LOCK);
    sc.handleInput(KEY_ENTER); t0 = g_millis; bool shot = false;
    while (sc._gstate == 1 && g_millis - t0 < 40000) {
      g_millis += 20; sc.poll();
      if (sc._gstate != 1) break;
      int x = sc.lockX(g_millis);
      if (!sc._judged && x >= 96 - 2 && x <= 96 + 2) sc.handleInput(KEY_ENTER);
      if (!shot && sc._ping == 2 && x > 60) { shot = true; gd.clear(); sc.render(gd); gd.dump("out/game_lock.txt"); }
    }
    CHECK(sc._gstate == 2); CHECK(sc._hits == MQ_LOCK_PINGS); CHECK(sc._perfect);
    CHECK(m.save().trophies & MQ_TROPHY_PERFECT_LOCK);
    gd.clear(); sc.render(gd); gd.dump("out/game_lock_result.txt");
    // an interrupted game (a message arrived) ends with its score so far when MeshQuest is reopened
    m.onAdvert(contact(201, "Cut"), 0, 0); sc._mode = 4; sc._gtype = MQ_GAME_TUNING; CHECK(m.peekPending(sc._game, MQ_GAME_TUNING)); sc._gstate = 0;
    sc.handleInput(KEY_ENTER); CHECK(sc._gstate == 1); g_millis += 3000; sc.poll();
    uint32_t played = m.save().games_played; sc.open(); CHECK(sc._mode == 0); CHECK(m.save().games_played == played);
    CHECK(m.pendingCount() == 0);  // interrupted game counted
    // token chooser and backup screens
    m.award(600, "t"); sc._mode = 0; sc._sel = 1; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 1); CHECK(sc._switching);
    CHECK(sc._pick != MQ_RANGER); sc.handleInput(KEY_ENTER); CHECK(sc._mode == 5);
    gd.clear(); sc.render(gd); gd.dump("out/tokens.txt");
    sc.handleInput(KEY_ENTER); CHECK(m.getClass() != MQ_RANGER);
    sc._mode = 0; sc._sel = 8; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 6); gd.clear(); sc.render(gd); gd.dump("out/backup_menu.txt");
    sc._mode = 2; gd.clear(); sc.render(gd); gd.dump("out/stats2.txt");
    sc._mode = 0; sc._sel = 0; gd.clear(); sc.render(gd); gd.dump("out/menu2.txt");
    gd.clear(); m.renderHomePage(gd, 18); gd.dump("out/home2.txt");
  }

  // ---- class token feats ----
  {
    // Shadow Network + Rogue weapon: 6 new nodes at night over 3+ nights
    InternalFS.files.clear(); clk.t = T0 - (T0 % DAY) + 200 * DAY + 18 * 3600;   // noon local
    MeshQuest r; r.begin(&clk, &sens, &prefs, self); r.setEnabled(true); r.chooseClass(MQ_ROGUE);
    r.onAdvert(contact(1, "Day"), 1, 5); CHECK(!(r.save().classes[MQ_ROGUE].flags & MQ_CF_STARTER_WEAPON)); CHECK(r.save().shadow_count == 0);
    clk.t += 10 * 3600;                                    // 22:00 local
    for (int i = 0; i < 6; i++) r.onAdvert(contact(10 + i, "N"), 1, 5);
    CHECK(r.save().classes[MQ_ROGUE].flags & MQ_CF_STARTER_WEAPON); CHECK(r.save().shadow_count == 6); CHECK(r.save().shadow_nights_n == 1);
    CHECK(r.classTokenLeft() == 0);                         // all one night: not yet
    clk.t += DAY; r.onAdvert(contact(20, "N2"), 1, 5); CHECK(r.classTokenLeft() == 0);
    clk.t += 3 * 3600; r.onAdvert(contact(21, "N2b"), 1, 5);   // 01:00, same night
    CHECK(r.save().shadow_nights_n == 2);
    clk.t += DAY; r.onAdvert(contact(22, "N3"), 1, 5);
    CHECK(r.classTokenLeft() > 29 * DAY); CHECK(r.save().feats_done[MQ_ROGUE] == 1); CHECK(r.save().shadow_count == 0);
    CHECK(r.takeTokenUp() == MQ_TOKEN_CLASS + 1);
    CHECK(r.tokenUsable(MQ_TOKEN_CLASS)); CHECK(r.switchClass(MQ_MAGE, MQ_TOKEN_CLASS)); CHECK(r.switchClass(MQ_ROGUE, MQ_TOKEN_CLASS));
    clk.t += 31 * DAY; CHECK(!r.tokenUsable(MQ_TOKEN_CLASS));
  }
  {
    // Farsight
    InternalFS.files.clear(); clk.t = T0 + 300 * DAY;
    MeshQuest m; m.begin(&clk, &sens, &prefs, self); m.setEnabled(true); m.chooseClass(MQ_MAGE);
    loc.valid = true; loc.lat = 32448700; loc.lon = -99733100;
    ContactInfo f1 = contact(40, "F1"); f1.gps_lat = 32700000; f1.gps_lon = -99733100;   // ~17 mi
    ContactInfo f2 = contact(41, "F2"); f2.gps_lat = 32160000; f2.gps_lon = -99733100;   // ~20 mi
    ContactInfo f3 = contact(42, "F3"); f3.gps_lat = 32448700; f3.gps_lon = -99400000;   // ~19 mi
    ContactInfo nearc = contact(43, "Near"); nearc.gps_lat = 32500000; nearc.gps_lon = -99733100;
    m.onAdvert(f1, 1, 0); CHECK(m.save().far_n == 0);       // relayed: no
    m.onAdvert(f1, 0, 0); m.onAdvert(nearc, 0, 0); m.onAdvert(f2, 0, 0); CHECK(m.save().far_n == 2);
    clk.t += 3600; m.onAdvert(f3, 0, 0); CHECK(m.classTokenLeft() == 0);   // all from one square within 12 h
    clk.t += 13 * 3600; ContactInfo f4 = contact(44, "F4"); f4.gps_lat = 32700000; f4.gps_lon = -99500000;
    m.onAdvert(f4, 0, 0); CHECK(m.classTokenLeft() > 0);
  }
  {
    // Cartographer's Seal
    InternalFS.files.clear(); clk.t = T0 + 400 * DAY;
    MeshQuest g; g.begin(&clk, &sens, &prefs, self); g.setEnabled(true); g.chooseClass(MQ_RANGER);
    loc.valid = true; loc.lat = 32448700; loc.lon = -99733100;
    CHECK(g.markSeal() == 1); CHECK(g.save().seal_set); CHECK(g.save().seal_count == 0);
    mesh::Packet rp; rp.flood = true; rp.path_len = 1;
    int32_t r0 = g.save().seal_r0, c0 = g.save().seal_c0;
    int scored = 0;
    for (int rr = 0; rr < 10 && g.save().seal_set; rr++)
      for (int cc = 0; cc < 10 && g.save().seal_set; cc++) {
        // centre of square (r0+rr, c0+cc)
        double lat = (r0 + rr + 0.5) * 0.3 / 69.05;
        double mpd = 69.17 * cos(((r0 + rr) + 0.5) * 0.3 / 69.05 * M_PI / 180.0);
        double lon = (c0 + cc + 0.5) * 0.3 / mpd;
        loc.lat = (long)(lat * 1e6); loc.lon = (long)(lon * 1e6);
        g.onPacketHeard(&rp); g_millis += 20000; g.loop(); scored++;
      }
    printf("seal: squares walked %d, feat done %u\n", scored, g.save().feats_done[MQ_RANGER]);
    CHECK(g.save().feats_done[MQ_RANGER] == 1); CHECK(scored == 85); CHECK(!g.save().seal_set);
    CHECK(g.markSeal() == -1); CHECK(!g.save().seal_set);               // same area: can't seal it twice
    loc.lat = (long)((r0 + 25) * 0.3 / 69.05 * 1e6); CHECK(g.markSeal() == 1);   // 7+ miles north: a new block
    CHECK(g.save().seal_count == 0);
  }
  {
    // Keystone
    InternalFS.files.clear(); clk.t = T0 + 500 * DAY;
    MeshQuest a; a.begin(&clk, &sens, &prefs, self); a.setEnabled(true); a.chooseClass(MQ_ARTIFICER);
    uint8_t rpt[6] = { 0x5A, 1, 2, 3, 4, 5 }; a.toggleMyRepeater(rpt);
    mesh::Packet q; q.flood = true; q.type = PAYLOAD_TYPE_ADVERT; q.payload_len = 100; q.path_len = 1; q.path[0] = 0x5A;
    for (int day = 0; day < 8; day++) {
      if (day != 3) { q.payload[1] = 0x70 + (day % 5); a.onPacketHeard(&q); }     // repeater heard 7 of 8 days
      if (day < 7) CHECK(a.classTokenLeft() == 0);
      clk.t += DAY;
    }
    printf("keystone: nodes %u days %u\n", a.save().ks_n, a.save().ks_days);
    q.payload[1] = 0x7F; a.onPacketHeard(&q);
    CHECK(a.classTokenLeft() == 0);                        // 5 nodes, but heard 8 of 9 days (89%)
    clk.t += DAY; q.payload[1] = 0x7E; a.onPacketHeard(&q);
    CHECK(a.classTokenLeft() > 0);                         // heard 9 of 10 days (90%)
    printf("keystone done %u\n", a.save().feats_done[MQ_ARTIFICER]);
  }
  {
    // trophies: Jack of All Trades
    InternalFS.files.clear(); clk.t = T0 + 600 * DAY;
    MeshQuest j; j.begin(&clk, &sens, &prefs, self); j.setEnabled(true); j.chooseClass(MQ_RANGER);
    for (int i = 0; i < 6; i++) j._save.classes[i].intel = 1600;
    j.award(1, "x"); CHECK(j.save().trophies & MQ_TROPHY_JACK);
  }
  {
    // tools: fox hunt, power saver, map
    InternalFS.files.clear(); clk.t = T0 + 700 * DAY;
    MeshQuest t; t.begin(&clk, &sens, &prefs, self);       // game OFF: tools still work
    uint8_t fk[6] = { 0x33, 9, 9, 9, 9, 9 };
    t.setFoxTarget(fk, "Fox Repeater"); t.setTool(MQ_TOOL_FOX, true);
    mesh::Packet p; p.flood = true; p.type = PAYLOAD_TYPE_ADVERT; p.payload_len = 100;
    memcpy(p.payload, fk, 6); p.path_len = 0;
    t.onPacketHeard(&p, -3.25f, -101); CHECK(t.foxCount() == 1); CHECK(t.foxReading(0).snr_x4 == -13);
    p.path_len = 2; p.path[0] = 0x11; p.path[1] = 0x33; memset(p.payload, 0, 6);
    t.onPacketHeard(&p, 2.0f, -95); CHECK(t.foxCount() == 2); CHECK(t.foxReading(0).snr_x4 == 8);   // relayed by fox
    p.path[1] = 0x44; t.onPacketHeard(&p, 9.0f, -80); CHECK(t.foxCount() == 2);                     // not via fox
    p.path_len = 0; p.type = PAYLOAD_TYPE_TXT_MSG; p.payload[1] = 0x33; t.onPacketHeard(&p, 1.0f, -90); CHECK(t.foxCount() == 3);
    loc.period = 0; t.setTool(MQ_TOOL_SAVER, true);
    CHECK(loc.period == MQ_SAVER_GPS_SECS); CHECK(!t.toolOn(MQ_TOOL_FOX)); CHECK(t.foxCount() == 0);
    t.setTool(MQ_TOOL_SAVER, false); CHECK(loc.period == 0);
    loc.period = 30; t.setTool(MQ_TOOL_SAVER, true); MeshQuest t2; t2.begin(&clk, &sens, &prefs, self);  // reboot keeps saver
    CHECK(t2.toolOn(MQ_TOOL_SAVER)); t.setTool(MQ_TOOL_SAVER, false); CHECK(loc.period == 30);
    // map
    t.rememberCell(((uint32_t)(uint16_t)100 << 16) | (uint16_t)(-200));
    t.rememberCell(((uint32_t)(uint16_t)101 << 16) | (uint16_t)(-199));
    uint8_t bits[(32 * 28 + 7) / 8]; CHECK(t.loadMapView(90, -210, 32, 28, bits) == 2);
    CHECK(t.loadMapView(0, 0, 32, 28, bits) == 0);
    // screens
    UITask ui; MQRepeater list[2] = { { {0x33,9,9,9,9,9}, "Fox Repeater" }, { {7}, "Hilltop" } }; ui.rpts = list; ui.nrpt = 2;
    MeshQuestScreen sc(&ui, &t); FakeDisplay fd;
    t.setTool(MQ_TOOL_FOX, true); t.setTool(MQ_TOOL_MAP, true);
    sc._mode = 8; fd.clear(); sc.render(fd); fd.dump("out/tools.txt");
    for (int i = 0; i < 6; i++) t.onPacketHeard(&p, -8.0f + i * 2.5f, -100 + i);
    sc._mode = 10; fd.clear(); sc.render(fd); fd.dump("out/fox.txt");
    t.setEnabled(true); t.chooseClass(MQ_RANGER);
    loc.valid = true; loc.lat = 32448700; loc.lon = -99733100;
    int32_t cr, cc; t.currentCell(cr, cc);
    for (int i = -6; i < 7; i++) for (int k = -3; k < 4; k++) if ((i * k) % 3) t.rememberCell(((uint32_t)(uint16_t)(cr + k) << 16) | (uint16_t)(cc + i));
    sc._mode = 8; sc._tool_sel = 1; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 9); CHECK(sc._map_count > 10);
    g_millis = 1000; fd.clear(); sc.render(fd); fd.dump("out/map.txt");
    sc._mode = 12; sc._tr_page = 0; sc._tr_sel = 1; t._save.trophies |= 3; fd.clear(); sc.render(fd); fd.dump("out/trophies.txt");
    sc._tr_page = 1; fd.clear(); sc.render(fd); fd.dump("out/feat.txt");
    sc._mode = 0; sc._sel = 3; fd.clear(); sc.render(fd); fd.dump("out/menu3.txt");
    sc._mode = 5; sc._pick = 2; sc._tsel = 3; fd.clear(); sc.render(fd); fd.dump("out/tokens2.txt");
    sc._mode = 0; sc._sel = 7; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 13);
    for (int pg = 0; pg < 14; pg++) {
      fd.clear(); sc.render(fd); char pth[40]; snprintf(pth, sizeof(pth), "out/help_%d.txt", pg); fd.dump(pth);
      int lowest = 0;                                      // page text must stay above the page counter
      for (auto& t : fd.texts) { int x, y; sscanf(t.c_str(), "%d %d", &x, &y); if (y < 110 && y > lowest) lowest = y; else if (y >= 110 && y < 118) lowest = 999; }
      CHECK(lowest <= 99);
      sc.handleInput(KEY_RIGHT);
    }
    CHECK(sc._tr_sel == 14 - 1); sc.handleInput(KEY_ENTER); CHECK(sc._mode == 0);
    fd.clear(); sc.render(fd); fd.dump("out/menu4.txt");
  }

  // ---- proving a repeater is yours with an admin login ----
  {
    InternalFS.files.clear(); clk.t = T0 + 800 * DAY;
    MeshQuest a; a.begin(&clk, &sens, &prefs, self); a.setEnabled(true); a.chooseClass(MQ_ARTIFICER);
    ContactInfo rpt = contact(0x5A, "Hill", ADV_TYPE_REPEATER);
    UITask ui; MQRepeater list[1]; memcpy(list[0].key, rpt.id.pub_key, 6); strcpy(list[0].name, "Hill"); ui.rpts = list; ui.nrpt = 1;
    MeshQuestScreen sc(&ui, &a); FakeDisplay fd;
    sc._mode = 0; sc._sel = 5; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 3);
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 14); CHECK(!a.isMyRepeater(rpt.id.pub_key));    // no instant marking
    sc.handleInput(KEY_UP); sc.handleInput(KEY_RIGHT); sc.handleInput(KEY_DOWN); sc.handleInput(KEY_RIGHT); sc.handleInput(KEY_LEFT);
    CHECK(strcmp(sc._pw, "b ") == 0);
    fd.clear(); sc.render(fd); fd.dump("out/password.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 15); CHECK(ui.logins == 1); CHECK(strcmp(ui.last_pw, "b ") == 0);
    CHECK(sc._pw[0] == 0);                                                       // password not kept
    a.onLoginResult(rpt, true, false); sc.poll(); CHECK(sc._mode == 3); CHECK(!a.isMyRepeater(rpt.id.pub_key));   // guest login: no
    sc.handleInput(KEY_ENTER); sc.handleInput(KEY_ENTER); a.onLoginResult(rpt, false, false); sc.poll(); CHECK(!a.isMyRepeater(rpt.id.pub_key));
    sc.handleInput(KEY_ENTER); sc.handleInput(KEY_ENTER); a.onLoginResult(rpt, true, true); sc.poll();
    CHECK(sc._mode == 3); CHECK(a.isMyRepeater(rpt.id.pub_key)); CHECK(a.takeRepeaterAdded() == 1);
    sc.handleInput(KEY_ENTER); CHECK(!a.isMyRepeater(rpt.id.pub_key));          // unmarking needs no password
    a.onLoginResult(rpt, true, true); CHECK(a.isMyRepeater(rpt.id.pub_key));     // admin login from the phone app also proves it
    ContactInfo chat = contact(0x77, "Phone", ADV_TYPE_CHAT); a.onLoginResult(chat, true, true); CHECK(!a.isMyRepeater(chat.id.pub_key));
    // timeout
    a.toggleMyRepeater(rpt.id.pub_key); sc._mode = 3; sc.handleInput(KEY_ENTER); sc.handleInput(KEY_ENTER);
    g_millis += 31000; sc.poll(); CHECK(sc._mode == 3); CHECK(!a.isMyRepeater(rpt.id.pub_key));
    // older saves: marked repeaters must be proven again
    a.onLoginResult(rpt, true, true); a._save.version = 5; a._dirty_save = true; a.saveNow();
    MeshQuest b; b.begin(&clk, &sens, &prefs, self); CHECK(b.save().my_rpt_count == 0); CHECK(b.isEnabled());
  }

  // ---- mini-game tabs, switches and skipping ----
  {
    InternalFS.files.clear(); clk.t = T0 + 900 * DAY;
    MeshQuest g; g.begin(&clk, &sens, &prefs, self); g.setEnabled(true); g.chooseClass(MQ_RANGER);
    for (int i = 0; i < 3; i++) g.onAdvert(contact(220 + i, "T"), 0, 0);
    mesh::Packet rp; rp.flood = true; rp.path_len = 1; g.onPacketHeard(&rp);
    loc.valid = true; loc.lat = 35000000; loc.lon = -96000000;
    for (int k = 0; k < 6; k++) { loc.lat += 5000; g_millis += 20000; g.loop(); }
    CHECK(g.pendingCount(MQ_GAME_TUNING) == 3); CHECK(g.pendingCount(MQ_GAME_LOCK) == 2); CHECK(g.pendingCount() == 5);
    MQPending p; CHECK(g.peekPending(p, MQ_GAME_LOCK)); CHECK(p.game == MQ_GAME_LOCK);
    uint32_t intel = g.getIntel();
    CHECK(g.skipPending(MQ_GAME_TUNING)); CHECK(g.pendingCount(MQ_GAME_TUNING) == 2); CHECK(g.getIntel() == intel);   // keeps 1x only
    g.setGameOn(MQ_GAME_LOCK, false); CHECK(g.pendingCount(MQ_GAME_LOCK) == 0); CHECK(!g.gameOn(MQ_GAME_LOCK));
    for (int k = 0; k < 3; k++) { loc.lat += 5000; g_millis += 20000; g.loop(); }
    CHECK(g.pendingCount(MQ_GAME_LOCK) == 0); CHECK(g.getIntel() == intel + 90);      // squares still pay 1x
    g.setGameOn(MQ_GAME_TUNING, false); g.onAdvert(contact(230, "U"), 0, 0); CHECK(g.pendingCount() == 0);
    g.setGameOn(MQ_GAME_TUNING, true); g.onAdvert(contact(231, "V"), 0, 0); CHECK(g.pendingCount(MQ_GAME_TUNING) == 1);
    MeshQuest g2; g._dirty_save = true; g.saveNow(); g2.begin(&clk, &sens, &prefs, self); CHECK(!g2.gameOn(MQ_GAME_LOCK));
    // the screen: tabs, toggles, and skip from the intro
    UITask ui; MeshQuestScreen sc(&ui, &g);
    sc._mode = 0; sc._sel = 2; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 16);
    sc._gsel = 5; sc.handleInput(KEY_ENTER); CHECK(g.gameOn(MQ_GAME_LOCK));
    sc._gsel = 0; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4); CHECK(sc._gstate == 0);
    sc.handleInput(KEY_LEFT); CHECK(g.pendingCount(MQ_GAME_TUNING) == 0); CHECK(sc._mode == 16);
    sc._gsel = 1; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 16);              // none waiting
    // practice: each game for nothing; no Intel, no pending finds or Elixirs used
    g._save.charms[MQ_CHARM_ELIXIR] = 2;
    uint32_t before = g.getIntel(); int waiting = g.pendingCount();
    for (int t = 0; t < 3; t++) {
      sc._mode = 16; sc._gsel = 3; sc._ptype = 0;
      for (int k = 0; k < t; k++) sc.handleInput(KEY_RIGHT);
      sc.handleInput(KEY_ENTER);
      CHECK(sc._mode == 4); CHECK(sc._practice); CHECK(sc._gstate == 1);
      CHECK(sc._game.game == (t == 0 ? MQ_GAME_TUNING : t == 1 ? MQ_GAME_LOCK : MQ_GAME_RAVEN));
      for (int k = 0; k < 4000 && sc._gstate == 1; k++) { g_millis += 20; sc.poll(); if (k % 7 == 0) sc.handleInput(KEY_ENTER); }
      CHECK(sc._gstate == 2); CHECK(sc._extra == 0);
      FakeDisplay pd; sc.render(pd); char pth[48]; snprintf(pth, sizeof(pth), "out/practice_%d.txt", t); pd.dump(pth);
      sc.handleInput(KEY_ENTER); CHECK(sc._gstate == 1); CHECK(sc._practice);              // again
      sc.handleInput(KEY_CANCEL); CHECK(sc._gstate == 2); sc.handleInput(KEY_CANCEL); CHECK(sc._mode == 16); CHECK(!sc._practice);
    }
    CHECK(g.getIntel() == before); CHECK(g.pendingCount() == waiting); CHECK(g._save.charms[MQ_CHARM_ELIXIR] == 2);
    sc._gsel = 3; FakeDisplay md; sc.render(md); md.dump("out/minigames_menu.txt");
  }

  // ---- Raven Post ----
  {
    InternalFS.files.clear(); clk.t = T0 + 950 * DAY;
    MeshQuest h; h.begin(&clk, &sens, &prefs, self); h.setEnabled(true); h.chooseClass(MQ_HERALD);
    ContactInfo to = contact(240, "Castle"); to.out_path_len = 3;
    h.onMessageDelivered(to); CHECK(h.pendingCount(MQ_GAME_RAVEN) == 1);
    MQPending rp; h.peekPending(rp, MQ_GAME_RAVEN); CHECK(rp.diff == 3); CHECK(rp.pts == 37);   // (10 + 15) x 1.5 Herald
    UITask ui; MeshQuestScreen sc(&ui, &h); FakeDisplay fd;
    sc._mode = 0; sc._sel = 2; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 16); CHECK(sc._gsel == 2);
    fd.clear(); sc.render(fd); fd.dump("out/minigames3.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4); fd.clear(); sc.render(fd); fd.dump("out/raven_intro.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._gstate == 1); CHECK(sc._pings == 5);
    unsigned long t0 = g_millis; bool shot = false;
    while (sc._gstate == 1 && g_millis - t0 < 60000) {          // a perfect flier
      g_millis += 20; sc.poll(); if (sc._gstate != 1) break;
      int x = ravenTowerX(sc._ping, sc._target);
      if (!sc._judged && abs(x - RAVEN_X) <= 2) sc.handleInput(KEY_ENTER);
      if (!shot && sc._ping == 1 && x < 80) { shot = true; fd.clear(); sc.render(fd); fd.dump("out/raven_run.txt"); }
    }
    CHECK(sc._gstate == 2); CHECK(sc._perfect); CHECK(sc._extra == 55);     // 37 x 1 extra x 1.5 Herald
    fd.clear(); sc.render(fd); fd.dump("out/raven_result.txt");
    // a lazy flier lands short
    h.onMessageDelivered(to); sc._gtype = MQ_GAME_RAVEN; CHECK(h.peekPending(sc._game, MQ_GAME_RAVEN)); sc._gstate = 0; sc._mode = 4;
    sc.handleInput(KEY_ENTER); t0 = g_millis;
    while (sc._gstate == 1 && g_millis - t0 < 60000) { g_millis += 20; sc.poll(); }
    CHECK(sc._gstate == 2); CHECK(sc._cursor < 0); CHECK(sc._extra == 0); CHECK(sc._ping < sc._pings);
    h.setGameOn(MQ_GAME_RAVEN, false); h.onMessageDelivered(to); CHECK(h.pendingCount(MQ_GAME_RAVEN) == 0);
  }

  // ---- random encounters and charms ----
  {
    InternalFS.files.clear(); clk.t = T0 - (T0 % DAY) + 1000 * DAY + 18 * 3600;   // noon local
    MeshQuest e; e.begin(&clk, &sens, &prefs, self); e.setEnabled(true); e.chooseClass(MQ_ROGUE);
    loc.valid = false;
    // the daily dice: over many days, about half get an encounter, never more than one a day
    int days_with = 0;
    for (int dd = 0; dd < 200; dd++) {
      e._save.enc_state = 0; e._save.enc_day = 0; e.encounterLoop();
      if (e._save.enc_state == 1 || e._save.enc_state == 2) days_with++;   // waiting, or already here
      CHECK(e._save.enc_after >= 9 * 3600UL && e._save.enc_after < 21 * 3600UL);
      e._save.enc_state = 0; clk.t += DAY;
    }
    printf("encounter days: %d of 200\n", days_with);
    CHECK(days_with > 70 && days_with < 130);
    mesh::Packet rp; rp.flood = true; rp.path_len = 1;
    // NEW RULES: no repeater needed, and it never times out; it waits until you deal with it
    e._save.enc_state = 0; e._save.enc_day = e.today(); e._repeater_heard_at = 0;
    e._save.enc_state = 1; e._save.enc_type = MQ_ENC_BANDITS; e._save.enc_after = 0;
    e.encounterLoop(); CHECK(e.encounter() == MQ_ENC_BANDITS); CHECK(e.takeEncounterPopup() == 1);   // no repeater heard
    for (int i = 0; i < 6; i++) e.onAdvert(contact(160 + i, "N"), 1, 5);
    uint32_t before = e.getIntel(), today = e._save.today_intel;
    clk.t += 5 * 3600; e.encounterLoop(); CHECK(e.encounter() == MQ_ENC_BANDITS);   // hours later: still waiting
    clk.t += 2 * DAY; e.encounterLoop(); CHECK(e.encounter() == MQ_ENC_BANDITS);    // days later too
    CHECK(e.getIntel() == before);
    // fleeing (your choice) still costs: 40, but never more than a quarter of today's Intel
    e.rollDay(); e._save.today_intel = today;
    e.skipEncounter(); CHECK(e.encounter() == MQ_ENC_NONE);
    uint32_t lost = before - e.getIntel(); printf("fleeing bandits cost %u of %u today\n", lost, today);
    CHECK(lost == (today / 4 < 40 ? today / 4 : 40)); CHECK(e._save.bandits_lost == 1);
    // a Ward of Shadows stops it
    e._save.charms[MQ_CHARM_WARD] = 1; e.startEncounterForTest(MQ_ENC_BANDITS); before = e.getIntel();
    e.skipEncounter(); CHECK(e.getIntel() == before); CHECK(e.charmCount(MQ_CHARM_WARD) == 0);
    // never below your rank: a Scout at 510 loses at most 10
    e._save.classes[MQ_ROGUE].intel = 510; e._save.today_intel = 1000; e.startEncounterForTest(MQ_ENC_BANDITS);
    e.finishBandits(3); CHECK(e.getIntel() == 500);
    e._save.classes[MQ_ROGUE].intel = 800; e.startEncounterForTest(MQ_ENC_BANDITS);
    CHECK(e.finishBandits(1) == MQ_BANDIT_WIN); CHECK(e.getIntel() == 825);
    // the merchant: only Intel above your rank can be spent
    e._save.classes[MQ_ROGUE].intel = 520; e.startEncounterForTest(MQ_ENC_MERCHANT);
    CHECK(!e.buyCharm(MQ_CHARM_FORTUNE, 25));
    e._save.classes[MQ_ROGUE].intel = 600; CHECK(e.buyCharm(MQ_CHARM_FORTUNE, 25)); CHECK(e.getIntel() == 575);
    CHECK(e.charmCount(MQ_CHARM_FORTUNE) == 3);
    // Amulet of Fortune doubles the next 3 finds
    clk.t = clk.t - (clk.t % DAY) + 18 * 3600;            // daytime: no Rogue night bonus
    before = e.getIntel(); e.onAdvert(contact(170, "A"), 1, 5); CHECK(e.getIntel() == before + 100);
    e.onAdvert(contact(171, "B"), 1, 5); e.onAdvert(contact(172, "C"), 1, 5); before = e.getIntel();
    e.onAdvert(contact(173, "D"), 1, 5); CHECK(e.getIntel() == before + 50); CHECK(e.charmCount(MQ_CHARM_FORTUNE) == 0);
    e.leaveMerchant(); CHECK(e.encounter() == MQ_ENC_NONE);
    // the screens: bandits fight, played well and badly
    UITask ui; MeshQuestScreen sc(&ui, &e); FakeDisplay fd;
    e._save.classes[MQ_ROGUE].intel = 900;
    e.startEncounterForTest(MQ_ENC_BANDITS); sc.openEncounter(); fd.clear(); sc.render(fd); fd.dump("out/enc_bandits.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4); CHECK(sc._game.game == MQ_GAME_BANDIT);
    CHECK(ui.last_sound && strcmp(ui.last_sound, MQ_SND_BANDITS) == 0);   // the suspense tune, once the fight starts
    int snd_before = ui.sounds;
    unsigned long t0 = g_millis; bool shot = false;
    while (sc._gstate == 1 && g_millis - t0 < 30000) {
      g_millis += 20; sc.poll(); if (sc._gstate != 1) break;
      { unsigned long tt = g_millis - sc._gstart; int ax = 128 - (int)((long)(tt - 900UL * sc._ping - 1500) * 90 / 1000);
        if (sc._ping < sc._pings && ax < 50 && sc._arrow_lane[sc._ping] == sc._lane) sc.handleInput(sc._lane < 2 ? KEY_DOWN : KEY_UP); }
      if (!shot && g_millis - t0 > 3000) { shot = true; fd.clear(); sc.render(fd); fd.dump("out/bandit_run.txt"); }
    }
    CHECK(sc._gstate == 2); CHECK(sc._hits == 0); CHECK(sc._extra == MQ_BANDIT_WIN);
    CHECK(ui.sounds == snd_before);                            // no hits, no buzz
    fd.clear(); sc.render(fd); fd.dump("out/bandit_result.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 0);
    e.startEncounterForTest(MQ_ENC_BANDITS); sc.openEncounter(); sc.handleInput(KEY_ENTER); t0 = g_millis;
    while (sc._gstate == 1 && g_millis - t0 < 30000) {       // stands still in the middle lane
      g_millis += 20; sc.poll(); if (sc._gstate != 1) break;
      if (sc._ping < sc._pings) { sc._arrow_lane[sc._ping] = 1; }
    }
    CHECK(sc._hits == MQ_BANDIT_MAX_HITS); CHECK(sc._extra == 0);
    CHECK(strcmp(ui.last_sound, MQ_SND_HIT) == 0);              // each arrow that hits buzzes
    // the merchant: browse, haggle well, buy
    e.startEncounterForTest(MQ_ENC_MERCHANT); e._save.enc_stock[0] = MQ_CHARM_ELIXIR; e._save.enc_stock[1] = MQ_CHARM_WARD;
    sc.openEncounter(); fd.clear(); sc.render(fd); fd.dump("out/enc_merchant.txt");
    CHECK(!ui.last_sound || strcmp(ui.last_sound, MQ_SND_MERCHANT) != 0);   // the pop-up itself is silent
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 18); fd.clear(); sc.render(fd); fd.dump("out/shop.txt");
    CHECK(strcmp(ui.last_sound, MQ_SND_MERCHANT) == 0);
    sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4); CHECK(sc._game.game == MQ_GAME_HAGGLE); CHECK(sc._shop_item == MQ_CHARM_ELIXIR);
    t0 = g_millis;
    while (sc._gstate == 1 && g_millis - t0 < 20000) {
      g_millis += 10; sc.poll();
      if (abs(sc._cursor - 64) <= 1) { fd.clear(); sc.render(fd); fd.dump("out/haggle.txt"); sc.handleInput(KEY_ENTER); }
    }
    CHECK(sc._price == MQ_CHARM_PRICE_BEST); fd.clear(); sc.render(fd); fd.dump("out/haggle_result.txt");
    before = e.getIntel(); sc.handleInput(KEY_ENTER); CHECK(e.getIntel() == before - 25); CHECK(e.charmCount(MQ_CHARM_ELIXIR) == 1);
    CHECK(sc._mode == 18); CHECK(e.merchantStock(0) == 0xFF);
    sc._shop_sel = 2; sc.handleInput(KEY_ENTER); CHECK(e.encounter() == MQ_ENC_NONE);   // "Leave" (row 1 asks for other wares)
    // ---- Deja vu: night encounters, most of them dreams ----
    {
      int pf = fails;
      uint32_t lm = clk.t - (e.localNow() % DAY);            // local midnight today
      e._save.enc_state = 0; e._save.enc_day = e.today();     // today's day dice already rolled, nothing pending
      CHECK(e.dejaVuOn());                                    // on by default
      // a third as often: count nights with an encounter waiting (no repeater heard, so none starts)
      int nights = 0;
      for (int n = 0; n < 600; n++) {
        clk.t = lm + n * DAY + 23 * 3600; e._save.enc_day = e.today(); e._save.enc_state = 0;
        e.encounterLoop();
        if (e._save.night_state == 1 || e._save.night_state == 2) nights++;   // waiting, or already here
        e._save.enc_state = 0;
        CHECK(e._save.night_after < 12 * 3600UL);
      }
      printf("deja vu nights with an encounter: %d of 600\n", nights);
      CHECK(nights > 60 && nights < 140);                     // ~16%
      // a night's dice are rolled once: 3 am belongs to the same night as 11 pm
      clk.t = lm + 700 * DAY + 23 * 3600; e._save.enc_day = e.today(); e.encounterLoop();
      uint16_t nid = e._save.night_id; e._save.night_state = 1; e._save.night_after = 7 * 3600;   // due at 4 am
      clk.t += 4 * 3600; e.encounterLoop();
      CHECK(e._save.night_id == nid); CHECK(e.encounter() == MQ_ENC_NONE);    // 3 am: not yet due
      CHECK(e._save.enc_day != e.today());                    // the new day's dice wait until 9 am
      clk.t += 3600; e._repeater_heard_at = 0; e.encounterLoop();             // 4 am, no repeater needed
      CHECK(e.encounter() != MQ_ENC_NONE); CHECK(e.encounterAtNight()); CHECK(e.takeEncounterPopup() == 1);
      CHECK(e._save.night_state == 2);
      // it waits: still there at 9 am, and the day's dice wait for it
      clk.t = lm + 701 * DAY + 9 * 3600 + 60; e.encounterLoop();
      CHECK(e.encounter() != MQ_ENC_NONE); CHECK(e._save.enc_day != e.today());
      { MeshQuestScreen s2(&ui, &e); s2.open(); fd.clear(); s2.render(fd); CHECK(s2._mode == 17);   // the main screen greets you with it
        fd.dump("out/enc_waiting_night.txt");
        s2.handleInput(KEY_CANCEL); CHECK(s2._mode == 0); fd.clear(); s2.render(fd); CHECK(s2._mode == 0);   // later: the menu
        s2.open(); fd.clear(); s2.render(fd); CHECK(s2._mode == 17); }                                  // next visit: there again
      uint32_t rw; uint8_t q;
      e.skipEncounter(false); e.takeDreamWake(rw, q);
      e.encounterLoop(); CHECK(e._save.enc_day == e.today());     // dealt with: the day's dice roll
      // 70% of night encounters are dreams
      int dreams = 0, hints = 0;
      for (int n = 0; n < 600; n++) {
        clk.t = lm + (800 + n) * DAY + 23 * 3600; e._save.enc_day = e.today(); e._save.enc_state = 0;
        e._save.night_id = 0; e.encounterLoop(); e._save.night_state = 1; e._save.night_after = 0;
        e.encounterLoop();
        CHECK(e.encounter() != MQ_ENC_NONE);
        if (e._save.enc_flags & MQ_EF_DREAM) dreams++;
        if (e._save.enc_flags & MQ_EF_HINT) { hints++; CHECK(e._save.enc_flags & MQ_EF_DREAM); }
        e._save.enc_state = 0;
      }
      printf("dreams: %d of 600, with the dreamy splash: %d\n", dreams, hints);
      CHECK(dreams > 370 && dreams < 470);
      // dream bandits: fleeing costs nothing, then the wake-up splash
      auto dream = [&](uint8_t type) { e.startEncounterForTest(type); e._save.enc_flags |= MQ_EF_NIGHT | MQ_EF_DREAM; };
      e._save.classes[MQ_ROGUE].intel = 900; e._save.today_intel = 400; e._save.charms[MQ_CHARM_WARD] = 0;
      dream(MQ_ENC_BANDITS); sc.openEncounter(); uint32_t before = e.getIntel();
      sc.handleInput(KEY_LEFT); CHECK(e.getIntel() == before); CHECK(sc._mode == 22); CHECK(e.encounter() == MQ_ENC_NONE);
      fd.clear(); sc.render(fd); fd.dump("out/dejavu_flee.txt");
      sc.handleInput(KEY_ENTER); CHECK(sc._mode == 0);
      // dream bandits: losing the fight costs nothing; winning pays a little
      dream(MQ_ENC_BANDITS); before = e.getIntel(); CHECK(e.finishBandits(3) == 0); CHECK(e.getIntel() == before);
      CHECK(e.takeDreamWake(rw, q) == 1 + MQ_ENC_BANDITS); CHECK(rw == 0);
      dream(MQ_ENC_BANDITS); before = e.getIntel(); CHECK(e.finishBandits(0) == MQ_DREAM_WIN); CHECK(e.getIntel() == before + MQ_DREAM_WIN);
      CHECK(e.takeDreamWake(rw, q) == 1 + MQ_ENC_BANDITS); CHECK(rw == MQ_DREAM_WIN);
      // through the screens: fight, results, then the splash
      dream(MQ_ENC_BANDITS); sc.openEncounter(); sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4);
      sc._hits = 0; sc.endGame(); CHECK(sc._extra == MQ_DREAM_WIN);
      sc.handleInput(KEY_ENTER); CHECK(sc._mode == 22); CHECK(sc._dream_got == MQ_DREAM_WIN);
      fd.clear(); sc.render(fd); fd.dump("out/dejavu_bandits.txt"); sc.handleInput(KEY_ENTER); CHECK(sc._mode == 0);
      // dream merchant: the deal pays a little Intel, no charm, nothing spent
      dream(MQ_ENC_MERCHANT); e._save.enc_stock[0] = MQ_CHARM_ELIXIR; e._save.enc_stock[1] = 0xFF;
      uint8_t el = e.charmCount(MQ_CHARM_ELIXIR); before = e.getIntel();
      sc.openEncounter(); sc.handleInput(KEY_ENTER); CHECK(sc._mode == 18);
      sc._shop_sel = 0; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 4);
      sc._cursor = 64; sc.endGame(); sc.handleInput(KEY_ENTER);
      CHECK(sc._mode == 22); CHECK(e.getIntel() == before + MQ_DREAM_DEAL); CHECK(e.charmCount(MQ_CHARM_ELIXIR) == el);
      CHECK(e.encounter() == MQ_ENC_NONE);
      fd.clear(); sc.render(fd); fd.dump("out/dejavu_merchant.txt"); sc.handleInput(KEY_ENTER);
      // walking away from a dream merchant
      dream(MQ_ENC_MERCHANT); sc.openEncounter(); sc.handleInput(KEY_ENTER); sc.handleInput(KEY_CANCEL); CHECK(sc._mode == 22);
      sc.handleInput(KEY_ENTER);
      // a real night encounter (not a dream) has the usual stakes
      e.startEncounterForTest(MQ_ENC_BANDITS); e._save.enc_flags |= MQ_EF_NIGHT; before = e.getIntel();
      sc.openEncounter(); sc.handleInput(KEY_LEFT); CHECK(e.getIntel() < before); CHECK(sc._mode == 0);
      // the splash pools: day and night lines differ, and every line fits in two screen lines
      for (int t = 0; t < 2; t++) for (int n = 0; n < 2; n++) for (int k = 0; k < 8; k++) {
        e.startEncounterForTest(t ? MQ_ENC_BANDITS : MQ_ENC_MERCHANT); e._save.enc_start = k * 7;
        if (n) e._save.enc_flags |= MQ_EF_NIGHT;
        CHECK(strlen(e.encounterSplash()) <= 42);
        if (n) { const char* real = e.encounterSplash(); e._save.enc_flags |= MQ_EF_DREAM;
                 CHECK(strcmp(e.encounterSplash(), real) == 0);              // a dream without the hint looks real
                 e._save.enc_flags |= MQ_EF_HINT; CHECK(strcmp(e.encounterSplash(), real) != 0);
                 CHECK(strlen(e.encounterSplash()) <= 42); }
        MeshQuestScreen s3(&ui, &e); s3.open(); fd.clear(); s3.render(fd);
        if (t == 1 && n == 1 && k == 0) fd.dump("out/enc_splash_bandits_night.txt");
        if (t == 0 && n == 0 && k == 1) fd.dump("out/enc_splash_merchant_day.txt");
      }
      e._save.enc_state = 0;
      // every quote fits and wraps
      for (int i = 0; i < 16; i++) { CHECK(strlen(MeshQuest::dreamQuote(MQ_ENC_BANDITS, i)) < 60); CHECK(strlen(MeshQuest::dreamQuote(MQ_ENC_MERCHANT, i)) < 60); }
      // Deja vu demo from Mini-games: plays the encounter, changes nothing, leaves a waiting one alone
      e._save.enc_state = 0; e.startEncounterForTest(MQ_ENC_BANDITS);   // a real one is waiting
      uint32_t snap = e.getIntel(); uint8_t ch[3] = { e.charmCount(0), e.charmCount(1), e.charmCount(2) };
      MeshQuestScreen s4(&ui, &e); s4._mode = 16; s4._gsel = 3; s4._ptype = 0;
      s4.handleInput(KEY_LEFT); s4.handleInput(KEY_LEFT); CHECK(s4._ptype % 5 == 3);
      fd.clear(); s4.render(fd); fd.dump("out/minigames_dejavu.txt");
      s4.handleInput(KEY_ENTER); CHECK(s4._mode == 4); CHECK(s4._game.game == MQ_GAME_BANDIT); CHECK(s4._practice);
      s4._hits = 0; s4.endGame(); CHECK(s4._extra == 0);
      fd.clear(); s4.render(fd); fd.dump("out/demo_bandit_result.txt");
      s4.handleInput(KEY_ENTER); CHECK(s4._mode == 22); CHECK(s4._demo_wake);
      fd.clear(); s4.render(fd); fd.dump("out/demo_wake.txt");
      s4.handleInput(KEY_ENTER); CHECK(s4._mode == 16);
      s4.handleInput(KEY_RIGHT); CHECK(s4._ptype % 5 == 4);
      s4.handleInput(KEY_ENTER); CHECK(s4._game.game == MQ_GAME_HAGGLE); s4._cursor = 64; s4.endGame();
      s4.handleInput(KEY_ENTER); CHECK(s4._mode == 22);
      s4.handleInput(KEY_ENTER); CHECK(s4._mode == 16);
      CHECK(e.getIntel() == snap); CHECK(e.encounter() == MQ_ENC_BANDITS);
      CHECK(e.charmCount(0) == ch[0] && e.charmCount(1) == ch[1] && e.charmCount(2) == ch[2]);
      s4.handleInput(KEY_RIGHT); CHECK(s4._ptype % 5 == 0);              // back round to the practice games
      e._save.enc_state = 0;
      CHECK(e.dejaVuOn());                                               // always on now
      sc._mode = 8; fd.clear(); sc.render(fd); fd.dump("out/tools.txt"); sc._mode = 0;
      printf("deja vu checks: %d failed\n", fails - pf);
    }
    // ---- the 35 new trophies ----
    {
      int pf = fails;
      for (int i = 0; i < MQ_TROPHY_COUNT; i++) {
        CHECK(strlen(MeshQuest::trophyName(i)) > 0 && strlen(MeshQuest::trophyName(i)) <= 19);
        CHECK(strlen(MeshQuest::trophyHow(i)) > 0 && strlen(MeshQuest::trophyHow(i)) <= 63);
      }
      CHECK(MQ_TROPHY_COUNT == 42);
      e._save.trophies = 0; e._save.trophies2 = 0; e._trophies_seen = 0; e._trophies2_seen = 0; e.takeTrophyUp();
      // dreams
      e.startEncounterForTest(MQ_ENC_BANDITS); e._save.enc_flags |= MQ_EF_NIGHT | MQ_EF_DREAM;
      e.finishBandits(0); CHECK(e.hasTrophy(MQT_SWEET_DREAMS)); CHECK(e.hasTrophy(MQT_UNTOUCHABLE));
      CHECK(!e.hasTrophy(MQT_NIGHT_OWL));                       // a dream isn't a real night
      e._save.dreams = 10; e.checkTrophies(); CHECK(e.hasTrophy(MQT_LUCID));
      // a real night encounter
      e.startEncounterForTest(MQ_ENC_MERCHANT); e._save.enc_flags |= MQ_EF_NIGHT; e.leaveMerchant();
      CHECK(e.hasTrophy(MQT_NIGHT_OWL));
      // merchant's best price, all charms
      e._save.classes[e._save.cls].intel += 1000;
      e.startEncounterForTest(MQ_ENC_MERCHANT); e._save.enc_stock[0] = 0; CHECK(e.buyCharm(0, MQ_CHARM_PRICE_BEST));
      CHECK(e.hasTrophy(MQT_SILVER_TONGUE));
      e._save.charms[0] = e._save.charms[1] = e._save.charms[2] = 1; e.checkTrophies(); CHECK(e.hasTrophy(MQT_CHARMS));
      // escaping
      MeshQuest::s_test_imu = false;
      for (int k = 0; k < 60 && !e.hasTrophy(MQT_SLIPPERY); k++) { e.startEncounterForTest(MQ_ENC_BANDITS); e.tryEscapeBandits(); e._save.enc_state = 0; }
      CHECK(e.hasTrophy(MQT_SLIPPERY));
      // counts and states
      e._save.bandits_won = 10; e._save.camp_won[BC_TIERS - 1] = 1; e._save.nodes_found = 50; e._save.squares_found = 100;
      e._save.orb_reads = 50; e._save.streak = 7; e._save.checkins = 30; e._save.mag_cal = 1; e._save.cov_logged = 50;
      e.checkTrophies();
      for (uint8_t t : { MQT_BANDIT_BANE, MQT_CAMP_CRUSHER, MQT_CENSUS, MQT_CARTOGRAPHER, MQT_ORB_SEEKER, MQT_REGULAR,
                         MQT_DEVOTED, MQT_COMPASS_ROSE, MQT_SURVEYOR, MQT_RISING_STAR }) CHECK(e.hasTrophy(t));
      // perfects
      MQPending pp; memset(&pp, 0, sizeof(pp)); pp.pts = 10;
      pp.game = MQ_GAME_TUNING; e.finishGame(pp, 100, true); CHECK(e.hasTrophy(MQT_FINE_TUNED));
      pp.game = MQ_GAME_RAVEN;  e.finishGame(pp, 100, true); CHECK(e.hasTrophy(MQT_SWIFT_RAVEN));
      pp.game = MQ_GAME_LOCK;   e.finishGame(pp, 100, true); e.checkTrophies(); CHECK(e.hasTrophy(MQT_TRIPLE_CROWN));
      // the device
      e.noteContacts(25); e.checkTrophies(); CHECK(e.hasTrophy(MQT_SOCIAL));
      e.deviceEvent(MQ_DEV_SENT_DIRECT); CHECK(e.hasTrophy(MQT_FIRST_WORDS));
      for (int k = 0; k < 10; k++) { e.deviceEvent(MQ_DEV_SENT_CHANNEL); e.deviceEvent(MQ_DEV_QUICK); e.deviceEvent(MQ_DEV_REPLY); }
      for (int k = 0; k < 5; k++) e.deviceEvent(MQ_DEV_ROOM_POST);
      e.deviceEvent(MQ_DEV_DELIVERED); e.deviceEvent(MQ_DEV_CLEARED);
      for (uint8_t t : { MQT_TOWN_CRIER, MQT_QUICK_DRAW, MQT_PEN_PAL, MQT_ROOM_REGULAR, MQT_SIGNED, MQT_CLEAN_SLATE }) CHECK(e.hasTrophy(t));
      // night shift: a message at 2 am local
      uint32_t keep = clk.t; clk.t = clk.t - (e.localNow() % DAY) + 2 * 3600; e.deviceEvent(MQ_DEV_SENT_DIRECT);
      CHECK(e.hasTrophy(MQT_NIGHT_SHIFT)); clk.t = keep;
      // power saver for a full day
      e._save.tools |= MQ_TOOL_SAVER; e.checkTrophies(); CHECK(e._save.saver_since != 0); CHECK(!e.hasTrophy(MQT_POWER_SAVER));
      clk.t += DAY + 60; e.checkTrophies(); CHECK(e.hasTrophy(MQT_POWER_SAVER));
      e._save.tools &= ~MQ_TOOL_SAVER; e.checkTrophies(); CHECK(e._save.saver_since == 0); clk.t = keep;
      // marathon: 7 days of uptime
      uint32_t gm = g_millis; g_millis = 7UL * 86400UL * 1000UL + 5; e.checkTrophies(); CHECK(e.hasTrophy(MQT_MARATHON)); g_millis = gm;
      // trophies past 31 live in the second word, and a new one pops up
      CHECK(e._save.trophies2 != 0);
      e._save.trophies2 &= ~(1UL << (MQT_DEVOTED - 32)); e.markDirty(); e.takeTrophyUp();
      e.giveTrophy(MQT_DEVOTED); CHECK(e.takeTrophyUp() == MQT_DEVOTED + 1);
      // the streak: consecutive days count up, a gap starts again
      e._save.checkin_day = e.today() - 1; e._save.streak = 3;
      mesh::Packet fp; fp.flood = true; fp.path_len = 1; e.onPacketHeard(&fp); CHECK(e._save.streak == 4);
      e._save.checkin_day = e.today() - 3; e.onPacketHeard(&fp); CHECK(e._save.streak == 1);
      // the trophy screen scrolls through all 42 and shows the count
      MeshQuestScreen s5(&ui, &e); s5._mode = 12; s5._tr_page = 0; s5._tr_sel = 0;
      for (int k = 0; k < 41; k++) s5.handleInput(KEY_DOWN);
      CHECK(s5._tr_sel == 41); fd.clear(); s5.render(fd); fd.dump("out/trophies_end.txt");
      s5.handleInput(KEY_DOWN); CHECK(s5._tr_sel == 0); fd.clear(); s5.render(fd); fd.dump("out/trophies_top.txt");
      // saved and loaded: the second word survives
      uint32_t t2 = e._save.trophies2; e._dirty_save = true; e.saveNow();
      MeshQuest e2; e2.begin(&clk, &sens, &prefs, self); CHECK(e2._save.trophies2 == t2); CHECK(e2.hasTrophy(MQT_DEVOTED));
      { uint32_t r; uint8_t q; e.takeDreamWake(r, q); } e._save.enc_state = 0; MeshQuest::s_test_imu = true;
      printf("trophy checks: %d failed\n", fails - pf);
    }
    // ---- motion extras ----
    {
      MeshQuest::s_test_imu = true; MeshQuest::s_test_mag_ok = true; e._imu_tried = false;
      int esc = 0;
      for (int k = 0; k < 200; k++) {
        e.startEncounterForTest(MQ_ENC_BANDITS);
        int r = e.tryEscapeBandits(); if (r == 1) { esc++; CHECK(e.encounter() == MQ_ENC_NONE); } else CHECK(e.encounter() == MQ_ENC_BANDITS);
        CHECK(e.tryEscapeBandits() == -1);                     // once per encounter
        e._save.enc_state = 0;
      }
      printf("escaped bandits %d of 200\n", esc); CHECK(esc > 50 && esc < 110);
      uint32_t lost_before = e._save.bandits_lost;
      // a shake on the bandit screen tries to escape
      int16_t up[3] = { 0, 0, 16384 }, side[3] = { 16384, 0, 0 }, tilt[3] = { 2500, 0, 16200 };
      e.startEncounterForTest(MQ_ENC_BANDITS); sc.openEncounter(); fd.clear(); sc.render(fd); fd.dump("out/enc_escape.txt");
      for (int j = 0; j < 8; j++) { memcpy(MeshQuest::s_test_acc, j % 2 ? tilt : up, 6); g_millis += 70; sc.poll(); }
      CHECK(!e.escapeTried());                                 // gentle tilting is not a shake
      for (int j = 0; j < 12; j++) { memcpy(MeshQuest::s_test_acc, j % 2 ? side : up, 6); g_millis += 70; sc.poll(); }
      CHECK(e.escapeTried());
      CHECK(sc._mode == 0 || (sc._mode == 4 && sc._game.game == MQ_GAME_BANDIT));   // away, or caught and fighting
      CHECK(e._save.bandits_lost == lost_before);              // escaping costs nothing
      sc._mode = 0; e._save.enc_state = 0;
      // Down does the same, for devices without the sensor
      e.startEncounterForTest(MQ_ENC_BANDITS); sc.openEncounter(); sc.handleInput(KEY_DOWN); CHECK(e.escapeTried());
      sc._mode = 0; e._save.enc_state = 0;
      // the merchant: other wares, once a visit
      int fresh = 0;
      for (int k = 0; k < 200; k++) {
        e.startEncounterForTest(MQ_ENC_MERCHANT); uint8_t o0 = e._save.enc_stock[0], o1 = e._save.enc_stock[1];
        int r = e.askOtherWares();
        if (r == 1) { fresh++; CHECK(e._save.enc_stock[0] != o0 && e._save.enc_stock[0] != o1); }
        else CHECK(e._save.enc_stock[0] == o0);
        CHECK(e.askOtherWares() == -1);
        e._save.enc_state = 0;
      }
      printf("merchant found other wares %d of 200\n", fresh); CHECK(fresh > 70 && fresh < 130);
      e.startEncounterForTest(MQ_ENC_MERCHANT); e._save.enc_stock[0] = MQ_CHARM_ELIXIR; e._save.enc_stock[1] = MQ_CHARM_WARD;
      sc.openEncounter(); sc.handleInput(KEY_ENTER); CHECK(sc._mode == 18);
      fd.clear(); sc.render(fd); fd.dump("out/shop_wares.txt");
      sc._shop_sel = 2; sc.handleInput(KEY_ENTER); CHECK(e.waresAsked()); CHECK(sc._mode == 18); CHECK(sc._shop_sel == 0);
      fd.clear(); sc.render(fd);
      sc._shop_sel = 2; sc.handleInput(KEY_ENTER); CHECK(e.encounter() == MQ_ENC_NONE);   // now row 2 is Leave
      // a shake in the shop asks too
      e.startEncounterForTest(MQ_ENC_MERCHANT); sc.openEncounter(); sc.handleInput(KEY_ENTER);
      for (int j = 0; j < 12; j++) { memcpy(MeshQuest::s_test_acc, j % 2 ? side : up, 6); g_millis += 70; sc.poll(); }
      CHECK(e.waresAsked());
      e._save.enc_state = 0; sc._mode = 0;

      // compass: calibrate by turning, then read headings flat and upright
      e._save.tools &= ~MQ_TOOL_SAVER; e.setTool(MQ_TOOL_FOX, true); e.recalibrateCompass();
      const int OX = 50, OY = -30, OZ = 20;
      auto feed = [&](float mx, float my, float mz, const int16_t* acc) {   // field in accelerometer axes
        MeshQuest::s_test_mag[0] = (int16_t)(mx + OX); MeshQuest::s_test_mag[1] = (int16_t)(-my + OY); MeshQuest::s_test_mag[2] = (int16_t)(-mz + OZ);
        memcpy(MeshQuest::s_test_acc, acc, 6);
        g_millis += 50; sc.poll();
      };
      sc._mode = 10;
      feed(0, 200, -300, up); CHECK(e.compassCalibrating());
      fd.clear(); sc.render(fd); fd.dump("out/orb_calibrate.txt");
      for (int a = 0; a <= 360; a += 10) feed(200 * sinf(a * M_PI / 180), 200 * cosf(a * M_PI / 180), -300, up);
      CHECK(e.compassCalibrating());                            // flat circles alone are not enough
      for (int a = 0; a <= 360; a += 10) feed(0, 360 * cosf(a * M_PI / 180), 360 * sinf(a * M_PI / 180), up);   // roll it over
      CHECK(e.save().mag_cal == 1); CHECK(!e.compassCalibrating());
      for (int a = 0; a <= 360; a += 10) feed(360 * sinf(a * M_PI / 180), 360 * cosf(a * M_PI / 180), 0, up);   // and turn some more
      CHECK(abs((e.save().mag_lo[0] + e.save().mag_hi[0]) / 2 - OX) <= 2);
      CHECK(abs((e.save().mag_lo[1] + e.save().mag_hi[1]) / 2 - OY) <= 2);
      CHECK(abs((e.save().mag_lo[2] + e.save().mag_hi[2]) / 2 - OZ) <= 2);
      for (int j = 0; j < 20; j++) feed(0, 200, -300, up);
      printf("heading flat, top north: %d\n", e.heading()); CHECK(e.heading() <= 2 || e.heading() >= 358);
      for (int j = 0; j < 20; j++) feed(-200, 0, -300, up);
      printf("heading flat, top east: %d\n", e.heading()); CHECK(abs(e.heading() - 90) <= 2);
      for (int j = 0; j < 20; j++) feed(200, 0, -300, up);
      CHECK(abs(e.heading() - 270) <= 2);
      int16_t upright[3] = { 0, 16384, 0 };
      for (int j = 0; j < 20; j++) feed(0, -300, -200, upright);
      printf("heading upright, looking north: %d\n", e.heading()); CHECK(e.heading() <= 2 || e.heading() >= 358);
      for (int j = 0; j < 20; j++) feed(-200, -300, 0, upright);
      printf("heading upright, looking east: %d\n", e.heading()); CHECK(abs(e.heading() - 90) <= 2);
      // the strip, with the strongest reading's direction marked
      e._fox[0].snr_x4 = 20; e._fox[0].rssi = -90; e._fox[0].ms = g_millis; e._fox[0].heading = 120;
      e._fox[1].snr_x4 = 4;  e._fox[1].rssi = -99; e._fox[1].ms = g_millis; e._fox[1].heading = 200;
      e._fox_n = 2; e._fox_head = 2;
      fd.clear(); sc.render(fd); fd.dump("out/orb_compass.txt");
      for (int j = 0; j < 20; j++) feed(0, 200, -300, up);         // facing north: the marker is off to the right
      fd.clear(); sc.render(fd); fd.dump("out/orb_compass_north.txt");
      // a reading heard now records the heading
      mesh::Packet fp; fp.flood = false; fp.type = PAYLOAD_TYPE_ADVERT; fp.payload_len = 10; fp.path_len = 0;
      memcpy(e._save.fox_key, "\x77\x01\x02\x03\x04\x05", 6); memcpy(fp.payload, e._save.fox_key, 6);
      e.onPacketHeard(&fp, 3.0f, -80); CHECK(e.foxReading(0).heading >= 0 && (e.foxReading(0).heading <= 2 || e.foxReading(0).heading >= 358));
      // leaving the screen stops the sensor
      sc._mode = 8; g_millis += 2000; e.loop(); CHECK(!e._fast_on);
      // no sensor: no strip, the orb still works
      MeshQuest::s_test_imu = false; MeshQuest::s_test_mag_ok = false;
      MeshQuest ns; InternalFS.files.clear(); ns.begin(&clk, &sens, &prefs, self); ns.setEnabled(true); ns.setTool(MQ_TOOL_FOX, true);
      MeshQuestScreen nsc(&ui, &ns); nsc._mode = 10; nsc.poll(); CHECK(!ns.compassAvailable());
      fd.clear(); nsc.render(fd);
      MeshQuest::s_test_acc[0] = 0; MeshQuest::s_test_acc[1] = 0; MeshQuest::s_test_acc[2] = 16384;
      sc._mode = 0;
    }
    // Elixir of Luck forgives a miss in the next mini-game
    e.onPacketHeard(&rp); loc.valid = true; loc.lat = 36000000; loc.lon = -95000000;
    for (int k = 0; k < 3; k++) { loc.lat += 5000; g_millis += 20000; e.loop(); }
    sc._mode = 4; sc._gtype = MQ_GAME_LOCK; CHECK(e.peekPending(sc._game, MQ_GAME_LOCK)); sc._gstate = 0;
    sc.handleInput(KEY_ENTER); sc._hits = 5; sc.endGame(); CHECK(sc._hits == 6); CHECK(sc._perfect); CHECK(e.charmCount(MQ_CHARM_ELIXIR) == 0);
    loc.valid = false;
    // top bar icons
    e.onAdvert(contact(180, "X"), 0, 0); ContactInfo to = contact(181, "Y"); to.out_path_len = 1; e.onMessageDelivered(to);
    FakeDisplay tb; e.drawWaitingIcons(tb, 90, 0); tb.dump("out/topbar.txt");
    gd_home: { FakeDisplay hd; e.renderHomePage(hd, 18); hd.dump("out/home5.txt"); }
  }

  // ---- motion mode: GPS sleeps when still, wakes on movement ----
  {
    InternalFS.files.clear();
    MeshQuest mm; mm.begin(&clk, &sens, &prefs, self);
    loc.gps_on = true;
    mm.setPowerMode(2); CHECK(mm.powerMode() == 2); CHECK(mm._motion_active);
    unsigned long t = g_millis;
    mm.motionTick(false, t + 60000); CHECK(loc.gps_on);
    mm.motionTick(false, t + MQ_MOTION_IDLE_MILLIS + 1); CHECK(!loc.gps_on); CHECK(mm.gpsAsleep());
    mm.motionTick(true, t + MQ_MOTION_IDLE_MILLIS + 5000); CHECK(loc.gps_on); CHECK(!mm.gpsAsleep());
    mm.motionTick(false, t + 2 * MQ_MOTION_IDLE_MILLIS + 6000); CHECK(!loc.gps_on);
    mm.setPowerMode(0); CHECK(loc.gps_on); CHECK(!mm._motion_active);   // switching off wakes the GPS
    loc.gps_on = false; mm.setPowerMode(2);                            // GPS the user turned off stays off
    mm.motionTick(true, t + 999999); CHECK(!loc.gps_on);
    mm.setPowerMode(1); CHECK(loc.period == MQ_SAVER_GPS_SECS); mm.setPowerMode(0);
    loc.gps_on = true;
  }

  // drawings for a visual check: each class at Initiate (starter weapon), Adept, Champion, Legend
  FakeDisplay d;
  for (int cls = 0; cls < MQ_CLASS_COUNT; cls++) {
    uint8_t ranks[4] = { MQ_INITIATE, MQ_ADEPT, MQ_CHAMPION, MQ_LEGEND };
    uint8_t weap[4] = { 1, 2, 3, 3 };
    for (int k = 0; k < 4; k++) {
      d.clear(); mq.drawAvatar(d, 10, 10, cls, ranks[k], weap[k], true);
      char path[64]; snprintf(path, sizeof(path), "out/avatar_%d_%d.txt", cls, k); d.dump(path);
    }
  }
  d.clear(); mq.renderHomePage(d, 18); d.dump("out/home_page.txt");
  MeshQuestScreen scr(nullptr, &mq);
  d.clear(); scr.render(d); d.dump("out/menu.txt");

  for (int k = 0; k < MQ_CLASS_COUNT; k++) {   // class picker screens
    MeshQuest fresh; InternalFS.files.clear(); fresh.begin(&clk, &sens, &prefs, self); fresh.setEnabled(true);
    MeshQuestScreen ps(nullptr, &fresh); ps.handleInput(KEY_DOWN); ps.handleInput(KEY_ENTER);
    for (int i = 0; i < k; i++) ps.handleInput(KEY_RIGHT);
    d.clear(); ps.render(d); char path[64]; snprintf(path, sizeof(path), "out/picker_%d.txt", k); d.dump(path);
  }
  // ---- Bandit Camp ----
  {
    InternalFS.files.clear(); clk.t = T0 + 200 * DAY;
    MeshQuest b; b.begin(&clk, &sens, &prefs, self); b.setEnabled(true); b.chooseClass(MQ_RANGER);
    UITask ui; MeshQuestScreen sc(&ui, &b); FakeDisplay cd;
    sc._mode = 0; sc._sel = 9; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 19);
    cd.clear(); sc.render(cd); cd.dump("out/camp_menu.txt");
    CHECK(b.campUnlocked(0)); CHECK(!b.campUnlocked(1)); CHECK(!b.campUnlocked(4));
    sc._bc_sel = 1; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 19);          // outposts need Adept
    b._save.classes[MQ_RANGER].intel = 15000; CHECK(b.campUnlocked(4));
    // play a hideout: copy what the solver would do, shot by shot
    for (int tier : { 0, 2, 4 }) {
      sc._mode = 19; sc._bc_sel = tier; sc.handleInput(KEY_ENTER); CHECK(sc._mode == 20); CHECK(sc._bc_state == 0);
      cd.clear(); sc.render(cd);
      int polls = 0;
      while (sc._bc_state == 0 && polls < 5000) { g_millis += 10; sc.poll(); polls++; }
      CHECK(sc._bc_state == 1); printf("%s: scouted in %d steps, %u shots, %u bandits\n", BC_TIER_NAMES[tier], polls, sc._camp.shots_total, sc._camp.bandits);
      cd.clear(); sc.render(cd); char pth[48]; snprintf(pth, sizeof(pth), "out/camp_%d.txt", tier); cd.dump(pth);
      uint16_t wins = b.campWins(tier); int shots = 0;
      while (sc._bc_state == 1 && shots < 30) {
        BanditCamp probe = sc._camp; int best_kill = -1, best_dmg = -1, ba = 0, bp = 1;
        for (int a = 0; a < BC_ANGLES; a++) for (int pw = 1; pw <= BC_POWERS; pw++) {
          BanditCamp t = probe; t.playShot(a, pw); int k = probe.bandits - t.bandits, dm = t.damage + t.fallen(probe);
          if (k > best_kill || (k == best_kill && dm > best_dmg)) { best_kill = k; best_dmg = dm; ba = a; bp = pw; } }
        while (sc._bc_angle < ba) sc.handleInput(KEY_UP); while (sc._bc_angle > ba) sc.handleInput(KEY_DOWN);
        while (sc._bc_power < bp) sc.handleInput(KEY_RIGHT); while (sc._bc_power > bp) sc.handleInput(KEY_LEFT);
        sc.handleInput(KEY_ENTER); shots++;
        if (shots == 1) { g_millis += 300; sc.poll(); cd.clear(); sc.render(cd); snprintf(pth, sizeof(pth), "out/camp_%d_fly.txt", tier); cd.dump(pth); }
        for (int k = 0; k < 2000 && (sc._bc_state == 2 || sc._bc_state == 3); k++) { g_millis += 20; sc.poll(); }
      }
      CHECK(sc._bc_state == 4); CHECK(b.campWins(tier) == wins + 1);
      cd.clear(); sc.render(cd); snprintf(pth, sizeof(pth), "out/camp_%d_won.txt", tier); cd.dump(pth);
    }
    CHECK(ui.sounds > 0);
    // run out of shots, then try the same camp again
    sc._mode = 19; sc._bc_sel = 0; sc.handleInput(KEY_ENTER);
    while (sc._bc_state == 0) { g_millis += 10; sc.poll(); }
    uint32_t seed = sc._camp.seed; uint8_t total = sc._camp.shots_total, band = sc._camp.bandits;
    sc._bc_angle = 0; sc._bc_power = 1;                       // straight into the ground
    for (int s = 0; s < total; s++) { sc.handleInput(KEY_ENTER); for (int k = 0; k < 2000 && (sc._bc_state == 2 || sc._bc_state == 3); k++) { g_millis += 20; sc.poll(); } }
    CHECK(sc._bc_state == 5); cd.clear(); sc.render(cd); cd.dump("out/camp_lost.txt");
    sc.handleInput(KEY_ENTER); CHECK(sc._bc_state == 1); CHECK(sc._camp.seed == seed); CHECK(sc._camp.shots_left == total); CHECK(sc._camp.bandits == band);
    sc._camp.shots_left = 0; sc._bc_state = 5; sc.handleInput(KEY_LEFT); CHECK(sc._bc_state == 0);   // a new camp
    CHECK(sc.keepAwake());
    sc.handleInput(KEY_CANCEL); CHECK(sc._mode == 19); sc.handleInput(KEY_CANCEL); CHECK(sc._mode == 0);
    // no Intel for it, and the tally survives a restart
    uint32_t intel = b.getIntel(); CHECK(intel == 15000);
    b.saveNow(); MeshQuest b2; b2.begin(&clk, &sens, &prefs, self); CHECK(b2.campWins(4) == 1); CHECK(b2.campWins(0) == 1);
    // Start over: clears progress, keeps switches, compass and proven repeaters
    b2._save.my_rpt_count = 1; b2._save.my_rpt[0][0] = 0x42; b2._save.games_off = 0x80; b2._save.mag_cal = 1;
    b2._save.mag_hi[0] = 321; b2.markDirty(true); b2.saveNow();
    CHECK(b2.getIntel() > 0);
    MeshQuestScreen so(&ui, &b2); so._mode = 6; so._bsel = 0;
    so.handleInput(KEY_DOWN); so.handleInput(KEY_DOWN); CHECK(so._bsel == 2);
    cd.clear(); so.render(cd); cd.dump("out/backup_menu.txt");
    so.handleInput(KEY_ENTER); CHECK(so._bconf == 1);
    cd.clear(); so.render(cd); cd.dump("out/start_over_confirm.txt");
    so.handleInput(KEY_ENTER); CHECK(so._bconf == 0); CHECK(so._mode == 6); CHECK(b2.getIntel() > 0);   // "No" keeps the game
    so.handleInput(KEY_ENTER); so.handleInput(KEY_DOWN); CHECK(so._bconf == 2);
    so.handleInput(KEY_CANCEL); CHECK(so._bconf == 0); CHECK(b2.getIntel() > 0);                        // Back keeps it too
    so.handleInput(KEY_ENTER); so.handleInput(KEY_DOWN); so.handleInput(KEY_ENTER);
    CHECK(so._mode == 0); CHECK(b2.getIntel() == 0); CHECK(b2.getClass() == MQ_NO_CLASS); CHECK(b2.campWins(4) == 0);
    CHECK(b2._num_nodes == 0); CHECK(b2._save.my_rpt_count == 1); CHECK(b2._save.games_off == 0x80);
    CHECK(b2._save.mag_cal == 1); CHECK(b2._save.mag_hi[0] == 321);
    MeshQuest b3; b3.begin(&clk, &sens, &prefs, self);
    CHECK(b3.getIntel() == 0); CHECK(b3.getClass() == MQ_NO_CLASS); CHECK(b3._num_nodes == 0); CHECK(b3._save.my_rpt_count == 1);
    CHECK(b3._save.squares_found == 0);
    so._mode = 0; cd.clear(); so.render(cd); cd.dump("out/after_start_over.txt");
  }
  // avatar poses and idle frames for every class, for a contact sheet
  {
    Clock ck; ck.t = 1765000000; SensorManager sn; NodePrefs pf; memset(&pf, 0, sizeof(pf)); uint8_t sk[32] = {9};
    MeshQuest av; av.begin(&ck, &sn, &pf, sk);
    for (int cls = 0; cls < MQ_CLASS_COUNT; cls++)
      for (int pose = 0; pose <= MQ_POSE_SLEEP; pose++)
        for (int fr = 0; fr < 2; fr++) {
          FakeDisplay fd; g_millis = 400 * (fr ? 2 : 0) + 100000; fd.clear();
          av.drawAvatar(fd, 0, 22, cls, pose == 0 && fr ? MQ_LEGEND : MQ_CHAMPION, 3, true, pose);
          char pth[64]; snprintf(pth, sizeof(pth), "out/av_%d_%d_%d.txt", cls, pose, fr); fd.dump(pth);
        }
    // home page: look on a new node, then rest after a long gap
    av._save.enabled = 1; av._save.cls = MQ_RANGER; g_millis = 200000;
    CHECK(av.homePose() == MQ_POSE_STAND);
    av.react(MQ_POSE_LOOK, 4000); av.react(MQ_POSE_CHEER, 3000); CHECK(av.homePose() == MQ_POSE_LOOK);   // cheer doesn't cut the look short
    g_millis += 4100; CHECK(av.homePose() == MQ_POSE_STAND);
    g_millis += 31UL * 60000; CHECK(av.homePose() == MQ_POSE_SIT); g_millis += 2500; CHECK(av.homePose() == MQ_POSE_STAND);
    g_millis += 7UL * 3600000; CHECK(av.homePose() == MQ_POSE_SLEEP); g_millis += 3500; CHECK(av.homePose() == MQ_POSE_SIT);
    g_millis += 1500; CHECK(av.homePose() == MQ_POSE_STAND);
    CHECK(av.homeRefreshMs() == MQ_HOME_ANIM_MILLIS);
  }
  printf("text overflows: %d\n", overflow);
  printf("%d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}
