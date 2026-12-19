#pragma once
// ---------------------------------------------------------------------------
// MeshQuest: a mesh-building exploration game that runs beside MeshCore.
// Only compiled in when the build sets -D MESHQUEST=1.
//
// Game rules come from the MeshQuest design guide; tunable numbers live in
// MeshQuestConfig.h. When the game is switched off it does nothing at all:
// no scoring, no flash writes, and it never touches normal messaging.
// ---------------------------------------------------------------------------
#ifdef MESHQUEST

#include <Arduino.h>
#include <MeshCore.h>
#include <Packet.h>
#include <helpers/ContactInfo.h>
#include <helpers/SensorManager.h>
#include <helpers/ui/DisplayDriver.h>
#include <helpers/ui/UIScreen.h>
#include "MeshQuestConfig.h"
#include "BanditCamp.h"

// where Intel comes from, for the Stats breakdown
enum MQSource : uint8_t { MQ_SRC_NEW_NODE = 0, MQ_SRC_REPEAT, MQ_SRC_SQUARE, MQ_SRC_GAMES, MQ_SRC_MSGS,
                          MQ_SRC_CHECKIN, MQ_SRC_RELAY, MQ_SRC_WELCOME, MQ_SRC_BANDITS, MQ_SRC_LOST, MQ_SRC_COUNT };

// Backup and restore travel over the USB serial port, which this firmware only
// uses for the rescue CLI. Builds that talk to the phone app over USB leave it out.
#if defined(NRF52_PLATFORM) && !defined(ENABLE_USB_INTERFACE)
  #define MQ_BACKUP 1
#endif

class UITask;
class NodePrefs;

enum MQClass : uint8_t {
  MQ_RANGER = 0, MQ_ROGUE, MQ_MAGE, MQ_ARTIFICER, MQ_PALADIN, MQ_HERALD,
  MQ_CLASS_COUNT,
  MQ_NO_CLASS = 0xFF
};

enum MQRank : uint8_t {
  MQ_INITIATE = 0, MQ_SCOUT, MQ_ADEPT, MQ_VETERAN, MQ_CHAMPION, MQ_LEGEND, MQ_RANK_COUNT
};

#define MQ_TROPHY_FIRST_CONTACT  (1UL << 0)
#define MQ_TROPHY_PERFECT_LOCK   (1UL << 1)
#define MQ_TROPHY_LONG_SHOT      (1UL << 2)   // needs regional data (room server)
#define MQ_TROPHY_TRAILBLAZER    (1UL << 3)   // needs the room server
#define MQ_TROPHY_ROAD_WARRIOR   (1UL << 4)   // needs the breadcrumb trail
#define MQ_TROPHY_BUILDER        (1UL << 5)   // needs the room server
#define MQ_TROPHY_JACK           (1UL << 6)
// every trophy by number: 0-31 live in trophies, 32 and up in trophies2
enum MQTrophyIdx : uint8_t {
  MQT_FIRST_CONTACT = 0, MQT_PERFECT_LOCK, MQT_LONG_SHOT, MQT_TRAILBLAZER, MQT_ROAD_WARRIOR, MQT_BUILDER, MQT_JACK,
  // the game
  MQT_SWEET_DREAMS, MQT_LUCID, MQT_NIGHT_OWL, MQT_NIGHT_CRAWLER, MQT_UNTOUCHABLE, MQT_BANDIT_BANE, MQT_SLIPPERY,
  MQT_SILVER_TONGUE, MQT_CHARMS, MQT_CAMP_CRUSHER, MQT_FINE_TUNED, MQT_SWIFT_RAVEN, MQT_TRIPLE_CROWN,
  MQT_CENSUS, MQT_CARTOGRAPHER, MQT_TINKERER, MQT_ORB_SEEKER, MQT_REGULAR, MQT_RISING_STAR, MQT_TOKEN_BEARER,
  // using the device
  MQT_FIRST_WORDS, MQT_TOWN_CRIER, MQT_SIGNED, MQT_QUICK_DRAW, MQT_PEN_PAL, MQT_ROOM_REGULAR, MQT_NIGHT_SHIFT,
  MQT_CLEAN_SLATE, MQT_SOCIAL, MQT_MARATHON, MQT_POWER_SAVER, MQT_SAFE_KEEPING, MQT_COMPASS_ROSE, MQT_SURVEYOR,
  MQT_DEVOTED,
  MQT_COUNT
};
#define MQ_TROPHY_COUNT          MQT_COUNT

// things you do with the radio itself that trophies count (from the Messages screens)
enum MQDeviceEvent : uint8_t { MQ_DEV_SENT_DIRECT = 1, MQ_DEV_SENT_CHANNEL, MQ_DEV_QUICK, MQ_DEV_REPLY,
                               MQ_DEV_ROOM_POST, MQ_DEV_DELIVERED, MQ_DEV_CLEARED };

