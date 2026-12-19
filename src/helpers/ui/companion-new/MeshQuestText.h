#pragma once
// =============================================================================
// MeshQuest words you can change. Each list is a pool: one line is picked at
// random. Add or remove lines freely; keep each line under about 40 characters
// so it fits in two lines on the 128-pixel screen.
// =============================================================================

// The splash that greets you when an encounter is waiting: four pools,
// bandits or merchant, by day (9 am - 9 pm) or by night (9 pm - 9 am)
static const char* const MQ_SPLASH_BANDITS_DAY[] = {
  "Bandits block the road ahead!",
  "Arrows whistle past. Bandits!",
  "Shadows move by the roadside...",
  "A rough voice: \"Your Intel or else!\"",
  "Ambush on the trail!",
  "An arrow thunks into the post beside you.",
  "Archers on the ridge!",
};
static const char* const MQ_SPLASH_BANDITS_NIGHT[] = {
  "Torches flicker in the dark. Bandits!",
  "A twig snaps beyond the campfire...",
  "Masked figures circle in the moonlight.",
  "Something's out there in the dark.",
  "Shadows move between the trees.",
  "Something snapped a twig nearby.",
  "An arrow whistles past in the dark.",
  "Bowstrings creak in the shadows.",
};
static const char* const MQ_SPLASH_MERCHANT_DAY[] = {
  "A trader waves you over.",
  "A wagon of charms rolls up.",
  "A merchant spreads out his wares.",
  "\"Charms! Fine charms for sale!\"",
  "A cart rattles up the road.",
  "Someone's selling. Interested?",
};
static const char* const MQ_SPLASH_MERCHANT_NIGHT[] = {
  "A lantern sways. A merchant, so late?",
  "A cloaked trader steps out of the fog.",
  "\"Psst. Rare charms. Tonight only.\"",
  "A wagon creaks by in the moonlight.",
  "A lantern bobs in the dark.",
  "A hooded trader whispers your name.",
};

// Deja vu: the dreamy splash. Only some dreams show it (MQ_DREAM_HINT_PCT), so
// seeing it means a dream, but not seeing it doesn't mean it's real.
static const char* const MQ_SPLASH_BANDITS_DREAM[] = {
  "The road shimmers... bandits, or a dream?",
  "Bandits again? This feels familiar...",
  "Hazy figures drift out of the mist.",
  "You've lived this ambush before...",
};
static const char* const MQ_SPLASH_MERCHANT_DREAM[] = {
  "A merchant you swear you've met before.",
  "His wagon floats an inch off the road.",
  "Everything glows softly. A merchant?",
  "Deja vu... this trader, this place.",
};

// Deja vu: what your character says on waking from a dream
static const char* const MQ_DREAM_LINES[] = {
  "\"That felt so real... was any of it?\"",
  "\"Deja vu. I've walked this road before.\"",
  "\"My heart's still pounding. Just a dream.\"",
  "\"I woke up holding my radio like a sword.\"",
  "\"Even in my sleep, the mesh hums.\"",
  "\"I could swear I felt those arrows.\"",
  "\"I can still smell their campfire smoke.\"",
  "\"I'd know that merchant's face anywhere.\"",
  "\"That felt too real.\"",
  "\"Was I just... there?\"",
  "\"I can still smell the smoke.\"",
  "\"Just a dream. Right?\"",
};

#define MQ_POOL_N(a) ((int)(sizeof(a) / sizeof((a)[0])))
