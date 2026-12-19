#include "MeshQuest.h"
#include <stdarg.h>
#ifdef MESHQUEST

#include "UITask.h"
#include <helpers/CompanionNodePrefs.h>
#include <helpers/AdvertDataHelpers.h>
#include <helpers/sensors/LocationProvider.h>
#include <RTClib.h>
#include <math.h>
#include "MeshQuestText.h"

// ---- storage: the separate flash chip when there is one ---------------------
#if defined(NRF52_PLATFORM)
  #include <InternalFileSystem.h>
  #if defined(QSPIFLASH)
    #include <CustomLFS_QSPIFlash.h>
    #define MQ_FS  QSPIFlash
  #else
    #define MQ_FS  InternalFS
  #endif
  #define MQ_HAS_FS 1
  using namespace Adafruit_LittleFS_Namespace;
#endif

#define MQ_MAGIC        0x3153514DUL   // "MQS1"
#define MQ_VERSION      6
#define MQ_SAVE_FILE    "/mq_save"
#define MQ_NODES_FILE   "/mq_nodes"
#define MQ_GRID_FILE    "/mq_grid"
#define MQ_TMP_SUFFIX   ".new"
#define MQ_JOURNAL_FILE "/mq_jrnl"
#define MQ_COV_FILE     "/mq_cov"

static const uint32_t MIN_VALID_EPOCH = 1735689600UL;  // 2025-01-01
static const uint32_t RANK_AT[MQ_RANK_COUNT] = {
  0, MQ_RANK_SCOUT, MQ_RANK_ADEPT, MQ_RANK_VETERAN, MQ_RANK_CHAMPION, MQ_RANK_LEGEND
};

// =============================================================================
// Names and text
// =============================================================================
const char* MeshQuest::className(uint8_t cls) {
  static const char* names[MQ_CLASS_COUNT] = { "Ranger", "Rogue", "Mage", "Artificer", "Paladin", "Herald" };
  return cls < MQ_CLASS_COUNT ? names[cls] : "None";
}

const char* MeshQuest::classBonus(uint8_t cls) {
  static const char* bonus[MQ_CLASS_COUNT] = {
    "Explorer. +50% for new map squares (after 10 nodes).",
    "Opportunist. +50% for nodes found at night or on weak signals.",
    "Radio wizard. +50% for nodes heard directly from far away.",
    "Builder. Scores for nodes your own repeaters carry.",
    "Support. +50% on a new find when you welcome it and your message gets through.",
    "Messenger. +50% for delivered messages."
  };
  return cls < MQ_CLASS_COUNT ? bonus[cls] : "";
}

const char* MeshQuest::rankName(uint8_t rank) {
  static const char* names[MQ_RANK_COUNT] = { "Initiate", "Scout", "Adept", "Veteran", "Champion", "Legend" };
  return rank < MQ_RANK_COUNT ? names[rank] : "";
}

const char* MeshQuest::tokenName(uint8_t token) {
  static const char* names[MQ_TOKEN_KINDS] = { "Novice", "Journeyman", "Master", "Class" };
  return token < MQ_TOKEN_KINDS ? names[token] : "";
}

uint8_t MeshQuest::tokenKeepPct(uint8_t token) {
  static const uint8_t keep[MQ_TOKEN_KINDS] = { MQ_NOVICE_KEEP_PCT, MQ_JOURNEY_KEEP_PCT, 100, 100 };
  return token < MQ_TOKEN_KINDS ? keep[token] : 0;
}

const char* MeshQuest::trophyName(uint8_t i) {
  static const char* n[MQ_TROPHY_COUNT] = {
    "First Contact", "Perfect Lock", "Long Shot", "Trailblazer", "Road Warrior", "Builder", "Jack of All",
    "Sweet Dreams", "Lucid Dreamer", "Night Owl", "Night Crawler", "Untouchable", "Bandit Bane", "Slippery",
    "Silver Tongue", "Charm Collector", "Camp Crusher", "Fine Tuned", "Swift Raven", "Triple Crown",
    "Census Taker", "Cartographer", "Tinkerer", "Orb Seeker", "Regular", "Rising Star", "Token Bearer",
    "First Words", "Town Crier", "Signed and Sealed", "Quick Draw", "Pen Pal", "Room Regular", "Night Shift",
    "Clean Slate", "Social Butterfly", "Marathon", "Power Saver", "Safe Keeping", "Compass Rose", "Surveyor",
    "Devoted" };
  return i < MQ_TROPHY_COUNT ? n[i] : "";
}

const char* MeshQuest::trophyHow(uint8_t i) {
  static const char* h[MQ_TROPHY_COUNT] = {
    "Hear your first node.",
    "Get the full 2x in Satellite Lock.",
    "Hear a node from farther than most. Needs the room server.",
    "First player to find a node. Needs the room server.",
    "Log 500 miles of trail. Needs the trail tool.",
    "Someone finds your repeater. Needs the room server.",
    "Reach Adept in every class.",
    // the game
    "Wake up from your first dream.",
    "Wake up from 10 dreams.",
    "Face a real night encounter, not a dream.",
    "Find a new node between midnight and 4 am.",
    "Beat bandits without taking an arrow.",
    "Beat bandits 10 times.",
    "Escape bandits before the fight starts.",
    "Get the merchant's best price.",
    "Hold one of each charm at once.",
    "Conquer a Citadel in Bandit Camp.",
    "Score a perfect Signal Tuning.",
    "Score a perfect Raven Post.",
    "Score a perfect in all three mini-games.",
    "Find 50 different nodes.",
    "Discover 100 map squares.",
    "Prove your first repeater is yours.",
    "Log 50 Scrying Orb readings.",
    "Check in 7 days in a row.",
    "Reach Scout rank in any class.",
    "Earn your first class switch token.",
    // using the device
    "Send your first message from the keyboard.",
    "Post 10 times to Public or a channel.",
    "Get a delivery receipt on a direct message.",
    "Send 10 quick replies.",
    "Reply to 10 messages from the Inbox.",
    "Post to a room server 5 times.",
    "Send a message between midnight and 5 am.",
    "Use Delete all to clear your Inbox.",
    "Have 25 contacts saved.",
    "Keep the device running 7 days straight.",
    "Run a full day with the power saver on.",
    "Make a game backup over USB.",
    "Calibrate the compass.",
    "Log 50 squares with the coverage map on.",
    "Check in on 30 different days."
  };
  return i < MQ_TROPHY_COUNT ? h[i] : "";
}

const char* MeshQuest::featName(uint8_t cls) {
  static const char* n[MQ_CLASS_COUNT] = { "Cartographer's Seal", "Shadow Network", "Farsight",
                                           "Keystone", "Torchbearer", "Guild Founder" };
  return cls < MQ_CLASS_COUNT ? n[cls] : "";
}

const char* MeshQuest::featHow(uint8_t cls) {
  static const char* h[MQ_CLASS_COUNT] = {
    "Mark a 3-mile block, then cover 85 of its 100 squares.",
    "Find 6 new nodes at night, over at least 3 nights.",
    "Hear 3 nodes directly from over 15 miles away.",
    "Your repeater carries 5 nodes in 30 days and is heard 90% of days.",
    "Mentor 3 new players to Scout. Needs the room server.",
    "Run a busy room server. Needs the room server."
  };
  return cls < MQ_CLASS_COUNT ? h[cls] : "";
}

const char* MeshQuest::weaponName(uint8_t cls, uint8_t level) {
  static const char* first[MQ_CLASS_COUNT]  = { "Shortbow", "Dagger", "Wand", "Wrench", "Mace+shield", "Horn" };
  static const char* second[MQ_CLASS_COUNT] = { "Longbow", "Twin daggers", "Staff", "Hammer", "Sword+shield", "Banner" };
  if (cls >= MQ_CLASS_COUNT || level == 0) return "None";
  return level >= 3 ? second[cls] : first[cls];
}

// =============================================================================
// Setup, time and position
// =============================================================================
MeshQuest::MeshQuest() : _rtc(NULL), _sensors(NULL), _prefs(NULL), _self_key(NULL), _num_nodes(0),
    _dirty_save(false), _dirty_nodes(false), _save_at(0), _next_gps_poll(0), _repeater_heard_at(0),
    _cur_cell(0), _have_cell(false), _cell_done(false), _recent_next(0), _relay_tag_count(0), _rank_up(0), _cov_live(false), _cov_dirty(false), _trophies_seen(0), _react(0), _react_until(0), _rest(0), _rest_start(0), _home_seen(0), _token_up(0), _login_status(0), _repeater_added(0), _rng_state(0x1234567), _cell_since(0), _enc_popup(0), _fox_n(0), _fox_head(0), _other_rpt_n(0), _other_rpt_head(0), _clash_cb(NULL), _clash_ctx(NULL), _saver_prev_period(0), _saver_applied(false),
    _motion_active(false), _gps_asleep(false), _imu_ok(false), _imu_tried(false), _last_motion(0), _next_imu_read(0),
    _fast_on(false), _fast_mag(false), _mag_ok(false), _fast_seen(0), _next_fast(0), _jolt_n(0), _shook(false),
    _calibrating(false), _hx(1), _hy(0), _heading_ok(false), _heading_at(0) {
  _dream_wake = 0; _dream_quote = 0; _dream_reward = 0;
  _trophies2_seen = 0; _trophy_up = 0; _contacts_n = 0; _next_trophy_check = 0;
  _acc[0] = _acc[1] = _acc[2] = 0;
  memset(&_save, 0, sizeof(_save));
  memset(&_cov, 0, sizeof(_cov));
  memset(_recent_cells, 0, sizeof(_recent_cells));
  memset(_login_key, 0, sizeof(_login_key));
  _last_event[0] = 0;
}

void MeshQuest::begin(mesh::RTCClock* rtc, SensorManager* sensors, NodePrefs* prefs, const uint8_t* self_pub_key) {
  _rtc = rtc;
  _sensors = sensors;
  _prefs = prefs;
  _self_key = self_pub_key;
  load();
  applySaver();
}

bool MeshQuest::clockValid() const {
  return _rtc != NULL && _rtc->getCurrentTime() >= MIN_VALID_EPOCH;
}

uint32_t MeshQuest::localNow() const {
  float tz = _prefs ? _prefs->tz_offset : 0;
  return (uint32_t)((int64_t)_rtc->getCurrentTime() + (int64_t)(tz * 3600.0f));
}

uint32_t MeshQuest::toLocal(uint32_t t) const {
  float tz = _prefs ? _prefs->tz_offset : 0;
  return (uint32_t)((int64_t)t + (int64_t)(tz * 3600.0f));
}

uint16_t MeshQuest::today() const {
  return (uint16_t)(localNow() / 86400UL);
}

bool MeshQuest::isNight() const {
  uint8_t h = (localNow() % 86400UL) / 3600UL;
  return h >= MQ_NIGHT_START_HOUR || h < MQ_NIGHT_END_HOUR;
}

bool MeshQuest::getFix(int32_t& lat, int32_t& lon) const {
  if (_sensors == NULL) return false;
  LocationProvider* loc = _sensors->getLocationProvider();
  if (loc == NULL || !loc->isValid()) return false;
  lat = loc->getLatitude();
  lon = loc->getLongitude();
  return !(lat == 0 && lon == 0);
}

bool MeshQuest::repeaterFresh() const {
  return _repeater_heard_at != 0 && clockValid()
      && _rtc->getCurrentTime() - _repeater_heard_at <= MQ_REPEATER_FRESH_SECS;
}

static uint32_t cellFor(int32_t lat_e6, int32_t lon_e6);

// miles between two points given in millionths of a degree
static float milesBetween(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2) {
  const float DEG = 1e-6f * (float)M_PI / 180.0f;
  float mid = (lat1 + lat2) * 0.5f * DEG;
  float dx = (lon2 - lon1) * DEG * cosf(mid);
  float dy = (lat2 - lat1) * DEG;
  return sqrtf(dx * dx + dy * dy) * 3958.8f;
}

// =============================================================================
// Scoring
// =============================================================================
void MeshQuest::rollDay() {
  uint16_t d = today();
  if (_save.today_day != d) {
    _save.today_day = d;
    _save.today_intel = 0;
    _save.today_repeat = 0;
    _save.today_squares = 0;
  }
}

void MeshQuest::markDirty(bool nodes) {
  if (_save.trophies != _trophies_seen || _save.trophies2 != _trophies2_seen) noteTrophies();
  if (!_dirty_save && !_dirty_nodes) _save_at = millis() + MQ_SAVE_DELAY_MILLIS;
  _dirty_save = true;
  if (nodes) _dirty_nodes = true;
}

void MeshQuest::award(uint32_t pts, const char* what, uint8_t src) {
  if (_save.cls >= MQ_CLASS_COUNT || pts == 0) return;
  rollDay();
  if (src < MQ_SRC_COUNT) _save.src[src] += pts;
  uint8_t before = getRank();

  _save.classes[_save.cls].intel += pts;
  DateTime dt(localNow());
  uint16_t month = (uint16_t)(dt.year() * 12 + dt.month() - 1);
  if (_save.month_id != month) {
    _save.month_id = month;
    _save.month_intel = 0;
  }
  _save.month_intel += pts;
  _save.today_intel += pts;

  uint8_t after = getRank();
  if (after > before) { _rank_up = after + 1; journal(MQ_J_RANK, "Reached %s", rankName(after)); }
  grantTokens();

  snprintf(_last_event, sizeof(_last_event), "+%lu %s", (unsigned long)pts, what);
  react(MQ_POSE_CHEER, after > before ? 6000 : 3000);
  markDirty();
}

// Tokens come from ranks reached in each class: Novice at Scout, Journeyman at
// Veteran, and the Master token (kept for good) at Legend.
void MeshQuest::grantTokens() {
  if (_save.cls >= MQ_CLASS_COUNT) return;
  bool all_adept = true;
  for (int i = 0; i < MQ_CLASS_COUNT; i++) all_adept = all_adept && _save.classes[i].intel >= MQ_RANK_ADEPT;
  if (all_adept) _save.trophies |= MQ_TROPHY_JACK;
  MQClassSave& c = _save.classes[_save.cls];
  uint8_t r = getRank();
  if (r >= MQ_SCOUT && !(c.flags & MQ_CF_GOT_NOVICE)) {
    c.flags |= MQ_CF_GOT_NOVICE;
    if (_save.tokens[MQ_TOKEN_NOVICE] < 255) _save.tokens[MQ_TOKEN_NOVICE]++;
    _token_up = MQ_TOKEN_NOVICE + 1;
  }
  if (r >= MQ_VETERAN && !(c.flags & MQ_CF_GOT_JOURNEY)) {
    c.flags |= MQ_CF_GOT_JOURNEY;
    if (_save.tokens[MQ_TOKEN_JOURNEY] < 255) _save.tokens[MQ_TOKEN_JOURNEY]++;
    _token_up = MQ_TOKEN_JOURNEY + 1;
  }
  if (r >= MQ_LEGEND && !(c.flags & MQ_CF_GOT_MASTER)) {
    c.flags |= MQ_CF_GOT_MASTER;
    _save.tokens[MQ_TOKEN_MASTER] = 1;
    _token_up = MQ_TOKEN_MASTER + 1;
  }
}

static uint32_t withBonus(uint32_t pts, bool bonus) {
  return bonus ? pts + (pts * MQ_SPECIALTY_PCT) / 100 : pts;
}

void MeshQuest::onPacketHeard(const mesh::Packet* pkt, float snr, float rssi) {
  if (pkt == NULL) return;
  // remember repeaters and room servers from their adverts: pub key (32), timestamp (4),
  // signature (64), then the flags byte whose low nibble is the node type
  if (pkt->getPayloadType() == PAYLOAD_TYPE_ADVERT && pkt->payload_len > 100) {
    uint8_t t = pkt->payload[100] & 0x0F;
    if (t == ADV_TYPE_REPEATER || t == ADV_TYPE_ROOM) noteRepeaterKey(pkt->payload);
  }
  if (toolOn(MQ_TOOL_FOX)) foxCheck(pkt, snr, rssi);
  if (!_save.enabled || !clockValid()) return;
  covHeard(snr, rssi);                             // coverage log for the square you're in
  // a flood packet that has picked up hops reached us from a repeater
  if (!pkt->isRouteFlood() || pkt->getPathHashCount() == 0) return;

  _repeater_heard_at = _rtc->getCurrentTime();
  if (_save.cls >= MQ_CLASS_COUNT) return;
  checkRelay(pkt);

  uint16_t d = today();
  if (_save.checkin_day != d) {
    _save.streak = (_save.checkin_day && (uint16_t)(_save.checkin_day + 1) == d) ? _save.streak + 1 : 1;   // Regular
    _save.checkin_day = d;
    _save.checkins++;
    award(MQ_PTS_CHECKIN, "check-in", MQ_SRC_CHECKIN);
  }
}

void MeshQuest::onAdvert(const ContactInfo& contact, uint8_t path_len, float snr) {
  if (!_save.enabled || !clockValid() || _save.cls >= MQ_CLASS_COUNT) return;
  if (_self_key && memcmp(contact.id.pub_key, _self_key, 5) == 0) return;   // own node never scores

  uint8_t hops = path_len & 63;
  if (contact.type == ADV_TYPE_REPEATER && hops == 0) {
    _repeater_heard_at = _rtc->getCurrentTime();   // heard a repeater directly
  }
  if (isMyRepeater(contact.id.pub_key)) {          // the player's own repeaters never score
    if (_save.cls == MQ_ARTIFICER) keystoneHeard();
    return;
  }

  // Farsight: heard directly from far away (any day, not just new finds)
  if (_save.cls == MQ_MAGE && hops == 0 && (contact.gps_lat != 0 || contact.gps_lon != 0)) {
    int32_t flat, flon;
    if (getFix(flat, flon) && milesBetween(flat, flon, contact.gps_lat, contact.gps_lon) > MQ_FARSIGHT_MILES) {
      farsightAdd(contact.id.pub_key, cellFor(flat, flon));
    }
  }

  uint16_t d = today();
  MQNode* n = NULL;
  for (int i = 0; i < _num_nodes; i++) {
    if (memcmp(_nodes[i].key, contact.id.pub_key, 5) == 0) { n = &_nodes[i]; break; }
  }
  if (n == NULL) {
    if (_num_nodes < MQ_MAX_NODES) {
      n = &_nodes[_num_nodes++];
    } else {                     // table full: forget the node heard longest ago
      n = &_nodes[0];
      for (int i = 1; i < _num_nodes; i++) {
        if (_nodes[i].last_day < n->last_day) n = &_nodes[i];
      }
    }
    memcpy(n->key, contact.id.pub_key, 5);
    n->times = 0;
    n->last_day = 0;
  } else if (n->last_day == d) {
    return;                      // this node already scored today
  }

  uint32_t pts = n->times == 0 ? MQ_PTS_NODE_NEW : (n->times == 1 ? MQ_PTS_NODE_SECOND : MQ_PTS_NODE_LATER);
  if (n->times == 0) {
    _save.nodes_found++;
    _save.trophies |= MQ_TROPHY_FIRST_CONTACT;
    if ((localNow() % 86400UL) < 4 * 3600UL) giveTrophy(MQT_NIGHT_CRAWLER);
    if (_save.cls == MQ_PALADIN) {           // a newcomer the Paladin can welcome
      MQWelcome* w = &_save.welcome[0];
      for (int i = 0; i < MQ_MAX_WELCOMES; i++) {   // reuse a used slot, else the oldest
        if (_save.welcome[i].used || _save.welcome[i].at == 0) { w = &_save.welcome[i]; break; }
        if (_save.welcome[i].at < w->at) w = &_save.welcome[i];
      }
      memcpy(w->key, contact.id.pub_key, 6);
      w->pts = (uint8_t)pts;
      w->used = 0;
      w->at = _rtc->getCurrentTime();
    }
  }
  if (n->times < 255) n->times++;
  n->last_day = d;

  bool is_new = n->times == 1;
  bool bonus = false;
  if (_save.cls == MQ_ROGUE) {
    bool night = isNight();
    bonus = night || snr <= MQ_ROGUE_WEAK_SNR;
    if (is_new && bonus) _save.classes[MQ_ROGUE].flags |= MQ_CF_STARTER_WEAPON;   // Rogue's first sneaky find
    if (is_new && night) {                       // Shadow Network
      uint16_t night_id = (uint16_t)((localNow() - 12 * 3600UL) / 86400UL);
      bool seen = false;
      for (int i = 0; i < _save.shadow_nights_n; i++) if (_save.shadow_nights[i] == night_id) seen = true;
      if (!seen && _save.shadow_nights_n < 6) _save.shadow_nights[_save.shadow_nights_n++] = night_id;
      if (_save.shadow_count < 255) _save.shadow_count++;
      if (_save.shadow_count >= MQ_SHADOW_NODES && _save.shadow_nights_n >= MQ_SHADOW_NIGHTS) completeFeat(MQ_ROGUE);
    }
  } else if (_save.cls == MQ_MAGE && hops == 0 && (contact.gps_lat != 0 || contact.gps_lon != 0)) {
    int32_t lat, lon;
    if (getFix(lat, lon)) {
      bonus = milesBetween(lat, lon, contact.gps_lat, contact.gps_lon) >= MQ_MAGE_LONG_MILES;
    }
  }

  char what[24];
  snprintf(what, sizeof(what), "%s", contact.name[0] ? contact.name : "node");
  uint32_t paid = withBonus(pts, bonus);
  if (!is_new) {                                 // nodes you already know: capped each day
    rollDay();
    uint32_t room = _save.today_repeat < MQ_REPEAT_DAILY_CAP ? MQ_REPEAT_DAILY_CAP - _save.today_repeat : 0;
    if (paid > room) paid = room;
    _save.today_repeat += paid;
    if (paid == 0) { markDirty(true); return; }  // still counted as heard today, just no Intel
  }
  if (_save.charms[MQ_CHARM_FORTUNE]) { paid *= 2; _save.charms[MQ_CHARM_FORTUNE]--; }   // Amulet of Fortune
  if (is_new) {
    react(MQ_POSE_LOOK, 4000);                   // the avatar looks up at a new node
    journal(MQ_J_NODE, "Found %s", contact.name[0] ? contact.name : "a node");
    static const uint32_t MARKS[] = { 25, 50, 100, 250, 500, 1000 };
    for (uint32_t m : MARKS) if (_save.nodes_found == m) journal(MQ_J_MILESTONE, "Node #%lu!", (unsigned long)m);
  }
  award(paid, what, is_new ? MQ_SRC_NEW_NODE : MQ_SRC_REPEAT);
  // Signal Tuning: weaker and more distant nodes wobble harder
  uint8_t diff = snr >= 5.0f ? 0 : (snr >= 0.0f ? 1 : (snr >= -7.0f ? 2 : 3));
  if (hops >= 2 && diff < 3) diff++;
  addPending(MQ_GAME_TUNING, paid, diff, what);
  markDirty(true);
}

void MeshQuest::onMessageDelivered(const ContactInfo& contact) {
  if (!_save.enabled || !clockValid() || _save.cls >= MQ_CLASS_COUNT) return;
  uint16_t d = today();
  if (_save.msg_day != d) {
    _save.msg_day = d;
    _save.msg_count = 0;
  }
  // Paladin: a welcome message to a node found in the last day, confirmed by a
  // delivery receipt, pays the +50% class bonus on that find
  if (_save.cls == MQ_PALADIN) {
    uint32_t now = _rtc->getCurrentTime();
    for (int i = 0; i < MQ_MAX_WELCOMES; i++) {
      MQWelcome* w = &_save.welcome[i];
      if (w->at == 0 || w->used || memcmp(w->key, contact.id.pub_key, 6) != 0) continue;
      w->used = 1;
      if (now - w->at <= MQ_WELCOME_WINDOW_SECS) {
        _save.welcomes_scored++;
        _save.classes[MQ_PALADIN].flags |= MQ_CF_STARTER_WEAPON;   // Paladin's first welcome
        award((uint32_t)w->pts * MQ_SPECIALTY_PCT / 100, "welcome", MQ_SRC_WELCOME);
      }
      break;
    }
  }

  if (_save.msg_count >= MQ_MSG_DAILY_CAP) return;
  _save.msg_count++;
  _save.msgs_scored++;

  uint8_t hops = contact.out_path_len == OUT_PATH_UNKNOWN ? 0 : (contact.out_path_len & 63);
  uint32_t pts = MQ_PTS_MSG_BASE + MQ_PTS_MSG_PER_HOP * hops;
  if (_save.cls == MQ_HERALD) {
    _save.classes[MQ_HERALD].flags |= MQ_CF_STARTER_WEAPON;    // Herald's first class action
  }
  uint32_t paid = withBonus(pts, _save.cls == MQ_HERALD);
  award(paid, "msg sent", MQ_SRC_MSGS);
  char name[12];
  snprintf(name, sizeof(name), "%s", contact.name[0] ? contact.name : "message");
  addPending(MQ_GAME_RAVEN, paid, hops, name);     // Raven Post: one tower per hop
}

// ---- the player's own repeaters ---------------------------------------------
void MeshQuest::noteRepeaterKey(const uint8_t* key) {
  if (isMyRepeater(key)) return;
  for (int i = 0; i < _other_rpt_n; i++) if (memcmp(_other_rpt[i], key, 6) == 0) return;
  memcpy(_other_rpt[_other_rpt_head], key, 6);
  _other_rpt_head = (_other_rpt_head + 1) % MQ_OTHER_RPTS;
  if (_other_rpt_n < MQ_OTHER_RPTS) _other_rpt_n++;
}

bool MeshQuest::hashClashes(const uint8_t* mine, uint8_t sz) const {
  if (sz == 0 || sz > 6) return false;
  for (int i = 0; i < _other_rpt_n; i++)
    if (memcmp(_other_rpt[i], mine, sz) == 0 && memcmp(_other_rpt[i], mine, 6) != 0) return true;
  if (_clash_cb && _clash_cb(_clash_ctx, mine, mine, sz)) return true;
  return false;
}

int MeshQuest::myRepeaterIdx(const uint8_t* key) const {
  for (int i = 0; i < _save.my_rpt_count && i < MQ_MAX_MY_REPEATERS; i++) {
    if (memcmp(_save.my_rpt[i], key, 6) == 0) return i;
  }
  return -1;
}

int MeshQuest::toggleMyRepeater(const uint8_t* key) {
  int i = myRepeaterIdx(key);
  if (i >= 0) {                                    // remove it
    for (int j = i; j + 1 < _save.my_rpt_count; j++) memcpy(_save.my_rpt[j], _save.my_rpt[j + 1], 6);
    _save.my_rpt_count--;
    _dirty_save = true;
    saveNow();
    return 0;
  }
  if (_save.my_rpt_count >= MQ_MAX_MY_REPEATERS) return -1;
  memcpy(_save.my_rpt[_save.my_rpt_count++], key, 6);
  _dirty_save = true;
  saveNow();
  return 1;
}

void MeshQuest::onLoginResult(const ContactInfo& contact, bool ok, bool is_admin) {
  bool expected = memcmp(contact.id.pub_key, _login_key, 6) == 0;
  uint8_t status = !ok ? 3 : (!is_admin ? 2 : 1);
  if (status == 1 && contact.type == ADV_TYPE_REPEATER && !isMyRepeater(contact.id.pub_key)) {
    if (_save.my_rpt_count >= MQ_MAX_MY_REPEATERS) status = 4;
    else {
      memcpy(_save.my_rpt[_save.my_rpt_count++], contact.id.pub_key, 6);
      _dirty_save = true;
      saveNow();
      _repeater_added = 1;
      snprintf(_last_event, sizeof(_last_event), "Yours: %s", contact.name);
      journal(MQ_J_REPEATER, "Claimed %s", contact.name);
    }
  }
  if (expected) { _login_status = status; memset(_login_key, 0, sizeof(_login_key)); }
}

// Artificer bonus: a flood packet records a short hash of every repeater it
// passed through. When one of those is the player's own repeater, credit the
// node that sent the packet (once per node per day, up to a daily cap).
void MeshQuest::checkRelay(const mesh::Packet* pkt) {
  if (_save.cls != MQ_ARTIFICER || _save.my_rpt_count == 0) return;

  uint8_t sz = pkt->getPathHashSize(), hops = pkt->getPathHashCount();
  bool via_mine = false;
  for (int h = 0; h < hops && !via_mine; h++) {
    const uint8_t* hash = &pkt->path[h * sz];
    for (int r = 0; r < _save.my_rpt_count; r++) {
      // a hash another repeater shares could be either one: do not credit it
      if (memcmp(hash, _save.my_rpt[r], sz) == 0 && !hashClashes(_save.my_rpt[r], sz)) { via_mine = true; break; }
    }
  }
  if (!via_mine) return;
  keystoneHeard();

  // who sent it: adverts carry the sender's public key; direct messages, requests,
  // responses and path packets carry a one-byte source hash after the destination hash
  uint32_t tag;
  uint8_t type = pkt->getPayloadType();
  if (type == PAYLOAD_TYPE_ADVERT && pkt->payload_len >= 4) {
    if (_self_key && memcmp(pkt->payload, _self_key, 4) == 0) return;   // our own advert
    if (isMyRepeater(pkt->payload)) return;                             // the repeater itself
    memcpy(&tag, pkt->payload, 4);
    if (tag == 0) tag = 1;                                              // 0 means empty
  } else if ((type == PAYLOAD_TYPE_TXT_MSG || type == PAYLOAD_TYPE_REQ || type == PAYLOAD_TYPE_RESPONSE
              || type == PAYLOAD_TYPE_PATH) && pkt->payload_len >= 2) {
    if (_self_key && pkt->payload[1] == _self_key[0]) return;           // sent by us
    tag = 0xFF000000UL | ((uint32_t)type << 8) | pkt->payload[1];
  } else {
    return;   // group messages and other types do not say who sent them
  }

  uint16_t d = today();
  if (_save.relay_day != d) {
    _save.relay_day = d;
    _save.relay_count = 0;
    _relay_tag_count = 0;
  }
  if (_save.relay_count >= MQ_RELAY_DAILY_CAP) return;
  for (int i = 0; i < _relay_tag_count; i++) if (_relay_tags[i] == tag) return;
  if (_relay_tag_count < MQ_RELAY_DAILY_CAP) _relay_tags[_relay_tag_count++] = tag;

  // Keystone: different nodes carried by your repeater within 30 days
  if (_save.ks_start != 0) {
    bool known = false;
    for (int i = 0; i < _save.ks_n; i++) if (_save.ks_tags[i] == tag) known = true;
    if (!known && _save.ks_n < MQ_KEYSTONE_NODES) _save.ks_tags[_save.ks_n++] = tag;
    uint32_t days = today() - (uint16_t)((_save.ks_start + (int32_t)((_prefs ? _prefs->tz_offset : 0) * 3600)) / 86400UL) + 1;
    if (_save.ks_n >= MQ_KEYSTONE_NODES && days >= MQ_KEYSTONE_MIN_DAYS
        && (uint32_t)_save.ks_days * 100 >= (uint32_t)MQ_KEYSTONE_UPTIME_PCT * days) completeFeat(MQ_ARTIFICER);
  }

  _save.relay_count++;
  _save.relays_scored++;
  _save.classes[MQ_ARTIFICER].flags |= MQ_CF_STARTER_WEAPON;    // Artificer's first class action
  award(MQ_PTS_RELAY_NODE, "relayed", MQ_SRC_RELAY);
}