#define MQ_TOOL_MAP              0x01   // coverage map
#define MQ_TOOL_FOX              0x02   // fox hunt
#define MQ_TOOL_SAVER            0x04   // power saver: GPS every 10 minutes
#define MQ_TOOL_MOTION           0x08   // power saver: GPS sleeps until the device moves

#define MQ_EF_HINT               0x20   // enc_flags: a dream that shows the dreamy splash
#define MQ_EF_NIGHT              0x40   // enc_flags: this encounter came at night
#define MQ_EF_DREAM              0x80   // enc_flags: ...and it is only a dream

#define MQ_CF_STARTER_WEAPON     0x01   // per-class flag: first class action done
#define MQ_CF_GOT_NOVICE         0x02   // this class has already earned its Novice token
#define MQ_CF_GOT_JOURNEY        0x04   // ...its Journeyman token
#define MQ_CF_GOT_MASTER         0x08   // ...its Master token

enum MQGame : uint8_t { MQ_GAME_TUNING = 1, MQ_GAME_LOCK = 2, MQ_GAME_RAVEN = 3,
                       MQ_GAME_BANDIT = 4, MQ_GAME_HAGGLE = 5 };   // the last two belong to encounters
struct MQCovRec {             // coverage log: one square
  uint32_t cell;
  int8_t   rssi;               // strongest RSSI heard there, dBm (-128 = none)
  int8_t   snr_x4;             // best SNR x4 (-128 = none)
  uint8_t  count;              // packets heard there (stops at 255)
  uint8_t  flags;
  uint16_t day;                // last day visited
  uint16_t reserved;
};

struct MQJournal {            // Adventure Journal entry, 32 bytes
  uint32_t at;                 // RTC time
  uint8_t  type;               // MQJournalType
  uint8_t  cls;                // your class then
  uint16_t value;
  char     text[24];
};
enum MQJournalType : uint8_t { MQ_J_NODE = 1, MQ_J_RANK, MQ_J_CLASS, MQ_J_TROPHY, MQ_J_FEAT, MQ_J_BANDITS, MQ_J_CHARM,
                               MQ_J_CAMP, MQ_J_SQUARES, MQ_J_MILESTONE, MQ_J_REPEATER, MQ_J_START };

enum MQPose : uint8_t { MQ_POSE_STAND = 0, MQ_POSE_LOOK, MQ_POSE_CHEER, MQ_POSE_SIT, MQ_POSE_SLEEP };
enum MQEncounter : uint8_t { MQ_ENC_NONE = 0, MQ_ENC_MERCHANT = 1, MQ_ENC_BANDITS = 2 };
enum MQCharm : uint8_t { MQ_CHARM_FORTUNE = 0, MQ_CHARM_ELIXIR, MQ_CHARM_WARD, MQ_CHARM_COUNT };

enum MQToken : uint8_t { MQ_TOKEN_NOVICE = 0, MQ_TOKEN_JOURNEY, MQ_TOKEN_MASTER, MQ_TOKEN_COUNT };
#define MQ_TOKEN_CLASS           3      // class token from a class token feat (not counted, time-limited)
#define MQ_TOKEN_KINDS           4

struct MQFar {               // Farsight: a node heard directly from far away
  uint8_t  key[4];
  uint32_t cell;
  uint32_t at;
};

struct MQFoxReading {
  int16_t  snr_x4;
  int16_t  rssi;
  uint32_t ms;
  int16_t  heading;           // which way you faced (degrees), -1 when the compass was not running
};
#define MQ_FOX_READINGS          24
#define MQ_OTHER_RPTS            32

#define MQ_MAX_PENDING          16      // finds waiting for their mini-game

struct MQPending {           // a find whose mini-game has not been played yet
  uint8_t  game;             // MQGame, 0 = empty slot
  uint8_t  diff;             // Signal Tuning: difficulty 0-3; Satellite Lock: satellites seen
  uint16_t pts;              // points the find already paid (the 1x)
  uint32_t at;               // RTC time of the find
  char     name[12];
};

#define MQ_MAX_MY_REPEATERS      4      // repeaters the player can register as their own

#define MQ_MAX_WELCOMES          8      // new finds a Paladin can still welcome

struct MQWelcome {           // a newly found node waiting for a Paladin's welcome message
  uint8_t  key[6];
  uint8_t  pts;              // points the find paid, before bonuses
  uint8_t  used;
  uint32_t at;               // RTC time of the find
};

struct MQRepeater {          // a repeater from the contact list, for the My repeaters screen
  uint8_t key[6];
  char    name[20];
};

