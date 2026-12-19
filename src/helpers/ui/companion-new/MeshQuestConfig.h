#pragma once
// ---------------------------------------------------------------------------
// MeshQuest settings file.
// Every point value, cap, cooldown and distance lives here so the game can be
// rebalanced without touching the game code. Any value can also be overridden
// from platformio.ini with -D <NAME>=<value>.
// ---------------------------------------------------------------------------

// ---- Intel payouts --------------------------------------------------------
#ifndef MQ_PTS_NODE_NEW
  #define MQ_PTS_NODE_NEW        10   // first time a node is heard
#endif
#ifndef MQ_PTS_NODE_SECOND
  #define MQ_PTS_NODE_SECOND      5   // the second day it is heard
#endif
#ifndef MQ_PTS_NODE_LATER
  #define MQ_PTS_NODE_LATER       1   // every later day it is heard
#endif
#ifndef MQ_REPEAT_DAILY_CAP
  #define MQ_REPEAT_DAILY_CAP   100   // Intel a day from hearing nodes you already know
#endif
#ifndef MQ_SQUARE_DAILY_CAP
  #define MQ_SQUARE_DAILY_CAP    50   // new squares that pay Intel each day (more still clear the map)
#endif
#ifndef MQ_PTS_SQUARE
  #define MQ_PTS_SQUARE           5   // new grid square visited
#endif
#ifndef MQ_PTS_MSG_BASE
  #define MQ_PTS_MSG_BASE        10   // message delivered (confirmed by ACK)
#endif
#ifndef MQ_PTS_MSG_PER_HOP
  #define MQ_PTS_MSG_PER_HOP      5   // plus this much per hop on the route
#endif
#ifndef MQ_MSG_DAILY_CAP
  #define MQ_MSG_DAILY_CAP        5   // scoring messages per day
#endif
#ifndef MQ_PTS_CHECKIN
  #define MQ_PTS_CHECKIN          5   // daily check-in: hear any repeater that day
#endif
#ifndef MQ_SPECIALTY_PCT
  #define MQ_SPECIALTY_PCT       50   // class specialty bonus, percent
#endif

#ifndef MQ_PTS_RELAY_NODE
  #define MQ_PTS_RELAY_NODE       5   // Artificer: each different node your repeater carries for, per day
#endif
#ifndef MQ_RELAY_DAILY_CAP
  #define MQ_RELAY_DAILY_CAP     20   // Artificer: nodes credited per day at most
#endif

#ifndef MQ_WELCOME_WINDOW_SECS
  #define MQ_WELCOME_WINDOW_SECS 86400  // Paladin: welcome a new node within this time of finding it
#endif

// ---- Mini-games and tokens --------------------------------------------------
#ifndef MQ_GAME_WINDOW_SECS
  #define MQ_GAME_WINDOW_SECS  86400  // a find's mini-game can be played for this long
#endif
#ifndef MQ_TUNING_MILLIS
  #define MQ_TUNING_MILLIS     12000  // Signal Tuning run time
#endif
#ifndef MQ_TUNING_STEP
  #define MQ_TUNING_STEP          10  // pixels the tuner moves per press
#endif
#ifndef MQ_TUNING_ZONE
  #define MQ_TUNING_ZONE           9  // how close (pixels) the tuner must be to count as on signal
#endif
#ifndef MQ_TUNING_PERFECT_PCT
  #define MQ_TUNING_PERFECT_PCT   85  // time on the signal that counts as a perfect run
#endif
#ifndef MQ_LOCK_SQUARES
  #define MQ_LOCK_SQUARES          3  // one Satellite Lock for every 3 new squares
#endif
#ifndef MQ_LOCK_PINGS
  #define MQ_LOCK_PINGS            6  // Satellite Lock pings per game
#endif
#ifndef MQ_NOVICE_KEEP_PCT
  #define MQ_NOVICE_KEEP_PCT      25  // share of your Intel a Novice switch starts the new class with
#endif
#ifndef MQ_JOURNEY_KEEP_PCT
  #define MQ_JOURNEY_KEEP_PCT     50  // ...a Journeyman switch
#endif
#ifndef MQ_MASTER_COOLDOWN_SECS
  #define MQ_MASTER_COOLDOWN_SECS 604800  // Master token: one switch per week
#endif