// ---- grid squares -----------------------------------------------------------
static uint32_t cellFor(int32_t lat_e6, int32_t lon_e6) {
  const float MILES_PER_DEG_LAT = 69.05f;
  float lat = lat_e6 / 1e6f, lon = lon_e6 / 1e6f;
  int32_t row = (int32_t)floorf(lat * MILES_PER_DEG_LAT / MQ_GRID_MILES);
  float row_lat = (row + 0.5f) * MQ_GRID_MILES / MILES_PER_DEG_LAT;    // same width for a whole row
  float miles_per_deg_lon = 69.17f * cosf(row_lat * (float)M_PI / 180.0f);
  if (miles_per_deg_lon < 0.5f) miles_per_deg_lon = 0.5f;
  int32_t col = (int32_t)floorf(lon * miles_per_deg_lon / MQ_GRID_MILES);
  return ((uint32_t)(uint16_t)row << 16) | (uint16_t)col;
}

bool MeshQuest::cellKnown(uint32_t cell) {
  for (int i = 0; i < 16; i++) if (_recent_cells[i] == cell && cell != 0) return true;
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_GRID_FILE, FILE_O_READ);
  if (!f) return false;
  uint32_t buf[64];
  bool found = false;
  int n;
  while (!found && (n = f.read((uint8_t*)buf, sizeof(buf))) >= 4) {
    for (int i = 0; i < n / 4; i++) {
      if (buf[i] == cell) { found = true; break; }
    }
  }
  f.close();
  if (found) {
    _recent_cells[_recent_next] = cell;
    _recent_next = (_recent_next + 1) % 16;
  }
  return found;
#else
  return false;
#endif
}

void MeshQuest::rememberCell(uint32_t cell) {
  _recent_cells[_recent_next] = cell;
  _recent_next = (_recent_next + 1) % 16;
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_GRID_FILE, FILE_O_WRITE);   // opens at the end of the file
  if (f) {
    f.write((const uint8_t*)&cell, 4);
    f.close();
  }
#endif
}

void MeshQuest::checkSquare() {
  if (!_save.enabled || !clockValid() || _save.cls >= MQ_CLASS_COUNT) return;
  int32_t lat, lon;
  if (!getFix(lat, lon)) return;

  uint32_t cell = cellFor(lat, lon);
  covEnter(cell);
  if (!_have_cell || cell != _cur_cell) {
    _have_cell = true;
    _cur_cell = cell;
    _cell_done = false;
    _cell_since = millis();
  }
  if (_cell_done) return;
  if (!repeaterFresh()) return;          // squares only count while a real repeater is heard
  _cell_done = true;
  if (cellKnown(cell)) return;           // revisits score nothing

  rememberCell(cell);
  _save.squares_found++;
  journalSquare();
  if (_save.cls == MQ_RANGER && _save.seal_set) {          // Cartographer's Seal
    int32_t r = (int16_t)(cell >> 16), c = (int16_t)(cell & 0xFFFF);
    if (r >= _save.seal_r0 && r < _save.seal_r0 + MQ_SEAL_SIZE && c >= _save.seal_c0 && c < _save.seal_c0 + MQ_SEAL_SIZE) {
      if (_save.seal_count < 255) _save.seal_count++;
      if (_save.seal_count >= MQ_SEAL_NEEDED) completeFeat(MQ_RANGER);
    }
  }
  if (_save.cls == MQ_RANGER) {
    _save.classes[MQ_RANGER].flags |= MQ_CF_STARTER_WEAPON;    // Ranger's first GPS checkpoint
  }
  rollDay();
  if (_save.today_squares >= MQ_SQUARE_DAILY_CAP) {     // the map still clears, but no more Intel today
    snprintf(_last_event, sizeof(_last_event), "Square (daily max)");
    markDirty();
    return;
  }
  _save.today_squares++;
  bool ranger_bonus = (_save.cls == MQ_RANGER) && (_save.nodes_found >= MQ_RANGER_MIN_NODES);
  uint32_t paid = withBonus(MQ_PTS_SQUARE, ranger_bonus);
  if (_save.charms[MQ_CHARM_FORTUNE]) { paid *= 2; _save.charms[MQ_CHARM_FORTUNE]--; }   // Amulet of Fortune
  award(paid, "new square", MQ_SRC_SQUARE);
  // Satellite Lock comes once every few new squares and covers all of them
  _save.lock_pts = (uint16_t)(_save.lock_pts + paid > 65535 ? 65535 : _save.lock_pts + paid);
  if (++_save.lock_n >= MQ_LOCK_SQUARES) {
    LocationProvider* loc = _sensors->getLocationProvider();
    long sats = loc ? loc->satellitesCount() : 0;
    char name[12];
    snprintf(name, sizeof(name), "%d squares", _save.lock_n);
    addPending(MQ_GAME_LOCK, _save.lock_pts, (uint8_t)(sats < 0 ? 0 : (sats > 40 ? 40 : sats)), name);
    _save.lock_n = 0;
    _save.lock_pts = 0;
  }
}

void MeshQuest::loop() {
  motionLoop();
  if (_fast_on && millis() - _fast_seen > 1500) fastStop();   // the motion screen was left
  if (!_save.enabled) return;
  encounterLoop();
  if (_save.cls < MQ_CLASS_COUNT && (long)(millis() - _next_trophy_check) >= 0) {
    _next_trophy_check = millis() + 5000;
    checkTrophies();
  }
  if (clockValid()) {                     // finds not played within a day keep their 1x
    uint32_t now = _rtc->getCurrentTime();
    for (int i = 0; i < MQ_MAX_PENDING; i++) {
      if (_save.pending[i].game && now - _save.pending[i].at > MQ_GAME_WINDOW_SECS) {
        _save.pending[i].game = 0;
        markDirty();
      }
    }
  }
  if (millis() >= _next_gps_poll) {
    _next_gps_poll = millis() + MQ_GPS_POLL_MILLIS;
    checkSquare();
  }
  if ((_dirty_save || _dirty_nodes) && (long)(millis() - _save_at) >= 0) {
    saveNow();
  }
}

// =============================================================================
// Mini-games: every discovery pays 1x at once and waits up to a day for its
// mini-game, which can raise it to 2x. Starting a game uses the find up.
// =============================================================================
void MeshQuest::addPending(uint8_t game, uint32_t pts, uint8_t diff, const char* name) {
  if (!gameOn(game)) return;                        // switched off: the find just keeps its 1x
  MQPending* slot = &_save.pending[0];
  for (int i = 0; i < MQ_MAX_PENDING; i++) {        // an empty slot, else drop the oldest
    if (_save.pending[i].game == 0) { slot = &_save.pending[i]; break; }
    if (_save.pending[i].at < slot->at) slot = &_save.pending[i];
  }
  slot->game = game;
  slot->diff = diff;
  slot->pts = pts > 65535 ? 65535 : (uint16_t)pts;
  slot->at = _rtc->getCurrentTime();
  strncpy(slot->name, name ? name : "", sizeof(slot->name) - 1);
  slot->name[sizeof(slot->name) - 1] = 0;
  markDirty();
}

static bool pendingMatches(const MQPending& p, uint8_t game) { return p.game && (game == 0 || p.game == game); }

int MeshQuest::pendingCount(uint8_t game) const {
  int n = 0;
  for (int i = 0; i < MQ_MAX_PENDING; i++) if (pendingMatches(_save.pending[i], game)) n++;
  return n;
}

static int oldestPending(const MQPending* list, uint8_t game) {
  int best = -1;
  for (int i = 0; i < MQ_MAX_PENDING; i++) {
    if (pendingMatches(list[i], game) && (best < 0 || list[i].at < list[best].at)) best = i;
  }
  return best;
}

bool MeshQuest::peekPending(MQPending& out, uint8_t game) const {
  int best = oldestPending(_save.pending, game);
  if (best < 0) return false;
  out = _save.pending[best];
  return true;
}

bool MeshQuest::takePending(MQPending& out, uint8_t game) {
  int best = oldestPending(_save.pending, game);
  if (best < 0) return false;
  out = _save.pending[best];
  _save.pending[best].game = 0;
  _save.games_played++;
  if (out.game == MQ_GAME_TUNING && _save.cls == MQ_MAGE) {
    _save.classes[MQ_MAGE].flags |= MQ_CF_STARTER_WEAPON;    // Mage's first tuning game
  }
  _dirty_save = true;
  saveNow();                     // a started game counts even if it is interrupted
  return true;
}

bool MeshQuest::skipPending(uint8_t game) {
  int best = oldestPending(_save.pending, game);
  if (best < 0) return false;
  _save.pending[best].game = 0;
  markDirty();
  return true;
}

void MeshQuest::setGameOn(uint8_t game, bool on) {
  if (on) _save.games_off &= ~(1 << game);
  else {
    _save.games_off |= (1 << game);
    for (int i = 0; i < MQ_MAX_PENDING; i++) if (_save.pending[i].game == game) _save.pending[i].game = 0;   // keep their 1x
    if (game == MQ_GAME_LOCK) { _save.lock_n = 0; _save.lock_pts = 0; }
  }
  _dirty_save = true;
  saveNow();
}

uint32_t MeshQuest::finishGame(const MQPending& p, uint8_t score_pct, bool perfect) {
  if (perfect) score_pct = 100;
  uint32_t extra = ((uint32_t)p.pts * (multiplierX10(score_pct) - 10)) / 10;
  if (p.game == MQ_GAME_TUNING && _save.cls == MQ_MAGE) extra = withBonus(extra, true);   // Mage specialty
  if (p.game == MQ_GAME_RAVEN && _save.cls == MQ_HERALD) extra = withBonus(extra, true);  // Herald specialty
  if (p.game == MQ_GAME_LOCK && perfect) _save.trophies |= MQ_TROPHY_PERFECT_LOCK;
  if (p.game == MQ_GAME_TUNING && perfect) giveTrophy(MQT_FINE_TUNED);
  if (p.game == MQ_GAME_RAVEN && perfect) giveTrophy(MQT_SWIFT_RAVEN);
  if (extra > 0) award(extra, p.game == MQ_GAME_TUNING ? "tuning" : (p.game == MQ_GAME_LOCK ? "sat lock" : "raven post"), MQ_SRC_GAMES);
  else markDirty();
  return extra;
}

// =============================================================================
// Class switching with tokens: each class keeps its own Intel and gear; the
// class you switch to starts from at least the token's share of your current Intel.
// =============================================================================
uint32_t MeshQuest::masterReadyIn() const {
  if (_save.master_used_at == 0 || !clockValid()) return 0;
  uint32_t since = _rtc->getCurrentTime() - _save.master_used_at;
  return since >= MQ_MASTER_COOLDOWN_SECS ? 0 : MQ_MASTER_COOLDOWN_SECS - since;
}

uint32_t MeshQuest::classTokenLeft() const {
  if (!clockValid() || _save.free_switch_until == 0) return 0;
  uint32_t now = _rtc->getCurrentTime();
  return now < _save.free_switch_until ? _save.free_switch_until - now : 0;
}

bool MeshQuest::tokenUsable(uint8_t token) const {
  if (token == MQ_TOKEN_CLASS) return classTokenLeft() > 0;
  if (token >= MQ_TOKEN_COUNT || _save.tokens[token] == 0) return false;
  if (token == MQ_TOKEN_MASTER) return clockValid() && masterReadyIn() == 0;
  return true;
}

bool MeshQuest::switchClass(uint8_t cls, uint8_t token) {
  if (cls >= MQ_CLASS_COUNT || _save.cls >= MQ_CLASS_COUNT || cls == _save.cls || !tokenUsable(token)) return false;
  uint32_t carry = (uint64_t)_save.classes[_save.cls].intel * tokenKeepPct(token) / 100;
  if (_save.classes[cls].intel < carry) _save.classes[cls].intel = carry;
  if (token == MQ_TOKEN_MASTER) _save.master_used_at = _rtc->getCurrentTime();
  else if (token != MQ_TOKEN_CLASS) _save.tokens[token]--;
  _save.cls = cls;
  snprintf(_last_event, sizeof(_last_event), "Now a %s", className(cls));
  journal(MQ_J_CLASS, "Switched to %s", className(cls));
  _dirty_save = true;
  saveNow();
  return true;
}

// =============================================================================
// Class token feats: completing your class's feat gives 30 days of free class
// switching. Doing the feat again renews it.
// =============================================================================
void MeshQuest::completeFeat(uint8_t cls) {
  if (!clockValid()) return;
  uint32_t now = _rtc->getCurrentTime();
  uint32_t base = _save.free_switch_until > now ? _save.free_switch_until : now;
  _save.free_switch_until = (base - now > MQ_CLASS_TOKEN_SECS) ? base : now + MQ_CLASS_TOKEN_SECS;
  if (_save.feats_done[cls] < 255) _save.feats_done[cls]++;
  switch (cls) {                         // start the feat over so it can be repeated
    case MQ_RANGER: {                    // remember the block so it can't be sealed twice
      int i = _save.sealed_n < 8 ? _save.sealed_n++ : 7;
      if (_save.sealed_n == 8 && i == 7) memmove(_save.sealed[0], _save.sealed[1], sizeof(_save.sealed[0]) * 7);
      _save.sealed[i][0] = _save.seal_r0; _save.sealed[i][1] = _save.seal_c0;
      _save.seal_set = 0; _save.seal_count = 0;
      break;
    }
    case MQ_ROGUE:     _save.shadow_count = 0; _save.shadow_nights_n = 0; break;
    case MQ_MAGE:      _save.far_n = 0; break;
    case MQ_ARTIFICER: _save.ks_start = 0; _save.ks_n = 0; _save.ks_days = 0; _save.ks_last_day = 0; break;
  }
  _token_up = MQ_TOKEN_CLASS + 1;
  snprintf(_last_event, sizeof(_last_event), "Feat: %s!", featName(cls));
  journal(MQ_J_FEAT, "Feat: %s", featName(cls));
  markDirty();
}

// Keystone: count the days your own repeater is heard, inside a 30-day window
void MeshQuest::keystoneHeard() {
  if (_save.cls != MQ_ARTIFICER || !clockValid()) return;
  uint32_t now = _rtc->getCurrentTime();
  if (_save.ks_start == 0 || now - _save.ks_start > MQ_KEYSTONE_WINDOW) {
    _save.ks_start = now; _save.ks_n = 0; _save.ks_days = 0; _save.ks_last_day = 0;
  }
  uint16_t d = today();
  if (_save.ks_last_day != d) {
    _save.ks_last_day = d;
    if (_save.ks_days < 255) _save.ks_days++;
    markDirty();
  }
}

// Farsight: 3 different far nodes heard directly; if all from one square, two must be 12 hours apart
void MeshQuest::farsightAdd(const uint8_t* key, uint32_t cell) {
  uint32_t now = _rtc->getCurrentTime();
  for (int i = 0; i < _save.far_n; i++) if (memcmp(_save.far[i].key, key, 4) == 0) return;
  int slot = _save.far_n;
  if (slot >= 3) {                                       // replace the oldest
    slot = 0;
    for (int i = 1; i < 3; i++) if (_save.far[i].at < _save.far[slot].at) slot = i;
  } else {
    _save.far_n++;
  }
  memcpy(_save.far[slot].key, key, 4);
  _save.far[slot].cell = cell;
  _save.far[slot].at = now;
  markDirty();
  if (_save.far_n < 3) return;
  bool same = _save.far[0].cell == _save.far[1].cell && _save.far[1].cell == _save.far[2].cell;
  bool spread = false;
  for (int i = 0; i < 3; i++)
    for (int j = i + 1; j < 3; j++) {
      uint32_t a = _save.far[i].at, b = _save.far[j].at;
      if ((a > b ? a - b : b - a) >= MQ_FARSIGHT_GAP_SECS) spread = true;
    }
  if (!same || spread) completeFeat(MQ_MAGE);
}

int MeshQuest::markSeal() {
  int32_t row, col;
  if (!currentCell(row, col)) return 0;
  int16_t r0 = (int16_t)(row - MQ_SEAL_SIZE / 2), c0 = (int16_t)(col - MQ_SEAL_SIZE / 2);
  for (int i = 0; i < _save.sealed_n; i++) {
    if (abs(r0 - _save.sealed[i][0]) < MQ_SEAL_SIZE && abs(c0 - _save.sealed[i][1]) < MQ_SEAL_SIZE) return -1;
  }
  _save.seal_r0 = r0;
  _save.seal_c0 = c0;
  _save.seal_set = 1;
  uint8_t bits[(MQ_SEAL_SIZE * MQ_SEAL_SIZE + 7) / 8];
  int n = loadMapView(_save.seal_r0, _save.seal_c0, MQ_SEAL_SIZE, MQ_SEAL_SIZE, bits);
  _save.seal_count = n > 255 ? 255 : n;                  // squares already covered count too
  _dirty_save = true;
  saveNow();
  if (_save.cls == MQ_RANGER && _save.seal_count >= MQ_SEAL_NEEDED) completeFeat(MQ_RANGER);
  return 1;
}

void MeshQuest::featProgress(char* buf, int len) const {
  switch (_save.cls) {
    case MQ_RANGER:
      if (!_save.seal_set) snprintf(buf, len, "No block marked yet");
      else snprintf(buf, len, "Covered %u of %u", _save.seal_count, MQ_SEAL_NEEDED);
      break;
    case MQ_ROGUE:
      snprintf(buf, len, "%u/%u nodes, %u/%u nights", _save.shadow_count > MQ_SHADOW_NODES ? MQ_SHADOW_NODES : _save.shadow_count,
               MQ_SHADOW_NODES, _save.shadow_nights_n, MQ_SHADOW_NIGHTS);
      break;
    case MQ_MAGE:
      snprintf(buf, len, "%u of 3 far nodes", _save.far_n);
      break;
    case MQ_ARTIFICER:
      if (_save.ks_start == 0) snprintf(buf, len, "Mark your repeater");
      else snprintf(buf, len, "%u/%u nodes, heard %ud", _save.ks_n, MQ_KEYSTONE_NODES, _save.ks_days);
      break;
    default:
      snprintf(buf, len, "Not built yet");
  }
}

// =============================================================================
// Field tools: coverage map, fox hunt, power saver
// =============================================================================
void MeshQuest::setTool(uint8_t tool, bool on) {
  if (on) _save.tools |= tool; else _save.tools &= ~tool;
  if (tool == MQ_TOOL_SAVER && on) _save.tools &= ~MQ_TOOL_FOX;   // power saver turns the fox hunt off
  if (!(_save.tools & MQ_TOOL_FOX)) clearFox();
  _dirty_save = true;
  saveNow();
  applySaver();
}

// Power saver: the GPS wakes for a fix every 10 minutes instead of running all the time
void MeshQuest::applySaver() {
  LocationProvider* loc = _sensors ? _sensors->getLocationProvider() : NULL;
  if (loc == NULL) return;
  bool want = toolOn(MQ_TOOL_SAVER);
  if (want && !_saver_applied) {
    _saver_prev_period = loc->getGpsPeriod();
    if (_saver_prev_period < MQ_SAVER_GPS_SECS) loc->setGpsPeriod(MQ_SAVER_GPS_SECS);
    _saver_applied = true;
  } else if (!want && _saver_applied) {
    loc->setGpsPeriod(_saver_prev_period);
    _saver_applied = false;
  }
}

void MeshQuest::setPowerMode(uint8_t mode) {
  _save.tools &= ~(MQ_TOOL_SAVER | MQ_TOOL_MOTION);
  if (mode == 1) _save.tools = (_save.tools | MQ_TOOL_SAVER) & ~MQ_TOOL_FOX;   // timed saver turns the fox hunt off
  if (mode == 2) _save.tools |= MQ_TOOL_MOTION;
  if (!(_save.tools & MQ_TOOL_FOX)) clearFox();
  _dirty_save = true;
  saveNow();
  applySaver();
  motionLoop();
}

// =============================================================================
// Random encounters: about every other day, once you have stopped somewhere
// you can hear the mesh, a Wandering Merchant or a band of Bandits shows up.
// =============================================================================
const char* MeshQuest::charmName(uint8_t c) {
  static const char* n[MQ_CHARM_COUNT] = { "Amulet of Fortune", "Elixir of Luck", "Ward of Shadows" };
  return c < MQ_CHARM_COUNT ? n[c] : "";
}

const char* MeshQuest::charmHow(uint8_t c) {
  static const char* h[MQ_CHARM_COUNT] = { "Double Intel on your next 3 finds.", "Your next mini-game forgives one miss.",
                                           "Stops the next bandit theft." };
  return c < MQ_CHARM_COUNT ? h[c] : "";
}

uint32_t MeshQuest::rnd(uint32_t n) {
  _rng_state ^= _rng_state << 13; _rng_state ^= _rng_state >> 17; _rng_state ^= _rng_state << 5;
  return n ? _rng_state % n : 0;
}

bool MeshQuest::isStopped() {
  unsigned long now = millis();
  if (_motion_active && _imu_ok) return now - _last_motion >= MQ_ENC_STILL_SECS * 1000UL;   // the motion sensor knows best
  int32_t lat, lon;
  if (!getFix(lat, lon)) return true;                       // no GPS: assume you are not driving
  return _have_cell && now - _cell_since >= MQ_ENC_STILL_SECS * 1000UL;
}

uint32_t MeshQuest::encounterLeft() const {
  if (_save.enc_state != 2 || !clockValid()) return 0;
  uint32_t gone = _rtc->getCurrentTime() - _save.enc_start;
  return gone >= MQ_ENC_SECS ? 0 : MQ_ENC_SECS - gone;
}

void MeshQuest::startEncounterForTest(uint8_t type) {
  _save.enc_type = type;
  _save.enc_state = 2;
  _save.enc_start = _rtc->getCurrentTime();
  _save.enc_stock[0] = rnd(MQ_CHARM_COUNT);
  _save.enc_stock[1] = rnd(2) ? (_save.enc_stock[0] + 1 + rnd(MQ_CHARM_COUNT - 1)) % MQ_CHARM_COUNT : 0xFF;
  _save.enc_flags = 0;
  _enc_popup = 1;
  markDirty();
}

void MeshQuest::encounterLoop() {
  if (!clockValid() || _save.cls >= MQ_CLASS_COUNT) return;
  uint32_t now = _rtc->getCurrentTime();
  uint16_t d = today();
  uint32_t tod = localNow() % 86400UL;
  bool waiting = _save.enc_state == 2;                      // an encounter waits until you deal with it
  // roll the dice once a day, at 9 in the morning (the night belongs to Deja vu),
  // but not while an encounter is still waiting for you
  if (_save.enc_day != d && !waiting && tod >= MQ_ENC_FROM_HOUR * 3600UL) {
    _rng_state ^= now * 2654435761UL ^ (_self_key ? (_self_key[0] << 8 | _self_key[1]) : 0);
    if (_rng_state == 0) _rng_state = 1;
    _save.enc_day = d;
    _save.enc_state = rnd(100) < MQ_ENC_CHANCE_PCT ? 1 : 0;
    _save.enc_type = rnd(2) ? MQ_ENC_BANDITS : MQ_ENC_MERCHANT;
    _save.enc_after = MQ_ENC_FROM_HOUR * 3600UL + rnd((MQ_ENC_TO_HOUR - MQ_ENC_FROM_HOUR) * 3600UL);
    markDirty();
  }
  // by day (9 am to 9 pm) it simply arrives at its time and waits for you
  bool day_window = tod >= MQ_ENC_FROM_HOUR * 3600UL && tod < MQ_ENC_TO_HOUR * 3600UL;
  if (_save.enc_state == 1 && tod >= _save.enc_after && day_window) startEncounterForTest(_save.enc_type);

  // Deja vu: from 9 at night to 9 in the morning, a third as often, and most turn out to be dreams
  bool night = tod >= MQ_DREAM_FROM_HOUR * 3600UL || tod < MQ_DREAM_TO_HOUR * 3600UL;
  if (!dejaVuOn() || !night) return;
  uint16_t nid = (uint16_t)((localNow() - MQ_DREAM_TO_HOUR * 3600UL) / 86400UL);   // the evening it started
  if (_save.night_id != nid) {                              // roll tonight's dice once
    _save.night_id = nid;
    _save.night_state = rnd(100) < MQ_DREAM_CHANCE_PCT ? 1 : 0;
    _save.night_type = rnd(2) ? MQ_ENC_BANDITS : MQ_ENC_MERCHANT;
    _save.night_after = rnd((24 - MQ_DREAM_FROM_HOUR + MQ_DREAM_TO_HOUR) * 3600UL);
    markDirty();
  }
  if (_save.night_state != 1 || _save.enc_state == 2) return;
  uint32_t since = (tod + 86400UL - MQ_DREAM_FROM_HOUR * 3600UL) % 86400UL;   // seconds since 9 pm
  if (since >= _save.night_after) {
    _save.night_state = 2;
    if (_save.enc_state == 1) _save.enc_state = 0;           // a day encounter that never came; its window has closed
    startEncounterForTest(_save.night_type);
    _save.enc_flags |= MQ_EF_NIGHT;
    if (rnd(100) < MQ_DREAM_PCT) {
      _save.enc_flags |= MQ_EF_DREAM;
      if (rnd(100) < MQ_DREAM_HINT_PCT) _save.enc_flags |= MQ_EF_HINT;   // only some dreams give themselves away
    }
    markDirty();
  }
}

// By day the pop-up waits until you've stopped moving (it never grabs the screen
// while you drive); at night it's put up quietly. Either way the encounter waits.
uint8_t MeshQuest::takeEncounterPopup() {
  if (!_enc_popup) return 0;
  if (_save.enc_state != 2) { _enc_popup = 0; return 0; }
  if (!(_save.enc_flags & MQ_EF_NIGHT) && !isStopped()) return 0;
  _enc_popup = 0;
  return 1;
}

const char* MeshQuest::encounterSplash() const {
  uint32_t k = _save.enc_start / 7;                        // the same line each time you look at this one
  bool night = (_save.enc_flags & MQ_EF_NIGHT) != 0;
  if ((_save.enc_flags & (MQ_EF_DREAM | MQ_EF_HINT)) == (MQ_EF_DREAM | MQ_EF_HINT)) {   // a dream that gives itself away
    if (_save.enc_type == MQ_ENC_BANDITS) return MQ_SPLASH_BANDITS_DREAM[k % MQ_POOL_N(MQ_SPLASH_BANDITS_DREAM)];
    return MQ_SPLASH_MERCHANT_DREAM[k % MQ_POOL_N(MQ_SPLASH_MERCHANT_DREAM)];
  }
  if (_save.enc_type == MQ_ENC_BANDITS)
    return night ? MQ_SPLASH_BANDITS_NIGHT[k % MQ_POOL_N(MQ_SPLASH_BANDITS_NIGHT)] : MQ_SPLASH_BANDITS_DAY[k % MQ_POOL_N(MQ_SPLASH_BANDITS_DAY)];
  return night ? MQ_SPLASH_MERCHANT_NIGHT[k % MQ_POOL_N(MQ_SPLASH_MERCHANT_NIGHT)] : MQ_SPLASH_MERCHANT_DAY[k % MQ_POOL_N(MQ_SPLASH_MERCHANT_DAY)];
}

// a dream ends: you wake with a small reward at most, and nothing lost
void MeshQuest::endDream(uint32_t reward, bool show) {
  uint8_t type = _save.enc_type;
  _save.enc_state = 0;
  _save.enc_flags &= ~(MQ_EF_NIGHT | MQ_EF_DREAM | MQ_EF_HINT);
  if (_save.dreams < 65535) _save.dreams++;
  giveTrophy(MQT_SWEET_DREAMS);
  journal(MQ_J_BANDITS, type == MQ_ENC_BANDITS ? "Dreamt of bandits" : "Dreamt of a merchant");
  if (reward) award(reward, "a vivid dream", type == MQ_ENC_BANDITS ? MQ_SRC_BANDITS : MQ_SRC_COUNT);
  else snprintf(_last_event, sizeof(_last_event), "Only a dream");
  if (show) { _dream_wake = 1 + type; _dream_reward = reward; _dream_quote = rnd(255); }
  markDirty();
}

const char* MeshQuest::dreamQuote(uint8_t type, uint8_t i) {
  (void)type;
  return MQ_DREAM_LINES[i % MQ_POOL_N(MQ_DREAM_LINES)];
}