struct MQClassSave {          // 8 bytes per class
  uint32_t intel;             // lifetime Intel earned in this class
  uint8_t  flags;             // MQ_CF_*
  uint8_t  reserved[3];
};

struct MQSave {
  uint32_t magic;
  uint16_t version;
  uint8_t  enabled;           // 1 = game on
  uint8_t  cls;               // MQClass, or MQ_NO_CLASS before setup
  MQClassSave classes[MQ_CLASS_COUNT];
  uint32_t month_intel;       // Intel earned this calendar month (leaderboard)
  uint16_t month_id;          // year*12 + month of month_intel
  uint16_t checkin_day;       // last day the daily check-in paid out
  uint16_t msg_day;           // day msg_count belongs to
  uint8_t  msg_count;         // scoring messages so far that day
  uint8_t  reserved1;
  uint16_t today_day;
  uint16_t reserved2;
  uint32_t today_intel;       // Intel earned today (all sources)
  uint32_t trophies;          // MQ_TROPHY_* bits
  uint32_t nodes_found;       // distinct nodes ever scored
  uint32_t squares_found;     // distinct grid squares ever scored
  uint32_t msgs_scored;
  uint32_t checkins;
  // version 2: the player's own repeaters, and the Artificer relay bonus
  uint8_t  my_rpt[MQ_MAX_MY_REPEATERS][6];   // public key prefixes
  uint8_t  my_rpt_count;
  uint8_t  relay_count;      // nodes credited today through the player's repeaters
  uint16_t relay_day;
  uint32_t relays_scored;
  // version 3: Paladin welcome bonus
  MQWelcome welcome[MQ_MAX_WELCOMES];
  uint32_t welcomes_scored;
  // version 4: mini-games and class-switch tokens
  MQPending pending[MQ_MAX_PENDING];
  uint32_t games_played;
  uint8_t  tokens[MQ_TOKEN_COUNT];   // Novice and Journeyman counts; Master 0/1 (kept once earned)
  uint8_t  reserved3;
  uint32_t master_used_at;           // RTC time of the last switch with the Master token
  // version 5: field tools, class token feats
  uint8_t  tools;                    // MQ_TOOL_* bits
  uint8_t  fox_key[6];
  char     fox_name[16];
  uint8_t  seal_set, seal_count;     // Cartographer's Seal: marked 10x10 block, squares covered
  int16_t  seal_r0, seal_c0;
  uint8_t  shadow_count, shadow_nights_n;   // Shadow Network: night finds and distinct nights
  uint16_t shadow_nights[6];
  MQFar    far[3];                   // Farsight
  uint8_t  far_n;
  uint8_t  ks_n, ks_days;            // Keystone: nodes relayed, days the repeater was heard
  uint16_t ks_last_day;
  uint32_t ks_start;
  uint32_t ks_tags[5];
  uint32_t free_switch_until;        // class token: free switching until this RTC time
  uint8_t  feats_done[MQ_CLASS_COUNT];
  // version 6: blocks already sealed (a new Cartographer's Seal block may not overlap them)
  int16_t  sealed[8][2];
  uint8_t  sealed_n;
  uint8_t  lock_n;                  // new squares waiting to make up the next Satellite Lock
  uint16_t lock_pts;                 // ...and the points they paid
  uint8_t  games_off;                // bit per MQGame type the player has switched off
  // random encounters and charms
  uint16_t enc_day;                  // day the encounter dice were rolled
  uint8_t  enc_type;                 // MQEncounter
  uint8_t  enc_state;                // 0 none, 1 waiting for its moment, 2 showing
  uint32_t enc_after;                // local second of the day it may appear after
  uint32_t enc_start;                // RTC time it appeared
  uint8_t  enc_stock[2];             // merchant's charms (0xFF = none)
  uint8_t  charms[MQ_CHARM_COUNT];   // Fortune finds left, Elixirs, Wards
  uint16_t bandits_won, bandits_lost;
  uint16_t charms_bought;
  // motion extras
  uint8_t  enc_flags;                // bit 0: tried to escape these bandits, bit 1: asked this merchant for other wares
  uint8_t  mag_cal;                  // 1 once the compass has been calibrated
  int16_t  mag_lo[3], mag_hi[3];     // compass: lowest and highest raw reading seen on each axis
  uint16_t camp_won[5];              // Bandit Camp: camps conquered at each size (just for glory)
  uint16_t today_repeat;             // Intel from repeat sightings today (capped)
  uint16_t today_squares;            // new squares that paid today (capped)
  uint32_t src[MQ_SRC_COUNT];        // where Intel came from, counted since this was added
  // Adventure Journal: today's new squares, written as one line when the day changes
  uint16_t jr_day, jr_squares;
  // Deja vu: the night's encounter dice (added at the end, so older saves load with these at zero)
  uint16_t night_id;                 // which night the dice were rolled for
  uint8_t  night_state;              // 0 none tonight, 1 waiting for its moment, 2 done
  uint8_t  night_type;               // MQEncounter
  uint32_t night_after;              // seconds after MQ_DREAM_FROM_HOUR it may appear
  // more trophies (added at the end, so older saves load with these at zero)
  uint32_t trophies2;                // trophies 32 and up
  uint16_t dreams, orb_reads, cov_logged, streak;
  uint16_t posts_chan, quick_n, replies, room_posts;
  uint32_t saver_since;              // RTC time the power saver was last switched on (0 = off)
};