// ---- Random encounters and charms -------------------------------------------
#define MQ_ENC_CHANCE_PCT        50   // chance each day of an encounter (at most one a day)
#define MQ_ENC_FROM_HOUR          9   // it may appear from this local hour...
#define MQ_ENC_TO_HOUR           21   // ...until this hour (9 pm); night belongs to Deja vu
#define MQ_ENC_SECS            1800   // (no longer used: an encounter now waits until you deal with it)
#define MQ_ENC_STILL_SECS       120   // it waits until you have been still this long
#define MQ_ENC_REPEATER_SECS   1800   // ...and heard a repeater within this long
#define MQ_BANDIT_LOSS           25   // Intel stolen if the bandits win
#define MQ_BANDIT_IGNORE         40   // Intel stolen if you ignore or flee them
#define MQ_BANDIT_WIN            25   // Intel for fending them off
#define MQ_BANDIT_ARROWS         10
#define MQ_BANDIT_MAX_HITS        3
#define MQ_CHARM_PRICE_FULL      40   // a charm's price with a poor haggle
#define MQ_CHARM_PRICE_BEST      25   // ...and with a perfect one
#define MQ_FORTUNE_FINDS          3   // Amulet of Fortune: finds at double Intel

// ---- Deja vu: night encounters, most of them only dreams --------------------
#define MQ_DREAM_FROM_HOUR       21   // night encounters may appear from this local hour...
#define MQ_DREAM_TO_HOUR          9   // ...until this hour the next morning
#define MQ_DREAM_CHANCE_PCT      (MQ_ENC_CHANCE_PCT / 3)   // a third as often as by day
#define MQ_DREAM_PCT             70   // chance a night encounter was only a dream
#define MQ_DREAM_HINT_PCT        50   // ...and chance a dream gives itself away with a dreamy splash
#define MQ_DREAM_WIN             10   // Intel for beating bandits in a dream (a real win pays MQ_BANDIT_WIN)
#define MQ_DREAM_DEAL             5   // Intel for striking a deal in a dream (no charm, nothing spent)

// ---- Map grid -------------------------------------------------------------
#ifndef MQ_GRID_MILES
  #define MQ_GRID_MILES        0.3f   // grid square size, miles per side
#endif
#ifndef MQ_REPEATER_FRESH_SECS
  #define MQ_REPEATER_FRESH_SECS 600  // a square only counts if a repeater was heard this recently
#endif
#ifndef MQ_GPS_POLL_MILLIS
  #define MQ_GPS_POLL_MILLIS   10000  // how often the game checks the GPS position
#endif

// ---- Class specialties ----------------------------------------------------
#ifndef MQ_NIGHT_START_HOUR
  #define MQ_NIGHT_START_HOUR    20   // Rogue: night runs from this local hour...
#endif
#ifndef MQ_NIGHT_END_HOUR
  #define MQ_NIGHT_END_HOUR       6   // ...until this local hour
#endif
#ifndef MQ_ROGUE_WEAK_SNR
  #define MQ_ROGUE_WEAK_SNR    -7.0f  // Rogue: a signal at or below this SNR counts as weak
#endif
#ifndef MQ_MAGE_LONG_MILES
  #define MQ_MAGE_LONG_MILES   10.0f  // Mage: a node heard directly from at least this far
#endif
#ifndef MQ_RANGER_MIN_NODES
  #define MQ_RANGER_MIN_NODES    10   // Ranger: distinct nodes found before class bonus engages
#endif

// ---- Ranks (lifetime Intel in the current class) --------------------------
#define MQ_RANK_SCOUT        500
#define MQ_RANK_ADEPT       1500
#define MQ_RANK_VETERAN     5000
#define MQ_RANK_CHAMPION   10000
#define MQ_RANK_LEGEND     15000

// ---- Class token feats -----------------------------------------------------
#define MQ_CLASS_TOKEN_SECS   2592000UL  // a class token gives 30 days of free switching
#define MQ_SEAL_SIZE             10   // Cartographer's Seal: block of 10 x 10 squares (3 miles)
#define MQ_SEAL_NEEDED           85   // ...squares to cover
#define MQ_SHADOW_NODES           6   // Shadow Network: new nodes found at night
#define MQ_SHADOW_NIGHTS          3   // ...spread over at least this many nights
#define MQ_FARSIGHT_MILES     15.0f   // Farsight: heard directly from farther than this
#define MQ_FARSIGHT_GAP_SECS  43200   // ...12 hours apart if all from one square
#define MQ_KEYSTONE_NODES         5   // Keystone: nodes your repeater carries
#define MQ_KEYSTONE_WINDOW  2592000UL  // ...within 30 days
#define MQ_KEYSTONE_MIN_DAYS      7   // ...watched for at least a week
#define MQ_KEYSTONE_UPTIME_PCT   90   // ...repeater heard on this share of days

