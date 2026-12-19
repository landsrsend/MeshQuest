#include <Arduino.h>
#include <vector>
#include <string>
#include <helpers/ui/DisplayDriver.h>
#define private public
#include "Compose.h"
#undef private
uint32_t g_millis = 1000;
MockSerial Serial;
ColorVal UIColor::window_bkg = 0, UIColor::title_bkg = 0, UIColor::title_txt = 1, UIColor::primary_txt = 1,
         UIColor::secondary_txt = 1, UIColor::warning_txt = 1, UIColor::popup_bkg = 0, UIColor::popup_txt = 1,
         UIColor::corp_blue = 1;
int overflow = 0;
// 128x128 framebuffer that records text for later rendering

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


#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); fails++; } else passes++; } while (0)
int fails = 0, passes = 0;

struct Host : ComposeHost {
  std::vector<ComposeTarget> t; std::string last; int sends = 0, chan_sends = 0, done = 0; uint8_t last_attempt = 0; int result = 2;
  uint32_t now = 1800000000;
  uint32_t nowSecs() override { return now; }
  int listTargets(ComposeTarget* out, int max) override { int n = 0; for (auto& x : t) if (n < max) out[n++] = x; return n; }
  int sendDirect(const uint8_t*, const char* text, uint8_t attempt, uint32_t& to) override { last = text; sends++; last_attempt = attempt; to = 5000; return result; }
  bool sendChannel(uint8_t, const char* text) override { last = text; chan_sends++; return true; }
  void composeAlert(const char* s, int) override { printf("ALERT: %s\n", s); }
  void composeDone() override { done++; }
};

static ComposeTarget tgt(uint8_t kind, const char* name, uint8_t k0 = 0) {
  ComposeTarget x; memset(&x, 0, sizeof(x)); x.kind = kind; strcpy(x.name, name); x.key[0] = k0; x.chan = 0; return x;
}

// move the highlight to a letter and press it
static void typeLetter(ComposeScreen& s, char ch) {
  for (int r = 0; r < 3; r++) for (int c = 0; c < 10; c++) {
    char k = COMPOSE_LETTERS[r][c];
    if (k == ch || (k >= 'a' && k <= 'z' && k - 'a' + 'A' == ch)) {
      while (s._row != r) s.handleInput(KEY_DOWN);
      while (s._col != c) s.handleInput(KEY_RIGHT);
      s.handleInput(KEY_ENTER); return;
    }
  }
}
static void pressBottom(ComposeScreen& s, int k) {
  while (s._row != 3) s.handleInput(KEY_DOWN);
  while (s._col != k) s.handleInput(KEY_RIGHT);
  s.handleInput(KEY_ENTER);
}