struct MQNode {               // 8 bytes per remembered node
  uint8_t  key[5];            // public key prefix
  uint8_t  times;             // how many days it has scored (saturates)
  uint16_t last_day;          // last day it scored
};

class MeshQuest {
  mesh::RTCClock* _rtc;
  SensorManager*  _sensors;
  NodePrefs*      _prefs;
  const uint8_t*  _self_key;

  MQSave   _save;
  MQNode   _nodes[MQ_MAX_NODES];
  uint16_t _num_nodes;

  bool     _dirty_save, _dirty_nodes;
  unsigned long _save_at;
  unsigned long _next_gps_poll;
  uint32_t _repeater_heard_at;      // RTC secs, last time a repeater was heard
  uint32_t _cur_cell;
  bool     _have_cell;
  bool     _cell_done;
  uint32_t _recent_cells[16];
  uint8_t  _recent_next;

  uint32_t _relay_tags[MQ_RELAY_DAILY_CAP];   // nodes already credited today (RAM only)
  uint8_t  _relay_tag_count;

  char     _last_event[32];
  uint8_t  _rank_up;                // set to new rank number + 1 when a rank is crossed
  MQCovRec _cov;                    // coverage: the square you're in now
  bool     _cov_live, _cov_dirty;
  uint32_t _trophies_seen;          // trophies already written to the journal
  void covEnter(uint32_t cell);
  void covHeard(float snr, float rssi);
  void journalSquare();
  void noteTrophies();
  uint8_t  _react;                  // avatar reaction pose (MQ_POSE_LOOK / CHEER) ...
  unsigned long _react_until;       // ... shown until this millis()
  uint8_t  _rest;                   // avatar resting on wake: MQ_POSE_SIT or MQ_POSE_SLEEP, 0 none
  unsigned long _rest_start;        // millis() the rest began
  unsigned long _home_seen;         // millis() the home page was last drawn (0 = never)
  uint8_t  _token_up;               // set to MQToken + 1 when a token is earned
  uint8_t  _login_key[6];
  uint8_t  _login_status;
  uint8_t  _repeater_added;          // set when a login just proved a repeater is yours
public:
  void startOver();          // wipe game progress; keeps switches, compass calibration and proven repeaters
  // Adventure Journal
  void journal(uint8_t type, const char* fmt, ...);
  int  journalCount() const;
  bool journalGet(int newest, MQJournal& out) const;   // newest = 0
  uint16_t squaresToday() const { return _save.jr_day == today() ? _save.jr_squares : 0; }
  uint32_t toLocal(uint32_t t) const;
  // coverage log
  void covFlush();
  int  coverageCount() const;
  int  loadCoverageWeak(int32_t row0, int32_t col0, int w, int h, uint8_t* bits);
  static bool covWeak(const MQCovRec& r);
  uint8_t takeRepeaterAdded() { uint8_t r = _repeater_added; _repeater_added = 0; return r; }
private:
  MQFoxReading _fox[MQ_FOX_READINGS];
  uint8_t  _fox_n, _fox_head;
  // other repeaters heard (key prefixes), so a shared route hash is not credited
  uint8_t  _other_rpt[MQ_OTHER_RPTS][6];
  uint8_t  _other_rpt_n, _other_rpt_head;
  bool (*_clash_cb)(void* ctx, const uint8_t* mine, const uint8_t* hash, uint8_t sz);
  void*    _clash_ctx;
  void noteRepeaterKey(const uint8_t* key);
  uint32_t _saver_prev_period;
  bool     _saver_applied;
  // motion-wake power mode
  bool     _motion_active, _gps_asleep, _imu_ok, _imu_tried;
  unsigned long _last_motion, _next_imu_read;
  int16_t  _acc[3];
  // fast sampling while a motion screen is open (shake, compass)
  bool     _fast_on, _fast_mag, _mag_ok;
  unsigned long _fast_seen, _next_fast;
  int16_t  _fast_prev[3];
  unsigned long _jolts[MQ_SHAKE_JOLTS];
  uint8_t  _jolt_n;
  bool     _shook;
  bool     _calibrating;
  float    _hx, _hy;                  // smoothed heading as a unit vector
  bool     _heading_ok;
  unsigned long _heading_at;
  void     fastStart(bool mag);
  void     fastStop();
  void     fastTick(unsigned long now);
  bool     magRead(int16_t* m);
  void     headingFrom(const int16_t* a, const int16_t* m);
  bool imuBegin();
  bool imuRead(int16_t* a);
  void imuSleep();
  void motionLoop();
#ifdef MQ_BACKUP
  // restore over USB: a streaming parser that writes to temporary files
  uint8_t  _rs_state, _rs_sec, _rs_hdr_n, _rs_hdr[5], _rs_got;
  uint32_t _rs_left, _rs_crc, _rs_crc_rx, _rs_bytes;
  int      _rs_nib, _rs_prefix_n, _rs_crc_n;
  void rsByte(uint8_t b);
#endif

