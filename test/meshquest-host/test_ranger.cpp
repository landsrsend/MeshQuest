// Ranger: the +50% on map squares only starts after MQ_RANGER_MIN_NODES distinct nodes.
// Built with the firmware's real point values (no test_values.h).
#define MESHQUEST 1
#include <Arduino.h>
#include <InternalFileSystem.h>
#define private public
#define class struct
#include "MeshQuest.h"
#undef class
#include <helpers/CompanionNodePrefs.h>
#include "UITask.h"
#include <cstdio>
#include <cstring>
uint32_t g_millis = 1000;
MockFS InternalFS;
MockSerial Serial;
int UITask::listRepeaters(MQRepeater*, int, bool) { return 0; }
ColorVal UIColor::window_bkg = 0, UIColor::title_bkg = 0, UIColor::title_txt = 1, UIColor::primary_txt = 1,
         UIColor::secondary_txt = 1, UIColor::warning_txt = 1, UIColor::popup_bkg = 0, UIColor::popup_txt = 1,
         UIColor::corp_blue = 1;
struct Clock : mesh::RTCClock { uint32_t t = 0; uint32_t getCurrentTime() override { return t; } };
int fails = 0, passes = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } else passes++; } while (0)
static ContactInfo contact(uint8_t id) { ContactInfo c; memset(&c, 0, sizeof(c)); c.id.pub_key[0] = id; c.id.pub_key[1] = 0xCD; strcpy(c.name, "N"); c.type = 1; return c; }
int main() {
  Clock clk; clk.t = 1765000000 + 18 * 3600; SensorManager sens; LocationProvider loc; sens.loc = &loc; NodePrefs prefs; prefs.tz_offset = -6;
  uint8_t self[32] = { 0x77, 0x77 };
  MeshQuest r; r.begin(&clk, &sens, &prefs, self); r.setEnabled(true); r.chooseClass(MQ_RANGER);
  for (int g = 0; g < 3; g++) r.setGameOn(g == 0 ? MQ_GAME_TUNING : (g == 1 ? MQ_GAME_LOCK : MQ_GAME_RAVEN), false);
  mesh::Packet rp; rp.flood = true; rp.path_len = 1;
  loc.valid = true; loc.lat = 33000000; loc.lon = -98000000; loc.sats = 9;
  auto square = [&]() { r.onPacketHeard(&rp); uint32_t b = r.getIntel(); loc.lat += 5000; g_millis += 20000; r.loop(); return r.getIntel() - b; };
  square();                                                       // first square (and the day's check-in)
  for (int i = 0; i < MQ_RANGER_MIN_NODES - 1; i++) r.onAdvert(contact(10 + i), 1, 5);
  CHECK(r.save().nodes_found == MQ_RANGER_MIN_NODES - 1);
  CHECK(square() == MQ_PTS_SQUARE);                                // not yet: plain pay
  r.onAdvert(contact(99), 1, 5);
  CHECK(r.save().nodes_found == MQ_RANGER_MIN_NODES);
  CHECK(square() == MQ_PTS_SQUARE + MQ_PTS_SQUARE * MQ_SPECIALTY_PCT / 100);   // now +50%
  printf("%d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}