// ---- Field tools -----------------------------------------------------------
#define MQ_SAVER_GPS_SECS      600   // power saver: GPS gets a fix every 10 minutes, then sleeps
#ifndef MQ_MOTION_IDLE_MILLIS
  #define MQ_MOTION_IDLE_MILLIS 180000  // motion mode: GPS sleeps after 3 minutes without movement
#endif
#ifndef MQ_MOTION_THRESHOLD
  #define MQ_MOTION_THRESHOLD   1000  // motion mode: change in acceleration that counts as movement (16384 = 1 g)
#endif
#define MQ_MOTION_READ_MILLIS  500   // how often the motion sensor is read

// ---- Storage --------------------------------------------------------------
#ifndef MQ_MAX_NODES
  #define MQ_MAX_NODES          512   // nodes remembered for scoring (8 bytes of RAM each)
#endif
#ifndef MQ_SAVE_DELAY_MILLIS
  #define MQ_SAVE_DELAY_MILLIS 30000  // batch writes to flash, at most one save per 30 s
#endif

// ---- motion extras: shake and compass ------------------------------------------
#define MQ_SHAKE_JOLTS            4   // jolts within the window that make a shake
#define MQ_SHAKE_WINDOW_MILLIS 1500
#define MQ_SHAKE_JOLT          14000  // change in acceleration that counts as a jolt (16384 = 1 g)
#define MQ_ESCAPE_PCT            40   // chance a shake (or Down) slips away from the bandits
#define MQ_REROLL_PCT            50   // chance the merchant has other wares
#define MQ_FAST_READ_MILLIS      40   // sampling while a motion screen is open
#define MQ_MAG_CAL_SPAN         250   // raw compass range each of two axes must cover to calibrate
#ifndef MQ_COMPASS_OFFSET_DEG
  #define MQ_COMPASS_OFFSET_DEG   0   // turn the compass if the board sits rotated in the case
#endif

// ---- game sounds (the Super IO buzzer) -----------------------------------------
#define MQ_SND_TICK      "tick:d=32,o=7,b=255:c"
#define MQ_SND_CATCH     "catch:d=32,o=6,b=200:e7"
#define MQ_SND_MISS      "miss:d=16,o=4,b=200:c"
#define MQ_SND_CHIRP     "chirp:d=32,o=7,b=240:g,c8"
#define MQ_SND_HIT       "hit:d=8,o=4,b=255:c"
#define MQ_SND_MERCHANT  "merchant:d=16,o=6,b=180:c,e,g,c7,8p,g,c7,8e7"
#define MQ_SND_BANDITS   "bandits:d=8,o=4,b=110:a,p,g#,p,g,p,4f#,2d#"
#define MQ_SOUND_OFF_BIT 0x80   // in games_off: game sounds switched off

// ---- screen stays on during mini-games and the Scrying Orb ---------------------
#define MQ_AWAKE_MAX_MILLIS  (30UL * 60 * 1000)   // ...until this long without a button press

// ---- Bandit Camp sounds ---------------------------------------------------------
#define MQ_SND_FIRE      "fire:d=32,o=5,b=255:c,e"
#define MQ_SND_THUD      "thud:d=16,o=4,b=200:e"
#define MQ_SND_WIN       "win:d=16,o=6,b=180:c,e,g,8c7"

// ---- avatar animation ----
#ifndef MQ_REST_AFTER_MINS
  #define MQ_REST_AFTER_MINS   30   // home page unseen this long: the avatar is sitting, resting, when you look
#endif
#ifndef MQ_SLEEP_AFTER_HOURS
  #define MQ_SLEEP_AFTER_HOURS 6    // unseen this long: asleep by a campfire
#endif
#ifndef MQ_HOME_ANIM_MILLIS
  #define MQ_HOME_ANIM_MILLIS  400  // home page redraw while the avatar animates
#endif

// ---- Adventure Journal and coverage log ----
#ifndef MQ_JOURNAL_MAX
  #define MQ_JOURNAL_MAX   600   // entries kept on the storage chip (32 bytes each) ...
#endif
#ifndef MQ_JOURNAL_KEEP
  #define MQ_JOURNAL_KEEP  500   // ... trimmed back to this many, oldest dropped
#endif
#ifndef MQ_COV_MAX
  #define MQ_COV_MAX       8000  // coverage squares logged (12 bytes each)
#endif
#ifndef MQ_COV_WEAK_SNR
  #define MQ_COV_WEAK_SNR  -5    // a square whose best SNR is below this (dB) shows as weak on the map
#endif