  bool clockValid() const;
  uint32_t localNow() const;
  uint16_t today() const;
  bool isNight() const;
  bool getFix(int32_t& lat, int32_t& lon) const;

  void award(uint32_t pts, const char* what, uint8_t src = MQ_SRC_COUNT);
  void grantTokens();
  void completeFeat(uint8_t cls);
  void keystoneHeard();
  void farsightAdd(const uint8_t* key, uint32_t cell);
  void applySaver();
  void encounterLoop();
  bool isStopped();
  void penalty(uint32_t pts, const char* what);
  uint32_t rnd(uint32_t n);
  uint32_t _rng_state;
  unsigned long _cell_since;
  uint8_t  _enc_popup;
  uint32_t _trophies2_seen;
  uint8_t  _trophy_up;
  int      _contacts_n;
  unsigned long _next_trophy_check;
  void checkTrophies();             // the trophies that are counts or states, checked now and then
  void nightFaced();                // Night Owl: a real night encounter, dealt with
  uint8_t  _dream_wake;             // a dream just ended: 1 + the encounter type, for the splash
  uint8_t  _dream_quote;
  uint32_t _dream_reward;
  void endDream(uint32_t reward, bool show);
  void foxCheck(const mesh::Packet* pkt, float snr, float rssi);
  void addPending(uint8_t game, uint32_t pts, uint8_t diff, const char* name);
  void markDirty(bool nodes = false);
  void rollDay();

  bool cellKnown(uint32_t cell);
  void rememberCell(uint32_t cell);
  void checkSquare();
  void checkRelay(const mesh::Packet* pkt);
  int  myRepeaterIdx(const uint8_t* key) const;

  void load();
  void saveNow();

public:
  MeshQuest();
  void begin(mesh::RTCClock* rtc, SensorManager* sensors, NodePrefs* prefs, const uint8_t* self_pub_key);
  void loop();

  // events from the mesh (all ignored while the game is off)
  void onPacketHeard(const mesh::Packet* pkt, float snr = 0, float rssi = 0);
  void onAdvert(const ContactInfo& contact, uint8_t path_len, float snr);
  void onMessageDelivered(const ContactInfo& contact);

  // state
  bool isEnabled() const { return _save.enabled; }
  void setEnabled(bool on);
  uint8_t getClass() const { return _save.cls; }
  bool chooseClass(uint8_t cls);      // only before a class is chosen (switch tokens come later)
  uint32_t getIntel() const;
  uint8_t getRank() const;
  uint32_t nextRankAt() const;        // 0 when at the top rank
  uint8_t weaponLevel() const;        // 0 none, 1 starter, 2 Scout upgrade, 3 Veteran weapon
  const MQSave& save() const { return _save; }
  const char* lastEvent() const { return _last_event; }
  bool clockOk() const { return clockValid(); }
  bool repeaterFresh() const;
  bool isMyRepeater(const uint8_t* key) const { return myRepeaterIdx(key) >= 0; }
  // true when another repeater shares the first sz bytes of one of yours
  bool hashClashes(const uint8_t* mine, uint8_t sz) const;
  void setClashCheck(bool (*cb)(void*, const uint8_t*, const uint8_t*, uint8_t), void* ctx) { _clash_cb = cb; _clash_ctx = ctx; }
  int  toggleMyRepeater(const uint8_t* key);   // 1 added, 0 removed, -1 list full
  // ownership is proven by an admin login to the repeater (from the device or the phone app)
  void onLoginResult(const ContactInfo& contact, bool ok, bool is_admin);
  void expectLogin(const uint8_t* key) { memcpy(_login_key, key, 6); _login_status = 0; }
  uint8_t loginStatus() const { return _login_status; }   // 0 waiting, 1 added, 2 not admin, 3 failed, 4 list full
  void react(uint8_t pose, unsigned long ms);
  uint8_t homePose();        // the avatar's pose on the home page right now
  int homeRefreshMs() const; // how soon the home page wants redrawing
  uint8_t takeRankUp() { uint8_t r = _rank_up; _rank_up = 0; return r; }
  uint8_t takeTokenUp() { uint8_t t = _token_up; _token_up = 0; return t; }