int main() {
  Host h; h.t.push_back(tgt(1, "Public")); h.t.push_back(tgt(0, "Bob", 0x42)); h.t.push_back(tgt(0, "Alice", 0x43));
  ComposeScreen s(&h);
  FakeDisplay d;

  s.open(); CHECK(s._n == 3); d.clear(); s.render(d); d.dump("out/compose_pick.txt");
  s.handleInput(KEY_UP); CHECK(s._sel == 2);            // wraps to the bottom
  s.handleInput(KEY_DOWN); s.handleInput(KEY_DOWN); CHECK(s._sel == 1);
  s.handleInput(KEY_ENTER); CHECK(s.mode() == ComposeScreen::KEYS); CHECK(strcmp(s._to.name, "Bob") == 0);
  CHECK(s._shift == 1);                                  // capital to start

  typeLetter(s, 'H'); typeLetter(s, 'i'); CHECK(strcmp(s.text(), "Hi") == 0);
  pressBottom(s, CK_SPACE); typeLetter(s, 'b'); typeLetter(s, 'o'); typeLetter(s, 'b');
  CHECK(strcmp(s.text(), "Hi bob") == 0);
  s.handleInput(KEY_CANCEL); CHECK(strcmp(s.text(), "Hi bo") == 0);   // Back deletes
  typeLetter(s, 'b'); typeLetter(s, '.'); pressBottom(s, CK_SPACE); CHECK(s._shift == 1);   // capital after a full stop
  typeLetter(s, 'O'); typeLetter(s, 'k');
  CHECK(strcmp(s.text(), "Hi bob. Ok") == 0);
  pressBottom(s, CK_SYM); s._row = 0; s._col = 6; s.handleInput(KEY_ENTER); CHECK(strcmp(s.text(), "Hi bob. Ok7") == 0);
  pressBottom(s, CK_SYM);
  // navigation wraps and lands on the wide keys
  s._row = 2; s._col = 9; s.handleInput(KEY_DOWN); CHECK(s._row == 3 && s._col == CK_SEND);
  s.handleInput(KEY_DOWN); CHECK(s._row == 0 && s._col >= 8);
  s._row = 0; s._col = 0; s.handleInput(KEY_LEFT); CHECK(s._col == 9);
  s._row = 0; s._col = 0; s.handleInput(KEY_UP); CHECK(s._row == 3 && s._col == CK_SHIFT);
  d.clear(); s.render(d); d.dump("out/compose_keys.txt");

  // send and wait for the receipt
  pressBottom(s, CK_SEND); CHECK(h.sends == 1); CHECK(h.last == "Hi bob. Ok7"); CHECK(s.mode() == ComposeScreen::STATUS);
  CHECK(s._state == 1);
  d.clear(); s.render(d); d.dump("out/compose_status.txt");
  uint8_t other[6] = { 0x43 }; s.onDelivered(other); CHECK(s._state == 1);    // someone else's receipt
  g_millis += 6000; s.poll(); CHECK(h.sends == 2); CHECK(h.last_attempt == 1); // no receipt: try again
  uint8_t bob[6] = { 0x42 }; s.onDelivered(bob); CHECK(s._state == 2);
  s.handleInput(KEY_ENTER); CHECK(h.done == 1);

  // no receipt after three tries
  s.openFor(tgt(0, "Bob", 0x42)); typeLetter(s, 'y'); pressBottom(s, CK_SEND);
  g_millis += 6000; s.poll(); g_millis += 6000; s.poll(); CHECK(h.sends == 5);
  g_millis += 6000; s.poll(); CHECK(h.sends == 5); CHECK(s._state == 3);

  // channel, quick reply
  s.open(); s.handleInput(KEY_ENTER); CHECK(s._to.kind == 1);
  pressBottom(s, CK_QUICK); CHECK(s.mode() == ComposeScreen::QUICK);
  d.clear(); s.render(d); d.dump("out/compose_quick.txt");
  s.handleInput(KEY_DOWN); s.handleInput(KEY_ENTER); CHECK(h.chan_sends == 1); CHECK(h.last == "On my way"); CHECK(s._state == 4);
  d.clear(); s.render(d);

  // Back on an empty message: back to the list; from a reply: leaves
  s.open(); s.handleInput(KEY_ENTER); s.handleInput(KEY_CANCEL); CHECK(s.mode() == ComposeScreen::PICK);
  int dn = h.done; s.openFor(tgt(0, "Bob", 0x42)); s.handleInput(KEY_CANCEL); CHECK(h.done == dn + 1);
  // empty send is refused, message length is capped
  s.openFor(tgt(0, "Bob", 0x42)); pressBottom(s, CK_SEND); CHECK(s.mode() == ComposeScreen::KEYS);
  for (int i = 0; i < 200; i++) typeLetter(s, 'a'); CHECK(s._len == COMPOSE_MAX_LEN);
  d.clear(); s.render(d); d.dump("out/compose_full.txt");
  // empty list
  Host e; ComposeScreen s2(&e); s2.open(); d.clear(); s2.render(d); s2.handleInput(KEY_ENTER); CHECK(e.done == 1);

  // ---- inbox ----
  {
    Host h2; h2.t.push_back(tgt(1, "Public")); h2.t.push_back(tgt(0, "Bob", 0x42));
    MsgInbox* box = new MsgInbox();
    ComposeScreen s3(&h2, box);
    s3.openMenu(); CHECK(s3.mode() == ComposeScreen::MENU);
    d.clear(); s3.render(d); d.dump("out/msg_menu_empty.txt");
    s3.handleInput(KEY_DOWN); s3.handleInput(KEY_ENTER); CHECK(s3.mode() == ComposeScreen::INBOX);
    d.clear(); s3.render(d); d.dump("out/inbox_empty.txt");
    uint8_t bob[6] = { 0x42 };
    box->add(h2.now - 7200, 0, bob, 0, "Bob", "Are you heading out to the ranch this weekend? I can bring the spare antenna and the solar panel if you want to try the hill.");
    uint16_t s2 = box->add(h2.now - 300, 1, NULL, 0, "Public", "Alice: anyone hear the new repeater on the water tower?");
    box->add(h2.now - 20, 0, bob, 0, "Bob", "On my way");
    CHECK(box->n == 3); CHECK(box->unreadCount() == 3); CHECK(strcmp(box->get(0).text, "On my way") == 0);
    box->markSerialRead(s2); CHECK(box->unreadCount() == 2); CHECK(!box->get(1).unread);
    s3.openMenu(); d.clear(); s3.render(d); d.dump("out/msg_menu.txt");
    s3.openInbox(); d.clear(); s3.render(d); d.dump("out/inbox.txt");
    s3.handleInput(KEY_DOWN); s3.handleInput(KEY_DOWN); CHECK(s3._isel == 2);
    s3.handleInput(KEY_ENTER); CHECK(s3.mode() == ComposeScreen::READ); CHECK(!box->get(2).unread); CHECK(box->unreadCount() == 1);
    d.clear(); s3.render(d); d.dump("out/inbox_read.txt");
    s3.handleInput(KEY_DOWN); s3.handleInput(KEY_DOWN); s3.handleInput(KEY_DOWN); d.clear(); s3.render(d);
    CHECK(s3._rscroll <= 2);                                   // scrolls, but not past the end
    s3.handleInput(KEY_RIGHT); CHECK(s3._ropen == 0); CHECK(box->unreadCount() == 0);   // next message wraps round
    s3.handleInput(KEY_ENTER); CHECK(s3.mode() == ComposeScreen::KEYS); CHECK(strcmp(s3._to.name, "Bob") == 0);
    CHECK(s3._to.key[0] == 0x42);                              // reply goes to Bob
    s3.openInbox(); s3._isel = 1; s3.handleInput(KEY_ENTER); s3.handleInput(KEY_ENTER);
    CHECK(s3.mode() == ComposeScreen::KEYS); CHECK(s3._to.kind == 1);   // reply to the channel
    s3.openInbox(); s3.handleInput(KEY_CANCEL); CHECK(s3.mode() == ComposeScreen::MENU);
    int dn = h2.done; s3.handleInput(KEY_CANCEL); CHECK(h2.done == dn + 1);
    // it holds the last 30, newest first
    for (int i = 0; i < 40; i++) { char t[20]; snprintf(t, sizeof(t), "msg %d", i); box->add(h2.now + i, 0, bob, 0, "Bob", t); }
    CHECK(box->n == INBOX_MAX); CHECK(strcmp(box->get(0).text, "msg 39") == 0); CHECK(strcmp(box->get(29).text, "msg 10") == 0);
    // saved and loaded byte for byte
    MsgInbox* copy = new MsgInbox(); memcpy(copy, box, MsgInbox::savedSize());
    CHECK(copy->valid()); CHECK(strcmp(copy->get(0).text, "msg 39") == 0); CHECK(copy->unreadCount() == box->unreadCount());
    MsgInbox junk; memset(&junk, 0x5A, MsgInbox::savedSize()); CHECK(!junk.valid());
    // a long message is cut to fit, never overflowing
    char big[400]; memset(big, 'x', sizeof(big) - 1); big[399] = 0;
    box->add(h2.now, 0, bob, 0, "A very long sender name indeed", big);
    CHECK(strlen(box->get(0).text) == INBOX_TEXT - 1); CHECK(strlen(box->get(0).from) == 23);
    s3.openInbox(); d.clear(); s3.render(d); s3.handleInput(KEY_ENTER); d.clear(); s3.render(d); d.dump("out/inbox_long.txt");
    // long press: confirm, then delete
    {
      int before = box->n; char second[24]; strcpy(second, box->get(1).text);
      s3.openInbox(); s3.handleInput(KEY_CONTEXT_MENU); CHECK(s3._confirm_del);
      d.clear(); s3.render(d); d.dump("out/inbox_delete.txt");
      s3.handleInput(KEY_CANCEL); CHECK(!s3._confirm_del); CHECK(box->n == before);           // Back keeps it
      s3.handleInput(KEY_CONTEXT_MENU); s3.handleInput(KEY_ENTER);
      CHECK(box->n == before - 1); CHECK(strcmp(box->get(0).text, second) == 0); CHECK(box->dirty);
      s3._isel = 3; s3.handleInput(KEY_ENTER); CHECK(s3.mode() == ComposeScreen::READ);
      char fourth[24]; strcpy(fourth, box->get(4).text);
      s3.handleInput(KEY_CONTEXT_MENU); s3.handleInput(KEY_ENTER);                       // from the reading view
      CHECK(s3.mode() == ComposeScreen::INBOX); CHECK(box->n == before - 2); CHECK(strcmp(box->get(3).text, fourth) == 0);
      while (box->n > 1) { s3._isel = box->n - 1; s3.handleInput(KEY_CONTEXT_MENU); s3.handleInput(KEY_ENTER); CHECK(s3._isel < box->n); }
      s3._isel = 0; s3.handleInput(KEY_CONTEXT_MENU); s3.handleInput(KEY_ENTER); CHECK(box->n == 0);
      d.clear(); s3.render(d);
      s3.handleInput(KEY_CONTEXT_MENU); CHECK(!s3._confirm_del);                              // nothing left to delete
      box->add(h2.now, 0, bob, 0, "Bob", "after"); CHECK(box->n == 1); CHECK(strcmp(box->get(0).text, "after") == 0);
    }
    printf("inbox: %d bytes saved\n", MsgInbox::savedSize());
    delete box; delete copy;
  }
  printf("text overflows: %d\n%d passed, %d failed\n", overflow, passes, fails);
  return fails ? 1 : 0;
}