// Bandits take Intel, but never more than a quarter of today's and never below your rank
void MeshQuest::penalty(uint32_t pts, const char* what) {
  if (_save.charms[MQ_CHARM_WARD]) {
    _save.charms[MQ_CHARM_WARD]--;
    snprintf(_last_event, sizeof(_last_event), "Ward stopped the %s", what);
    markDirty();
    return;
  }
  rollDay();
  uint32_t cap = _save.today_intel / 4;
  if (pts > cap) pts = cap;
  uint32_t& intel = _save.classes[_save.cls].intel;
  uint32_t floor = RANK_AT[getRank()];
  if (intel - pts < floor) pts = intel > floor ? intel - floor : 0;
  intel -= pts;
  _save.src[MQ_SRC_LOST] += pts;
  _save.today_intel -= pts < _save.today_intel ? pts : _save.today_intel;
  _save.month_intel -= pts < _save.month_intel ? pts : _save.month_intel;
  snprintf(_last_event, sizeof(_last_event), "-%lu %s", (unsigned long)pts, what);
  markDirty();
}

void MeshQuest::skipEncounter(bool by_player) {
  if (_save.enc_state != 2) return;
  if (by_player) nightFaced();
  if (_save.enc_flags & MQ_EF_DREAM) { endDream(0, by_player); return; }   // fled a dream: nothing lost
  if (_save.enc_type == MQ_ENC_BANDITS) {
    penalty(MQ_BANDIT_IGNORE, "bandits");
    _save.bandits_lost++;
    journal(MQ_J_BANDITS, "Fled from bandits");
  }
  _save.enc_state = 0;
  markDirty();
}

uint32_t MeshQuest::finishBandits(uint8_t hits) {
  if (_save.enc_state != 2 || _save.enc_type != MQ_ENC_BANDITS) return 0;
  if (hits == 0) giveTrophy(MQT_UNTOUCHABLE);
  nightFaced();
  if (_save.enc_flags & MQ_EF_DREAM) {                      // a dream fight: a little Intel, no loss
    uint32_t got = hits >= MQ_BANDIT_MAX_HITS ? 0 : MQ_DREAM_WIN;
    endDream(got, true);
    return got;
  }
  _save.enc_state = 0;
  if (hits >= MQ_BANDIT_MAX_HITS) {
    _save.bandits_lost++;
    penalty(MQ_BANDIT_LOSS, "bandits");
    journal(MQ_J_BANDITS, "Robbed by bandits");
    return 0;
  }
  _save.bandits_won++;
  journal(MQ_J_BANDITS, "Beat the bandits");
  award(MQ_BANDIT_WIN, "bandits beaten", MQ_SRC_BANDITS);
  return MQ_BANDIT_WIN;
}

bool MeshQuest::buyCharm(uint8_t charm, uint32_t price) {
  if (_save.enc_state != 2 || _save.enc_type != MQ_ENC_MERCHANT || charm >= MQ_CHARM_COUNT) return false;
  if (_save.enc_flags & MQ_EF_DREAM) { endDream(MQ_DREAM_DEAL, true); return true; }   // you wake before he hands it over
  uint32_t& intel = _save.classes[_save.cls].intel;
  nightFaced();
  uint32_t floor = RANK_AT[getRank()];                      // only Intel above your rank can be spent,
  if (intel < floor + price) return false;                  // so buying never costs you gear
  intel -= price;
  _save.src[MQ_SRC_LOST] += price;
  uint8_t& have = _save.charms[charm];
  have = charm == MQ_CHARM_FORTUNE ? (have + MQ_FORTUNE_FINDS > 255 ? 255 : have + MQ_FORTUNE_FINDS) : (have < 9 ? have + 1 : 9);
  for (int i = 0; i < 2; i++) if (_save.enc_stock[i] == charm) _save.enc_stock[i] = 0xFF;   // sold
  if (price <= MQ_CHARM_PRICE_BEST) giveTrophy(MQT_SILVER_TONGUE);
  _save.charms_bought++;
  snprintf(_last_event, sizeof(_last_event), "Bought %s", charmName(charm));
  journal(MQ_J_CHARM, "Bought %s", charmName(charm));
  markDirty();
  return true;
}

void MeshQuest::leaveMerchant() {
  if (_save.enc_state == 2 && _save.enc_type == MQ_ENC_MERCHANT) {
    if (_save.enc_flags & MQ_EF_DREAM) { endDream(0, true); return; }
    nightFaced();
    _save.enc_state = 0; markDirty();
  }
}

bool MeshQuest::useElixir() {
  if (!_save.charms[MQ_CHARM_ELIXIR]) return false;
  _save.charms[MQ_CHARM_ELIXIR]--;
  markDirty();
  return true;
}

// ---- Motion-wake power mode: the Super IO's ICM-20948 motion sensor ---------
// The GPS stays on while the device is moving and sleeps after a few still
// minutes. It only ever sleeps a GPS that was on; a GPS you switched off stays off.
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  #include <Wire.h>
  #define IMU_WIRE Wire1
  static uint8_t s_imu_addr = 0;
  static bool imuWrite(uint8_t reg, uint8_t val) {
    IMU_WIRE.beginTransmission(s_imu_addr); IMU_WIRE.write(reg); IMU_WIRE.write(val);
    return IMU_WIRE.endTransmission() == 0;
  }
  static bool imuReadRegs(uint8_t reg, uint8_t* buf, uint8_t n) {
    IMU_WIRE.beginTransmission(s_imu_addr); IMU_WIRE.write(reg);
    if (IMU_WIRE.endTransmission(false) != 0) return false;
    if (IMU_WIRE.requestFrom(s_imu_addr, n) != n) return false;
    for (int i = 0; i < n; i++) buf[i] = IMU_WIRE.read();
    return true;
  }
#endif

bool MeshQuest::imuBegin() {
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  IMU_WIRE.begin();
  IMU_WIRE.setClock(100000);
  const uint8_t addrs[2] = { 0x68, 0x69 };
  for (int i = 0; i < 2; i++) {
    s_imu_addr = addrs[i];
    uint8_t who = 0;
    imuWrite(0x7F, 0x00);                                   // register bank 0
    if (imuReadRegs(0x00, &who, 1) && who == 0xEA) {        // WHO_AM_I of the ICM-20948
      imuWrite(0x06, 0x80); delay(15);                      // reset
      imuWrite(0x06, 0x21);                                 // awake, low-power, auto clock
      imuWrite(0x07, 0x07);                                 // accelerometer on, gyro off
      imuWrite(0x05, 0x20);                                 // accelerometer duty-cycled
      imuWrite(0x7F, 0x20);                                 // bank 2
      imuWrite(0x10, 0x00); imuWrite(0x11, 224);            // about 5 samples a second
      imuWrite(0x7F, 0x00);
      return true;
    }
  }
  s_imu_addr = 0;
  return false;
#else
  return s_test_imu;
#endif
}

bool MeshQuest::imuRead(int16_t* a) {
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  uint8_t b[6];
  if (!s_imu_addr || !imuReadRegs(0x2D, b, 6)) return false;
  for (int i = 0; i < 3; i++) a[i] = (int16_t)((b[2 * i] << 8) | b[2 * i + 1]);
  return true;
#else
  if (!s_test_imu) return false;
  memcpy(a, s_test_acc, sizeof(s_test_acc));
  return true;
#endif
}

void MeshQuest::imuSleep() {
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  if (s_imu_addr) { imuWrite(0x7F, 0x00); imuWrite(0x06, 0x41); }   // back to sleep
#endif
}

void MeshQuest::motionTick(bool moved, unsigned long now) {
  LocationProvider* loc = _sensors ? _sensors->getLocationProvider() : NULL;
  if (loc == NULL) return;
  if (moved) {
    _last_motion = now;
    if (_gps_asleep) { loc->setGpsOn(true); _gps_asleep = false; }
  } else if (!_gps_asleep && loc->isGpsOn() && now - _last_motion >= MQ_MOTION_IDLE_MILLIS) {
    loc->setGpsOn(false);
    _gps_asleep = true;
  }
}

void MeshQuest::motionLoop() {
  bool want = toolOn(MQ_TOOL_MOTION);
  unsigned long now = millis();
  if (want && !_motion_active) {                   // mode switched on
    if (!_imu_tried) { _imu_ok = imuBegin(); _imu_tried = true; }
    else if (_imu_ok) _imu_ok = imuBegin();
    _motion_active = true;
    _last_motion = now;
    _gps_asleep = false;
    if (_imu_ok) imuRead(_acc);
  } else if (!want && _motion_active) {            // mode switched off: wake the GPS we put to sleep
    if (_gps_asleep) {
      LocationProvider* loc = _sensors ? _sensors->getLocationProvider() : NULL;
      if (loc) loc->setGpsOn(true);
      _gps_asleep = false;
    }
    imuSleep();
    _motion_active = false;
  }
  if (!_motion_active || !_imu_ok || (long)(now - _next_imu_read) < 0) return;
  _next_imu_read = now + MQ_MOTION_READ_MILLIS;
  int16_t a[3];
  if (!imuRead(a)) return;
  int32_t change = 0;
  for (int i = 0; i < 3; i++) change += abs((int32_t)a[i] - _acc[i]);
  memcpy(_acc, a, sizeof(_acc));
  motionTick(change > MQ_MOTION_THRESHOLD, now);
}

// ---- Motion extras: shake and a compass, while their screens are open --------
#ifndef ARDUINO
int16_t MeshQuest::s_test_acc[3] = { 0, 0, 16384 };
int16_t MeshQuest::s_test_mag[3] = { 0, 0, 0 };
bool MeshQuest::s_test_imu = false, MeshQuest::s_test_mag_ok = false;
#endif
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  #define AK_ADDR 0x0C          // the ICM-20948's built-in AK09916 magnetometer, reached in bypass mode
  static bool akWrite(uint8_t reg, uint8_t val) {
    IMU_WIRE.beginTransmission(AK_ADDR); IMU_WIRE.write(reg); IMU_WIRE.write(val);
    return IMU_WIRE.endTransmission() == 0;
  }
  static bool akRead(uint8_t reg, uint8_t* buf, uint8_t n) {
    IMU_WIRE.beginTransmission(AK_ADDR); IMU_WIRE.write(reg);
    if (IMU_WIRE.endTransmission(false) != 0) return false;
    if (IMU_WIRE.requestFrom((uint8_t)AK_ADDR, n) != n) return false;
    for (int i = 0; i < n; i++) buf[i] = IMU_WIRE.read();
    return true;
  }
#endif

bool MeshQuest::hasMotionSensor() {
  if (!_imu_tried) { _imu_ok = imuBegin(); _imu_tried = true; if (_imu_ok && !_motion_active) imuSleep(); }
  return _imu_ok;
}

void MeshQuest::fastStart(bool mag) {
  if (!hasMotionSensor()) return;
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  imuWrite(0x7F, 0x00);
  imuWrite(0x06, 0x01);                                   // awake, full-rate samples
  imuWrite(0x05, 0x00);
  imuWrite(0x07, 0x07);                                   // accelerometer on, gyro off
  imuWrite(0x7F, 0x20); imuWrite(0x10, 0x00); imuWrite(0x11, 10); imuWrite(0x7F, 0x00);   // about 100 a second
  _mag_ok = false;
  if (mag) {
    imuWrite(0x03, 0x00);                                 // I2C master off
    imuWrite(0x0F, 0x02);                                 // bypass: the magnetometer joins the bus
    delay(2);
    uint8_t wia = 0;
    if (akRead(0x01, &wia, 1) && wia == 0x09) { akWrite(0x31, 0x04); _mag_ok = true; }   // 20 readings a second
  }
#else
  _mag_ok = mag && s_test_mag_ok;
#endif
  _fast_on = true; _fast_mag = mag; _jolt_n = 0; _shook = false; _heading_ok = false;
  imuRead(_fast_prev);
}

void MeshQuest::fastStop() {
  if (!_fast_on) return;
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  if (_mag_ok) akWrite(0x31, 0x00);                       // magnetometer off
  imuWrite(0x7F, 0x20); imuWrite(0x10, 0x00); imuWrite(0x11, 224); imuWrite(0x7F, 0x00);
  imuWrite(0x05, 0x20);
  if (_motion_active) imuWrite(0x06, 0x21); else imuSleep();
#endif
  _fast_on = false; _mag_ok = false; _heading_ok = false; _calibrating = false;
}

void MeshQuest::imuService(bool want_compass) {
  unsigned long now = millis();
  _fast_seen = now;
  if (!_fast_on || (want_compass && !_fast_mag)) { fastStop(); fastStart(want_compass); }
  if (!_fast_on || (long)(now - _next_fast) < 0) return;
  _next_fast = now + MQ_FAST_READ_MILLIS;
  fastTick(now);
}

bool MeshQuest::magRead(int16_t* m) {
#if defined(MQ_IMU_ICM20948) && defined(ARDUINO)
  uint8_t b[9];
  if (!akRead(0x10, b, 9) || !(b[0] & 1)) return false;   // ST1 data ready; reading ST2 (b[8]) releases it
  for (int i = 0; i < 3; i++) m[i] = (int16_t)(b[1 + 2 * i] | (b[2 + 2 * i] << 8));
  return true;
#else
  if (!s_test_mag_ok) return false;
  memcpy(m, s_test_mag, sizeof(s_test_mag));
  return true;
#endif
}

void MeshQuest::fastTick(unsigned long now) {
  int16_t a[3];
  if (!imuRead(a)) return;
  int32_t change = 0;
  for (int i = 0; i < 3; i++) change += abs((int32_t)a[i] - _fast_prev[i]);
  memcpy(_fast_prev, a, sizeof(_fast_prev));
  if (change > MQ_SHAKE_JOLT && (_jolt_n == 0 || now - _jolts[_jolt_n - 1] >= 60)) {
    int keep = 0;                                         // forget jolts outside the window
    for (int i = 0; i < _jolt_n; i++) if (now - _jolts[i] <= MQ_SHAKE_WINDOW_MILLIS) _jolts[keep++] = _jolts[i];
    _jolt_n = keep;
    if (_jolt_n < MQ_SHAKE_JOLTS) _jolts[_jolt_n++] = now;
    if (_jolt_n >= MQ_SHAKE_JOLTS) { _shook = true; _jolt_n = 0; }
  }
  if (!_fast_mag || !_mag_ok) return;
  int16_t m[3];
  if (!magRead(m)) return;
  // hard-iron calibration: the middle of each axis's range is its offset. The range
  // keeps growing whenever the compass runs, so it gets better the more you turn.
  if (!_save.mag_cal && !_calibrating) {
    _calibrating = true;
    memcpy(_save.mag_lo, m, sizeof(_save.mag_lo)); memcpy(_save.mag_hi, m, sizeof(_save.mag_hi));
    return;
  }
  int spans = 0;
  bool grew = false;
  for (int i = 0; i < 3; i++) {
    if (m[i] < _save.mag_lo[i]) { _save.mag_lo[i] = m[i]; grew = true; }
    if (m[i] > _save.mag_hi[i]) { _save.mag_hi[i] = m[i]; grew = true; }
    if (_save.mag_hi[i] - _save.mag_lo[i] >= MQ_MAG_CAL_SPAN) spans++;
  }
  if (_calibrating) {
    if (spans < 3) return;                                // keep turning, every way
    _save.mag_cal = 1;
    _calibrating = false;
    _dirty_save = true;
    saveNow();
  } else if (grew) {
    markDirty();
  }
  headingFrom(a, m);
}

// Tilt-compensated heading. The magnetometer's Y and Z axes point the opposite way
// to the accelerometer's. "Forward" is the top edge when the device lies flat and
// straight out of the back when you hold the screen up in front of you.
void MeshQuest::headingFrom(const int16_t* a, const int16_t* m) {
  float ax = a[0], ay = a[1], az = a[2];
  float off[3];
  for (int i = 0; i < 3; i++) off[i] = ((float)_save.mag_lo[i] + _save.mag_hi[i]) / 2;
  float mx = m[0] - off[0];
  float my = -(m[1] - off[1]);
  float mz = -(m[2] - off[2]);
  float an = sqrtf(ax * ax + ay * ay + az * az);
  if (an < 1) return;
  ax /= an; ay /= an; az /= an;
  float hx = my * az - mz * ay, hy = mz * ax - mx * az, hz = mx * ay - my * ax;   // east
  float hn = sqrtf(hx * hx + hy * hy + hz * hz);
  if (hn < 1e-3f) return;
  hx /= hn; hy /= hn; hz /= hn;
  float nx = ay * hz - az * hy, ny = az * hx - ax * hz, nz = ax * hy - ay * hx;   // north
  float e, n;
  if (1 - ay * ay >= 1 - az * az) { e = hy; n = ny; }     // flat-ish: the top edge
  else { e = -hz; n = -nz; }                               // upright: out of the back
  (void)nx;
  float len = sqrtf(e * e + n * n);
  if (len < 1e-3f) return;
  float c = n / len, s = e / len;
  if (!_heading_ok) { _hx = c; _hy = s; }
  else { _hx = 0.7f * _hx + 0.3f * c; _hy = 0.7f * _hy + 0.3f * s; }
  _heading_ok = true;
  _heading_at = millis();
}

int MeshQuest::heading() const {
  if (!_heading_ok || !_save.mag_cal) return -1;
  int deg = (int)lroundf(atan2f(_hy, _hx) * 180.0f / (float)M_PI) + MQ_COMPASS_OFFSET_DEG;
  deg %= 360;
  if (deg < 0) deg += 360;
  return deg;
}

void MeshQuest::recalibrateCompass() {
  _save.mag_cal = 0;
  _calibrating = false;
  _heading_ok = false;
  markDirty();
}

bool MeshQuest::takeShake() {
  bool s = _shook;
  _shook = false;
  return s;
}

int MeshQuest::tryEscapeBandits() {
  if (_save.enc_state != 2 || _save.enc_type != MQ_ENC_BANDITS || (_save.enc_flags & 1)) return -1;
  _save.enc_flags |= 1;
  markDirty();
  if (rnd(100) < MQ_ESCAPE_PCT) {
    giveTrophy(MQT_SLIPPERY);
    nightFaced();
    if (_save.enc_flags & MQ_EF_DREAM) { endDream(0, true); return 1; }
    _save.enc_state = 0;                                   // slipped away: nothing lost, nothing won
    snprintf(_last_event, sizeof(_last_event), "Slipped past bandits");
    journal(MQ_J_BANDITS, "Slipped past bandits");
    return 1;
  }
  return 0;
}

int MeshQuest::askOtherWares() {
  if (_save.enc_state != 2 || _save.enc_type != MQ_ENC_MERCHANT || (_save.enc_flags & 2)) return -1;
  _save.enc_flags |= 2;
  markDirty();
  if (rnd(100) >= MQ_REROLL_PCT) return 0;
  uint8_t old0 = _save.enc_stock[0], old1 = _save.enc_stock[1];
  uint8_t pick[MQ_CHARM_COUNT];                            // lead with something he did not show before
  int np = 0;
  for (int i = 0; i < MQ_CHARM_COUNT; i++) if (i != old0 && i != old1) pick[np++] = i;
  _save.enc_stock[0] = np ? pick[rnd(np)] : rnd(MQ_CHARM_COUNT);
  _save.enc_stock[1] = rnd(2) ? (_save.enc_stock[0] + 1 + rnd(MQ_CHARM_COUNT - 1)) % MQ_CHARM_COUNT : 0xFF;
  return 1;
}

void MeshQuest::setFoxTarget(const uint8_t* key, const char* name) {
  memcpy(_save.fox_key, key, 6);
  strncpy(_save.fox_name, name ? name : "", sizeof(_save.fox_name) - 1);
  _save.fox_name[sizeof(_save.fox_name) - 1] = 0;
  clearFox();
  _dirty_save = true;
  saveNow();
}

const MQFoxReading& MeshQuest::foxReading(int i) const {
  int idx = (_fox_head - 1 - i + 2 * MQ_FOX_READINGS) % MQ_FOX_READINGS;
  return _fox[idx];
}

// A reading counts only when the signal came straight from the target: its own
// zero-hop advert or message, or a packet it relayed as the last hop.
void MeshQuest::foxCheck(const mesh::Packet* pkt, float snr, float rssi) {
  static const uint8_t zero[6] = { 0 };
  if (memcmp(_save.fox_key, zero, 6) == 0) return;
  uint8_t hops = pkt->getPathHashCount(), sz = pkt->getPathHashSize();
  bool from_fox = false;
  if (hops == 0) {
    uint8_t type = pkt->getPayloadType();
    if (type == PAYLOAD_TYPE_ADVERT && pkt->payload_len >= 6) {
      from_fox = memcmp(pkt->payload, _save.fox_key, 6) == 0;
    } else if ((type == PAYLOAD_TYPE_TXT_MSG || type == PAYLOAD_TYPE_REQ || type == PAYLOAD_TYPE_RESPONSE
                || type == PAYLOAD_TYPE_PATH) && pkt->payload_len >= 2) {
      from_fox = pkt->payload[1] == _save.fox_key[0];
    }
  } else if (pkt->isRouteFlood()) {
    from_fox = memcmp(&pkt->path[(hops - 1) * sz], _save.fox_key, sz) == 0;
  }
  if (!from_fox) return;
  MQFoxReading& r = _fox[_fox_head];
  r.snr_x4 = (int16_t)(snr * 4);
  r.rssi = (int16_t)rssi;
  r.ms = millis();
  r.heading = (compassReady() && millis() - _heading_at < 3000) ? heading() : -1;
  _fox_head = (_fox_head + 1) % MQ_FOX_READINGS;
  if (_fox_n < MQ_FOX_READINGS) _fox_n++;
  if (_save.orb_reads < 65535) _save.orb_reads++;      // Orb Seeker
}

bool MeshQuest::currentCell(int32_t& row, int32_t& col) {
  int32_t lat, lon;
  uint32_t cell;
  if (getFix(lat, lon)) cell = cellFor(lat, lon);
  else if (_have_cell) cell = _cur_cell;
  else return false;
  row = (int16_t)(cell >> 16);
  col = (int16_t)(cell & 0xFFFF);
  return true;
}

int MeshQuest::loadMapView(int32_t row0, int32_t col0, int w, int h, uint8_t* bits) {
  memset(bits, 0, (w * h + 7) / 8);
  int found = 0;
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_GRID_FILE, FILE_O_READ);
  if (!f) return 0;
  uint32_t buf[64];
  int n;
  while ((n = f.read((uint8_t*)buf, sizeof(buf))) >= 4) {
    for (int i = 0; i < n / 4; i++) {
      int32_t r = (int16_t)(buf[i] >> 16) - row0, c = (int16_t)(buf[i] & 0xFFFF) - col0;
      if (r < 0 || r >= h || c < 0 || c >= w) continue;
      int bit = r * w + c;
      if (!(bits[bit >> 3] & (1 << (bit & 7)))) { bits[bit >> 3] |= 1 << (bit & 7); found++; }
    }
  }
  f.close();
#endif
  return found;
}

// =============================================================================
// State
// =============================================================================
void MeshQuest::setEnabled(bool on) {
  _save.enabled = on ? 1 : 0;
  _dirty_save = true;
  saveNow();
}

bool MeshQuest::chooseClass(uint8_t cls) {
  if (cls >= MQ_CLASS_COUNT || _save.cls < MQ_CLASS_COUNT) return false;
  _save.cls = cls;
  snprintf(_last_event, sizeof(_last_event), "Welcome, %s!", className(cls));
  journal(MQ_J_CLASS, "Became a %s", className(cls));
  _dirty_save = true;
  saveNow();
  return true;
}

uint32_t MeshQuest::getIntel() const {
  return _save.cls < MQ_CLASS_COUNT ? _save.classes[_save.cls].intel : 0;
}

uint8_t MeshQuest::getRank() const {
  uint32_t intel = getIntel();
  uint8_t r = 0;
  while (r + 1 < MQ_RANK_COUNT && intel >= RANK_AT[r + 1]) r++;
  return r;
}

uint32_t MeshQuest::nextRankAt() const {
  uint8_t r = getRank();
  return r + 1 < MQ_RANK_COUNT ? RANK_AT[r + 1] : 0;
}

uint8_t MeshQuest::weaponLevel() const {
  if (_save.cls >= MQ_CLASS_COUNT) return 0;
  uint8_t r = getRank();
  if (r >= MQ_VETERAN) return 3;
  if (r >= MQ_SCOUT) return 2;
  return (_save.classes[_save.cls].flags & MQ_CF_STARTER_WEAPON) ? 1 : 0;
}

// =============================================================================
// Save data
// =============================================================================
void MeshQuest::load() {
  memset(&_save, 0, sizeof(_save));
  _save.cls = MQ_NO_CLASS;
  _num_nodes = 0;
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_SAVE_FILE, FILE_O_READ);
  if (f) {
    MQSave tmp;
    memset(&tmp, 0, sizeof(tmp));
    int n = f.read((uint8_t*)&tmp, sizeof(tmp));
    f.close();
    if (n >= 8 && tmp.magic == MQ_MAGIC && tmp.version <= MQ_VERSION) {   // older saves load; new fields start at zero
      memcpy(&_save, &tmp, sizeof(_save));
      if (tmp.version < 6) {               // repeaters marked before ownership checks must be proven again
        _save.my_rpt_count = 0;
        _save.ks_start = 0; _save.ks_n = 0; _save.ks_days = 0;
      }
    }
  }
  f = MQ_FS.open(MQ_NODES_FILE, FILE_O_READ);
  if (f) {
    uint16_t count = 0;
    if (f.read((uint8_t*)&count, 2) == 2) {
      if (count > MQ_MAX_NODES) count = MQ_MAX_NODES;
      int n = f.read((uint8_t*)_nodes, count * sizeof(MQNode));
      _num_nodes = n > 0 ? n / sizeof(MQNode) : 0;
    }
    f.close();
  }
#endif
  _save.magic = MQ_MAGIC;
  _save.version = MQ_VERSION;
  _trophies_seen = _save.trophies;
  _trophies2_seen = _save.trophies2;
}

// Start over: a brand-new game. The switches you set (game on, tools, mini-game
// and sound switches), the compass calibration and the repeaters you proved are
// yours are kept; everything earned is cleared. Messages and contacts are not
// part of the game and are never touched.
void MeshQuest::startOver() {
  MQSave keep = _save;
  memset(&_save, 0, sizeof(_save));
  _save.magic = MQ_MAGIC;
  _save.version = MQ_VERSION;
  _save.cls = MQ_NO_CLASS;
  _save.enabled = keep.enabled;
  _save.tools = keep.tools & ~MQ_TOOL_FOX;
  _save.games_off = keep.games_off;
  _save.mag_cal = keep.mag_cal;
  memcpy(_save.mag_lo, keep.mag_lo, sizeof(_save.mag_lo));
  memcpy(_save.mag_hi, keep.mag_hi, sizeof(_save.mag_hi));
  memcpy(_save.my_rpt, keep.my_rpt, sizeof(_save.my_rpt));
  _save.my_rpt_count = keep.my_rpt_count;
  _save.enc_stock[0] = _save.enc_stock[1] = 0xFF;
  _num_nodes = 0;
  clearFox();
  _have_cell = false; _cell_done = false; _relay_tag_count = 0;
  for (int i = 0; i < 16; i++) _recent_cells[i] = 0;
  _rank_up = 0; _token_up = 0; _enc_popup = 0; _dream_wake = 0;
  _last_event[0] = 0;
#ifdef MQ_HAS_FS
  MQ_FS.remove(MQ_GRID_FILE);
  MQ_FS.remove(MQ_NODES_FILE);
  MQ_FS.remove(MQ_JOURNAL_FILE);           // a new story; the coverage log is about the mesh, so it stays
#endif
  _trophies_seen = 0; _trophies2_seen = 0; _trophy_up = 0;
  _dirty_save = true; _dirty_nodes = true;
  saveNow();
  journal(MQ_J_START, "A fresh start");
}

bool MeshQuest::fileLoad(const char* name, void* buf, int len) {
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(name, FILE_O_READ);
  if (!f) return false;
  int got = f.read((uint8_t*)buf, len);
  f.close();
  return got == len;
#else
  return false;
#endif
}

void MeshQuest::fileSave(const char* name, const void* buf, int len) {
#ifdef MQ_HAS_FS
  MQ_FS.remove(name);
  File f = MQ_FS.open(name, FILE_O_WRITE);
  if (f) { f.write((const uint8_t*)buf, len); f.close(); }
#endif
}

void MeshQuest::saveNow() {
  if (_save.trophies != _trophies_seen || _save.trophies2 != _trophies2_seen) noteTrophies();
  covFlush();
#ifdef MQ_HAS_FS
  if (_dirty_save) {
    MQ_FS.remove(MQ_SAVE_FILE);
    File f = MQ_FS.open(MQ_SAVE_FILE, FILE_O_WRITE);
    if (f) {
      f.write((const uint8_t*)&_save, sizeof(_save));
      f.close();
    }
  }
  if (_dirty_nodes) {
    MQ_FS.remove(MQ_NODES_FILE);
    File f = MQ_FS.open(MQ_NODES_FILE, FILE_O_WRITE);
    if (f) {
      f.write((const uint8_t*)&_num_nodes, 2);
      f.write((const uint8_t*)_nodes, _num_nodes * sizeof(MQNode));
      f.close();
    }
  }
#endif
  _dirty_save = _dirty_nodes = false;
}