  // random encounters: a Wandering Merchant or Bandits, about every other day
  uint8_t encounter() const { return _save.enc_state == 2 ? _save.enc_type : MQ_ENC_NONE; }
  uint32_t encounterLeft() const;            // seconds before it moves on
  bool hasTrophy(uint8_t i) const {
    return i < 32 ? ((_save.trophies >> i) & 1) : (i < MQ_TROPHY_COUNT && ((_save.trophies2 >> (i - 32)) & 1));
  }
  void giveTrophy(uint8_t i);
  int  trophyCount() const { int n = 0; for (int i = 0; i < MQ_TROPHY_COUNT; i++) n += hasTrophy(i); return n; }
  uint8_t takeTrophyUp() { uint8_t t = _trophy_up; _trophy_up = 0; return t; }   // 1 + newest trophy, for a pop-up
  void deviceEvent(uint8_t ev);              // MQ_DEV_*: messages sent, receipts, inbox cleared
  void noteContacts(int n) { _contacts_n = n; }
  uint8_t takeEncounterPopup();              // 1 = pop it up now (by day, only once you've stopped moving)
  const char* encounterSplash() const;       // a line from the splash pool for the waiting encounter
  bool encounterAtNight() const { return (_save.enc_flags & MQ_EF_NIGHT) != 0; }
  bool dejaVuOn() const { return true; }      // Deja vu is part of the game: always on
  // Deja vu: after a dream ends, the wake-up splash. Returns 0 if none, else 1 + encounter type.
  uint8_t takeDreamWake(uint32_t& reward, uint8_t& quote) {
    uint8_t w = _dream_wake; _dream_wake = 0; reward = _dream_reward; quote = _dream_quote; return w;
  }
  static const char* dreamQuote(uint8_t type, uint8_t i);
  void skipEncounter(bool by_player = true); // bandits take 40 (a Ward stops it); the merchant just leaves
  uint32_t finishBandits(uint8_t hits);      // returns Intel won, or 0 after a loss
  uint8_t merchantStock(int i) const { return _save.enc_stock[i]; }
  bool buyCharm(uint8_t charm, uint32_t price);
  void leaveMerchant();
  uint8_t charmCount(uint8_t c) const { return c < MQ_CHARM_COUNT ? _save.charms[c] : 0; }
  bool useElixir();                          // the next mini-game forgives one miss
  static const char* charmName(uint8_t c);
  static const char* charmHow(uint8_t c);
  void startEncounterForTest(uint8_t type);  // used by tests
  int  drawWaitingIcons(DisplayDriver& d, int right_x, int y);   // top-bar icons for waiting mini-games
  void drawEncounterArt(DisplayDriver& d, int x, int y, uint8_t type) const;

  // mini-games
  int  pendingCount(uint8_t game = 0) const;              // 0 = any type
  bool peekPending(MQPending& out, uint8_t game = 0) const;   // oldest waiting find
  bool takePending(MQPending& out, uint8_t game = 0);         // starting a game uses the find up
  bool skipPending(uint8_t game);                        // drop the oldest: the find keeps its 1x
  bool gameOn(uint8_t game) const { return !(_save.games_off & (1 << game)); }
  void setGameOn(uint8_t game, bool on);                 // off: finds of this type keep 1x, no game
  uint32_t finishGame(const MQPending& p, uint8_t score_pct, bool perfect);   // returns extra Intel
  static uint8_t multiplierX10(uint8_t score_pct) { return 10 + (10 * (score_pct > 100 ? 100 : score_pct)) / 100; }   // 1x to 2x

  // class switching with tokens
  bool tokenUsable(uint8_t token) const;
  uint32_t masterReadyIn() const;           // seconds until the Master token can be used again
  bool switchClass(uint8_t cls, uint8_t token);
  static const char* tokenName(uint8_t token);
  uint32_t classTokenLeft() const;          // seconds of free switching left

  // trophies and class token feats
  static const char* trophyName(uint8_t i);
  static const char* trophyHow(uint8_t i);
  static const char* featName(uint8_t cls);
  static const char* featHow(uint8_t cls);
  bool featBuilt(uint8_t cls) const { return cls != MQ_PALADIN && cls != MQ_HERALD; }
  void featProgress(char* buf, int len) const;   // current class's feat
  int  markSeal();                          // Ranger: mark the block around you. 1 ok, 0 no fix, -1 overlaps a sealed block

  // field tools
  bool toolOn(uint8_t tool) const { return (_save.tools & tool) != 0; }
  uint8_t powerMode() const { return toolOn(MQ_TOOL_MOTION) ? 2 : (toolOn(MQ_TOOL_SAVER) ? 1 : 0); }
  void setPowerMode(uint8_t mode);           // 0 off, 1 GPS every 10 min, 2 GPS wakes on motion
  bool motionSensorOk() const { return _imu_ok; }
  // shake and compass: call imuService() often while such a screen is open
  void imuService(bool want_compass);
  bool hasMotionSensor();             // tries the sensor once
  bool takeShake();                   // a shake since last asked
  bool compassReady() const { return _heading_ok && _save.mag_cal; }
  bool compassCalibrating() const { return _calibrating; }
  bool compassAvailable() const { return _mag_ok; }
  int  heading() const;               // 0-359, or -1
  void recalibrateCompass();
  // the motion extras: once per encounter, buttons work too
  int  tryEscapeBandits();            // 1 escaped, 0 caught (fight now), -1 already tried / none
  int  askOtherWares();               // 1 new stock, 0 nothing else, -1 already asked / none
  // Bandit Camp: play any time; bigger camps open with rank; no Intel, just a tally
  bool campUnlocked(uint8_t t) const { return t == 0 || getRank() >= t + 1; }
  uint16_t campWins(uint8_t t) const { return t < BC_TIERS ? _save.camp_won[t] : 0; }
  void campWon(uint8_t t) { if (t < BC_TIERS && _save.camp_won[t] < 65535) { _save.camp_won[t]++; markDirty(); } }
  bool soundOn() const { return !(_save.games_off & MQ_SOUND_OFF_BIT); }
  void setSound(bool on) { if (on) _save.games_off &= ~MQ_SOUND_OFF_BIT; else _save.games_off |= MQ_SOUND_OFF_BIT; markDirty(); }
  bool escapeTried() const { return _save.enc_flags & 1; }
  bool waresAsked() const { return _save.enc_flags & 2; }
#ifndef ARDUINO
  static int16_t s_test_acc[3], s_test_mag[3];
  static bool s_test_imu, s_test_mag_ok;
#endif
  bool gpsAsleep() const { return _gps_asleep; }
  void motionTick(bool moved, unsigned long now);   // GPS sleep/wake state machine
  void setTool(uint8_t tool, bool on);
  void setFoxTarget(const uint8_t* key, const char* name);
  void clearFox() { _fox_n = 0; _fox_head = 0; }
  int  foxCount() const { return _fox_n; }
  const MQFoxReading& foxReading(int i) const;   // 0 = newest
  bool currentCell(int32_t& row, int32_t& col);
  int  loadMapView(int32_t row0, int32_t col0, int w, int h, uint8_t* bits);   // returns squares found
  static uint8_t tokenKeepPct(uint8_t token);

#ifdef MQ_BACKUP
  // backup and restore over USB serial (see MeshQuest-Backup.html)
  bool sendBackup();
  void restoreBegin();
  int  restorePoll();                       // 0 waiting, 1 restored, -1 failed
  void restoreCancel();
  uint32_t restoreBytes() const { return _rs_bytes; }
#endif

  static const char* className(uint8_t cls);
  static const char* classBonus(uint8_t cls);
  static const char* rankName(uint8_t rank);
  // small files on the same storage as the game (used by the message inbox)
  static bool fileLoad(const char* name, void* buf, int len);
  static void fileSave(const char* name, const void* buf, int len);
  static const char* weaponName(uint8_t cls, uint8_t level);

  // drawing (monochrome shapes)
  void drawAvatar(DisplayDriver& d, int x, int y, uint8_t cls, uint8_t rank, uint8_t weapon, bool animate, uint8_t pose = 0) const;
  // an 18 x 18 version of your avatar (class hat, Adept cloak, weapon level) for the bandit fight
  void drawMiniAvatar(DisplayDriver& d, int x, int y, uint8_t cls, uint8_t rank, uint8_t weapon) const;
  void renderHomePage(DisplayDriver& d, int top);
};