// =============================================================================
// Adventure Journal: a dated log of the moments worth looking back on. Each
// entry is 32 bytes appended to a file on the storage chip; the oldest are
// dropped once there are too many.
// =============================================================================
void MeshQuest::journal(uint8_t type, const char* fmt, ...) {
#ifdef MQ_HAS_FS
  if (!clockValid()) return;
  MQJournal e;
  memset(&e, 0, sizeof(e));
  e.at = _rtc->getCurrentTime();
  e.type = type;
  e.cls = _save.cls;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.text, sizeof(e.text), fmt, ap);
  va_end(ap);
  File f = MQ_FS.open(MQ_JOURNAL_FILE, FILE_O_WRITE);   // opens at the end
  if (!f) return;
  f.write((const uint8_t*)&e, sizeof(e));
  uint32_t n = f.size() / sizeof(MQJournal);
  f.close();
  if (n > MQ_JOURNAL_MAX) {                   // keep the newest MQ_JOURNAL_KEEP
    char tmp[24];
    snprintf(tmp, sizeof(tmp), "%s%s", MQ_JOURNAL_FILE, MQ_TMP_SUFFIX);
    MQ_FS.remove(tmp);
    File in = MQ_FS.open(MQ_JOURNAL_FILE, FILE_O_READ);
    File out = MQ_FS.open(tmp, FILE_O_WRITE);
    if (in && out) {
      in.seek((n - MQ_JOURNAL_KEEP) * sizeof(MQJournal));
      MQJournal b;
      while (in.read((uint8_t*)&b, sizeof(b)) == (int)sizeof(b)) out.write((const uint8_t*)&b, sizeof(b));
    }
    if (in) in.close();
    if (out) out.close();
    MQ_FS.remove(MQ_JOURNAL_FILE);
    MQ_FS.rename(tmp, MQ_JOURNAL_FILE);
  }
#else
  (void)type; (void)fmt;
#endif
}

int MeshQuest::journalCount() const {
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_JOURNAL_FILE, FILE_O_READ);
  if (!f) return 0;
  int n = f.size() / sizeof(MQJournal);
  f.close();
  return n;
#else
  return 0;
#endif
}

// newest = 0
bool MeshQuest::journalGet(int newest, MQJournal& out) const {
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_JOURNAL_FILE, FILE_O_READ);
  if (!f) return false;
  int n = f.size() / sizeof(MQJournal);
  bool ok = false;
  if (newest >= 0 && newest < n) {
    f.seek((n - 1 - newest) * sizeof(MQJournal));
    ok = f.read((uint8_t*)&out, sizeof(out)) == (int)sizeof(out);
  }
  f.close();
  return ok;
#else
  (void)newest; (void)out;
  return false;
#endif
}

// a day's new squares go in as one line, written when the next day's first square comes
void MeshQuest::journalSquare() {
  uint16_t d = today();
  if (_save.jr_day != d) {
    if (_save.jr_squares > 0) journal(MQ_J_SQUARES, "%u new square%s", _save.jr_squares, _save.jr_squares == 1 ? "" : "s");
    _save.jr_day = d;
    _save.jr_squares = 0;
  }
  if (_save.jr_squares < 65535) _save.jr_squares++;
  static const uint32_t MARKS[] = { 100, 250, 500, 1000, 2500, 5000, 10000 };
  for (uint32_t m : MARKS) if (_save.squares_found == m) journal(MQ_J_MILESTONE, "Square #%lu!", (unsigned long)m);
}

void MeshQuest::noteTrophies() {
  uint32_t fresh = _save.trophies & ~_trophies_seen, fresh2 = _save.trophies2 & ~_trophies2_seen;
  _trophies_seen = _save.trophies; _trophies2_seen = _save.trophies2;
  for (uint8_t i = 0; i < MQ_TROPHY_COUNT; i++) {
    bool f = i < 32 ? ((fresh >> i) & 1) : ((fresh2 >> (i - 32)) & 1);
    if (f) { journal(MQ_J_TROPHY, "Trophy: %s", trophyName(i)); _trophy_up = i + 1; }
  }
}

void MeshQuest::giveTrophy(uint8_t i) {
  if (i >= MQ_TROPHY_COUNT || hasTrophy(i)) return;
  if (i < 32) _save.trophies |= 1UL << i; else _save.trophies2 |= 1UL << (i - 32);
  markDirty();
}

// Night Owl: called as you deal with an encounter
void MeshQuest::nightFaced() {
  if ((_save.enc_flags & MQ_EF_NIGHT) && !(_save.enc_flags & MQ_EF_DREAM)) giveTrophy(MQT_NIGHT_OWL);
}

// the trophies that are counts or states; checked every few seconds
void MeshQuest::checkTrophies() {
  if (_save.dreams >= 10) giveTrophy(MQT_LUCID);
  if (_save.bandits_won >= 10) giveTrophy(MQT_BANDIT_BANE);
  if (_save.charms[0] && _save.charms[1] && _save.charms[2]) giveTrophy(MQT_CHARMS);
  if (_save.camp_won[BC_TIERS - 1]) giveTrophy(MQT_CAMP_CRUSHER);
  if (hasTrophy(MQT_PERFECT_LOCK) && hasTrophy(MQT_FINE_TUNED) && hasTrophy(MQT_SWIFT_RAVEN)) giveTrophy(MQT_TRIPLE_CROWN);
  if (_save.nodes_found >= 50) giveTrophy(MQT_CENSUS);
  if (_save.squares_found >= 100) giveTrophy(MQT_CARTOGRAPHER);
  if (_save.my_rpt_count > 0) giveTrophy(MQT_TINKERER);
  if (_save.orb_reads >= 50) giveTrophy(MQT_ORB_SEEKER);
  if (_save.streak >= 7) giveTrophy(MQT_REGULAR);
  if (_save.cls < MQ_CLASS_COUNT && getRank() >= MQ_SCOUT) giveTrophy(MQT_RISING_STAR);
  bool token = _token_up != 0;
  for (int t = 0; t < MQ_TOKEN_KINDS; t++) token = token || _save.tokens[t];
  for (int c = 0; c < MQ_CLASS_COUNT; c++) token = token || _save.feats_done[c];
  if (token) giveTrophy(MQT_TOKEN_BEARER);
  if (_save.posts_chan >= 10) giveTrophy(MQT_TOWN_CRIER);
  if (_save.quick_n >= 10) giveTrophy(MQT_QUICK_DRAW);
  if (_save.replies >= 10) giveTrophy(MQT_PEN_PAL);
  if (_save.room_posts >= 5) giveTrophy(MQT_ROOM_REGULAR);
  if (_contacts_n >= 25) giveTrophy(MQT_SOCIAL);
  if (millis() >= 7UL * 86400UL * 1000UL) giveTrophy(MQT_MARATHON);
  if (clockValid()) {                                  // Power Saver: on for a full day
    uint32_t now = _rtc->getCurrentTime();
    if (powerMode() == 0) { if (_save.saver_since) { _save.saver_since = 0; markDirty(); } }
    else if (!_save.saver_since) { _save.saver_since = now; markDirty(); }
    else if (now - _save.saver_since >= 86400UL) giveTrophy(MQT_POWER_SAVER);
  }
  if (_save.mag_cal) giveTrophy(MQT_COMPASS_ROSE);
  if (_save.cov_logged >= 50) giveTrophy(MQT_SURVEYOR);
  if (_save.checkins >= 30) giveTrophy(MQT_DEVOTED);
}

void MeshQuest::deviceEvent(uint8_t ev) {
  if (!_save.enabled || _save.cls >= MQ_CLASS_COUNT) return;
  auto bump = [](uint16_t& v) { if (v < 65535) v++; };
  switch (ev) {
    case MQ_DEV_SENT_DIRECT:
    case MQ_DEV_SENT_CHANNEL:
      giveTrophy(MQT_FIRST_WORDS);
      if (ev == MQ_DEV_SENT_CHANNEL) bump(_save.posts_chan);
      if (clockValid() && (localNow() % 86400UL) < 5 * 3600UL) giveTrophy(MQT_NIGHT_SHIFT);
      break;
    case MQ_DEV_QUICK:     bump(_save.quick_n); break;
    case MQ_DEV_REPLY:     bump(_save.replies); break;
    case MQ_DEV_ROOM_POST: bump(_save.room_posts); break;
    case MQ_DEV_DELIVERED: giveTrophy(MQT_SIGNED); break;
    case MQ_DEV_CLEARED:   giveTrophy(MQT_CLEAN_SLATE); break;
  }
  markDirty();
  checkTrophies();
}

// =============================================================================
// Coverage log: for every square you pass through, the strongest signal heard
// there (RSSI and SNR) and how many packets, or none at all. Kept on the
// storage chip as 12-byte records; exported from the backup page as a map.
// =============================================================================
void MeshQuest::covEnter(uint32_t cell) {
  if (_cov_live && _cov.cell == cell) return;
  covFlush();
  memset(&_cov, 0, sizeof(_cov));
  _cov.cell = cell;
  _cov.rssi = -128;
  _cov.snr_x4 = -128;
  _cov.day = today();
  _cov_live = true;
  if (toolOn(MQ_TOOL_MAP) && _save.cov_logged < 65535) _save.cov_logged++;   // Surveyor
  _cov_dirty = true;                          // a square with nothing heard is worth logging too
}

void MeshQuest::covHeard(float snr, float rssi) {
  if (!_cov_live) return;
  int r = (int)(rssi < -127 ? -127 : (rssi > 127 ? 127 : rssi));
  int s = (int)(snr * 4 < -127 ? -127 : (snr * 4 > 127 ? 127 : snr * 4));
  if (r > _cov.rssi) _cov.rssi = (int8_t)r;
  if (s > _cov.snr_x4) _cov.snr_x4 = (int8_t)s;
  if (_cov.count < 255) _cov.count++;
  _cov_dirty = true;
}

void MeshQuest::covFlush() {
#ifdef MQ_HAS_FS
  if (!_cov_live || !_cov_dirty) return;
  _cov_dirty = false;
  File f = MQ_FS.open(MQ_COV_FILE, FILE_O_WRITE);
  if (!f) return;
  uint32_t n = f.size() / sizeof(MQCovRec);
  f.seek(0);
  MQCovRec r;
  int32_t at = -1;
  for (uint32_t i = 0; i < n; i++) {
    if (f.read((uint8_t*)&r, sizeof(r)) != (int)sizeof(r)) break;
    if (r.cell == _cov.cell) { at = (int32_t)i; break; }
  }
  if (at >= 0) {                              // merge: best signal, packets added up, latest day
    if (_cov.rssi > r.rssi) r.rssi = _cov.rssi;
    if (_cov.snr_x4 > r.snr_x4) r.snr_x4 = _cov.snr_x4;
    r.count = (uint8_t)(r.count + _cov.count > 255 ? 255 : r.count + _cov.count);
    if (_cov.day > r.day) r.day = _cov.day;
    f.seek(at * sizeof(MQCovRec));
    f.write((const uint8_t*)&r, sizeof(r));
  } else if (n < MQ_COV_MAX) {
    f.seek(n * sizeof(MQCovRec));
    f.write((const uint8_t*)&_cov, sizeof(_cov));
  }
  f.close();
  _cov.count = 0;                             // counted now; best signal stays for later merges
#endif
}

int MeshQuest::coverageCount() const {
#ifdef MQ_HAS_FS
  File f = MQ_FS.open(MQ_COV_FILE, FILE_O_READ);
  if (!f) return 0;
  int n = f.size() / sizeof(MQCovRec);
  f.close();
  return n;
#else
  return 0;
#endif
}

// marks squares in the view where the signal was weak or nothing was heard
int MeshQuest::loadCoverageWeak(int32_t row0, int32_t col0, int w, int h, uint8_t* bits) {
  memset(bits, 0, (w * h + 7) / 8);
  int found = 0;
#ifdef MQ_HAS_FS
  covFlush();
  File f = MQ_FS.open(MQ_COV_FILE, FILE_O_READ);
  if (!f) return 0;
  MQCovRec r;
  while (f.read((uint8_t*)&r, sizeof(r)) == (int)sizeof(r)) {
    if (!covWeak(r)) continue;
    int32_t row = (int16_t)(r.cell >> 16), col = (int16_t)(r.cell & 0xFFFF);
    int32_t dr = row - row0, dc = col - col0;
    if (dr < 0 || dr >= h || dc < 0 || dc >= w) continue;
    int bit = dr * w + dc;
    bits[bit >> 3] |= 1 << (bit & 7);
    found++;
  }
  f.close();
#endif
  return found;
}

bool MeshQuest::covWeak(const MQCovRec& r) {
  return r.count == 0 || r.snr_x4 < MQ_COV_WEAK_SNR * 4;
}

// =============================================================================
// Backup and restore over USB serial. One text line carries everything:
//   MQB1:<hex of sections>:<crc32 as 8 hex digits>\n
// Each section is: id (1 save, 2 nodes, 3 grid squares), length (4 bytes, LSB
// first), then the file's bytes. A restore is written to temporary files and
// only replaces the real ones once the whole line has arrived and checks out.
// =============================================================================
#ifdef MQ_BACKUP
static const char HEXD[] = "0123456789abcdef";
// sections: 1 save, 2 nodes, 3 grid squares, 4 Adventure Journal, 5 coverage log
#define MQ_SECTIONS 5
static const char* const SECTION_FILES[MQ_SECTIONS + 1] = { NULL, MQ_SAVE_FILE, MQ_NODES_FILE, MQ_GRID_FILE, MQ_JOURNAL_FILE, MQ_COV_FILE };
static const uint32_t SECTION_MAX[MQ_SECTIONS + 1] = { 0, 4096, 2 + MQ_MAX_NODES * sizeof(MQNode), 1048576UL,
                                                      (MQ_JOURNAL_MAX + 1) * sizeof(MQJournal), MQ_COV_MAX * sizeof(MQCovRec) };

static uint32_t crc32Byte(uint32_t crc, uint8_t b) {
  crc ^= b;
  for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1)));
  return crc;
}

static void tmpName(char* buf, int sec) {
  snprintf(buf, 24, "%s%s", SECTION_FILES[sec], MQ_TMP_SUFFIX);
}

bool MeshQuest::sendBackup() {
  if (!Serial) return false;                     // nothing listening on USB
  giveTrophy(MQT_SAFE_KEEPING);                  // before the files are written, so the backup has it
  _dirty_save = _dirty_nodes = true;
  saveNow();                                     // make the files current first

  uint32_t crc = 0xFFFFFFFFUL;
  char out[130];
  int n = 0;
  auto emit = [&](uint8_t b) {
    crc = crc32Byte(crc, b);
    out[n++] = HEXD[b >> 4];
    out[n++] = HEXD[b & 15];
    if (n >= 128) { Serial.write((const uint8_t*)out, n); n = 0; }
  };

  Serial.write((const uint8_t*)"MQB1:", 5);
  for (int sec = 1; sec <= MQ_SECTIONS; sec++) {
    File f = MQ_FS.open(SECTION_FILES[sec], FILE_O_READ);
    uint32_t len = f ? f.size() : 0;
    emit((uint8_t)sec);
    for (int i = 0; i < 4; i++) emit((uint8_t)(len >> (8 * i)));
    uint8_t buf[64];
    uint32_t left = len;
    while (f && left > 0) {
      int r = f.read(buf, left < sizeof(buf) ? left : sizeof(buf));
      if (r <= 0) break;
      for (int i = 0; i < r; i++) emit(buf[i]);
      left -= r;
    }
    while (left > 0) { emit(0); left--; }        // file shrank while reading: keep the length honest
    if (f) f.close();
  }
  if (n) Serial.write((const uint8_t*)out, n);
  crc ^= 0xFFFFFFFFUL;
  char tail[12];
  tail[0] = ':';
  for (int i = 0; i < 8; i++) tail[1 + i] = HEXD[(crc >> (28 - 4 * i)) & 15];
  tail[9] = '\n';
  Serial.write((const uint8_t*)tail, 10);
  return true;
}

static File    s_rs_file(MQ_FS);
static bool    s_rs_open = false;
static uint8_t s_rs_buf[64];
static int     s_rs_buf_n = 0;

static void rsFlush() {
  if (s_rs_open && s_rs_buf_n) s_rs_file.write(s_rs_buf, s_rs_buf_n);
  s_rs_buf_n = 0;
}

static void rsClose() {
  rsFlush();
  if (s_rs_open) s_rs_file.close();
  s_rs_open = false;
}

static void rsRemoveTmp() {
  char name[24];
  for (int sec = 1; sec <= MQ_SECTIONS; sec++) { tmpName(name, sec); MQ_FS.remove(name); }
}

void MeshQuest::restoreBegin() {
  rsClose();
  rsRemoveTmp();
  _rs_state = 0; _rs_prefix_n = 0; _rs_nib = -1; _rs_hdr_n = 0; _rs_sec = 0; _rs_got = 0;
  _rs_left = 0; _rs_crc = 0xFFFFFFFFUL; _rs_crc_rx = 0; _rs_crc_n = 0; _rs_bytes = 0;
  Serial.write((const uint8_t*)"MQREADY\n", 8);
}

void MeshQuest::restoreCancel() {
  rsClose();
  rsRemoveTmp();
  _rs_state = 0;
}

// one decoded payload byte: section headers, then file contents
void MeshQuest::rsByte(uint8_t b) {
  _rs_crc = crc32Byte(_rs_crc, b);
  _rs_bytes++;
  if (_rs_state != 1) return;
  if (_rs_left > 0) {
    s_rs_buf[s_rs_buf_n++] = b;
    if (s_rs_buf_n == sizeof(s_rs_buf)) rsFlush();
    if (--_rs_left == 0) { rsClose(); _rs_got |= 1 << _rs_sec; _rs_hdr_n = 0; }
    return;
  }
  _rs_hdr[_rs_hdr_n++] = b;
  if (_rs_hdr_n < 5) return;
  _rs_hdr_n = 0;
  _rs_sec = _rs_hdr[0];
  _rs_left = (uint32_t)_rs_hdr[1] | ((uint32_t)_rs_hdr[2] << 8) | ((uint32_t)_rs_hdr[3] << 16) | ((uint32_t)_rs_hdr[4] << 24);
  if (_rs_sec < 1 || _rs_sec > MQ_SECTIONS || _rs_left > SECTION_MAX[_rs_sec]) { _rs_state = 9; return; }
  char name[24];
  tmpName(name, _rs_sec);
  MQ_FS.remove(name);
  s_rs_open = s_rs_file.open(name, FILE_O_WRITE);
  if (!s_rs_open) { _rs_state = 9; return; }
  if (_rs_left == 0) { rsClose(); _rs_got |= 1 << _rs_sec; }
}

static int hexVal(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

int MeshQuest::restorePoll() {
  static const char PREFIX[] = "MQB1:";
  while (Serial.available() > 0) {
    int c = Serial.read();
    if (c < 0) break;
    if (_rs_state == 0) {                          // wait for the start of a backup line
      if (c == PREFIX[_rs_prefix_n]) {
        if (++_rs_prefix_n == 5) { _rs_state = 1; _rs_nib = -1; }
      } else {
        _rs_prefix_n = (c == 'M') ? 1 : 0;
      }
    } else if (_rs_state == 1) {                   // payload
      if (c == ':') {
        if (_rs_nib >= 0 || _rs_left > 0 || _rs_hdr_n > 0) _rs_state = 9;   // cut short
        else _rs_state = 2;
      } else {
        int v = hexVal(c);
        if (v < 0) { if (c != '\r' && c != '\n') _rs_state = 9; continue; }
        if (_rs_nib < 0) _rs_nib = v;
        else { rsByte((uint8_t)((_rs_nib << 4) | v)); _rs_nib = -1; }
      }
    } else if (_rs_state == 2) {                   // checksum
      int v = hexVal(c);
      if (v >= 0 && _rs_crc_n < 8) { _rs_crc_rx = (_rs_crc_rx << 4) | v; _rs_crc_n++; }
      else if ((c == '\n' || c == '\r') && _rs_crc_n == 8) {
        bool ok = (_rs_crc ^ 0xFFFFFFFFUL) == _rs_crc_rx && (_rs_got & 2);
        char name[24];
        if (ok) {                                  // the save must really be a MeshQuest save
          tmpName(name, 1);
          File f = MQ_FS.open(name, FILE_O_READ);
          uint32_t magic = 0;
          ok = f && f.read((uint8_t*)&magic, 4) == 4 && magic == MQ_MAGIC;
          if (f) f.close();
        }
        if (!ok) { rsRemoveTmp(); _rs_state = 9; Serial.write((const uint8_t*)"MQERR\n", 6); return -1; }
        _cov_live = false;                         // don't merge the old square into the restored log
        for (int sec = 1; sec <= MQ_SECTIONS; sec++) {
          if (!(_rs_got & (1 << sec))) {
            if (sec == 4) MQ_FS.remove(MQ_JOURNAL_FILE);   // an older backup: its journal wasn't kept
            continue;                                      // (a missing coverage log leaves this one alone)
          }
          tmpName(name, sec);
          MQ_FS.remove(SECTION_FILES[sec]);
          MQ_FS.rename(name, SECTION_FILES[sec]);
        }
        load();
        _repeater_heard_at = 0; _have_cell = false; _relay_tag_count = 0;
        for (int i = 0; i < 16; i++) _recent_cells[i] = 0;
        _rs_state = 3;
        Serial.write((const uint8_t*)"MQOK\n", 5);
        return 1;
      } else { _rs_state = 9; }
    }
    if (_rs_state == 9) {
      rsClose();
      rsRemoveTmp();
      Serial.write((const uint8_t*)"MQERR\n", 6);
      return -1;
    }
  }
  return _rs_state == 3 ? 1 : 0;
}
#endif // MQ_BACKUP

// =============================================================================
// Drawing: the avatar is a stick figure built from simple shapes
// =============================================================================
static void px(DisplayDriver& d, int x, int y) { d.fillRect(x, y, 1, 1); }

static void line(DisplayDriver& d, int x0, int y0, int x1, int y1) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    px(d, x0, y0);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

// circle outline; 'part' bit mask: 1 top half, 2 bottom half, 4 left half, 8 right half (0 = whole)
static void circle(DisplayDriver& d, int cx, int cy, int r, uint8_t part = 0) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    int pts[8][2] = { {x, y}, {y, x}, {-y, x}, {-x, y}, {-x, -y}, {-y, -x}, {y, -x}, {x, -y} };
    for (int i = 0; i < 8; i++) {
      int ox = pts[i][0], oy = pts[i][1];
      if (part & 1 && oy > 0) continue;
      if (part & 2 && oy < 0) continue;
      if (part & 4 && ox > 0) continue;
      if (part & 8 && ox < 0) continue;
      px(d, cx + ox, cy + oy);
    }
    y++;
    if (err < 0) err += 2 * y + 1; else { x--; err += 2 * (y - x) + 1; }
  }
}

// The bandit fight's little hero: your class, cloak and weapon in an 18 x 18 box, facing the arrows.
//   head centre (9,5) r 2, neck (9,8), hips (9,13), feet (6,18)/(12,18), right hand (13,11)
void MeshQuest::drawMiniAvatar(DisplayDriver& d, int x, int y, uint8_t cls, uint8_t rank, uint8_t weapon) const {
  d.setColor(UIColor::primary_txt);
  const int cx = x + 9, hy = y + 5;
  const int rx = x + 13, ry = y + 10;              // right hand, towards the arrows
  const int lx = x + 5,  ly = y + 11;              // left hand
  // cloak or armour from Adept rank
  if (rank >= MQ_ADEPT && cls < MQ_CLASS_COUNT) {
    switch (cls) {
      case MQ_RANGER:    line(d, cx - 1, y + 8, cx - 4, y + 14); line(d, cx + 1, y + 8, cx + 4, y + 14); break;
      case MQ_ROGUE:     line(d, cx - 1, y + 8, cx - 5, y + 17); line(d, cx + 1, y + 8, cx + 5, y + 17); break;
      case MQ_MAGE:      line(d, cx - 1, y + 8, cx - 4, y + 17); line(d, cx + 1, y + 8, cx + 4, y + 17); line(d, cx - 4, y + 17, cx + 4, y + 17); break;
      case MQ_ARTIFICER: d.drawRect(cx - 2, y + 10, 5, 5); break;            // apron
      case MQ_PALADIN:   line(d, cx - 1, y + 8, cx - 4, y + 15); line(d, cx + 1, y + 8, cx + 4, y + 15); line(d, cx - 4, y + 15, cx + 4, y + 15); break;
      case MQ_HERALD:    line(d, cx - 1, y + 8, cx - 3, y + 12); line(d, cx + 1, y + 8, cx + 3, y + 12); break;
    }
  }
  // body
  circle(d, cx, hy, 2);
  line(d, cx, y + 8, cx, y + 13);                  // spine
  line(d, cx, y + 9, lx, ly);                      // arms
  line(d, cx, y + 9, rx, ry);
  line(d, cx, y + 13, x + 6, y + 18);              // legs
  line(d, cx, y + 13, x + 12, y + 18);
  // hat
  switch (cls) {
    case MQ_RANGER:    line(d, cx - 4, y + 3, cx + 4, y + 3); d.fillRect(cx - 2, y + 1, 5, 2); px(d, cx + 3, y); break;
    case MQ_ROGUE:     circle(d, cx, hy, 3, 1); line(d, cx - 3, hy, cx - 2, y + 8); line(d, cx + 3, hy, cx + 2, y + 8); break;
    case MQ_MAGE:      line(d, cx - 3, y + 3, cx + 3, y + 3); line(d, cx - 2, y + 3, cx + 1, y - 2); line(d, cx + 2, y + 3, cx + 1, y - 2); break;
    case MQ_ARTIFICER: d.fillRect(cx - 2, y + 2, 5, 1); px(d, cx - 1, hy); px(d, cx + 1, hy); break;
    case MQ_PALADIN:
      d.setColor(UIColor::window_bkg); d.fillRect(cx - 3, y + 2, 7, 6);
      d.setColor(UIColor::primary_txt); d.drawRect(cx - 3, y + 2, 7, 6); line(d, cx - 1, y + 4, cx + 1, y + 4); px(d, cx, y + 5);
      break;
    case MQ_HERALD:    line(d, cx - 3, y + 3, cx + 3, y + 3); line(d, cx - 2, y + 3, cx + 2, y + 1); line(d, cx - 3, y + 3, cx - 5, y + 5); break;
  }
  // weapon: starter (1), Scout notch (2), Veteran weapon (3)
  if (weapon > 0) {
    switch (cls) {
      case MQ_RANGER:
        circle(d, rx, ry, weapon >= 3 ? 5 : 4, 8);
        line(d, rx, ry - (weapon >= 3 ? 5 : 4), rx, ry + (weapon >= 3 ? 5 : 4));
        break;
      case MQ_ROGUE:
        line(d, rx, ry, rx + 3, ry - 3);
        if (weapon >= 3) line(d, lx, ly, lx - 2, ly - 3);
        break;
      case MQ_MAGE:
        if (weapon >= 3) { line(d, rx, y + 3, rx, y + 17); circle(d, rx, y + 2, 1); }
        else { line(d, rx, ry, rx + 3, ry - 3); px(d, rx + 4, ry - 4); }
        break;
      case MQ_ARTIFICER:
        if (weapon >= 3) { line(d, rx, ry + 2, rx, ry - 5); d.fillRect(rx - 1, ry - 7, 3, 2); }
        else { line(d, rx, ry, rx + 3, ry - 3); px(d, rx + 4, ry - 4); px(d, rx + 3, ry - 4); }
        break;
      case MQ_PALADIN:
        d.drawRect(lx - 3, ly - 2, 3, 5);              // shield on the left arm
        if (weapon >= 3) { line(d, rx, ry, rx, ry - 7); line(d, rx - 1, ry - 2, rx + 1, ry - 2); }
        else line(d, rx, ry, rx, ry - 4);
        break;
      case MQ_HERALD:
        if (weapon >= 3) { line(d, rx, ry + 3, rx, y); d.drawRect(rx + 1, y, 4, 3); }
        else { line(d, rx, ry, rx + 3, ry - 1); line(d, rx + 3, ry - 2, rx + 3, ry + 1); }
        break;
    }
    if (weapon == 2) px(d, rx - 1, ry + 1);         // Scout upgrade notch
  }
}

// Figure layout inside a 44 x 80 box:
//   head centre (22,22) r 6, neck (22,29), hips (22,52), feet (14,74)/(30,74)
//   left hand (11,45), right hand (33,43)
// Small 7x7 icons for the top bar: a tuning fork, a satellite and a raven
static void iconTuning(DisplayDriver& d, int x, int y) {
  d.fillRect(x + 1, y, 1, 4); d.fillRect(x + 5, y, 1, 4); d.fillRect(x + 1, y + 4, 5, 1); d.fillRect(x + 3, y + 5, 1, 3);
}
static void iconSatellite(DisplayDriver& d, int x, int y) {
  d.fillRect(x + 2, y + 2, 3, 3); d.fillRect(x, y + 3, 2, 1); d.fillRect(x + 5, y + 3, 2, 1);
  d.fillRect(x, y + 1, 1, 5); d.fillRect(x + 6, y + 1, 1, 5);
}
static void iconRaven(DisplayDriver& d, int x, int y) {
  d.fillRect(x, y + 1, 1, 1); d.fillRect(x + 1, y + 2, 1, 1); d.fillRect(x + 2, y + 3, 3, 2);
  d.fillRect(x + 5, y + 2, 1, 1); d.fillRect(x + 6, y + 1, 1, 1); d.fillRect(x + 5, y + 4, 2, 1);
}

int MeshQuest::drawWaitingIcons(DisplayDriver& d, int right_x, int y) {
  if (!_save.enabled) return right_x;
  static const uint8_t TYPES[3] = { MQ_GAME_RAVEN, MQ_GAME_LOCK, MQ_GAME_TUNING };   // drawn right to left
  int x = right_x;
  for (int i = 0; i < 3; i++) {
    int n = pendingCount(TYPES[i]);
    if (!n) continue;
    char num[4];
    snprintf(num, sizeof(num), "%d", n > 9 ? 9 : n);
    x -= 6;
    d.setColor(UIColor::title_bkg);
    d.fillRect(x - 9, y, 15, 10);                           // clear behind it, over a long node name
    d.setColor(UIColor::title_txt);
    d.setCursor(x, y + 2);
    d.print(num);
    x -= 8;
    if (TYPES[i] == MQ_GAME_TUNING) iconTuning(d, x, y + 1);
    else if (TYPES[i] == MQ_GAME_LOCK) iconSatellite(d, x, y + 1);
    else iconRaven(d, x, y + 1);
    x -= 2;
  }
  return x;
}