// Full-screen MeshQuest menu: game on/off, class pick and stats.
class MeshQuestScreen : public UIScreen {
  UITask*    _task;
  MeshQuest* _mq;
  uint8_t    _sel;
  uint8_t    _mode;      // 0 menu, 1 class picker, 2 stats
  uint8_t    _pick;
  uint8_t    _rsel, _rtop;     // My repeaters: selected row and first row shown
  MQRepeater _rlist[24];
  int        _rcount;
  bool       _switching;      // class picker is choosing a class to switch to
  uint8_t    _tsel;           // token chooser row
  // mini-game state
  MQPending  _game;
  uint8_t    _gstate;         // 0 intro, 1 running, 2 result
  unsigned long _gstart, _glast;
  uint32_t   _rng;
  int        _cursor;         // Signal Tuning: player's tuner position
  float      _target;         // Signal Tuning: where the signal is
  uint16_t   _samples, _inzone;
  uint8_t    _ping, _pings, _hits, _judged;   // Satellite Lock
  unsigned long _ping_start;
  uint8_t    _score;
  uint32_t   _extra;
  bool       _perfect;
  uint8_t    _bsel;           // backup menu row
  uint8_t    _bconf;          // Start over confirm: 0 off, 1 = No highlighted, 2 = Yes highlighted
  uint8_t    _gtype, _gsel;   // mini-game tab being played, mini-game menu row
  bool       _practice;       // the mini-game being played is practice: nothing paid, nothing used
  uint8_t    _ptype;          // which game the Practice row starts
  // Bandit Camp
  BanditCamp _camp, _work;     // the camp, and the solver's copy while scouting it
  uint8_t    _stats_page;
  int        _jsel, _jtop;      // Adventure Journal: selected row, top row
  bool       _jdetail;          // ... showing one entry in full
  uint8_t    _mtop;             // main menu: first row shown
  uint8_t    _bc_sel, _bc_tier, _bc_state, _bc_angle, _bc_power, _bc_try, _bc_shots;
  uint32_t   _bc_seed;
  unsigned long _bc_t;
  char       _bc_title[24];
  void campNew(uint8_t tier);
  void campPoll();
  int  campRender(DisplayDriver& d);
  bool campInput(char c);
  uint8_t    _shop_sel, _shop_item;   // merchant: row, charm being haggled
  uint32_t   _price;
  uint8_t    _lane;           // bandits: the player's lane
  uint8_t    _arrow_lane[12];
public:
  void openEncounter() { _mode = 17; _gstate = 0; }
private:
  uint8_t    _dream_type, _dream_q;   // Deja vu splash: what you dreamt of, which line
  bool       _enc_later = false;      // "Back: later" from a waiting encounter: show the menu this visit
  bool       _demo_wake = false;      // the wake-up screen is the end of a Deja vu demo
  uint8_t    _tr_top = 0;             // trophy list: first row shown
  void startDemo(uint8_t enc);        // Deja vu demo from Mini-games: an encounter to play, nothing at stake
  void demoWake();
  uint32_t   _dream_got;
  bool       wakeIfDreamt();          // show the splash if a dream just ended
  char       _pw[16];         // admin password being typed
  uint8_t    _pw_len;
  unsigned long _login_at;
  uint8_t    _tool_sel, _tr_sel, _tr_page;
  int32_t    _map_r0, _map_c0, _map_cr, _map_cc;
  bool       _map_have;
  uint8_t    _map_bits[(32 * 28 + 7) / 8];
  uint8_t    _map_weak[(32 * 28 + 7) / 8];   // squares where the signal was weak or nothing was heard
  int        _map_count;
  void loadMap();
  uint32_t   rnd();
  void startGame();
  void endGame();
  void startPractice(uint8_t type);
  int  lockX(unsigned long now) const;
  int  renderGame(DisplayDriver& d);
public:
  MeshQuestScreen(UITask* task, MeshQuest* mq) : _task(task), _mq(mq), _sel(0), _mode(0), _pick(0), _rsel(0), _rtop(0), _rcount(0), _switching(false), _tsel(0), _gstate(0), _rng(1), _bsel(0), _bconf(0), _gtype(0), _practice(false), _ptype(0), _jsel(0), _jtop(0), _jdetail(false), _mtop(0), _gsel(0), _tool_sel(0), _tr_sel(0), _tr_page(0), _map_have(false), _map_count(0) { }
  void poll() override;
  // the screen stays on while a game is played or the Scrying Orb is open
  bool keepAwake() const { return _mode == 4 || _mode == 20 || (_mode == 10 && _mq->toolOn(MQ_TOOL_FOX)); }
  void tryEscape();
  void sound(const char* melody);
  unsigned long _tick_at;
  void askWares();
  void drawCompassStrip(DisplayDriver& d, const char* title);
  void open() {
    if (_mode == 4 && _gstate == 1) endGame();   // a game cut off by a message ends with its score so far
    _sel = 0; _mode = 0; _enc_later = false;    // a waiting encounter greets you again
  }
  int render(DisplayDriver& display) override;
  bool handleInput(char c) override;
};

#endif // MESHQUEST