// A merchant's cart, or a bandit's bow with an arrow
void MeshQuest::drawEncounterArt(DisplayDriver& d, int x, int y, uint8_t type) const {
  d.setColor(UIColor::primary_txt);
  if (type == MQ_ENC_MERCHANT) {
    d.drawRect(x + 4, y + 10, 26, 12);                      // cart
    line(d, x + 4, y + 10, x + 17, y + 2); line(d, x + 17, y + 2, x + 30, y + 10);   // canopy
    circle(d, x + 10, y + 24, 3); circle(d, x + 24, y + 24, 3);                      // wheels
    line(d, x + 30, y + 16, x + 38, y + 14);                                         // handle
    d.fillRect(x + 9, y + 13, 3, 3); d.fillRect(x + 15, y + 13, 3, 3); d.fillRect(x + 21, y + 13, 3, 3);   // wares
  } else {
    circle(d, x + 8, y + 14, 12, 8);                        // bow
    line(d, x + 8, y + 2, x + 8, y + 26);                   // string
    line(d, x + 8, y + 14, x + 38, y + 14);                 // arrow
    line(d, x + 38, y + 14, x + 34, y + 11); line(d, x + 38, y + 14, x + 34, y + 17);
    line(d, x + 10, y + 14, x + 7, y + 11); line(d, x + 10, y + 14, x + 7, y + 17);   // fletching
  }
}

void MeshQuest::drawAvatar(DisplayDriver& d, int x, int y, uint8_t cls, uint8_t rank, uint8_t weapon, bool animate, uint8_t pose) const {
  // frame ticks every 400 ms while animating; pose: MQ_POSE_* (stand, look up, cheer, sit, sleep)
  uint32_t frame = animate ? millis() / 400 : 0;
  const bool seated = pose == MQ_POSE_SIT || pose == MQ_POSE_SLEEP;
  const bool still = pose == MQ_POSE_STAND && animate;      // idle touches only while just standing
  d.setColor(UIColor::primary_txt);
  // upper body offset: seated drops it 12 px; standing breathes 1 px every 800 ms
  const int uy = seated ? 12 : (animate && pose != MQ_POSE_CHEER ? (int)((frame >> 1) & 1) : 0);
  auto Y = [&](int k) { return y + uy + k; };
  const int hem_max = seated ? y + 66 : y + 74;            // cloaks pool at the hips when seated
  auto bot = [&](int k) { int v = y + uy + k; return v > hem_max ? hem_max : v; };
  const int hx = x + 22;
  int hdx = 0, hdy = 0;                                      // head offset: lifts to look, droops to sleep
  if (pose == MQ_POSE_LOOK) hdy = -2;
  if (pose == MQ_POSE_SLEEP) { hdx = 2; hdy = 2; }
  const int gx = hx + hdx;                                   // head and hat centre x
  auto H = [&](int k) { return y + uy + hdy + k; };
  const int hy = H(22);

  // hands: standing, cheering (arms up) or resting on the knees
  int lx = x + 11, ly = Y(45), rx = x + 33, ry = Y(43);
  if (pose == MQ_POSE_CHEER) { lx = x + 8; ly = Y(24); rx = x + 36; ry = Y(25); }
  if (seated) { lx = x + 9; ly = Y(50); rx = x + 35; ry = Y(48); }
  const bool show_weapon = weapon > 0 && pose != MQ_POSE_SLEEP;   // laid down while asleep
  const int stir = (still || (animate && seated)) ? (int)((frame >> 1) & 1) : 0;

  // ---- cloak / armour (Adept), drawn first so it sits behind the body ----
  if (rank >= MQ_ADEPT && cls < MQ_CLASS_COUNT) {
    switch (cls) {
      case MQ_RANGER:     // short cloak with a ragged, leafy hem
        line(d, hx - 3, Y(31), hx - 11, bot(58)); line(d, hx + 3, Y(31), hx + 11, bot(58));
        for (int i = -11; i < 11; i += 4) { line(d, hx + i, bot(58), hx + i + 2, bot(61)); line(d, hx + i + 2, bot(61), hx + i + 4, bot(58)); }
        break;
      case MQ_ROGUE: {    // long tattered cloak that flutters
        int f = animate && (frame & 1) ? 2 : 0;
        line(d, hx - 3, Y(31), hx - 13 - f, bot(70)); line(d, hx + 3, Y(31), hx + 13 + f, bot(70));
        for (int i = -13 - f; i < 13 + f; i += 3) line(d, hx + i, bot(70), hx + i + 1, bot(67 + (i & 3)));
        break;
      }
      case MQ_MAGE:       // long robe-cloak with a star pattern
        line(d, hx - 3, Y(31), hx - 12, bot(72)); line(d, hx + 3, Y(31), hx + 12, bot(72));
        line(d, hx - 12, bot(72), hx + 12, bot(72));
        px(d, hx - 6, bot(50)); px(d, hx + 6, bot(58)); px(d, hx - 4, bot(64)); px(d, hx + 5, Y(42));
        break;
      case MQ_ARTIFICER:  // work apron
        d.drawRect(hx - 5, Y(38), 11, seated ? 10 : 18);
        line(d, hx - 5, Y(38), hx - 3, Y(30)); line(d, hx + 5, Y(38), hx + 3, Y(30));
        break;
      case MQ_PALADIN:    // cape with a cross emblem, its hem stirring
        line(d, hx - 3, Y(31), hx - 12 - stir, bot(64)); line(d, hx + 3, Y(31), hx + 12 + stir, bot(64));
        line(d, hx - 12 - stir, bot(64), hx + 12 + stir, bot(64));
        line(d, hx - 3, Y(42), hx + 3, Y(42)); line(d, hx, Y(38), hx, Y(48));
        break;
      case MQ_HERALD:     // short cape with a scalloped edge
        line(d, hx - 3, Y(31), hx - 10, bot(50)); line(d, hx + 3, Y(31), hx + 10, bot(50));
        for (int i = -10; i < 10; i += 5) circle(d, hx + i + 2, bot(50), 2, 2);
        break;
    }
  }

  // ---- body ----
  circle(d, gx, hy, 6);
  line(d, hx, Y(29), hx, Y(52));                   // spine
  line(d, hx, Y(34), lx, ly);                      // left arm
  line(d, hx, Y(34), rx, ry);                      // right arm
  if (seated) {                                    // sitting cross-legged on the ground
    line(d, hx, Y(52), x + 6, y + 70); line(d, x + 6, y + 70, x + 20, y + 74);
    line(d, hx, Y(52), x + 38, y + 70); line(d, x + 38, y + 70, x + 24, y + 74);
    line(d, x + 20, y + 74, x + 24, y + 74);
  } else {
    line(d, hx, Y(52), x + 14, y + 74);            // left leg
    line(d, hx, Y(52), x + 30, y + 74);            // right leg
  }

  // ---- hat ----
  switch (cls) {
    case MQ_RANGER: {   // wide-brim hat with a feather that sways
      int s = stir;
      line(d, gx - 11, H(15), gx + 11, H(15));
      d.fillRect(gx - 6, H(9), 12, 6);
      line(d, gx + 6, H(10), gx + 12 + s, H(3)); line(d, gx + 7, H(10), gx + 12 + s, H(4));
      break;
    }
    case MQ_ROGUE:      // deep hood that shades the face
      circle(d, gx, hy, 9, 1);
      line(d, gx - 9, hy, hx - 6, Y(31)); line(d, gx + 9, hy, hx + 6, Y(31));
      d.fillRect(gx - 5, hy - 5, 11, 4);
      break;
    case MQ_MAGE:       // pointed wizard hat with a star that twinkles
      line(d, gx - 9, H(16), gx + 9, H(16));
      line(d, gx - 6, H(16), gx + 2, H(1)); line(d, gx + 6, H(16), gx + 2, H(1));
      px(d, gx, H(10));
      if (!still || (frame & 1)) { px(d, gx - 1, H(10)); px(d, gx + 1, H(10)); px(d, gx, H(9)); px(d, gx, H(11)); }
      break;
    case MQ_ARTIFICER:  // leather cap with the goggles worn on the head
      d.fillRect(gx - 4, hy - 6, 9, 2);                 // cap crown
      line(d, gx - 6, hy - 1, gx + 6, hy - 1);          // goggle strap
      circle(d, gx - 3, hy - 1, 2); circle(d, gx + 3, hy - 1, 2);
      if (still && frame % 8 == 0) { px(d, gx - 4, hy - 2); px(d, gx + 2, hy - 2); }   // a glint off the lenses
      break;
    case MQ_PALADIN:    // knight's helm with a T-shaped visor
      d.setColor(UIColor::window_bkg);
      d.fillRect(gx - 7, hy - 7, 15, 15);
      d.setColor(UIColor::primary_txt);
      d.drawRect(gx - 7, hy - 7, 15, 15);
      line(d, gx - 4, hy - 1, gx + 4, hy - 1); line(d, gx, hy - 1, gx, hy + 4);
      break;
    case MQ_HERALD:     // floppy bard's hat whose tail flops
      line(d, gx - 8, H(16), gx + 8, H(16));
      line(d, gx - 8, H(16), gx - 4, H(10)); line(d, gx - 4, H(10), gx + 6, H(9));
      line(d, gx + 6, H(9), gx + 8, H(16)); line(d, gx - 8, H(16), gx - 11 - stir, H(19) + stir);
      break;
  }

  // ---- weapon, held in the right hand (rx, ry) ----
  if (show_weapon) {
    int wy = ry;
    bool flip = still && frame % 15 < 2;          // Rogue: flips the dagger now and then
    bool draw = still && frame % 16 < 2;          // Ranger: draws the bowstring now and then
    if (cls == MQ_ARTIFICER && still && frame % 12 == 0) wy -= 3;   // a tap of the wrench or hammer
    switch (cls) {
      case MQ_RANGER: {
        int r = weapon >= 3 ? 13 : 8;
        circle(d, rx, wy, r, 8);
        if (draw) { line(d, rx, wy - r, rx - 4, wy); line(d, rx - 4, wy, rx, wy + r); }
        else      line(d, rx, wy - r, rx, wy + r);
        break;
      }
      case MQ_ROGUE:
        if (flip) { line(d, rx, wy, rx + 6, wy + 6); line(d, rx + 1, wy + 3, rx + 3, wy + 1); }
        else      { line(d, rx, wy, rx + 6, wy - 6); line(d, rx + 1, wy - 3, rx + 3, wy - 1); }
        if (weapon >= 3) { line(d, lx, ly, lx - 6, ly - 6); line(d, lx - 3, ly - 1, lx - 1, ly - 3); }
        break;
      case MQ_MAGE:
        if (weapon >= 3) {
          line(d, rx, wy - 26, rx, wy + 30 > y + 74 ? y + 74 : wy + 30); circle(d, rx, wy - 28, 2);
          if (still && (frame & 2)) circle(d, rx, wy - 28, 4, 1);       // the crystal glows
        } else {
          line(d, rx, wy, rx + 7, wy - 7); px(d, rx + 8, wy - 8);
          if (still && (frame & 2)) { px(d, rx + 9, wy - 8); px(d, rx + 8, wy - 9); px(d, rx + 7, wy - 8); px(d, rx + 8, wy - 7); }
        }
        break;
      case MQ_ARTIFICER:
        if (weapon >= 3) { line(d, rx, wy + 4, rx, wy - 10); d.fillRect(rx - 3, wy - 13, 7, 4); }
        else             { line(d, rx, wy, rx + 6, wy - 6); circle(d, rx + 7, wy - 7, 2, 1); }
        break;
      case MQ_PALADIN: {
        d.drawRect(lx - 7, ly - 4, 7, 10);                                  // shield on the left arm
        if (still) { int g = frame % 6; if (g < 4) { px(d, lx - 6 + g, ly - 3 + g * 2); px(d, lx - 5 + g, ly - 3 + g * 2); } }   // a glint crosses it
        if (weapon >= 3) { line(d, rx, wy, rx, wy - 16); line(d, rx - 3, wy - 3, rx + 3, wy - 3); }
        else             { line(d, rx, wy, rx, wy - 8); circle(d, rx, wy - 10, 2); }
        break;
      }
      case MQ_HERALD:
        if (weapon >= 3) {
          line(d, rx, wy + 6, rx, wy - 22);
          if (still && (frame & 2)) {                                    // the banner ripples
            line(d, rx + 1, wy - 22, rx + 10, wy - 21); line(d, rx + 1, wy - 16, rx + 10, wy - 15);
            line(d, rx + 10, wy - 21, rx + 10, wy - 15);
          } else d.drawRect(rx + 1, wy - 22, 9, 6);
        } else { line(d, rx, wy, rx + 6, wy - 2); line(d, rx + 6, wy - 5, rx + 6, wy + 1); line(d, rx, wy, rx + 6, wy - 5); }
        break;
    }
    if (weapon == 2) px(d, rx - 1, ry + 1);   // Scout upgrade notch
  }

  // ---- class accessory (Champion) ----
  if (rank >= MQ_CHAMPION) {
    switch (cls) {
      case MQ_RANGER:    line(d, hx - 6, Y(30), hx - 10, Y(44)); line(d, hx - 4, Y(30), hx - 8, Y(44)); break; // quiver
      case MQ_ROGUE:     circle(d, hx - 4, Y(54), 2); break;                                              // coin pouch
      case MQ_MAGE:      d.drawRect(x + 1, Y(20) + (int)(frame & 1), 6, 5); break;                        // floating book
      case MQ_ARTIFICER: line(d, hx + 2, Y(50), hx + 6, Y(56)); break;                                   // wrench in belt
      case MQ_PALADIN:   line(d, hx - 3, Y(52), hx - 3, Y(55)); d.drawRect(hx - 5, Y(55), 4, 4); break; // lantern
      case MQ_HERALD:    d.drawRect(lx - 3, ly - 1, 3, 7); break;                                       // scroll
    }
  }

  // ---- Legend flourish, a small animation ----
  if (rank >= MQ_LEGEND && pose != MQ_POSE_SLEEP) {
    switch (cls) {
      case MQ_RANGER:    // compass rose spinning above the head
        if (frame & 1) { line(d, gx - 3, H(1), gx + 3, H(1)); line(d, gx, H(-2), gx, H(4)); }
        else           { line(d, gx - 2, H(-1), gx + 2, H(3)); line(d, gx - 2, H(3), gx + 2, H(-1)); }
        break;
      case MQ_ROGUE:     // trail of dotted shadow footsteps
        for (int i = 0; i < 4; i++) px(d, x + 2 + ((i * 6 + frame * 2) % 24), y + 77 - (i & 1));
        break;
      case MQ_MAGE: {    // sparks orbiting the staff's crystal
        static const int8_t ox[4] = { 4, 0, -4, 0 }, oy[4] = { 0, 4, 0, -4 };
        int k = frame % 4;
        px(d, rx + ox[k], ry - 28 + oy[k]); px(d, rx - ox[k], ry - 28 - oy[k]);
        break;
      }
      case MQ_ARTIFICER: // tiny gears turning on the back
        circle(d, hx - 9, Y(36), 2); circle(d, hx - 9, Y(42), 2);
        px(d, hx - 9 + ((frame & 1) ? 3 : -3), Y(36)); px(d, hx - 9, Y(42) + ((frame & 1) ? -3 : 3));
        break;
      case MQ_PALADIN:   // soft halo above the helm
        line(d, gx - 5 - (int)(frame & 1), H(11), gx + 5 + (int)(frame & 1), H(11));
        break;
      case MQ_HERALD: {  // music notes drifting up from the horn
        int ny = ry - 8 - (frame % 4) * 3;
        px(d, rx + 9, ny); px(d, rx + 10, ny); line(d, rx + 10, ny, rx + 10, ny - 4);
        break;
      }
    }
  }

  // ---- reactions and rest ----
  if (pose == MQ_POSE_LOOK) {                       // "!" beside the head: heard something new
    line(d, x + 40, Y(2), x + 40, Y(8)); px(d, x + 40, Y(10));
  }
  if (pose == MQ_POSE_CHEER && (frame & 1)) {       // little sparkles by the raised hands
    px(d, lx - 2, ly - 3); px(d, lx + 2, ly - 5); px(d, rx + 2, ry - 3); px(d, rx - 2, ry - 5);
  }
  if (pose == MQ_POSE_SLEEP) {
    // a small campfire by the feet, its flame flickering
    line(d, x + 38, y + 77, x + 46, y + 74); line(d, x + 38, y + 74, x + 46, y + 77);
    int f = (int)(frame & 1);
    line(d, x + 39, y + 73, x + 42, y + 66 - f); line(d, x + 42, y + 66 - f, x + 45, y + 73);
    px(d, x + 42, y + 71); px(d, x + 42, y + 70 - f);
    // and a drifting "z Z" above the drooping head
    int zy = H(6) - (int)(frame % 3);
    line(d, gx + 8, zy, gx + 10, zy); line(d, gx + 10, zy, gx + 8, zy + 2); line(d, gx + 8, zy + 2, gx + 10, zy + 2);
    line(d, gx + 12, zy - 6, gx + 16, zy - 6); line(d, gx + 16, zy - 6, gx + 12, zy - 2); line(d, gx + 12, zy - 2, gx + 16, zy - 2);
  }
}

void MeshQuest::react(uint8_t pose, unsigned long ms) {
  // a new-node "look" is not cut short by the Intel cheer that follows it
  if (_react == MQ_POSE_LOOK && pose == MQ_POSE_CHEER && (long)(_react_until - millis()) > 0) return;
  _react = pose; _react_until = millis() + ms;
}

// Called each time the home page is drawn. Unseen for a long while, the avatar
// is found resting (sitting, or asleep by a fire overnight) and gets up.
uint8_t MeshQuest::homePose() {
  unsigned long now = millis();
  if (_home_seen != 0) {
    unsigned long gap = now - _home_seen;
    if (gap >= (unsigned long)MQ_SLEEP_AFTER_HOURS * 3600000UL) { _rest = MQ_POSE_SLEEP; _rest_start = now; _react = 0; }
    else if (gap >= (unsigned long)MQ_REST_AFTER_MINS * 60000UL) { _rest = MQ_POSE_SIT; _rest_start = now; _react = 0; }
  }
  _home_seen = now ? now : 1;
  if (_rest) {
    unsigned long t = now - _rest_start;
    if (_rest == MQ_POSE_SLEEP) {
      if (t < 3200) return MQ_POSE_SLEEP;
      if (t < 4800) return MQ_POSE_SIT;
    } else if (t < 2400) return MQ_POSE_SIT;
    _rest = 0;
  }
  if (_react && (long)(_react_until - now) > 0) return _react;
  _react = 0;
  return MQ_POSE_STAND;
}

int MeshQuest::homeRefreshMs() const {
  return (_save.enabled && _save.cls < MQ_CLASS_COUNT) ? MQ_HOME_ANIM_MILLIS : 5000;
}

// Summary page shown in the home screen's page carousel.
void MeshQuest::renderHomePage(DisplayDriver& d, int top) {
  char buf[32];
  d.setTextSize(1);
  if (!_save.enabled || _save.cls >= MQ_CLASS_COUNT) {
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, top + 6, "MeshQuest");
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, top + 24, _save.enabled ? "Pick your class" : "Game is OFF");
    d.drawTextCentered(d.width() / 2, top + 40, "Press to open");
    return;
  }

  uint8_t rank = getRank();
  drawAvatar(d, 0, top + 4, _save.cls, rank, weaponLevel(), true, homePose());

  const int cx = 48;
  int y = top + 2;
  d.setColor(UIColor::primary_txt);
  d.drawTextLeftAlign(cx, y, className(_save.cls)); y += 11;
  d.setColor(UIColor::secondary_txt);
  d.drawTextLeftAlign(cx, y, rankName(rank)); y += 14;
  d.setColor(UIColor::primary_txt);
  snprintf(buf, sizeof(buf), "%lu Intel", (unsigned long)getIntel());
  d.drawTextLeftAlign(cx, y, buf); y += 11;
  d.setColor(UIColor::secondary_txt);
  uint32_t next = nextRankAt();
  if (next) snprintf(buf, sizeof(buf), "%lu to next", (unsigned long)(next - getIntel()));
  else      snprintf(buf, sizeof(buf), "Top rank");
  d.drawTextEllipsized(cx, y, d.width() - cx, buf); y += 14;
  bool fresh_day = clockValid() && _save.today_day == today();
  snprintf(buf, sizeof(buf), "Today +%lu", (unsigned long)(fresh_day ? _save.today_intel : 0));
  d.drawTextLeftAlign(cx, y, buf); y += 11;
  d.drawTextLeftAlign(cx, y, repeaterFresh() ? "Repeater: yes" : "Repeater: --"); y += 11;
  int waiting = pendingCount();
  if (encounter()) {
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(cx, y, "Encounter!");
  } else if (waiting) {
    d.setColor(UIColor::primary_txt);
    snprintf(buf, sizeof(buf), "Games: %d", waiting);
    d.drawTextLeftAlign(cx, y, buf);
  }
  y += 11;
  if (_save.charms[0] || _save.charms[1] || _save.charms[2]) {
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "AF%u EL%u WS%u", _save.charms[0], _save.charms[1], _save.charms[2]);
    d.drawTextLeftAlign(cx, y, buf);
  }

  y = d.height() - 10;
  if (!clockValid()) {
    d.setColor(UIColor::warning_txt);
    d.drawTextCentered(d.width() / 2, y, "Waiting for clock");
  } else if (_last_event[0]) {
    d.setColor(UIColor::primary_txt);
    d.drawTextEllipsized(0, y, d.width(), _last_event);
  }
}

// =============================================================================
// MeshQuest menu screen
// =============================================================================
#define MQ_MENU_ITEMS 12

// "How to play" pages: a title and a short text each
static const char* const HELP_TITLES[] = { "MeshQuest", "Earning Intel", "Classes", "Ranks and gear",
                                           "Mini-games", "Raven Post", "Encounters", "Shake it", "Switching class", "Tools",
                                           "Scrying Orb", "Bandit Camp", "Journal", "Good to know" };
static const char* const HELP_TEXT[] = {
  "Explore the mesh to earn Intel. Find nodes, visit new map squares and get messages through. Turn the game on and pick a class in this menu.",
  "New node: 10, next day 5, then 1 a day. New map square: 5, while a repeater is heard. Message delivered: 10 +5 a hop, 5 a day. Daily check-in: 5.",
  "+50% bonus: Ranger on squares (after 10 nodes), Rogue night or weak finds, Mage far nodes, Artificer your repeaters, Paladin welcomes, Herald messages.",
  "Ranks: Scout 500, Adept 1,500, Veteran 5,000, Champion 10,000, Legend 15,000. Each adds gear. Your first class action earns a weapon.",
  "Each find pays 1x and waits a day in Mini-games. Play to raise it to 2x. Tuning: keep the box on the signal. Lock: press as pings cross. Practice: free.",
  "Each delivered message sends a raven along its route, one tower per hop. Press as it flies over each tower to catch the updraft. Catch them all for 2x.",
  "9am-9pm a Merchant or Bandits may show up and wait for you. At night: rarer, and often just a dream. Merchant: haggle. Bandits: dodge arrows.",
  "With a motion sensor, shake to try to slip past Bandits (Down works too) or to ask the Merchant for other wares. Once each visit.",
  "Ranks earn tokens to switch class. Novice keeps 25% of your Intel, Journeyman 50%, Master all. Your class feat gives 30 days of free switching.",
  "Coverage map: clears the fog where you have been; hollow squares had weak or no signal. Power saver: GPS every 10 min, or only while moving.",
  "Pick a node and walk toward it. Bars: direct readings, newest right, taller is stronger. The top strip is a compass; the diamond marks your best signal.",
  "Knock down camps with a catapult. Up/Down: angle, Left/Right: power, press: fire. Clear every bandit. Bigger camps open with rank. For glory, not Intel.",
  "Your Journal keeps finds, rank-ups, fights, trophies and each day's new squares. Left/right jump a page; press to read an entry in full.",
  "Mark your repeaters under My repeaters. Back up over USB with the backup page; Start over is there too. While the game is off, it scores and saves nothing."
};
#define HELP_PAGES 14
#define MQ_TOOL_ITEMS 9
#define MAP_W 32
#define MAP_H 28

static void wrapText(DisplayDriver& d, int x, int y, int width, const char* text) {
  // Count characters rather than measuring whole lines: the display's measuring
  // call wraps long text itself, so a too-long line can look like it fits.
  int cw = d.getTextWidth("W");
  int max = cw > 0 ? width / cw : 21;
  if (max > 31) max = 31;
  if (max < 1) max = 1;
  char line[32];
  const char* p = text;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    int avail = (int)strlen(p);
    int len = avail <= max ? avail : max;
    if (len < avail) {                                   // break at the last whole word
      int sp = len;
      while (sp > 0 && p[sp] != ' ') sp--;
      if (sp > 0) len = sp;
    }
    memcpy(line, p, len);
    line[len] = 0;
    d.drawTextLeftAlign(x, y, line);
    p += len;
    y += 10;
  }
}

uint32_t MeshQuestScreen::rnd() {         // xorshift, good enough for wobble phases
  _rng ^= _rng << 13; _rng ^= _rng >> 17; _rng ^= _rng << 5;
  return _rng;
}

// ---- Signal Tuning and Satellite Lock ---------------------------------------
#define LOCK_ZONE_X   96
#define LOCK_GAP_MS   500

static int lockSats(const MQPending& g) { return g.diff > 12 ? 12 : g.diff; }
static int lockSpeed(const MQPending& g) { return 95 - 4 * lockSats(g); }           // pixels per second
static int lockHalfWidth(const MQPending& g) { return 6 + lockSats(g) / 3; }

int MeshQuestScreen::lockX(unsigned long now) const {
  if ((long)(now - _ping_start) < 0) return -100;                                   // between pings
  return 4 + (int)((now - _ping_start) * lockSpeed(_game) / 1000);
}

void MeshQuestScreen::startGame() {
  _gstate = 1;
  _gstart = _glast = millis();
  _rng = (uint32_t)_gstart * 2654435761UL + _game.at + 1;
  rnd(); rnd();
  _cursor = 64; _target = 64;
  _samples = _inzone = 0;
  _ping = 0; _hits = 0; _judged = 0;
  _pings = MQ_LOCK_PINGS;
  _ping_start = _gstart + LOCK_GAP_MS;
  _tick_at = 0;
  if (_game.game == MQ_GAME_BANDIT) sound(MQ_SND_BANDITS);   // the suspense before the arrows
  if (_game.game == MQ_GAME_BANDIT) {            // arrows in three lanes
    _pings = MQ_BANDIT_ARROWS;
    _lane = 1;
    for (int i = 0; i < MQ_BANDIT_ARROWS && i < 12; i++) _arrow_lane[i] = rnd() % 3;
  }
  if (_game.game == MQ_GAME_HAGGLE) _cursor = 8;
  if (_game.game == MQ_GAME_RAVEN) {             // one tower per hop, at least 3
    int towers = _game.diff + 2;
    _pings = towers < 3 ? 3 : (towers > 8 ? 8 : towers);
    _cursor = 2;                                 // the raven's height, 0 (ground) to 3
    _target = 0;                                 // how far the scenery has scrolled
  }
}

#define RAVEN_X       30
#define RAVEN_SPACING 60
#define RAVEN_START  140
#define RAVEN_WINDOW   8

static int ravenTowerX(int i, float scroll) { return RAVEN_START + i * RAVEN_SPACING - (int)scroll; }

void MeshQuestScreen::endGame() {
  if (_game.game == MQ_GAME_BANDIT) {                // encounter: no multiplier, win or lose
    _score = _hits;                                  // _hits counts arrows that struck you
    _perfect = _hits == 0;
    _extra = _practice ? 0 : _mq->finishBandits(_hits);   // a demo leaves any real encounter alone
    _gstate = 2;
    return;
  }
  if (_game.game == MQ_GAME_HAGGLE) {                // price from how close to the middle it stopped
    int off = abs(_cursor - 64);
    _price = MQ_CHARM_PRICE_BEST + (MQ_CHARM_PRICE_FULL - MQ_CHARM_PRICE_BEST) * (off > 48 ? 48 : off) / 48;
    _gstate = 2;
    return;
  }
  bool elixir = !_practice && _mq->useElixir();      // Elixir of Luck: forgive one miss (never spent on practice)
  if (elixir && _game.game != MQ_GAME_TUNING && _hits < _pings) _hits++;
  if (elixir && _game.game == MQ_GAME_TUNING) _inzone += MQ_TUNING_MILLIS / 50 / 7;
  if (_game.game == MQ_GAME_TUNING) {
    uint32_t expected = MQ_TUNING_MILLIS / 50;
    uint32_t total = _samples > expected ? _samples : expected;      // stopping early counts as off-signal
    uint32_t pct = (uint32_t)_inzone * 100 * 100 / (total * MQ_TUNING_PERFECT_PCT);
    _score = pct > 100 ? 100 : pct;
    _perfect = _score >= 100;
  } else {                                        // Satellite Lock and Raven Post: share of hits
    _score = _pings ? (uint8_t)(_hits * 100 / _pings) : 0;
    _perfect = _hits == _pings;
  }
  _extra = _practice ? 0 : _mq->finishGame(_game, _score, _perfect);   // practice pays nothing
  _gstate = 2;
}

// Practice: the real game with a made-up find, nothing paid and nothing used up
void MeshQuestScreen::startPractice(uint8_t type) {
  memset(&_game, 0, sizeof(_game));
  _game.game = type;
  _game.diff = type == MQ_GAME_TUNING ? 1 : (type == MQ_GAME_LOCK ? 6 : 3);   // middling: weak signal, 6 satellites, 3 hops
  strcpy(_game.name, "Practice");
  _gtype = type;
  _practice = true;
  _mode = 4;
  startGame();
}

// Deja vu demo: the bandit fight or the merchant's haggle, with nothing won, lost or spent.
// A waiting encounter is left alone.
void MeshQuestScreen::startDemo(uint8_t enc) {
  memset(&_game, 0, sizeof(_game));
  _game.game = enc == MQ_ENC_BANDITS ? MQ_GAME_BANDIT : MQ_GAME_HAGGLE;
  strcpy(_game.name, "Deja vu");
  _shop_item = rnd() % MQ_CHARM_COUNT;
  _practice = true;
  _mode = 4;
  startGame();
}

void MeshQuestScreen::demoWake() {
  _dream_type = _game.game == MQ_GAME_BANDIT ? MQ_ENC_BANDITS : MQ_ENC_MERCHANT;
  _dream_q = rnd() % 255;
  _dream_got = 0;
  _demo_wake = true;
  _mode = 22;
}

void MeshQuestScreen::sound(const char* melody) {
  if (_task && _mq->soundOn()) _task->playSound(melody);
}

bool MeshQuestScreen::wakeIfDreamt() {
  uint8_t w = _mq->takeDreamWake(_dream_got, _dream_q);
  if (!w) return false;
  _demo_wake = false;
  _dream_type = w - 1;
  _mode = 22;
  return true;
}

void MeshQuestScreen::tryEscape() {
  int r = _mq->tryEscapeBandits();
  if (r == 1) { _mode = 0; if (!wakeIfDreamt()) _task->showAlert("You slipped away!", 1800); }
  else if (r == 0) { _task->showAlert("They caught you!", 1500); _practice = false; _game.game = MQ_GAME_BANDIT; _mode = 4; startGame(); }
}

void MeshQuestScreen::askWares() {
  int r = _mq->askOtherWares();
  if (r == 1) { _task->showAlert("He digs out more", 1500); _shop_sel = 0; }
  else if (r == 0) { _task->showAlert("Nothing else today", 1500); _shop_sel = 0; }
}

// Heading strip across the top of the Scrying Orb, newest heading in the middle.
// The diamond marks the way you faced when the orb's signal was strongest.
void MeshQuestScreen::drawCompassStrip(DisplayDriver& d, const char* title) {
  if (_mq->compassCalibrating() || !_mq->compassReady()) {
    d.drawTextCentered(d.width() / 2, 2, _mq->compassCalibrating() ? "Turn and roll it" : title);
    return;
  }
  int hd = _mq->heading();
  static const char* const L[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  int mid = d.width() / 2;
  d.setColor(UIColor::primary_txt);
  for (int deg = 0; deg < 360; deg += 15) {
    int rel = deg - hd;
    while (rel > 180) rel -= 360;
    while (rel < -180) rel += 360;
    int x = mid + rel;
    if (deg % 45 == 0) {
      const char* s = L[deg / 45];
      int w = strlen(s) * 6;
      if (x - w / 2 >= 0 && x + w / 2 <= d.width()) d.drawTextLeftAlign(x - w / 2 + 1, 2, s);
    } else if (x >= 0 && x < d.width()) {
      d.fillRect(x, 8, 1, 3);
    }
  }
  d.fillRect(mid - 2, 0, 5, 1); d.fillRect(mid - 1, 1, 3, 1);   // you are facing here
  // the strongest reading's direction
  int best = -10000, bh = -1;
  for (int i = 0; i < _mq->foxCount(); i++) {
    const MQFoxReading& r = _mq->foxReading(i);
    if (r.heading >= 0 && r.snr_x4 > best) { best = r.snr_x4; bh = r.heading; }
  }
  if (bh < 0) return;
  int rel = bh - hd;
  while (rel > 180) rel -= 360;
  while (rel < -180) rel += 360;
  if (rel < -(mid - 4)) { d.drawTextLeftAlign(0, 2, "<"); return; }
  if (rel > mid - 4)    { d.drawTextLeftAlign(d.width() - 6, 2, ">"); return; }
  int x = mid + rel;
  d.setColor(UIColor::window_bkg);
  d.fillRect(x - 3, 2, 7, 9);
  d.setColor(UIColor::primary_txt);
  d.fillRect(x, 3, 1, 1); d.fillRect(x - 1, 4, 3, 1); d.fillRect(x - 2, 5, 5, 1);
  d.fillRect(x - 3, 6, 7, 1); d.fillRect(x - 2, 7, 5, 1); d.fillRect(x - 1, 8, 3, 1); d.fillRect(x, 9, 1, 1);
}

// =============================================================================
// Bandit Camp: a catapult against randomly built camps, any time, just for glory
// =============================================================================
enum { BCS_SCOUT = 0, BCS_AIM, BCS_FLY, BCS_SETTLE, BCS_WON, BCS_LOST };

void MeshQuestScreen::campNew(uint8_t tier) {
  _bc_tier = tier;
  _bc_seed = (uint32_t)millis() * 2654435761UL ^ ((uint32_t)_mq->campWins(tier) << 8) ^ tier;
  _bc_try = 0;
  _bc_shots = 0;
  _camp.build(tier, _bc_seed);
  _work = _camp;
  _bc_state = BCS_SCOUT;              // the solver checks it can be cleared, a step at a time
  _bc_angle = 7; _bc_power = 7;       // 45 degrees, middle power
  _bc_t = millis();
  if (tier == 4) snprintf(_bc_title, sizeof(_bc_title), "Citadel of %s", BC_WARLORDS[_camp.warlord]);
  else snprintf(_bc_title, sizeof(_bc_title), "%s %u", BC_TIER_NAMES[tier], _mq->campWins(tier) + 1);
  _mode = 20;
}

void MeshQuestScreen::campPoll() {
  unsigned long now = millis();
  if (_bc_state == BCS_SCOUT) {
    if (_work.won()) {
      _camp.shots_total = _camp.shots_left = _bc_shots + BC_SPARE_SHOTS;
      _bc_state = BCS_AIM;
      if (_task) _task->forceRefresh();
    } else if (_bc_shots >= BanditCamp::mostShots(_bc_tier) || !_work.solverShot()) {
      _bc_try++;                                         // not a fair camp: build another
      _camp.build(_bc_tier, _bc_seed + _bc_try * 7919);
      if (_bc_tier == 4) snprintf(_bc_title, sizeof(_bc_title), "Citadel of %s", BC_WARLORDS[_camp.warlord]);
      _work = _camp;
      _bc_shots = 0;
    } else {
      _bc_shots++;
    }
    return;
  }
  if (_bc_state == BCS_FLY) {
    uint8_t before = _camp.bandits;
    while (now - _bc_t >= 20) {
      _bc_t += 20;
      if (!_camp.stepFlight()) { _bc_state = BCS_SETTLE; _bc_t = now; break; }
    }
    if (_camp.bandits < before) sound(MQ_SND_CATCH);
    else if (_bc_state == BCS_SETTLE && _camp.damage) sound(MQ_SND_THUD);
    return;
  }
  if (_bc_state == BCS_SETTLE && now - _bc_t >= 70) {
    _bc_t = now;
    uint8_t before = _camp.bandits;
    bool moving = _camp.stepSettle();
    if (_camp.bandits < before) sound(MQ_SND_CATCH);
    if (moving) return;
    if (_camp.won()) { _bc_state = BCS_WON; _mq->campWon(_bc_tier); _mq->journal(MQ_J_CAMP, "Took %s", _bc_title); sound(MQ_SND_WIN); }
    else if (_camp.shots_left == 0) { _bc_state = BCS_LOST; sound(MQ_SND_MISS); }
    else _bc_state = BCS_AIM;
  }
}

static void campCell(DisplayDriver& d, const BCCell& cell, int x, int y) {
  switch (cell.type) {
    case BC_WOOD:                                        // a plank box
      d.drawRect(x, y, 6, 6); d.fillRect(x + 1, y + 3, 4, 1);
      break;
    case BC_STONE:
    case BC_IRON:
      d.fillRect(x, y, 5, 5);
      d.setColor(UIColor::window_bkg);
      if (cell.type == BC_IRON) px(d, x + 2, y + 2);    // a rivet
      if (cell.hp < (cell.type == BC_IRON ? 3 : 2)) { px(d, x + 1, y + 1); px(d, x + 2, y + 2); px(d, x + 3, y + 3); }   // cracked
      if (cell.type == BC_IRON && cell.hp == 1) { px(d, x + 3, y + 1); px(d, x + 1, y + 3); }
      d.setColor(UIColor::primary_txt);
      break;
    case BC_BANDIT:
      d.fillRect(x + 2, y, 2, 2);                        // head
      d.fillRect(x + 1, y + 2, 4, 2);                    // body
      px(d, x + 1, y + 4); px(d, x + 4, y + 4); px(d, x + 1, y + 5); px(d, x + 4, y + 5);
      break;
    case BC_WARLORD:
      px(d, x + 1, y); px(d, x + 3, y); px(d, x + 5, y); // crown
      d.fillRect(x + 1, y + 1, 5, 1);
      d.fillRect(x + 2, y + 2, 3, 2);                    // head
      d.fillRect(x + 1, y + 4, 5, 2);                    // shoulders
      if (cell.hp < 2) { d.setColor(UIColor::window_bkg); px(d, x + 3, y + 4); d.setColor(UIColor::primary_txt); }
      break;
  }
}

int MeshQuestScreen::campRender(DisplayDriver& d) {
  char buf[32];
  if (_mode == 19) {                                     // choose a camp size
    int y = 16;
    for (int i = 0; i <= BC_TIERS; i++, y += 11) {
      bool open = i < BC_TIERS && _mq->campUnlocked(i);
      if (i == BC_TIERS) snprintf(buf, sizeof(buf), "Back");
      else if (open) snprintf(buf, sizeof(buf), "%s: %u won", BC_TIER_PLURAL[i], _mq->campWins(i));
      else snprintf(buf, sizeof(buf), "%s: %s", BC_TIER_PLURAL[i], MeshQuest::rankName(i + 1));
      d.setColor(open || i == BC_TIERS ? UIColor::primary_txt : UIColor::secondary_txt);
      if (i == _bc_sel) { d.setColor(UIColor::primary_txt); d.fillRect(0, y - 1, d.width(), 10); d.setColor(UIColor::window_bkg); }
      d.drawTextLeftAlign(2, y, buf);
    }
    unsigned total = 0; int best = -1;
    for (int t = 0; t < BC_TIERS; t++) { total += _mq->campWins(t); if (_mq->campWins(t)) best = t; }
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "Camps conquered: %u", total);
    d.drawTextLeftAlign(0, 88, buf);
    snprintf(buf, sizeof(buf), "Furthest: %s", best >= 0 ? BC_TIER_NAMES[best] : "none yet");
    d.drawTextLeftAlign(0, 99, buf);
    d.drawTextLeftAlign(0, 113, "Just for glory");
    return 5000;
  }

  // the HUD
  d.setColor(UIColor::primary_txt);
  if (_bc_state == BCS_SCOUT) {
    d.drawTextCentered(d.width() / 2, 50, "Scouting the camp...");
    return 50;
  }
  snprintf(buf, sizeof(buf), "Shots %u", _camp.shots_left);
  d.drawTextLeftAlign(0, 15, buf);
  snprintf(buf, sizeof(buf), "Bandits %u", _camp.bandits);
  d.drawTextRightAlign(d.width() - 1, 15, buf);

  d.fillRect(0, BC_GROUND, d.width(), 1);               // the ground
  // the catapult
  d.fillRect(6, BC_GROUND - 4, 14, 3);
  d.fillRect(7, BC_GROUND - 1, 2, 1); d.fillRect(17, BC_GROUND - 1, 2, 1);
  line(d, 13, BC_GROUND - 4, 13, BC_SLING_Y + 2);
  int ax = BC_SLING_X - 1 + BC_COS[_bc_angle] * 8 / 1024, ay = BC_SLING_Y + 2 - BC_SIN[_bc_angle] * 8 / 1024;
  line(d, 13, BC_SLING_Y + 2, ax, ay);
  if (_bc_state == BCS_AIM) {
    d.fillRect(ax - 1, ay - 1, 3, 3);                    // a stone in the cup
    int16_t xs[14], ys[14];
    int n = _camp.aimPath(_bc_angle, _bc_power, xs, ys, 14, 3);
    for (int i = 0; i < n; i++) if (ys[i] > 24) px(d, xs[i], ys[i]);
  }
  if (_bc_state == BCS_FLY && _camp.flying) {
    int x = _camp.px / 256, y = _camp.py / 256;
    if (y > 13) d.fillRect(x - 1, y - 1, 3, 3);
  }
  for (int r = 0; r < BC_ROWS; r++)
    for (int col = 0; col < BC_COLS; col++)
      if (_camp.g[r][col].type) campCell(d, _camp.g[r][col], BC_X0 + col * BC_CELL, BC_GROUND - (r + 1) * BC_CELL);

  d.setColor(UIColor::secondary_txt);
  if (_bc_state == BCS_WON || _bc_state == BCS_LOST) {
    d.setColor(UIColor::window_bkg);
    d.fillRect(8, 34, 112, 40);
    d.setColor(UIColor::primary_txt);
    d.drawRect(8, 34, 112, 40);
    bool won = _bc_state == BCS_WON;
    d.drawTextCentered(d.width() / 2, 38, won ? "Camp conquered!" : "Out of shots");
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 50, won ? "Press: next camp" : "Press: try again");
    d.drawTextCentered(d.width() / 2, 61, won ? "Back: camps" : "Left: new camp");
    return 500;
  }
  snprintf(buf, sizeof(buf), "Angle %u  Power %u", 10 + 5 * _bc_angle, _bc_power);
  d.drawTextLeftAlign(0, 120, buf);
  return (_bc_state == BCS_FLY || _bc_state == BCS_SETTLE) ? 30 : 500;
}

bool MeshQuestScreen::campInput(char c) {
  if (_mode == 19) {
    const int rows = BC_TIERS + 1;
    if (c == KEY_UP || c == KEY_LEFT) { _bc_sel = (_bc_sel + rows - 1) % rows; return true; }
    if (c == KEY_DOWN || c == KEY_RIGHT) { _bc_sel = (_bc_sel + 1) % rows; return true; }
    if (c == KEY_CANCEL || (c == KEY_ENTER && _bc_sel == BC_TIERS)) { _mode = 0; return true; }
    if (c != KEY_ENTER) return false;
    if (!_mq->campUnlocked(_bc_sel)) {
      char msg[28];
      snprintf(msg, sizeof(msg), "Reach %s first", MeshQuest::rankName(_bc_sel + 1));
      if (_task) _task->showAlert(msg, 1500);
      return true;
    }
    campNew(_bc_sel);
    return true;
  }
  // playing
  if (c == KEY_CANCEL) { _mode = 19; return true; }
  switch (_bc_state) {
    case BCS_AIM:
      if (c == KEY_UP)    { if (_bc_angle < BC_ANGLES - 1) _bc_angle++; return true; }
      if (c == KEY_DOWN)  { if (_bc_angle > 0) _bc_angle--; return true; }
      if (c == KEY_RIGHT) { if (_bc_power < BC_POWERS) _bc_power++; return true; }
      if (c == KEY_LEFT)  { if (_bc_power > 1) _bc_power--; return true; }
      if (c == KEY_ENTER) {
        _camp.shots_left--;
        _camp.launch(_bc_angle, _bc_power);
        _bc_state = BCS_FLY;
        _bc_t = millis();
        sound(MQ_SND_FIRE);
        return true;
      }
      return false;
    case BCS_WON:
      if (c == KEY_ENTER) { campNew(_bc_tier); return true; }
      return false;
    case BCS_LOST:
      if (c == KEY_ENTER) { _camp.rebuild(); _bc_state = BCS_AIM; return true; }   // the same camp again
      if (c == KEY_LEFT) { campNew(_bc_tier); return true; }
      return false;
  }
  return false;
}

void MeshQuestScreen::poll() {
#ifdef MQ_BACKUP
  if (_mode == 7) {                            // waiting for a restore over USB
    int r = _mq->restorePoll();
    if (r > 0) { _task->showAlert("Restore done", 2000); _mode = 0; }
    else if (r < 0) { _task->showAlert("Restore failed", 2000); _mode = 6; }
    else if (_mq->restoreBytes() == 0 && millis() - _glast > 2000) {
      _glast = millis();
      Serial.write((const uint8_t*)"MQREADY\n", 8);   // keep telling the backup page we are ready
    }
    return;
  }
#endif
  if (_mode == 15) {                       // waiting for a repeater login
    uint8_t st = _mq->loginStatus();
    if (st) {
      static const char* msg[5] = { "", "Verified: yours!", "Not admin: not added", "Wrong password", "Max 4 repeaters" };
      _task->showAlert(msg[st], 2000);
      _mode = 3;
    } else if (millis() - _login_at > 30000) {
      _mq->expectLogin((const uint8_t*)"\0\0\0\0\0\0");
      _task->showAlert("No answer", 1500);
      _mode = 3;
    }
    return;
  }
  if (_mode == 20) { campPoll(); return; }
  if (_mode == 10 && _mq->toolOn(MQ_TOOL_FOX)) { _mq->imuService(true); return; }   // compass
  if (_mode == 17 || _mode == 18) {                        // shake to escape, shake for other wares
    uint8_t enc = _mq->encounter();
    if (!enc) return;
    if ((enc == MQ_ENC_BANDITS && _mode == 17 && !_mq->escapeTried()) || (enc == MQ_ENC_MERCHANT && !_mq->waresAsked())) {
      _mq->imuService(false);
      if (_mq->takeShake()) {
        if (enc == MQ_ENC_BANDITS) tryEscape(); else askWares();
        _task->forceRefresh();
      }
    }
    return;
  }
  if (_mode != 4 || _gstate != 1) return;
  unsigned long now = millis();
  if (_game.game == MQ_GAME_TUNING) {
    while (now - _glast >= 50 && _glast - _gstart < MQ_TUNING_MILLIS) {   // sample every 50 ms
      _glast += 50;
      float t = (_glast - _gstart) / 1000.0f;
      int d = _game.diff > 3 ? 3 : _game.diff;
      float w = 1.0f + 0.25f * d;
      float ph1 = (_rng & 1023) / 163.0f, ph2 = ((_rng >> 10) & 1023) / 163.0f;
      float x = 64 + (20 + 6 * d) * sinf(0.6f * w * t + ph1) + (5 + 3 * d) * sinf(1.5f * w * t + ph2);
      if (x < 6) x = 6;
      if (x > 121) x = 121;
      _target = x;
      _samples++;
      if (abs(_cursor - (int)x) <= MQ_TUNING_ZONE) _inzone++;
    }
    // Geiger-counter ticks: faster the closer the tuner is to the signal
    int dist = abs(_cursor - (int)_target);
    unsigned long period = 60 + dist * 12;
    if (period > 700) period = 700;
    if (now - _tick_at >= period) { _tick_at = now; sound(MQ_SND_TICK); }
    if (now - _gstart >= MQ_TUNING_MILLIS) endGame();
  } else if (_game.game == MQ_GAME_BANDIT) {
    // each arrow flies right to left; one leaves every 900 ms
    unsigned long t = now - _gstart;
    while (_ping < _pings && t >= 900UL * _ping + 1500) {
      int x = 128 - (int)((t - 900UL * _ping - 1500) * 90 / 1000);
      if (x > 22) break;                                   // this arrow hasn't reached you yet
      if (_arrow_lane[_ping] == _lane) { _hits++; sound(MQ_SND_HIT); }   // struck
      _ping++;
      if (_hits >= MQ_BANDIT_MAX_HITS) { endGame(); return; }
    }
    if (_ping >= _pings) endGame();
  } else if (_game.game == MQ_GAME_HAGGLE) {
    float t = (now - _gstart) / 1000.0f;                   // the price marker swings back and forth
    _cursor = 64 + (int)(56 * sinf(t * 3.9f));
    if (now - _gstart > 15000) endGame();                  // stopped by itself: whatever it says
  } else if (_game.game == MQ_GAME_RAVEN) {
    float dt = (now - _glast) / 1000.0f;
    _glast = now;
    float t = (now - _gstart) / 1000.0f;
    float gust = _pings >= 5 ? 0.3f * sinf(1.7f * t + (_rng & 255) / 40.0f) : 0;   // long routes get gusty
    _target += (34.0f + 3.0f * _pings) * (1.0f + gust) * dt;
    int x = ravenTowerX(_ping, _target);
    if (!_judged && x < RAVEN_X - RAVEN_WINDOW) { _judged = 1; _cursor--; }      // flew past without the updraft
    if (_cursor < 0) { endGame(); return; }                                       // landed short
    if (x < -12) {
      _ping++;
      _judged = 0;
      if (_ping >= _pings) endGame();
    }
  } else {
    int x = lockX(now);
    if (!_judged && x > LOCK_ZONE_X + lockHalfWidth(_game)) { _judged = 1; sound(MQ_SND_MISS); }   // went past: a miss
    if (x > 124) {
      _ping++;
      _judged = 0;
      _ping_start = now + LOCK_GAP_MS;
      if (_ping >= _pings) endGame();
    }
  }
}

int MeshQuestScreen::renderGame(DisplayDriver& d) {
  char buf[32];
  bool tuning = _game.game == MQ_GAME_TUNING;
  bool raven = _game.game == MQ_GAME_RAVEN;
  if (_game.game == MQ_GAME_BANDIT || _game.game == MQ_GAME_HAGGLE) {
    unsigned long now = millis();
    bool bandit = _game.game == MQ_GAME_BANDIT;
    d.setColor(UIColor::primary_txt);
    if (_gstate == 2) {
      if (bandit) {
        d.drawTextCentered(d.width() / 2, 30, _hits >= MQ_BANDIT_MAX_HITS ? "The bandits won" : "Bandits driven off!");
        if (_practice) snprintf(buf, sizeof(buf), "Demo: no stakes");
        else snprintf(buf, sizeof(buf), _extra ? "+%lu Intel" : "They took some Intel", (unsigned long)_extra);
        d.drawTextCentered(d.width() / 2, 48, buf);
        d.setColor(UIColor::secondary_txt);
        snprintf(buf, sizeof(buf), "Arrows that hit: %u", _hits);
        d.drawTextCentered(d.width() / 2, 66, buf);
        d.setColor(UIColor::primary_txt);
        d.drawTextCentered(d.width() / 2, d.height() - 10, "Press: done");
      } else {
        d.drawTextCentered(d.width() / 2, 20, MeshQuest::charmName(_shop_item));
        snprintf(buf, sizeof(buf), "Price: %lu Intel", (unsigned long)_price);
        d.setTextSize(1);
        d.drawTextCentered(d.width() / 2, 40, buf);
        d.setColor(UIColor::secondary_txt);
        d.drawTextCentered(d.width() / 2, 56, _price <= MQ_CHARM_PRICE_BEST ? "A bargain!" : "Fair enough...");
        d.setColor(UIColor::primary_txt);
        d.drawTextLeftAlign(0, 90, _practice ? "Press: buy (demo)" : "Press: buy");
        d.drawTextLeftAlign(0, 102, "Left: no thanks");
      }
      return 5000;
    }
    if (bandit) {                                          // three lanes, arrows from the right
      for (int l = 0; l < 3; l++) line(d, 0, 46 + l * 24, 127, 46 + l * 24);
      int py = 26 + _lane * 24;
      _mq->drawMiniAvatar(d, 5, py + 1, _mq->getClass(), _mq->getRank(), _mq->weaponLevel());   // you, in your gear
      unsigned long t = now - _gstart;
      for (int i = _ping; i < _pings; i++) {
        if (t < 900UL * i + 1500) continue;
        int x = 128 - (int)((t - 900UL * i - 1500) * 90 / 1000);
        if (x < -10 || x > 128) continue;
        int ay = 36 + _arrow_lane[i] * 24;
        line(d, x, ay, x + 10, ay); line(d, x, ay, x + 3, ay - 3); line(d, x, ay, x + 3, ay + 3);
      }
      snprintf(buf, sizeof(buf), "Hits %u/%u", _hits, MQ_BANDIT_MAX_HITS);
      d.drawTextLeftAlign(0, 16, buf);
      d.setColor(UIColor::secondary_txt);
      d.drawTextRightAlign(d.width() - 1, 16, "up/down");
    } else {                                               // the haggling bar
      d.drawTextCentered(d.width() / 2, 20, MeshQuest::charmName(_shop_item));
      d.drawRect(4, 56, 120, 12);
      d.fillRect(58, 52, 13, 20);                          // the sweet spot
      d.setColor(UIColor::window_bkg);
      d.fillRect(60, 58, 9, 8);
      d.setColor(UIColor::primary_txt);
      d.fillRect(_cursor - 1, 48, 3, 28);                  // the marker
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 90, "Press to stop it");
      d.drawTextCentered(d.width() / 2, 102, "in the middle");
    }
    return 40;
  }
  if (_gstate == 0 && raven) {                 // Raven Post intro
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 18, "Raven Post");
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "To: %s", _game.name);
    d.drawTextEllipsized(0, 32, d.width(), buf);
    snprintf(buf, sizeof(buf), "Paid +%u at 1x", (unsigned)_game.pts);
    d.drawTextLeftAlign(0, 43, buf);
    int towers = _game.diff + 2;
    snprintf(buf, sizeof(buf), "Towers: %d", towers < 3 ? 3 : (towers > 8 ? 8 : towers));
    d.drawTextLeftAlign(0, 54, buf);
    d.drawTextLeftAlign(0, 68, "Press as the raven");
    d.drawTextLeftAlign(0, 78, "flies over a tower");
    snprintf(buf, sizeof(buf), "Waiting: %d", _mq->pendingCount(_game.game));
    d.drawTextLeftAlign(0, 92, buf);
    d.drawTextLeftAlign(0, 104, "Left: skip (keep 1x)");
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Press: play");
    return 1000;
  }
  if (_gstate == 0) {                          // intro
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 18, tuning ? "Signal Tuning" : "Satellite Lock");
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "Find: %s", _game.name);
    d.drawTextEllipsized(0, 32, d.width(), buf);
    snprintf(buf, sizeof(buf), "Paid +%u at 1x", (unsigned)_game.pts);
    d.drawTextLeftAlign(0, 43, buf);
    if (tuning) {
      static const char* sig[4] = { "strong", "good", "weak", "faint" };
      snprintf(buf, sizeof(buf), "Signal: %s", sig[_game.diff > 3 ? 3 : _game.diff]);
    } else {
      snprintf(buf, sizeof(buf), "Satellites: %d", _game.diff);
    }
    d.drawTextLeftAlign(0, 54, buf);
    d.drawTextLeftAlign(0, 68, tuning ? "Keep the tuner on" : "Press as each ping");
    d.drawTextLeftAlign(0, 78, tuning ? "the signal: < >" : "crosses the box");
    snprintf(buf, sizeof(buf), "Waiting: %d", _mq->pendingCount(_game.game));
    d.drawTextLeftAlign(0, 92, buf);
    d.drawTextLeftAlign(0, 104, "Left: skip (keep 1x)");
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Press: play");
    return 1000;
  }

  if (_gstate == 2 && _practice) {             // practice result: just the score
    d.setColor(UIColor::primary_txt);
    d.setTextSize(2);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)_score);
    d.drawTextCentered(d.width() / 2, 26, buf);
    d.setTextSize(1);
    d.drawTextCentered(d.width() / 2, 54, "Practice");
    d.setColor(UIColor::secondary_txt);
    if (_perfect) d.drawTextCentered(d.width() / 2, 68, tuning ? "Perfect tuning!" : (raven ? "Scroll delivered!" : "Perfect Lock!"));
    else if (raven && _cursor < 0) d.drawTextCentered(d.width() / 2, 68, "Raven landed short");
    d.drawTextCentered(d.width() / 2, 82, "No Intel, no charms");
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 22, "Press: again");
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Back: done");
    return 5000;
  }

  if (_gstate == 2) {                          // result
    d.setColor(UIColor::primary_txt);
    uint8_t m = MeshQuest::multiplierX10(_perfect ? 100 : _score);
    snprintf(buf, sizeof(buf), "%u.%ux", m / 10, m % 10);
    d.setTextSize(2);
    d.drawTextCentered(d.width() / 2, 26, buf);
    d.setTextSize(1);
    snprintf(buf, sizeof(buf), "+%lu Intel", (unsigned long)_extra);
    d.drawTextCentered(d.width() / 2, 54, buf);
    d.setColor(UIColor::secondary_txt);
    if (_perfect) d.drawTextCentered(d.width() / 2, 68, tuning ? "Perfect tuning!" : (raven ? "Scroll delivered!" : "Perfect Lock!"));
    else if (raven && _cursor < 0) d.drawTextCentered(d.width() / 2, 68, "Raven landed short");
    snprintf(buf, sizeof(buf), "Score %u%%", (unsigned)_score);
    d.drawTextCentered(d.width() / 2, 82, buf);
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 10, _mq->pendingCount(_gtype) ? "Press: next" : "Press: done");
    return 5000;
  }

  // running: time bar under the title
  unsigned long now = millis();
  d.setColor(UIColor::primary_txt);
  if (raven) {
    const int ground = 112;
    line(d, 0, ground, 127, ground);
    for (int i = _ping; i < _pings && i < _ping + 3; i++) {     // stone towers with banners
      int x = ravenTowerX(i, _target);
      if (x < -12 || x > 140) continue;
      d.drawRect(x - 5, ground - 34, 11, 34);
      for (int b = -5; b <= 3; b += 4) d.fillRect(x + b, ground - 37, 2, 3);   // battlements
      line(d, x, ground - 37, x, ground - 46);
      d.fillRect(x + 1, ground - 46, 6, 4);                                      // banner
    }
    int h = _cursor < 0 ? 0 : _cursor;
    int ry = ground - 46 - h * 12 + ((now / 150) % 2);           // the raven, flapping
    bool up = (now / 150) % 2;
    d.fillRect(RAVEN_X - 2, ry, 6, 3);
    px(d, RAVEN_X + 4, ry); px(d, RAVEN_X + 5, ry + 1);         // beak
    if (up) { line(d, RAVEN_X - 1, ry, RAVEN_X - 5, ry - 5); line(d, RAVEN_X + 1, ry, RAVEN_X + 3, ry - 5); }
    else    { line(d, RAVEN_X - 1, ry + 2, RAVEN_X - 6, ry + 5); line(d, RAVEN_X + 1, ry + 2, RAVEN_X + 3, ry + 6); }
    d.fillRect(RAVEN_X - 1, ry + 3, 2, 2);                       // the scroll on its leg
    for (int i = 0; i < _pings; i++) {                           // towers caught so far
      int cx = d.width() / 2 - (_pings - 1) * 6 + i * 12;
      if (i < _hits) d.fillRect(cx - 3, 16, 7, 5); else d.drawRect(cx - 3, 16, 7, 5);
    }
    return 40;
  }
  if (tuning) {
    long left = (long)MQ_TUNING_MILLIS - (long)(now - _gstart);
    if (left < 0) left = 0;
    d.fillRect(0, 15, (int)(left * d.width() / MQ_TUNING_MILLIS), 2);
    int tx = (int)_target, base = 76;
    line(d, 4, base, 123, base);
    line(d, tx - 7, base, tx, base - 22); line(d, tx, base - 22, tx + 7, base);    // the signal peak
    line(d, tx - 3, base, tx, base - 10); line(d, tx, base - 10, tx + 3, base);
    d.drawRect(_cursor - MQ_TUNING_ZONE, base - 28, MQ_TUNING_ZONE * 2 + 1, 34);  // the tuner
    px(d, _cursor, base + 8); px(d, _cursor - 1, base + 9); px(d, _cursor + 1, base + 9);
    uint32_t pct = _samples ? (uint32_t)_inzone * 100 / _samples : 0;
    snprintf(buf, sizeof(buf), "On signal %lu%%", (unsigned long)pct);
    d.drawTextCentered(d.width() / 2, 92, buf);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 106, "< >  tune");
  } else {
    d.fillRect(0, 15, (_pings - _ping) * d.width() / _pings, 2);
    int hw = lockHalfWidth(_game);
    d.drawRect(LOCK_ZONE_X - hw, 50, hw * 2 + 1, 24);
    line(d, 4, 62, 123, 62);
    int x = lockX(now);
    if (x > -50 && x <= 124 && _ping < _pings) {                                  // the satellite ping
      d.fillRect(x - 2, 60, 5, 5);
      line(d, x - 7, 62, x - 3, 62); line(d, x + 3, 62, x + 7, 62);
      line(d, x - 7, 60, x - 7, 64); line(d, x + 7, 60, x + 7, 64);
    }
    for (int i = 0; i < _pings; i++) {                                            // hits so far
      int cx = d.width() / 2 - (_pings - 1) * 6 + i * 12;
      if (i < _hits) d.fillRect(cx - 3, 84, 7, 7);
      else d.drawRect(cx - 3, 84, 7, 7);
    }
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 104, "Press in the box");
  }
  return 40;
}

void MeshQuestScreen::loadMap() {
  _map_count = _mq->loadMapView(_map_r0, _map_c0, MAP_W, MAP_H, _map_bits);
  _mq->loadCoverageWeak(_map_r0, _map_c0, MAP_W, MAP_H, _map_weak);
}

int MeshQuestScreen::render(DisplayDriver& d) {
  char buf[40];
  if (_mode == 0 && !_enc_later && _mq->encounter()) { _mode = 17; _gstate = 0; }   // a waiting encounter greets you
  d.setTextSize(1);
  d.setColor(UIColor::title_txt);
  static const char* titles[23] = { "MeshQuest", "Choose class", "MeshQuest stats", "My repeaters",
                                    "Mini-game", "Use a token", "Backup", "Restore", "Tools",
                                    "Coverage map", "Scrying Orb", "Orb target", "Trophies", "How to play",
                                    "Admin password", "Logging in", "Mini-games", "Encounter", "Merchant",
                                    "Bandit Camp", "Bandit Camp", "Journal", "Deja vu" };
  const char* title = _mode == 1 && _switching ? "Switch class" : titles[_mode < 23 ? _mode : 0];
  if (_mode == 20) title = _bc_title;
  if (_mode == 2) title = _stats_page ? "< Intel sources" : "MeshQuest stats >";
  if (_mode == 4 && _game.game == MQ_GAME_BANDIT) title = "Bandits";
  if (_mode == 4 && _game.game == MQ_GAME_HAGGLE) title = "Haggle";
  if (_mode == 12 && _tr_page == 1) title = "Class token feat";
  if (_mode == 10 && _mq->toolOn(MQ_TOOL_FOX) && _mq->compassAvailable()) drawCompassStrip(d, title);
  else d.drawTextCentered(d.width() / 2, 2, title);
  d.fillRect(0, 12, d.width(), 1);

  if (_mode == 4) return renderGame(d);
  if (_mode == 19 || _mode == 20) return campRender(d);

  if (_mode == 22) {                      // Deja vu: you wake up
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 18, "You jolt awake.");
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 30, _dream_type == MQ_ENC_BANDITS ? "Bandits? A dream." : "Merchant? A dream.");
    d.setColor(UIColor::primary_txt);
    wrapText(d, 4, 46, d.width() - 8, MeshQuest::dreamQuote(_dream_type, _dream_q));
    d.setColor(UIColor::secondary_txt);
    if (_demo_wake) snprintf(buf, sizeof(buf), "Just a demo");
    else if (_dream_got) snprintf(buf, sizeof(buf), "+%lu Intel, somehow", (unsigned long)_dream_got);
    else snprintf(buf, sizeof(buf), "Nothing lost or won");
    d.drawTextCentered(d.width() / 2, 100, buf);
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Press: wake up");
    return 10000;
  }

  if (_mode == 17) {                      // an encounter pops up
    uint8_t enc = _mq->encounter();
    if (!enc) { d.setColor(UIColor::secondary_txt); d.drawTextCentered(d.width() / 2, 40, "It has gone"); return 2000; }
    bool bandits = enc == MQ_ENC_BANDITS;
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 16, bandits ? "Bandits!" : "Wandering Merchant");
    _mq->drawEncounterArt(d, 44, 28, enc);
    d.setColor(UIColor::secondary_txt);
    wrapText(d, 0, 60, d.width(), _mq->encounterSplash());   // up to two lines, from the splash pool
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 83, bandits ? "Press: fight" : "Press: browse");
    snprintf(buf, sizeof(buf), bandits ? "Left: flee (lose %u)" : "Left: pass", MQ_BANDIT_IGNORE);
    d.drawTextLeftAlign(0, 94, buf);
    if (bandits && !_mq->escapeTried())
      d.drawTextLeftAlign(0, 105, _mq->hasMotionSensor() ? "Shake/Down: escape" : "Down: try escape");
    d.setColor(UIColor::secondary_txt);
    d.drawTextLeftAlign(0, 117, "Back: later");
    return 5000;
  }

  if (_mode == 18) {                      // the merchant's wares
    int n = 0; uint8_t items[3];
    for (int i = 0; i < 2; i++) if (_mq->merchantStock(i) != 0xFF) items[n++] = _mq->merchantStock(i);
    bool ask = !_mq->waresAsked();                // one "other wares?" row until it is used
    int rows = n + (ask ? 1 : 0) + 1;
    int y = 16;
    for (int i = 0; i < rows; i++, y += 11) {
      d.setColor(UIColor::primary_txt);
      if (i == _shop_sel) { d.fillRect(0, y - 1, d.width(), 10); d.setColor(UIColor::window_bkg); }
      const char* label = i < n ? MeshQuest::charmName(items[i])
                        : (ask && i == n ? (_mq->hasMotionSensor() ? "Other wares? (shake)" : "Other wares?") : "Leave");
      d.drawTextLeftAlign(2, y, label);
    }
    d.setColor(UIColor::secondary_txt);
    if (_shop_sel < n) wrapText(d, 0, 16 + rows * 11 + 3, d.width(), MeshQuest::charmHow(items[_shop_sel]));
    snprintf(buf, sizeof(buf), "Price %u-%u Intel", MQ_CHARM_PRICE_BEST, MQ_CHARM_PRICE_FULL);
    d.drawTextLeftAlign(0, 90, buf);
    d.drawTextLeftAlign(0, 102, "You have:");
    snprintf(buf, sizeof(buf), "AF %u  EL %u  WS %u", _mq->charmCount(0), _mq->charmCount(1), _mq->charmCount(2));
    d.drawTextLeftAlign(0, 113, buf);
    return 5000;
  }

  if (_mode == 16) {                      // mini-games: one tab per game, practice, and their switches
    static const uint8_t TYPES[3] = { MQ_GAME_TUNING, MQ_GAME_LOCK, MQ_GAME_RAVEN };
    static const char* NAMES[3] = { "Signal Tuning", "Satellite Lock", "Raven Post" };
    static const char* SHORT[3] = { "Tuning", "Lock", "Raven" };
    int y = 16;
    for (int i = 0; i < 9; i++, y += 10) {
      if (i < 3) snprintf(buf, sizeof(buf), "%s (%d)", NAMES[i], _mq->pendingCount(TYPES[i]));
      else if (i == 3 && _ptype % 5 < 3) snprintf(buf, sizeof(buf), "Practice: <%s>", SHORT[_ptype % 5]);
      else if (i == 3) snprintf(buf, sizeof(buf), "Deja vu: <%s>", _ptype % 5 == 3 ? "Bandits" : "Merchant");
      else if (i < 7) snprintf(buf, sizeof(buf), "%s games: %s", SHORT[i - 4], _mq->gameOn(TYPES[i - 4]) ? "ON" : "OFF");
      else if (i == 7) snprintf(buf, sizeof(buf), "Game sounds: %s", _mq->soundOn() ? "ON" : "OFF");
      else snprintf(buf, sizeof(buf), "Back");
      d.setColor(UIColor::primary_txt);
      if (i == _gsel) {
        d.fillRect(0, y - 1, d.width(), 10);
        d.setColor(UIColor::window_bkg);
      }
      d.drawTextLeftAlign(4, y, buf);
    }
    d.setColor(UIColor::secondary_txt);
    wrapText(d, 0, 108, d.width(), _gsel != 3 ? "A game switched off pays its finds at 1x."
                                   : (_ptype % 5 < 3 ? "Left/right: pick. Nothing at stake." : "Encounter demo. Nothing at stake."));
    return 5000;
  }

  if (_mode == 14 || _mode == 15) {       // proving a repeater is yours with its admin password
    char name[24];
    d.translateUTF8ToBlocks(name, _rlist[_rsel].name, sizeof(name));
    d.setColor(UIColor::primary_txt);
    d.drawTextEllipsized(0, 16, d.width(), name);
    if (_mode == 15) {
      d.drawTextCentered(d.width() / 2, 44, "Asking the repeater...");
      d.setColor(UIColor::secondary_txt);
      unsigned long secs = (millis() - _login_at) / 1000;
      snprintf(buf, sizeof(buf), "%lus", secs);
      d.drawTextCentered(d.width() / 2, 58, buf);
      d.drawTextCentered(d.width() / 2, d.height() - 10, "Back: cancel");
      return 1000;
    }
    for (int i = 0; i < _pw_len; i++) {                     // the password, last letter boxed
      char ch[2] = { _pw[i], 0 };
      int x = 2 + i * 8;
      d.setColor(UIColor::primary_txt);
      if (i == _pw_len - 1) { d.fillRect(x - 1, 33, 8, 11); d.setColor(UIColor::window_bkg); }
      d.drawTextLeftAlign(x, 35, ch);
    }
    d.setColor(UIColor::secondary_txt);
    d.drawTextLeftAlign(0, 54, "Up/down: letter");
    d.drawTextLeftAlign(0, 64, "Right: add letter");
    d.drawTextLeftAlign(0, 74, "Left: delete");
    d.drawTextLeftAlign(0, 84, "Press: log in");
    d.drawTextLeftAlign(0, 94, "Back: cancel");
    wrapText(d, 0, 108, d.width(), "Or log in as admin in the app.");
    return 5000;
  }

  if (_mode == 13) {                      // how to play
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 16, HELP_TITLES[_tr_sel]);
    d.setColor(UIColor::secondary_txt);
    wrapText(d, 0, 29, d.width(), HELP_TEXT[_tr_sel]);
    snprintf(buf, sizeof(buf), "< %d of %d >", _tr_sel + 1, HELP_PAGES);
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 9, buf);
    return 5000;
  }

  if (_mode == 12) {                      // trophies, and the class token feat
    if (_tr_page == 0) {
      const int ROWS = 7;
      if (_tr_sel < _tr_top) _tr_top = _tr_sel;
      if (_tr_sel >= _tr_top + ROWS) _tr_top = _tr_sel - ROWS + 1;
      snprintf(buf, sizeof(buf), "%d/%d", _mq->trophyCount(), MQ_TROPHY_COUNT);
      d.setColor(UIColor::title_txt);
      d.drawTextRightAlign(d.width() - 1, 2, buf);
      int y = 16;
      for (int i = _tr_top; i < MQ_TROPHY_COUNT && i < _tr_top + ROWS; i++, y += 10) {
        bool got = _mq->hasTrophy(i);
        snprintf(buf, sizeof(buf), "%c %s", got ? '*' : '-', MeshQuest::trophyName(i));
        d.setColor(got ? UIColor::primary_txt : UIColor::secondary_txt);
        if (i == _tr_sel) {
          d.setColor(UIColor::primary_txt);
          d.fillRect(0, y - 1, d.width(), 10);
          d.setColor(UIColor::window_bkg);
        }
        d.drawTextLeftAlign(2, y, buf);
      }
      d.setColor(UIColor::secondary_txt);
      wrapText(d, 0, 88, d.width(), MeshQuest::trophyHow(_tr_sel));
      d.drawTextRightAlign(d.width() - 1, d.height() - 9, "> feat");
    } else {
      uint8_t cls = _mq->getClass();
      if (cls >= MQ_CLASS_COUNT) {
        d.setColor(UIColor::secondary_txt);
        d.drawTextCentered(d.width() / 2, 30, "Pick a class first");
        return 5000;
      }
      d.setColor(UIColor::primary_txt);
      d.drawTextCentered(d.width() / 2, 17, MeshQuest::featName(cls));
      d.setColor(UIColor::secondary_txt);
      wrapText(d, 0, 30, d.width(), MeshQuest::featHow(cls));
      d.setColor(UIColor::primary_txt);
      _mq->featProgress(buf, sizeof(buf));
      d.drawTextLeftAlign(0, 74, buf);
      uint32_t left = _mq->classTokenLeft();
      if (left) snprintf(buf, sizeof(buf), "Class token: %lud left", (unsigned long)((left + 86399) / 86400));
      else snprintf(buf, sizeof(buf), "Class token: none");
      d.drawTextLeftAlign(0, 86, buf);
      snprintf(buf, sizeof(buf), "Done %u times", _mq->save().feats_done[cls]);
      d.setColor(UIColor::secondary_txt);
      d.drawTextLeftAlign(0, 98, buf);
      if (cls == MQ_RANGER) d.drawTextCentered(d.width() / 2, d.height() - 9, "Press: mark block");
      else d.drawTextLeftAlign(0, d.height() - 9, "< trophies");
    }
    return 5000;
  }

  if (_mode == 8) {                       // tools
    int y = 16;
    for (int i = 0; i < MQ_TOOL_ITEMS; i++, y += 12) {
      switch (i) {
        case 0: snprintf(buf, sizeof(buf), "Coverage map: %s", _mq->toolOn(MQ_TOOL_MAP) ? "ON" : "OFF"); break;
        case 1: snprintf(buf, sizeof(buf), "View map"); break;
        case 2: snprintf(buf, sizeof(buf), "Scrying Orb: %s", _mq->toolOn(MQ_TOOL_FOX) ? "ON" : "OFF"); break;
        case 3: snprintf(buf, sizeof(buf), "Orb target: %s", _mq->save().fox_name[0] ? _mq->save().fox_name : "none"); break;
        case 4: snprintf(buf, sizeof(buf), "View Scrying Orb"); break;
        case 5: snprintf(buf, sizeof(buf), "Clear orb readings"); break;
        case 6: {
          static const char* modes[3] = { "OFF", "10 MIN", "MOTION" };
          snprintf(buf, sizeof(buf), "Power: %s", modes[_mq->powerMode()]);
          break;
        }
        case 7: snprintf(buf, sizeof(buf), _mq->save().mag_cal ? "Recalibrate compass" : "Calibrate compass"); break;
        case 8: snprintf(buf, sizeof(buf), "Back"); break;
      }
      d.setColor(UIColor::primary_txt);
      if (i == _tool_sel) {
        d.fillRect(0, y - 1, d.width(), 11);
        d.setColor(UIColor::window_bkg);
      }
      d.drawTextEllipsized(2, y, d.width() - 4, buf);
    }
    return 5000;
  }

  if (_mode == 9) {                       // coverage map: visited squares clear the fog
    if (!_map_have) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 40, "No GPS fix yet");
      return 2000;
    }
    const int CELL = 4, top = 16;
    for (int r = 0; r < MAP_H; r++) {
      for (int c = 0; c < MAP_W; c++) {
        int bit = r * MAP_W + c;
        int x = c * CELL, y = top + (MAP_H - 1 - r) * CELL;          // north is up
        d.setColor(UIColor::primary_txt);
        if (_map_weak[bit >> 3] & (1 << (bit & 7))) d.drawRect(x, y, CELL - 1, CELL - 1);   // weak or no signal
        else if (_map_bits[bit >> 3] & (1 << (bit & 7))) d.fillRect(x, y, CELL - 1, CELL - 1);
        else if (((r + c) & 1) == 0) d.fillRect(x + 1, y + 1, 1, 1);  // fog
      }
    }
    int pr = _map_cr - _map_r0, pc = _map_cc - _map_c0;              // you are here
    if (pr >= 0 && pr < MAP_H && pc >= 0 && pc < MAP_W && (millis() / 500) % 2 == 0) {
      int x = pc * CELL, y = top + (MAP_H - 1 - pr) * CELL;
      d.setColor(UIColor::window_bkg);
      d.fillRect(x - 1, y - 1, CELL + 1, CELL + 1);
      d.setColor(UIColor::primary_txt);
      d.drawRect(x - 2, y - 2, CELL + 3, CELL + 3);
    }
    snprintf(buf, sizeof(buf), "%d", _map_count);
    d.setColor(UIColor::title_txt);
    d.drawTextRightAlign(d.width() - 1, 2, buf);
    return 500;
  }

  if (_mode == 10) {                      // fox hunt
    d.setColor(UIColor::secondary_txt);
    if (!_mq->toolOn(MQ_TOOL_FOX)) {
      d.drawTextCentered(d.width() / 2, 30, "Scrying Orb is OFF");
      d.drawTextCentered(d.width() / 2, 42, "Press: turn on");
      return 2000;
    }
    if (!_mq->save().fox_name[0]) {
      d.drawTextCentered(d.width() / 2, 30, "No target yet");
      d.drawTextCentered(d.width() / 2, 42, "Press: pick one");
      return 2000;
    }
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 16, _mq->save().fox_name);
    int n = _mq->foxCount();
    if (n == 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 44, "Listening...");
      d.drawTextCentered(d.width() / 2, 56, "Not heard directly yet");
      return _mq->compassAvailable() ? 250 : 1000;
    }
    const MQFoxReading& r = _mq->foxReading(0);
    int s4 = r.snr_x4;
    snprintf(buf, sizeof(buf), "%s%d.%d dB", s4 < 0 ? "-" : "", abs(s4) / 4, (abs(s4) % 4) * 25 / 10);
    d.setTextSize(2);
    d.drawTextCentered(d.width() / 2, 28, buf);
    d.setTextSize(1);
    d.setColor(UIColor::secondary_txt);
    unsigned long ago = (millis() - r.ms) / 1000;
    snprintf(buf, sizeof(buf), "RSSI %d  %lus ago", r.rssi, ago);
    d.drawTextCentered(d.width() / 2, 48, buf);
    // signal history, newest on the right: -20 dB at the bottom, +12 dB at the top
    int best = -200;
    for (int i = 0; i < n; i++) {
      int v = _mq->foxReading(i).snr_x4;
      if (v > best) best = v;
      int h = (v + 80) * 36 / 128;
      if (h < 1) h = 1;
      if (h > 36) h = 36;
      d.setColor(UIColor::primary_txt);
      d.fillRect(d.width() - 5 - i * 5, 110 - h, 4, h);
    }
    // trend and best on one line, then a caption under the bars
    const char* trend = "";
    if (n >= 2) {
      int diff = s4 - _mq->foxReading(1).snr_x4;
      trend = diff >= 4 ? "Warmer  " : (diff <= -4 ? "Colder  " : "Steady  ");
    }
    snprintf(buf, sizeof(buf), "%sBest %d dB", trend, best / 4);
    d.setColor(UIColor::primary_txt);
    d.drawTextCentered(d.width() / 2, 60, buf);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 118, "Signal strength new>");
    return _mq->compassAvailable() ? 250 : 1000;
  }

  if (_mode == 11) {                      // fox target: any contact
    if (_rcount == 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 30, "No contacts yet");
      return 5000;
    }
    const int ROWS = 9;
    if (_rsel < _rtop) _rtop = _rsel;
    if (_rsel >= _rtop + ROWS) _rtop = _rsel - ROWS + 1;
    int y = 16;
    for (int i = _rtop; i < _rcount && i < _rtop + ROWS; i++, y += 11) {
      char name[24];
      d.translateUTF8ToBlocks(name, _rlist[i].name, sizeof(name));
      d.setColor(UIColor::primary_txt);
      if (i == _rsel) {
        d.fillRect(0, y - 1, d.width(), 10);
        d.setColor(UIColor::window_bkg);
      }
      d.drawTextEllipsized(2, y, d.width() - 4, name);
    }
    return 5000;
  }

  if (_mode == 1) {                       // class picker
    _mq->drawAvatar(d, 0, 18, _pick, MQ_INITIATE, 0, true);
    d.setColor(UIColor::primary_txt);
    snprintf(buf, sizeof(buf), "< %s >", MeshQuest::className(_pick));
    d.drawTextLeftAlign(46, 20, buf);
    d.setColor(UIColor::secondary_txt);
    wrapText(d, 46, 34, d.width() - 46, MeshQuest::classBonus(_pick));
    d.drawTextCentered(d.width() / 2, d.height() - 10, _switching ? "Press: pick token" : "Press: choose");
    return MQ_HOME_ANIM_MILLIS;   // the figure idles
  }

  if (_mode == 5) {                       // token chooser
    snprintf(buf, sizeof(buf), "To: %s", MeshQuest::className(_pick));
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 18, buf);
    const MQSave& s = _mq->save();
    int y = 30;
    for (int t = 0; t < MQ_TOKEN_KINDS; t++, y += 14) {
      if (t == MQ_TOKEN_CLASS) {
        uint32_t left = _mq->classTokenLeft();
        if (left) snprintf(buf, sizeof(buf), "Class: %lu days left", (unsigned long)((left + 86399) / 86400));
        else snprintf(buf, sizeof(buf), "Class: do your feat");
      } else if (t == MQ_TOKEN_MASTER) {
        uint32_t wait = _mq->masterReadyIn();
        if (!s.tokens[t]) snprintf(buf, sizeof(buf), "Master: at Legend");
        else if (wait) snprintf(buf, sizeof(buf), "Master: wait %lud", (unsigned long)((wait + 86399) / 86400));
        else snprintf(buf, sizeof(buf), "Master: keep all");
      } else {
        snprintf(buf, sizeof(buf), "%s x%u: %u%%", MeshQuest::tokenName(t), s.tokens[t], MeshQuest::tokenKeepPct(t));
      }
      d.setColor(UIColor::primary_txt);
      if (t == _tsel) {
        d.fillRect(0, y - 2, d.width(), 12);
        d.setColor(UIColor::window_bkg);
      }
      d.drawTextLeftAlign(2, y, buf);
    }
    d.setColor(UIColor::secondary_txt);
    d.drawTextLeftAlign(0, 90, "New class starts with");
    d.drawTextLeftAlign(0, 100, "that share of Intel.");
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Press: switch");
    return 5000;
  }

  if (_mode == 6 || _mode == 7) {         // backup and restore over USB
    if (_mode == 7) {
#ifdef MQ_BACKUP
      d.setColor(UIColor::primary_txt);
      d.drawTextCentered(d.width() / 2, 24, "Waiting for the");
      d.drawTextCentered(d.width() / 2, 35, "backup page...");
      snprintf(buf, sizeof(buf), "Received %lu bytes", (unsigned long)_mq->restoreBytes());
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 56, buf);
      d.drawTextCentered(d.width() / 2, d.height() - 10, "Back: cancel");
#endif
      return 500;
    }
    if (_bconf) {                         // Start over: are you sure?
      d.setColor(UIColor::primary_txt);
      d.drawTextCentered(d.width() / 2, 18, "Start over?");
      d.setColor(UIColor::secondary_txt);
      wrapText(d, 0, 32, d.width(), "Clears Intel, class, gear, nodes and map. Messages and contacts stay. Back up first!");
      static const char* yn[2] = { "No, keep my game", "Yes, start over" };
      int y = 86;
      for (int i = 0; i < 2; i++, y += 14) {
        d.setColor(UIColor::primary_txt);
        if (i == _bconf - 1) { d.fillRect(0, y - 2, d.width(), 12); d.setColor(UIColor::window_bkg); }
        d.drawTextLeftAlign(4, y, yn[i]);
      }
      return 5000;
    }
    static const char* rows[4] = { "Send backup", "Restore backup", "Start over", "Back" };
    int y = 20;
    for (int i = 0; i < 4; i++, y += 14) {

      d.setColor(UIColor::primary_txt);
      if (i == _bsel) {
        d.fillRect(0, y - 2, d.width(), 12);
        d.setColor(UIColor::window_bkg);
      }
      d.drawTextLeftAlign(4, y, rows[i]);
    }
    d.setColor(UIColor::secondary_txt);
    wrapText(d, 0, 80, d.width(), "Plug into USB and open MeshQuest-Backup.html in Chrome or Edge first.");
    return 5000;
  }

  if (_mode == 3) {                       // My repeaters: mark which repeaters are yours
    if (_rcount == 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 30, "No repeaters in");
      d.drawTextCentered(d.width() / 2, 41, "your contacts yet");
      return 5000;
    }
    const int ROWS = 8;
    if (_rsel < _rtop) _rtop = _rsel;
    if (_rsel >= _rtop + ROWS) _rtop = _rsel - ROWS + 1;
    int y = 17;
    for (int i = _rtop; i < _rcount && i < _rtop + ROWS; i++, y += 11) {
      char name[24];
      d.translateUTF8ToBlocks(name, _rlist[i].name, sizeof(name));
      snprintf(buf, sizeof(buf), "%c %s", _mq->isMyRepeater(_rlist[i].key) ? '*' : ' ', name);
      d.setColor(UIColor::primary_txt);
      if (i == _rsel) {
        d.fillRect(0, y - 1, d.width(), 10);
        d.setColor(UIColor::window_bkg);
      }
      d.drawTextEllipsized(2, y, d.width() - 4, buf);
    }
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Press: prove it's mine");
    return 5000;
  }

  if (_mode == 2 && _stats_page == 1) {  // stats, page 2: where Intel came from
    const MQSave& s = _mq->save();
    static const char* const SRC[MQ_SRC_COUNT] = { "New nodes", "Repeat nodes", "Squares", "Mini-games", "Messages",
                                                   "Check-ins", "Relays", "Welcomes", "Bandits won", "Lost & spent" };
    int y = 16;
    for (int i = 0; i < MQ_SRC_COUNT; i++, y += 9) {
      snprintf(buf, sizeof(buf), i == MQ_SRC_LOST && s.src[i] ? "-%lu" : "%lu", (unsigned long)s.src[i]);
      d.setColor(UIColor::secondary_txt);
      d.drawTextLeftAlign(0, y, SRC[i]);
      d.setColor(UIColor::primary_txt);
      d.drawTextRightAlign(d.width() - 1, y, buf);
    }
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "Repeats today %u/%u", s.today_repeat, MQ_REPEAT_DAILY_CAP);
    d.drawTextLeftAlign(0, y + 1, buf);
    snprintf(buf, sizeof(buf), "Squares today %u/%u", s.today_squares, MQ_SQUARE_DAILY_CAP);
    d.drawTextLeftAlign(0, y + 10, buf);
    return 5000;
  }

  if (_mode == 2) {                       // stats
    const MQSave& s = _mq->save();
    int y = 16;
    const char* labels[] = { "Intel", "This month", "Nodes found", "Squares", "Messages", "Check-ins",
                             "Relays", "Welcomes", "Games played", "Tokens", "Weapon", "Trophies" };
    for (int i = 0; i < 12; i++, y += 9) {
      switch (i) {
        case 0: snprintf(buf, sizeof(buf), "%lu", (unsigned long)_mq->getIntel()); break;
        case 1: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.month_intel); break;
        case 2: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.nodes_found); break;
        case 3: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.squares_found); break;
        case 4: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.msgs_scored); break;
        case 5: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.checkins); break;
        case 6: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.relays_scored); break;
        case 7: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.welcomes_scored); break;
        case 8: snprintf(buf, sizeof(buf), "%lu", (unsigned long)s.games_played); break;
        case 9: snprintf(buf, sizeof(buf), "N%u J%u M%u", s.tokens[0], s.tokens[1], s.tokens[2]); break;
        case 10: snprintf(buf, sizeof(buf), "%s", MeshQuest::weaponName(_mq->getClass(), _mq->weaponLevel())); break;
        case 11: {
          int n = 0;
          for (uint32_t t = s.trophies; t; t >>= 1) n += t & 1;
          snprintf(buf, sizeof(buf), "%d", n);
          break;
        }
      }
      d.setColor(UIColor::secondary_txt);
      d.drawTextLeftAlign(0, y, labels[i]);
      d.setColor(UIColor::primary_txt);
      d.drawTextRightAlign(d.width() - 1, y, buf);
    }
    return 5000;
  }

  if (_mode == 21) {                      // Adventure Journal
    static const char* MON[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    int today_n = _mq->squaresToday();
    int extra = today_n > 0 ? 1 : 0;
    int total = extra + _mq->journalCount();
    if (total == 0) {
      d.setColor(UIColor::secondary_txt);
      wrapText(d, 0, 40, d.width(), "Nothing here yet. Go out and explore!");
      return 5000;
    }
    if (_jsel >= total) _jsel = total - 1;
    MQJournal e;
    auto when = [&](uint32_t at, char* out, int n, bool full) {
      DateTime t(_mq->toLocal(at));
      int h = t.hour() % 12; if (h == 0) h = 12;
      if (full) snprintf(out, n, "%s %d %d, %d:%02d%s", MON[(t.month() + 11) % 12], t.day(), t.year(), h, t.minute(), t.hour() < 12 ? "am" : "pm");
      else      snprintf(out, n, "%s %d  %d:%02d%s", MON[(t.month() + 11) % 12], t.day(), h, t.minute(), t.hour() < 12 ? "am" : "pm");
    };
    if (_jdetail) {                       // one entry in full
      d.setColor(UIColor::primary_txt);
      if (extra && _jsel == 0) {
        d.drawTextLeftAlign(0, 18, "Today");
        snprintf(buf, sizeof(buf), "%d new square%s so far", today_n, today_n == 1 ? "" : "s");
        wrapText(d, 0, 34, d.width(), buf);
      } else if (_mq->journalGet(_jsel - extra, e)) {
        char ts[32];
        when(e.at, ts, sizeof(ts), true);
        d.setColor(UIColor::secondary_txt);
        d.drawTextLeftAlign(0, 18, ts);
        if (e.cls < MQ_CLASS_COUNT) { snprintf(buf, sizeof(buf), "As a %s", MeshQuest::className(e.cls)); d.drawTextLeftAlign(0, 30, buf); }
        d.setColor(UIColor::primary_txt);
        char shown[32];
        d.translateUTF8ToBlocks(shown, e.text, sizeof(shown));
        wrapText(d, 0, 48, d.width(), shown);
      }
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, d.height() - 10, "Back: list");
      return 5000;
    }
    const int ROWS = 5;
    if (_jsel < _jtop) _jtop = _jsel;
    if (_jsel >= _jtop + ROWS) _jtop = _jsel - ROWS + 1;
    int y = 16;
    for (int k = _jtop; k < total && k < _jtop + ROWS; k++, y += 21) {
      char ts[24], text[32];
      if (extra && k == 0) {
        snprintf(ts, sizeof(ts), "Today, so far");
        snprintf(text, sizeof(text), "%d new square%s", today_n, today_n == 1 ? "" : "s");
      } else if (_mq->journalGet(k - extra, e)) {
        when(e.at, ts, sizeof(ts), false);
        snprintf(text, sizeof(text), "%s", e.text);
      } else continue;
      bool sel = k == _jsel;
      if (sel) { d.setColor(UIColor::primary_txt); d.fillRect(0, y - 1, d.width(), 20); }
      d.setColor(sel ? UIColor::window_bkg : UIColor::secondary_txt);
      d.drawTextLeftAlign(2, y, ts);
      d.setColor(sel ? UIColor::window_bkg : UIColor::primary_txt);
      char shown[32];
      d.translateUTF8ToBlocks(shown, text, sizeof(shown));
      d.drawTextEllipsized(2, y + 9, d.width() - 4, shown);
    }
    snprintf(buf, sizeof(buf), "%d", total - extra);
    d.setColor(UIColor::title_txt);
    d.drawTextRightAlign(d.width() - 1, 2, buf);
    return 5000;
  }

  // main menu: scrolls when it doesn't all fit
  bool footer = !_mq->isEnabled() || !_mq->clockOk();
  int shown = footer ? 10 : 11;
  if (_sel < _mtop) _mtop = _sel;
  if (_sel >= _mtop + shown) _mtop = _sel - shown + 1;
  int y = 15;
  for (int i = _mtop; i < MQ_MENU_ITEMS && i < _mtop + shown; i++, y += 10) {
    switch (i) {
      case 0: snprintf(buf, sizeof(buf), "Game: %s", _mq->isEnabled() ? "ON" : "OFF"); break;
      case 1:
        if (_mq->getClass() < MQ_CLASS_COUNT) snprintf(buf, sizeof(buf), "Class: %s", MeshQuest::className(_mq->getClass()));
        else snprintf(buf, sizeof(buf), "Class: choose");
        break;
      case 2: snprintf(buf, sizeof(buf), "Mini-games (%d)", _mq->pendingCount()); break;
      case 3: snprintf(buf, sizeof(buf), "Trophies & feats"); break;
      case 4: snprintf(buf, sizeof(buf), "Tools"); break;
      case 5: snprintf(buf, sizeof(buf), "My repeaters (%d)", _mq->save().my_rpt_count); break;
      case 6: snprintf(buf, sizeof(buf), "Stats"); break;
      case 7: snprintf(buf, sizeof(buf), "How to play"); break;
      case 8: snprintf(buf, sizeof(buf), "Backup / restore"); break;
      case 9: snprintf(buf, sizeof(buf), "Bandit Camp"); break;
      case 10: snprintf(buf, sizeof(buf), "Journal"); break;
      case 11: snprintf(buf, sizeof(buf), "Back"); break;
    }
    d.setColor(UIColor::primary_txt);
    if (i == _sel) {
      d.fillRect(0, y - 1, d.width(), 10);
      d.setColor(UIColor::window_bkg);
    }
    d.drawTextLeftAlign(4, y, buf);
  }
  if (_mtop > 0 || _mtop + shown < MQ_MENU_ITEMS) {          // a small scroll mark on the right
    d.setColor(UIColor::secondary_txt);
    int bar = 10 * shown * shown / MQ_MENU_ITEMS, top = 15 + 10 * shown * _mtop / MQ_MENU_ITEMS;
    d.fillRect(d.width() - 2, top, 1, bar);
  }
  d.setColor(UIColor::secondary_txt);
  if (!_mq->isEnabled()) {
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Off: no scoring");
  } else if (!_mq->clockOk()) {
    d.drawTextCentered(d.width() / 2, d.height() - 10, "Waiting for clock");
  }
  return 5000;
}

bool MeshQuestScreen::handleInput(char c) {
  bool prev = (c == KEY_UP || c == KEY_LEFT || c == KEY_PREV);
  bool next = (c == KEY_DOWN || c == KEY_RIGHT || c == KEY_NEXT);
  if (_mode == 0 && !_enc_later && _mq->encounter()) { _mode = 17; _gstate = 0; return true; }

  if (_mode == 19 || _mode == 20) return campInput(c);

  if (_mode == 14) {                      // typing the admin password
    static const char CHARS[] = "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*-_.+=?/ ";
    const int NCH = sizeof(CHARS) - 1;
    char* cur = &_pw[_pw_len - 1];
    const char* at = strchr(CHARS, *cur);
    int idx = at ? (int)(at - CHARS) : 0;
    if (c == KEY_CANCEL) { _mode = 3; return true; }
    if (c == KEY_UP) { *cur = CHARS[(idx + 1) % NCH]; return true; }
    if (c == KEY_DOWN) { *cur = CHARS[(idx + NCH - 1) % NCH]; return true; }
    if (c == KEY_RIGHT) { if (_pw_len < 15) { _pw[_pw_len++] = 'a'; _pw[_pw_len] = 0; } return true; }
    if (c == KEY_LEFT) { if (_pw_len > 1) _pw[--_pw_len] = 0; else _pw[0] = 'a'; return true; }
    if (c == KEY_ENTER) {
      _mq->expectLogin(_rlist[_rsel].key);
      if (_task->startRepeaterLogin(_rlist[_rsel].key, _pw)) { _login_at = millis(); _mode = 15; }
      else _task->showAlert("Could not send", 1200);
      memset(_pw, 0, sizeof(_pw));          // don't keep the password around
      _pw_len = 0;
      return true;
    }
    return false;
  }

  if (_mode == 15) {                      // waiting for the login answer
    if (c == KEY_CANCEL) { _mode = 3; return true; }
    return false;
  }

  if (_mode == 13) {                      // how to play: any direction turns the page
    if (c == KEY_CANCEL || (c == KEY_ENTER && _tr_sel == HELP_PAGES - 1)) { _mode = 0; return true; }
    if (prev) { if (_tr_sel > 0) _tr_sel--; return true; }
    if (next || c == KEY_ENTER) { if (_tr_sel < HELP_PAGES - 1) _tr_sel++; return true; }
    return false;
  }

  if (_mode == 12) {                      // trophies and feat
    if (c == KEY_CANCEL) { _mode = 0; return true; }
    if (c == KEY_LEFT) { _tr_page = 0; return true; }
    if (c == KEY_RIGHT) { _tr_page = 1; return true; }
    if (_tr_page == 0) {
      if (c == KEY_UP || c == KEY_PREV) { _tr_sel = (_tr_sel + MQ_TROPHY_COUNT - 1) % MQ_TROPHY_COUNT; return true; }
      if (c == KEY_DOWN || c == KEY_NEXT) { _tr_sel = (_tr_sel + 1) % MQ_TROPHY_COUNT; return true; }
      if (c == KEY_ENTER) { _mode = 0; return true; }
    } else if (c == KEY_ENTER) {
      if (_mq->getClass() == MQ_RANGER) {
        int r = _mq->markSeal();
        _task->showAlert(r > 0 ? "Block marked" : (r == 0 ? "Need a GPS fix" : "Already sealed here"), 1200);
      }
      else _mode = 0;
      return true;
    }
    return false;
  }

  if (_mode == 8) {                       // tools
    if (prev) { _tool_sel = (_tool_sel + MQ_TOOL_ITEMS - 1) % MQ_TOOL_ITEMS; return true; }
    if (next) { _tool_sel = (_tool_sel + 1) % MQ_TOOL_ITEMS; return true; }
    if (c == KEY_CANCEL) { _mode = 0; return true; }
    if (c != KEY_ENTER) return false;
    switch (_tool_sel) {
      case 0: _mq->setTool(MQ_TOOL_MAP, !_mq->toolOn(MQ_TOOL_MAP)); break;
      case 1:
        if (!_mq->toolOn(MQ_TOOL_MAP)) { _task->showAlert("Map is OFF", 1000); break; }
        _map_have = _mq->currentCell(_map_cr, _map_cc);
        _map_r0 = _map_cr - MAP_H / 2; _map_c0 = _map_cc - MAP_W / 2;
        loadMap();
        _mode = 9;
        break;
      case 2:
        if (!_mq->toolOn(MQ_TOOL_FOX) && _mq->toolOn(MQ_TOOL_SAVER)) { _task->showAlert("Power saver is ON", 1200); break; }
        _mq->setTool(MQ_TOOL_FOX, !_mq->toolOn(MQ_TOOL_FOX));
        break;
      case 3:
        _rcount = _task->listRepeaters(_rlist, sizeof(_rlist) / sizeof(_rlist[0]), false);
        _rsel = _rtop = 0;
        _mode = 11;
        break;
      case 4: _mode = 10; break;
      case 5: _mq->clearFox(); _task->showAlert("Readings cleared", 1000); break;
      case 6:
        _mq->setPowerMode((_mq->powerMode() + 1) % 3);
        if (_mq->powerMode() == 1) _task->showAlert("GPS every 10 min", 1500);
        else if (_mq->powerMode() == 2 && _mq->motionSensorOk()) _task->showAlert("GPS wakes on motion", 1500);
        else if (_mq->powerMode() == 2) { _mq->setPowerMode(0); _task->showAlert("No motion sensor", 1500); }
        else _task->showAlert("Power saver OFF", 1000);
        break;
      case 7:
        if (!_mq->hasMotionSensor()) { _task->showAlert("No motion sensor", 1500); break; }
        _mq->recalibrateCompass();
        _task->showAlert("Open the Orb, turn", 2000);
        if (_mq->toolOn(MQ_TOOL_FOX)) _mode = 10;
        break;
      case 8: _mode = 0; break;
    }
    return true;
  }

  if (_mode == 9) {                       // map: pan with the d-pad, press to re-centre
    if (c == KEY_CANCEL) { _mode = 8; return true; }
    if (!_map_have) { if (c == KEY_ENTER) _mode = 8; return c == KEY_ENTER; }
    if (c == KEY_UP) _map_r0 += 7;
    else if (c == KEY_DOWN) _map_r0 -= 7;
    else if (c == KEY_LEFT) _map_c0 -= 8;
    else if (c == KEY_RIGHT) _map_c0 += 8;
    else if (c == KEY_ENTER) { _mq->currentCell(_map_cr, _map_cc); _map_r0 = _map_cr - MAP_H / 2; _map_c0 = _map_cc - MAP_W / 2; }
    else return false;
    loadMap();
    return true;
  }

  if (_mode == 10) {                      // fox hunt screen
    if (c == KEY_CANCEL) { _mode = 8; return true; }
    if (c == KEY_ENTER) {
      if (!_mq->toolOn(MQ_TOOL_FOX)) {
        if (_mq->toolOn(MQ_TOOL_SAVER)) _task->showAlert("Power saver is ON", 1200);
        else _mq->setTool(MQ_TOOL_FOX, true);
      } else if (!_mq->save().fox_name[0]) {
        _rcount = _task->listRepeaters(_rlist, sizeof(_rlist) / sizeof(_rlist[0]), false);
        _rsel = _rtop = 0;
        _mode = 11;
      }
      return true;
    }
    return false;
  }

  if (_mode == 11) {                      // pick the fox target
    if (c == KEY_CANCEL) { _mode = 8; return true; }
    if (_rcount == 0) { if (c == KEY_ENTER) _mode = 8; return c == KEY_ENTER; }
    if (prev) { _rsel = (_rsel + _rcount - 1) % _rcount; return true; }
    if (next) { _rsel = (_rsel + 1) % _rcount; return true; }
    if (c == KEY_ENTER) {
      _mq->setFoxTarget(_rlist[_rsel].key, _rlist[_rsel].name);
      _mode = 10;
      return true;
    }
    return false;
  }

  if (_mode == 4 && (_game.game == MQ_GAME_BANDIT || _game.game == MQ_GAME_HAGGLE)) {   // encounter games
    bool bandit = _game.game == MQ_GAME_BANDIT;
    if (_gstate == 1) {
      if (bandit) {
        if (c == KEY_UP || c == KEY_LEFT) { if (_lane > 0) _lane--; return true; }
        if (c == KEY_DOWN || c == KEY_RIGHT) { if (_lane < 2) _lane++; return true; }
        if (c == KEY_CANCEL) { _hits = MQ_BANDIT_MAX_HITS; endGame(); return true; }   // fleeing mid-fight is a loss
        return false;
      }
      if (c == KEY_ENTER) { endGame(); return true; }
      return false;
    }
    if (_practice) {                                     // Deja vu demo: wake up, nothing changes
      if (c == KEY_ENTER || c == KEY_CANCEL || (!bandit && c == KEY_LEFT)) { demoWake(); return true; }
      return false;
    }
    if (bandit) { if (c == KEY_ENTER || c == KEY_CANCEL) { _mode = 0; wakeIfDreamt(); return true; } return false; }
    if (c == KEY_ENTER) {
      bool ok = _mq->buyCharm(_shop_item, _price);
      _mode = 18;
      if (!wakeIfDreamt()) _task->showAlert(ok ? "Bought!" : "Not enough Intel", 1200);
      return true;
    }
    if (c == KEY_LEFT || c == KEY_CANCEL) { _mode = 18; return true; }
    return false;
  }

  if (_mode == 22) {                      // Deja vu splash
    if (c == KEY_ENTER || c == KEY_CANCEL) { _mode = _demo_wake ? 16 : 0; _demo_wake = false; return true; }
    return false;
  }

  if (_mode == 17) {                      // an encounter has appeared
    uint8_t enc = _mq->encounter();
    if (!enc) { _mode = 0; return c == KEY_ENTER || c == KEY_CANCEL; }
    if (c == KEY_ENTER) {
      if (enc == MQ_ENC_BANDITS) { _practice = false; _game.game = MQ_GAME_BANDIT; _mode = 4; startGame(); }
      else { _shop_sel = 0; _mode = 18; sound(MQ_SND_MERCHANT); }
      return true;
    }
    if (c == KEY_LEFT) {
      _mq->skipEncounter();
      _mode = 0;
      if (!wakeIfDreamt()) _task->showAlert(enc == MQ_ENC_BANDITS ? "You fled: they stole" : "The merchant moves on", 1500);
      return true;
    }
    if (c == KEY_DOWN && enc == MQ_ENC_BANDITS) { tryEscape(); return true; }
    if (c == KEY_CANCEL) { _enc_later = true; _mode = 0; return true; }   // later: the menu; it keeps waiting
    return false;
  }

  if (_mode == 18) {                      // the merchant's wares
    if (!_mq->encounter()) { _mode = 0; return true; }
    int n = 0; uint8_t items[3];
    for (int i = 0; i < 2; i++) if (_mq->merchantStock(i) != 0xFF) items[n++] = _mq->merchantStock(i);
    bool ask = !_mq->waresAsked();
    int rows = n + (ask ? 1 : 0) + 1;
    if (prev) { _shop_sel = (_shop_sel + rows - 1) % rows; return true; }
    if (next) { _shop_sel = (_shop_sel + 1) % rows; return true; }
    if (c == KEY_ENTER && ask && _shop_sel == n) { askWares(); return true; }
    if (c == KEY_CANCEL || (c == KEY_ENTER && _shop_sel >= n)) {
      _mq->leaveMerchant();
      _mode = 0;
      if (!wakeIfDreamt()) _task->showAlert("Safe travels!", 1000);
      return true;
    }
    if (c == KEY_ENTER) {
      _shop_item = items[_shop_sel];
      _practice = false;
      _game.game = MQ_GAME_HAGGLE;
      _mode = 4;
      startGame();
      return true;
    }
    return false;
  }

  if (_mode == 4) {                       // mini-game
    if (_gstate == 0) {
      if (c == KEY_ENTER) {
        _practice = false;
        if (_mq->takePending(_game, _gtype)) startGame(); else _mode = 16;
        return true;
      }
      if (c == KEY_LEFT) {                                       // skip this one, keep its 1x
        _mq->skipPending(_gtype);
        if (!_mq->peekPending(_game, _gtype)) _mode = 16;
        return true;
      }
      if (c == KEY_CANCEL) { _mode = 16; return true; }
      return false;
    }
    if (_gstate == 1) {
      if (c == KEY_CANCEL) { endGame(); return true; }          // stopping early still uses the find
      if (_game.game == MQ_GAME_RAVEN) {
        if (c == KEY_ENTER) {
          int x = ravenTowerX(_ping, _target);
          if (!_judged) {
            _judged = 1;
            if (abs(x - RAVEN_X) <= RAVEN_WINDOW) { _hits++; if (_cursor < 3) _cursor++; sound(MQ_SND_CHIRP); }   // caught the updraft
            else _cursor--;                                                              // flapped too early
          }
          return true;
        }
        return false;
      }
      if (_game.game == MQ_GAME_TUNING) {
        if (c == KEY_LEFT || c == KEY_UP) { _cursor -= MQ_TUNING_STEP; if (_cursor < 4) _cursor = 4; return true; }
        if (c == KEY_RIGHT || c == KEY_DOWN) { _cursor += MQ_TUNING_STEP; if (_cursor > 123) _cursor = 123; return true; }
      } else if (c == KEY_ENTER) {
        int x = lockX(millis());
        if (!_judged && x > -50 && x <= 124) {
          _judged = 1;
          if (abs(x - LOCK_ZONE_X) <= lockHalfWidth(_game)) { _hits++; sound(MQ_SND_CATCH); }
          else sound(MQ_SND_MISS);
        }
        return true;
      }
      return false;
    }
    // result
    if (_practice) {
      if (c == KEY_ENTER) { startPractice(_gtype); return true; }
      if (c == KEY_CANCEL) { _practice = false; _mode = 16; return true; }
      return false;
    }
    if (c == KEY_ENTER) {
      if (_mq->peekPending(_game, _gtype)) _gstate = 0; else _mode = 16;
      return true;
    }
    if (c == KEY_CANCEL) { _mode = 16; return true; }
    return false;
  }

  if (_mode == 16) {                      // mini-games menu
    static const uint8_t TYPES[3] = { MQ_GAME_TUNING, MQ_GAME_LOCK, MQ_GAME_RAVEN };
    if (_gsel == 3 && (c == KEY_LEFT || c == KEY_RIGHT)) { _ptype = (_ptype + (c == KEY_LEFT ? 4 : 1)) % 5; return true; }
    if (prev) { _gsel = (_gsel + 8) % 9; return true; }
    if (next) { _gsel = (_gsel + 1) % 9; return true; }
    if (c == KEY_CANCEL || (c == KEY_ENTER && _gsel == 8)) { _mode = 0; return true; }
    if (c != KEY_ENTER) return false;
    if (_gsel == 3 && _ptype % 5 >= 3) { startDemo(_ptype % 5 == 3 ? MQ_ENC_BANDITS : MQ_ENC_MERCHANT); return true; }
    if (_gsel == 3) { startPractice(TYPES[_ptype % 5]); return true; }
    if (_gsel == 7) {
      _mq->setSound(!_mq->soundOn());
      if (_mq->soundOn()) sound(MQ_SND_CATCH);
      return true;
    }
    if (_gsel < 3) {
      _gtype = TYPES[_gsel];
      _practice = false;
      if (_mq->peekPending(_game, _gtype)) { _gstate = 0; _mode = 4; }
      else _task->showAlert("None waiting: try Practice", 1200);
    } else {
      uint8_t g = TYPES[_gsel - 4];
      _mq->setGameOn(g, !_mq->gameOn(g));
    }
    return true;
  }

  if (_mode == 1) {                       // class picker
    if (prev || next) {
      do {
        _pick = prev ? (_pick + MQ_CLASS_COUNT - 1) % MQ_CLASS_COUNT : (_pick + 1) % MQ_CLASS_COUNT;
      } while (_switching && _pick == _mq->getClass());
      return true;
    }
    if (c == KEY_ENTER) {
      if (_switching) {
        _tsel = 0;
        while (_tsel < MQ_TOKEN_KINDS - 1 && !_mq->tokenUsable(_tsel)) _tsel++;
        _mode = 5;
        return true;
      }
      if (_mq->chooseClass(_pick)) {
        char msg[32];
        snprintf(msg, sizeof(msg), "You are a %s!", MeshQuest::className(_pick));
        _task->showAlert(msg, 1500);
      }
      _mode = 0;
      return true;
    }
    if (c == KEY_CANCEL) { _mode = 0; return true; }
    return false;
  }

  if (_mode == 5) {                       // token chooser
    if (prev) { _tsel = (_tsel + MQ_TOKEN_KINDS - 1) % MQ_TOKEN_KINDS; return true; }
    if (next) { _tsel = (_tsel + 1) % MQ_TOKEN_KINDS; return true; }
    if (c == KEY_ENTER) {
      if (_mq->switchClass(_pick, _tsel)) {
        char msg[32];
        snprintf(msg, sizeof(msg), "Now a %s!", MeshQuest::className(_pick));
        _task->showAlert(msg, 1500);
        _mode = 0;
      } else {
        _task->showAlert("Token not ready", 1200);
      }
      return true;
    }
    if (c == KEY_CANCEL) { _mode = 1; return true; }
    return false;
  }

  if (_mode == 6 && _bconf) {             // Start over: confirm
    if (prev || next) { _bconf = _bconf == 1 ? 2 : 1; return true; }
    if (c == KEY_CANCEL || (c == KEY_ENTER && _bconf == 1)) { _bconf = 0; return true; }
    if (c != KEY_ENTER) return false;
    _bconf = 0; _bsel = 0;
    _mq->startOver();
    _map_have = false;
    _task->showAlert("Fresh start!", 1500);
    _mode = 0;
    return true;
  }
  if (_mode == 6) {                       // backup menu
    if (prev) { _bsel = (_bsel + 3) % 4; return true; }
    if (next) { _bsel = (_bsel + 1) % 4; return true; }
    if (c == KEY_CANCEL || (c == KEY_ENTER && _bsel == 3)) { _mode = 0; return true; }
    if (c != KEY_ENTER) return false;
    if (_bsel == 2) { _bconf = 1; return true; }   // the confirm starts on "No"

#ifdef MQ_BACKUP
    if (_bsel == 0) {
      _task->showAlert(_mq->sendBackup() ? "Backup sent" : "Open backup page 1st", 1500);
    } else {
      _mq->restoreBegin();
      _glast = millis();
      _mode = 7;
    }
#else
    _task->showAlert("Not in this build", 1200);
#endif
    return true;
  }

  if (_mode == 7) {                       // waiting for a restore
#ifdef MQ_BACKUP
    if (c == KEY_CANCEL) { _mq->restoreCancel(); _mode = 6; return true; }
#endif
    return false;
  }

  if (_mode == 3) {                       // My repeaters
    if (c == KEY_CANCEL) { _mode = 0; return true; }
    if (_rcount == 0) { if (c == KEY_ENTER) _mode = 0; return c == KEY_ENTER; }
    if (prev) { _rsel = (_rsel + _rcount - 1) % _rcount; return true; }
    if (next) { _rsel = (_rsel + 1) % _rcount; return true; }
    if (c == KEY_ENTER) {
      if (_mq->isMyRepeater(_rlist[_rsel].key)) {
        _mq->toggleMyRepeater(_rlist[_rsel].key);
        _task->showAlert("Unmarked", 1000);
      } else if (_mq->save().my_rpt_count >= MQ_MAX_MY_REPEATERS) {
        _task->showAlert("Max 4 repeaters", 1200);
      } else {                            // prove it: log in as admin
        strcpy(_pw, "a");
        _pw_len = 1;
        _mode = 14;
      }
      return true;
    }
    return false;
  }

  if (_mode == 2) {                       // stats: left/right turn the page, others return
    if (c == KEY_LEFT || c == KEY_RIGHT) { _stats_page ^= 1; return true; }
    if (c == KEY_ENTER || c == KEY_CANCEL || prev || next) { _mode = 0; return true; }
    return false;
  }

  if (_mode == 21) {                      // Adventure Journal
    int total = (_mq->squaresToday() > 0 ? 1 : 0) + _mq->journalCount();
    if (_jdetail) {
      if (c == KEY_CANCEL || c == KEY_ENTER) { _jdetail = false; return true; }
      if (prev && _jsel > 0) { _jsel--; return true; }
      if (next && _jsel + 1 < total) { _jsel++; return true; }
      return false;
    }
    if (c == KEY_CANCEL) { _mode = 0; return true; }
    if (c == KEY_LEFT) { _jsel = _jsel > 5 ? _jsel - 5 : 0; return true; }              // a page at a time
    if (c == KEY_RIGHT) { _jsel = _jsel + 5 < total ? _jsel + 5 : (total > 0 ? total - 1 : 0); return true; }
    if (prev) { if (_jsel > 0) _jsel--; return true; }
    if (next) { if (_jsel + 1 < total) _jsel++; return true; }
    if (c == KEY_ENTER && total > 0) { _jdetail = true; return true; }
    return false;
  }

  if (prev) { _sel = (_sel + MQ_MENU_ITEMS - 1) % MQ_MENU_ITEMS; return true; }
  if (next) { _sel = (_sel + 1) % MQ_MENU_ITEMS; return true; }
  if (c == KEY_CANCEL) { _task->gotoHomeScreen(); return true; }
  if (c != KEY_ENTER) return false;

  switch (_sel) {
    case 0:
      _mq->setEnabled(!_mq->isEnabled());
      _task->showAlert(_mq->isEnabled() ? "MeshQuest ON" : "MeshQuest OFF", 1000);
      break;
    case 1:
      if (!_mq->isEnabled()) {
        _task->showAlert("Turn game on first", 1200);
      } else if (_mq->getClass() < MQ_CLASS_COUNT) {
        bool any = false;
        for (int t = 0; t < MQ_TOKEN_KINDS; t++) any = any || _mq->tokenUsable(t);
        if (!any) { _task->showAlert("Need a token", 1200); break; }
        _switching = true;
        _pick = (_mq->getClass() + 1) % MQ_CLASS_COUNT;
        _mode = 1;
      } else {
        _switching = false;
        _pick = 0;
        _mode = 1;
      }
      break;
    case 2:
      _gsel = _mq->pendingCount(MQ_GAME_TUNING) ? 0 : (_mq->pendingCount(MQ_GAME_LOCK) ? 1 : (_mq->pendingCount(MQ_GAME_RAVEN) ? 2 : 0));
      _mode = 16;
      break;
    case 3:
      _tr_sel = 0; _tr_page = 0;
      _mode = 12;
      break;
    case 4:
      _tool_sel = 0;
      _mode = 8;
      break;
    case 5:
      _rcount = _task->listRepeaters(_rlist, sizeof(_rlist) / sizeof(_rlist[0]), true);
      _rsel = _rtop = 0;
      _mode = 3;
      break;
    case 6:
      _mode = 2;
      _stats_page = 0;
      break;
    case 7:
      _tr_sel = 0;
      _mode = 13;
      break;
    case 8:
      _bsel = 0;
      _mode = 6;
      break;
    case 9:
      if (!_mq->isEnabled()) { _task->showAlert("Turn game on first", 1200); break; }
      _bc_sel = 0;
      _mode = 19;
      break;
    case 10:
      _jsel = _jtop = 0; _jdetail = false;
      _mode = 21;
      break;
    case 11:
      _task->gotoHomeScreen();
      break;
  }
  return true;
}

#endif // MESHQUEST
