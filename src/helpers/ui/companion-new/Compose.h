#pragma once
// Standalone messaging: pick a channel or contact, type on a QWERTY keyboard
// with the d-pad, send, and watch for the delivery receipt.

#include <Arduino.h>
#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include <helpers/ui/DisplayDriver.h>
#include <helpers/ui/UIScreen.h>

#ifndef COMPOSE_MAX_LEN
  #define COMPOSE_MAX_LEN      130   // characters in one message
#endif
#define COMPOSE_MAX_TARGETS     40
#define COMPOSE_TRIES            3   // direct messages: send up to this many times until a receipt

struct ComposeTarget {
  uint8_t  kind;          // 0 contact, 1 channel
  uint8_t  key[6];        // contact public key prefix
  uint8_t  chan;          // channel index
  char     name[24];
  uint32_t lastmod;       // contacts: newest first
};

// ---- inbox: the last messages received, kept through a restart ---------------
#define INBOX_MAX        30
#define INBOX_TEXT      161
#define INBOX_MAGIC     0x31584E49UL   // "INX1"

struct InboxMsg {
  uint32_t at;            // when it arrived (device clock, seconds)
  uint16_t serial;        // counts up with every message, so a pop-up can find its entry
  uint8_t  kind;          // 0 contact, 1 channel, 0xFF cannot reply
  uint8_t  key[6];
  uint8_t  chan;
  uint8_t  unread;
  char     from[24];
  char     text[INBOX_TEXT];
};

class MsgInbox {
public:
  uint32_t magic;
  uint8_t  n, head;        // head: the newest
  uint16_t next_serial;
  InboxMsg m[INBOX_MAX];
  // not saved
  bool     dirty;
  unsigned long changed;

  MsgInbox() { clear(); }
  void clear() { memset(this, 0, sizeof(*this)); magic = INBOX_MAGIC; head = INBOX_MAX - 1; }
  static int savedSize() { return (int)offsetof(MsgInbox, dirty); }
  bool valid() const { return magic == INBOX_MAGIC && n <= INBOX_MAX && head < INBOX_MAX; }

  uint16_t add(uint32_t at, uint8_t kind, const uint8_t* key, uint8_t chan, const char* from, const char* text) {
    head = (head + 1) % INBOX_MAX;
    if (n < INBOX_MAX) n++;
    InboxMsg& e = m[head];
    memset(&e, 0, sizeof(e));
    e.at = at; e.kind = kind; e.chan = chan; e.unread = 1; e.serial = next_serial++;
    if (key) memcpy(e.key, key, 6);
    strncpy(e.from, from ? from : "", sizeof(e.from) - 1);
    strncpy(e.text, text ? text : "", sizeof(e.text) - 1);
    touch(true);
    return e.serial;
  }
  // 0 is the newest
  InboxMsg& get(int i) { return m[(head + INBOX_MAX - i) % INBOX_MAX]; }
  int unreadCount() const { int u = 0; for (int i = 0; i < n; i++) if (m[(head + INBOX_MAX - i) % INBOX_MAX].unread) u++; return u; }
  void markRead(int i) { if (i < n && get(i).unread) { get(i).unread = 0; touch(false); } }
  void markSerialRead(uint16_t serial) {
    for (int i = 0; i < n; i++) if (get(i).serial == serial && get(i).unread) { get(i).unread = 0; touch(false); }
  }
  void touch(bool now) { dirty = true; changed = now ? 0 : millis(); }
  // delete one message (0 is the newest); older ones move up to fill the gap
  void remove(int i) {
    if (i < 0 || i >= n) return;
    for (int k = i; k < n - 1; k++) get(k) = get(k + 1);
    memset(&get(n - 1), 0, sizeof(InboxMsg));
    n--;
    touch(true);
  }
};

// what the compose screen needs from the rest of the firmware
class ComposeHost {
public:
  virtual int  listTargets(ComposeTarget* out, int max) = 0;   // channels, then contacts
  virtual int  listRooms(ComposeTarget* out, int max) { (void)out; (void)max; return 0; }
  // 0 failed, 1 sent by flood, 2 sent direct; timeout_ms is how long to wait for the receipt
  virtual int  sendDirect(const uint8_t* key, const char* text, uint8_t attempt, uint32_t& timeout_ms) = 0;
  virtual bool sendChannel(uint8_t idx, const char* text) = 0;
  virtual void composeAlert(const char* text, int ms) = 0;
  virtual void composeDone() = 0;                              // back to the home screen
  virtual uint32_t nowSecs() { return 0; }                     // device clock, for "5m ago"
  virtual int32_t  localOffset() { return 0; }                 // seconds to add for local time (time zone)
  // things worth counting (trophies): CE_* below
  virtual void composeEvent(uint8_t ev) { (void)ev; }
};

enum { CE_SENT_DIRECT = 1, CE_SENT_CHANNEL, CE_QUICK, CE_REPLY, CE_ROOM_POST, CE_DELIVERED, CE_CLEARED };

static const char* const COMPOSE_QUICK[] = { "OK", "On my way", "Copied", "Yes", "No", "Call me" };
#define COMPOSE_QUICK_N 6

// keyboard: 3 rows of 10 keys, then a row of 5 wide keys
static const char COMPOSE_LETTERS[3][11] = { "qwertyuiop", "asdfghjkl'", "zxcvbnm,.?" };
static const char COMPOSE_SYMBOLS[3][11] = { "1234567890", "@#$%&*-+=/", "!:;()\"_~<>" };
static const uint8_t COMPOSE_BOT_X[6] = { 0, 18, 40, 72, 104, 128 };   // Shift, 123, Space, Quick, Send
enum { CK_SHIFT = 0, CK_SYM, CK_SPACE, CK_QUICK, CK_SEND };

#define CK_TOP     48
#define CK_H       18
#define CK_W       12
#define CK_LEFT     4

class ComposeScreen : public UIScreen {
public:
  enum Mode : uint8_t { PICK = 0, KEYS, QUICK, STATUS, MENU, INBOX, READ, ROOMS, ROOM_FEED };

  ComposeScreen(ComposeHost* host, MsgInbox* inbox = NULL) : _host(host), _inbox(inbox) { reset(); }

  // the Messages menu: new message, inbox, or room servers
  void openMenu() {
    reset();
    if (!_inbox) { _mode = PICK; _n = _host->listTargets(_list, COMPOSE_MAX_TARGETS); return; }
    _mode = MENU;
    refreshRoomsSummary();
  }
  void openInbox() { reset(); _mode = INBOX; }
  void openRooms() { reset(); _mode = ROOMS; _n = _host->listRooms(_list, COMPOSE_MAX_TARGETS); }

  // open the "Send to" list
  void open() { reset(); _n = _host->listTargets(_list, COMPOSE_MAX_TARGETS); _mode = PICK; }

  // open the keyboard already addressed (Reply)
  void openFor(const ComposeTarget& t) {
    reset(); _to = t; _mode = KEYS; _from_reply = true; autoShift();
  }

  // a delivery receipt arrived for a message to this contact
  void onDelivered(const uint8_t* key) {
    if (_mode == STATUS && _state == ST_WAITING && _to.kind == 0 && memcmp(key, _to.key, 6) == 0) {
      _state = ST_DELIVERED;
      _host->composeEvent(CE_DELIVERED);
    }
  }

  Mode mode() const { return (Mode)_mode; }
  const char* text() const { return _text; }

  int render(DisplayDriver& d) override {
    d.setTextSize(1);
    if (_mode == MENU) {
      int r = renderMenu(d);
      if (_confirm_all) {
        char t[24]; snprintf(t, sizeof(t), "Delete all %d?", _inbox->n);
        renderConfirm(d, t);
      }
      return r;
    }
    if (_mode == ROOMS)     return renderRooms(d);
    if (_mode == ROOM_FEED || _mode == INBOX || _mode == READ) {
      int r = _mode == ROOM_FEED ? renderRoomFeed(d) : (_mode == INBOX ? renderInbox(d) : renderRead(d));
      if (_confirm_del) renderConfirm(d);
      return r;
    }
    if (_mode == PICK)   return renderPick(d);
    if (_mode == QUICK)  return renderQuick(d);
    if (_mode == STATUS) return renderStatus(d);
    return renderKeys(d);
  }

  bool handleInput(char c) override {
    if (_mode == MENU) {
      if (_confirm_all) {                       // "Delete all?"
        _confirm_all = false;
        if (c == KEY_ENTER) {
          _inbox->clear();
          _inbox->touch(true);                   // saved straight away
          _host->composeEvent(CE_CLEARED);
          refreshRoomsSummary();
          _host->composeAlert("Inbox cleared", 1000);
        }
        return true;
      }
      if (c == KEY_CONTEXT_MENU && _msel == 1 && _inbox->n > 0) { _confirm_all = true; return true; }   // a long press on Inbox
      return inputMenu(c);
    }
    if (_mode == ROOMS)  return inputRooms(c);
    if (((_mode == INBOX && _inbox->n > 0) ||
         (_mode == ROOM_FEED && _rf_n > 0) ||
         (_mode == READ && _inbox->n > 0))) {
      if (_confirm_del) {                        // "Delete this message?"
        _confirm_del = false;
        if (c == KEY_ENTER) {
          int i = _mode == READ ? _ropen : (_mode == ROOM_FEED ? _rf_idx[_rf_sel] : _isel);
          _inbox->remove(i);
          _host->composeAlert("Message deleted", 800);
          if (_mode == ROOM_FEED) {
            refreshRoomFeed();
          } else {
            if (_isel >= _inbox->n && _isel > 0) _isel = _inbox->n - 1;
            _mode = INBOX;
          }
        }
        return true;
      }
      if (c == KEY_CONTEXT_MENU) { _confirm_del = true; return true; }   // a long press
    }
    if (_mode == ROOM_FEED) return inputRoomFeed(c);
    if (_mode == INBOX)     return inputInbox(c);
    if (_mode == READ)      return inputRead(c);
    if (_mode == PICK)   return inputPick(c);
    if (_mode == QUICK)  return inputQuick(c);
    if (_mode == STATUS) { if (c == KEY_ENTER || c == KEY_CANCEL) { finish(); return true; } return false; }
    return inputKeys(c);
  }

  void poll() override {
    if (_mode != STATUS || _state != ST_WAITING || _to.kind != 0) return;
    if ((long)(millis() - _wait_until) < 0) return;
    if (_attempt + 1 < COMPOSE_TRIES) { _attempt++; sendNow(); }   // no receipt yet: try again
    else _state = ST_NO_RECEIPT;
  }

private:
  enum { ST_IDLE = 0, ST_WAITING, ST_DELIVERED, ST_NO_RECEIPT, ST_CHANNEL, ST_FAILED };

  ComposeHost*  _host;
  MsgInbox*     _inbox;
  uint8_t       _msel, _isel, _itop, _ropen;
  uint8_t       _rsel, _rtop, _rooms_n, _rooms_unread;
  uint8_t       _rf_idx[INBOX_MAX];
  int           _rf_n, _rf_sel, _rf_top;
  ComposeTarget _room_to;
  bool          _back_feed;     // posting from a room/channel chat: come back to it after sending
  bool          _confirm_del;
  bool          _confirm_all;   // "Delete all?" from a long press on Inbox in the Messages menu
  int           _rscroll;
  ComposeTarget _list[COMPOSE_MAX_TARGETS];
  int     _n, _sel, _top;
  ComposeTarget _to;
  char    _text[COMPOSE_MAX_LEN + 1];
  int     _len;
  uint8_t _mode, _row, _col, _shift, _sym, _qsel, _state, _attempt;
  bool    _from_reply;
  bool    _quick;              // this message is a quick reply
  unsigned long _wait_until;

  void reset() {
    _n = 0; _sel = 0; _top = 0; memset(&_to, 0, sizeof(_to));
    _text[0] = 0; _len = 0; _mode = PICK; _row = 0; _col = 0; _shift = 0; _sym = 0; _qsel = 0;
    _state = ST_IDLE; _attempt = 0; _from_reply = false; _quick = false; _wait_until = 0;
    _msel = 0; _isel = 0; _itop = 0; _ropen = 0; _rscroll = 0; _confirm_del = false; _confirm_all = false;
    _rsel = 0; _rtop = 0; _rooms_n = 0; _rooms_unread = 0;
    _rf_n = 0; _rf_sel = 0; _rf_top = 0; memset(&_room_to, 0, sizeof(_room_to)); _back_feed = false;
  }

  // a message belongs to this room server (by key) or channel (by index)
  static bool inFeed(const InboxMsg& e, const ComposeTarget& r) {
    if (r.kind == 1) return e.kind == 1 && e.chan == r.chan;
    return e.kind == 0 && memcmp(e.key, r.key, 6) == 0;
  }

  // done sending: back to the chat it came from, or home
  void finish() {
    if (!_back_feed) { _host->composeDone(); return; }
    ComposeTarget r = _room_to;
    reset();
    _room_to = r; _rf_top = -1; _mode = ROOM_FEED;
    refreshRoomFeed();
  }

  // ---- Messages menu ----------------------------------------------------
  void refreshRoomsSummary() {
    _rooms_n = (uint8_t)_host->listRooms(_list, COMPOSE_MAX_TARGETS);
    _rooms_unread = 0;
    if (!_inbox) return;
    for (int i = 0; i < _inbox->n; i++) {
      InboxMsg& e = _inbox->get(i);
      if (!e.unread) continue;
      for (int r = 0; r < _rooms_n; r++) {
        if (inFeed(e, _list[r])) { _rooms_unread++; break; }
      }
    }
  }

  int renderMenu(DisplayDriver& d) {
    char buf[24];
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 0, "Messages");
    d.fillRect(0, 10, d.width(), 1);
    int u = _inbox->unreadCount();
    for (int i = 0; i < 4; i++) {
      int y = 18 + i * 14;
      if (i == 0) snprintf(buf, sizeof(buf), "New message");
      else if (i == 1) { if (u) snprintf(buf, sizeof(buf), "Inbox (%d new)", u); else snprintf(buf, sizeof(buf), "Inbox (%d)", _inbox->n); }
      else if (i == 2) { if (_rooms_unread) snprintf(buf, sizeof(buf), "Rooms (%d new)", _rooms_unread); else snprintf(buf, sizeof(buf), "Rooms (%d)", _rooms_n); }
      else snprintf(buf, sizeof(buf), "Back");
      d.setColor(UIColor::primary_txt);
      if (i == _msel) { d.fillRect(0, y - 2, d.width(), 12); d.setColor(UIColor::window_bkg); }
      d.drawTextLeftAlign(4, y, buf);
    }
    if (_msel == 1 && _inbox->n > 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 118, "Hold: delete all");
    }
    return 2000;
  }

  bool inputMenu(char c) {
    if (c == KEY_UP || c == KEY_LEFT)   { _msel = (_msel + 3) % 4; return true; }
    if (c == KEY_DOWN || c == KEY_RIGHT) { _msel = (_msel + 1) % 4; return true; }
    if (c == KEY_CANCEL || (c == KEY_ENTER && _msel == 3)) { _host->composeDone(); return true; }
    if (c != KEY_ENTER) return false;
    if (_msel == 0) { open(); return true; }
    if (_msel == 1) { openInbox(); return true; }
    openRooms();
    return true;
  }

  // ---- Room servers list and per-room message feed -----------------------
  void roomStats(const ComposeTarget& rm, int& count, int& unread, int& latest_idx) {
    count = 0; unread = 0; latest_idx = -1;
    if (!_inbox) return;
    for (int i = 0; i < _inbox->n; i++) {
      InboxMsg& e = _inbox->get(i);
      if (inFeed(e, rm)) {
        if (latest_idx < 0) latest_idx = i;
        count++;
        if (e.unread) unread++;
      }
    }
  }

  // the chat, oldest first; everything shown counts as read.
  // If the newest message was selected, a new arrival becomes the selection.
  void refreshRoomFeed() {
    bool at_end = _rf_sel >= _rf_n - 1;
    _rf_n = 0;
    if (!_inbox) return;
    for (int i = _inbox->n - 1; i >= 0 && _rf_n < INBOX_MAX; i--) {
      if (inFeed(_inbox->get(i), _room_to)) _rf_idx[_rf_n++] = (uint8_t)i;
    }
    if (at_end || _rf_sel >= _rf_n) _rf_sel = _rf_n > 0 ? _rf_n - 1 : 0;
    for (int f = 0; f < _rf_n; f++) _inbox->markRead(_rf_idx[f]);
  }

  int renderRooms(DisplayDriver& d) {
    char buf[32], ago[8];
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 0, "Rooms");
    if (_n) { snprintf(buf, sizeof(buf), "%d", _n); d.drawTextRightAlign(d.width(), 0, buf); }
    d.fillRect(0, 10, d.width(), 1);
    if (_n == 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 46, "No channels or");
      d.drawTextCentered(d.width() / 2, 58, "room servers yet");
      return 5000;
    }
    const int ROWS = 5;
    if (_rsel < _rtop) _rtop = _rsel;
    if (_rsel >= _rtop + ROWS) _rtop = _rsel - ROWS + 1;
    for (int r = 0; r < ROWS && _rtop + r < _n; r++) {
      const ComposeTarget& rm = _list[_rtop + r];
      int cnt = 0, unr = 0, latest = -1;
      roomStats(rm, cnt, unr, latest);
      int y = 13 + r * 23;
      bool sel = (_rtop + r == _rsel);
      d.setColor(UIColor::primary_txt);
      if (sel) { d.fillRect(0, y - 1, d.width(), 21); d.setColor(UIColor::window_bkg); }
      snprintf(buf, sizeof(buf), "%s%s%.15s", unr ? "*" : "", rm.kind == 1 ? "#" : "", rm.name);
      d.drawTextLeftAlign(1, y, buf);
      if (latest >= 0) {
        age(ago, sizeof(ago), _inbox->get(latest).at);
        d.drawTextRightAlign(d.width() - 1, y, ago);
      }
      if (!sel) d.setColor(UIColor::secondary_txt);
      if (latest >= 0) {
        InboxMsg& le = _inbox->get(latest);
        snprintf(buf, sizeof(buf), "%d: %.17s", cnt, le.text);
        for (char* p = buf; *p; p++) if (*p == '\n') *p = ' ';
      } else {
        snprintf(buf, sizeof(buf), "No recent messages");
      }
      d.drawTextLeftAlign(1, y + 10, buf);
    }
    return 10000;
  }

  bool inputRooms(char c) {
    if (c == KEY_CANCEL) { openMenu(); _msel = 2; return true; }
    if (_n == 0) return c == KEY_ENTER ? (openMenu(), _msel = 2, true) : false;
    if (c == KEY_UP)    { _rsel = (_rsel + _n - 1) % _n; return true; }
    if (c == KEY_DOWN)  { _rsel = (_rsel + 1) % _n; return true; }
    if (c == KEY_LEFT)  { _rsel = _rsel >= 5 ? _rsel - 5 : 0; return true; }
    if (c == KEY_RIGHT) { _rsel = _rsel + 5 < _n ? _rsel + 5 : _n - 1; return true; }
    if (c == KEY_ENTER) {
      _room_to = _list[_rsel];
      _rf_n = 0; _rf_sel = 0; _rf_top = -1;    // open at the newest message
      refreshRoomFeed();
      _mode = ROOM_FEED;
      return true;
    }
    return false;
  }

  // ---- chat view: the whole conversation, oldest at the top -------------
  int renderRoomFeed(DisplayDriver& d) {
    char buf[32], ago[8];
    refreshRoomFeed();                       // pick up anything that came in
    d.setColor(UIColor::primary_txt);
    snprintf(buf, sizeof(buf), "%s%.15s", _room_to.kind == 1 ? "#" : "", _room_to.name);
    d.drawTextLeftAlign(0, 0, buf);
    if (_rf_n) {
      age(ago, sizeof(ago), _inbox->get(_rf_idx[_rf_sel]).at);
      d.drawTextRightAlign(d.width(), 0, ago);
    }
    d.fillRect(0, 10, d.width(), 1);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 118, _rf_n ? "Press:post Hold:del" : "Press: post");
    if (_rf_n == 0) {
      d.drawTextCentered(d.width() / 2, 50, "No messages yet");
      return 5000;
    }

    const int TOP = 13, BOTTOM = 112, LH = 10, GAP = 4, W = 20;
    int starts[12], lens[12], cnt[INBOX_MAX];
    for (int f = 0; f < _rf_n; f++) {                     // a header line (who, when), then the text
      const char* body; char who[16];
      splitSender(_inbox->get(_rf_idx[f]).text, who, sizeof(who), body);
      int n = wrapLines(body, starts, lens, 12, W);
      cnt[f] = 1 + (n ? n : 1);
    }
    const int avail = BOTTOM - TOP;
    // keep the selected message on screen
    if (_rf_top < 0 || _rf_top > _rf_sel) _rf_top = _rf_sel;
    while (_rf_top < _rf_sel && span(cnt, _rf_top, _rf_sel, LH, GAP) > avail) _rf_top++;
    // near the end, fill the screen so the newest sits at the bottom like a chat
    if (span(cnt, _rf_top, _rf_n - 1, LH, GAP) <= avail)
      while (_rf_top > 0 && span(cnt, _rf_top - 1, _rf_n - 1, LH, GAP) <= avail) _rf_top--;

    int y = TOP;
    for (int f = _rf_top; f < _rf_n && y + 8 <= BOTTOM; f++) {
      InboxMsg& e = _inbox->get(_rf_idx[f]);
      bool sel = (f == _rf_sel);
      const char* body; char who[16], when[12];
      splitSender(e.text, who, sizeof(who), body);
      stamp(when, sizeof(when), e.at);
      d.setColor(UIColor::secondary_txt);
      d.drawTextLeftAlign(4, y, who);
      d.drawTextRightAlign(d.width() - 1, y, when);
      if (sel) { d.setColor(UIColor::primary_txt); d.fillRect(0, y - 1, 2, LH); }
      y += LH;
      int n = wrapLines(body, starts, lens, 12, W);
      d.setColor(sel ? UIColor::primary_txt : UIColor::secondary_txt);
      for (int l = 0; l < n && y + 8 <= BOTTOM; l++) {
        memcpy(buf, body + starts[l], lens[l]); buf[lens[l]] = 0;
        d.drawTextLeftAlign(4, y, buf);
        if (sel) d.fillRect(0, y - 1, 2, LH);    // a bar beside the selected message
        y += LH;
      }
      if (n == 0) y += LH;
      if (f + 1 < _rf_n && y + 8 <= BOTTOM) {
        d.setColor(UIColor::secondary_txt);
        d.fillRect(4, y, d.width() - 8, 1);
      }
      y += GAP;
    }
    if (_rf_top > 0) { d.setColor(UIColor::secondary_txt); d.drawTextLeftAlign(100, 0, "^"); }   // more above
    return 10000;
  }

  // channel text arrives as "Name: message"; room posts have no name, so the header shows only the time
  static void splitSender(const char* text, char* who, int len, const char*& body) {
    const char* c = strstr(text, ": ");
    who[0] = 0; body = text;
    if (c && c > text && c - text < 24) {
      int n = c - text; if (n > len - 1) n = len - 1; if (n > 11) n = 11;   // leaves room for the time
      memcpy(who, text, n); who[n] = 0;
      body = c + 2;
    }
  }

  // local clock time: "9:42p" today, "2d 9:42p" on an earlier day
  void stamp(char* out, int len, uint32_t at) {
    uint32_t now = _host->nowSecs();
    out[0] = 0;
    if (!at || !now) return;
    int32_t off = _host->localOffset();
    uint32_t la = at + off, ln = now + off;
    unsigned h = (la % 86400UL) / 3600, m = (la % 3600UL) / 60;
    unsigned h12 = h % 12 == 0 ? 12 : h % 12;
    uint32_t days = ln / 86400UL > la / 86400UL ? ln / 86400UL - la / 86400UL : 0;
    if (days == 0) snprintf(out, len, "%u:%02u%c", h12, m, h < 12 ? 'a' : 'p');
    else snprintf(out, len, "%lud %u:%02u%c", (unsigned long)(days > 99 ? 99 : days), h12, m, h < 12 ? 'a' : 'p');
  }

  static int span(const int* cnt, int a, int b, int lh, int gap) {
    int h = 0;
    for (int f = a; f <= b; f++) h += cnt[f] * lh;
    return h + (b - a) * gap;
  }

  bool inputRoomFeed(char c) {
    if (c == KEY_CANCEL) {
      _n = _host->listRooms(_list, COMPOSE_MAX_TARGETS);
      if (_rsel >= _n) _rsel = _n > 0 ? _n - 1 : 0;
      _mode = ROOMS;
      return true;
    }
    if (c == KEY_ENTER) {                    // post to this room or channel
      ComposeTarget r = _room_to;
      openFor(r);
      _room_to = r; _back_feed = true;
      return true;
    }
    if (_rf_n == 0) return false;
    if (c == KEY_UP)    { if (_rf_sel > 0) _rf_sel--; return true; }
    if (c == KEY_DOWN)  { if (_rf_sel < _rf_n - 1) _rf_sel++; return true; }
    if (c == KEY_LEFT)  { _rf_sel = 0; _rf_top = 0; return true; }          // oldest
    if (c == KEY_RIGHT) { _rf_sel = _rf_n - 1; _rf_top = -1; return true; } // newest
    return false;
  }

  // ---- Inbox list: two lines per message ---------------------------------
  void age(char* out, int len, uint32_t at) {
    uint32_t now = _host->nowSecs();
    uint32_t s = (now > at && at) ? now - at : 0;
    if (!at || !now) out[0] = 0;
    else if (s < 60) snprintf(out, len, "now");
    else if (s < 3600) snprintf(out, len, "%lum", (unsigned long)(s / 60));
    else if (s < 86400) snprintf(out, len, "%luh", (unsigned long)(s / 3600));
    else snprintf(out, len, "%lud", (unsigned long)(s / 86400));
  }

  int renderInbox(DisplayDriver& d) {
    char buf[32], ago[8];
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 0, "Inbox");
    int u = _inbox->unreadCount();
    if (u) { snprintf(buf, sizeof(buf), "%d new", u); d.drawTextRightAlign(d.width(), 0, buf); }
    d.fillRect(0, 10, d.width(), 1);
    if (_inbox->n == 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 50, "No messages yet");
      return 5000;
    }
    const int ROWS = 5;
    if (_isel < _itop) _itop = _isel;
    if (_isel >= _itop + ROWS) _itop = _isel - ROWS + 1;
    for (int r = 0; r < ROWS && _itop + r < _inbox->n; r++) {
      InboxMsg& e = _inbox->get(_itop + r);
      int y = 13 + r * 23;
      bool sel = (_itop + r == _isel);
      d.setColor(UIColor::primary_txt);
      if (sel) { d.fillRect(0, y - 1, d.width(), 21); d.setColor(UIColor::window_bkg); }
      snprintf(buf, sizeof(buf), "%s%s%.15s", e.unread ? "*" : "", e.kind == 1 ? "#" : "", e.from);
      d.drawTextLeftAlign(1, y, buf);
      age(ago, sizeof(ago), e.at);
      d.drawTextRightAlign(d.width() - 1, y, ago);
      if (!sel) d.setColor(UIColor::secondary_txt);
      snprintf(buf, sizeof(buf), "%.21s", e.text);
      for (char* p = buf; *p; p++) if (*p == '\n') *p = ' ';
      d.drawTextLeftAlign(1, y + 10, buf);
    }
    return 10000;
  }

  bool inputInbox(char c) {
    if (c == KEY_CANCEL) { openMenu(); _msel = 1; return true; }
    if (_inbox->n == 0) return c == KEY_ENTER ? (openMenu(), true) : false;
    if (c == KEY_UP)    { _isel = (_isel + _inbox->n - 1) % _inbox->n; return true; }
    if (c == KEY_DOWN)  { _isel = (_isel + 1) % _inbox->n; return true; }
    if (c == KEY_LEFT)  { _isel = _isel >= 5 ? _isel - 5 : 0; return true; }
    if (c == KEY_RIGHT) { _isel = _isel + 5 < _inbox->n ? _isel + 5 : _inbox->n - 1; return true; }
    if (c == KEY_ENTER) { _ropen = _isel; _rscroll = 0; _inbox->markRead(_ropen); _mode = READ; return true; }
    return false;
  }

  void renderConfirm(DisplayDriver& d, const char* title = "Delete message?") {
    d.setColor(UIColor::window_bkg);
    d.fillRect(8, 38, 112, 44);
    d.setColor(UIColor::primary_txt);
    d.drawRect(8, 38, 112, 44);
    d.drawTextCentered(d.width() / 2, 43, title);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 56, "Press: delete");
    d.drawTextCentered(d.width() / 2, 67, "Back: keep");
  }

  // ---- reading one message -------------------------------------------------
  // word-wrap into lines of up to 21 characters; returns the number of lines
  static int wrapLines(const char* t, int starts[], int lens[], int max, int w = 21) {
    int n = 0, i = 0, len = strlen(t);
    while (i < len && n < max) {
      while (i < len && t[i] == ' ') i++;
      if (i >= len) break;
      int end = i, last_space = -1;
      while (end < len && end - i < w && t[end] != '\n') { if (t[end] == ' ') last_space = end; end++; }
      if (end < len && t[end] != '\n' && t[end] != ' ' && last_space > i) end = last_space;
      starts[n] = i; lens[n] = end - i; n++;
      i = end;
      if (i < len && t[i] == '\n') i++;
    }
    return n;
  }

  int renderRead(DisplayDriver& d) {
    char buf[32], ago[8];
    InboxMsg& e = _inbox->get(_ropen);
    d.setColor(UIColor::primary_txt);
    snprintf(buf, sizeof(buf), "%s%.15s", e.kind == 1 ? "#" : "", e.from);
    d.drawTextLeftAlign(0, 0, buf);
    age(ago, sizeof(ago), e.at);
    d.drawTextRightAlign(d.width(), 0, ago);
    d.fillRect(0, 10, d.width(), 1);
    int starts[12], lens[12];
    int n = wrapLines(e.text, starts, lens, 12);
    const int ROWS = 9;
    if (_rscroll > n - ROWS) _rscroll = n - ROWS;
    if (_rscroll < 0) _rscroll = 0;
    for (int l = 0; l < ROWS && _rscroll + l < n; l++) {
      int k = _rscroll + l;
      memcpy(buf, e.text + starts[k], lens[k]); buf[lens[k]] = 0;
      d.drawTextLeftAlign(0, 14 + l * 10, buf);
    }
    d.setColor(UIColor::secondary_txt);
    if (n > ROWS) d.drawTextRightAlign(d.width(), 106, _rscroll + ROWS < n ? "more v" : "");
    d.drawTextCentered(d.width() / 2, 118, e.kind != 0xFF ? "Press: reply" : "Back: inbox");
    return 10000;
  }

  bool inputRead(char c) {
    InboxMsg& e = _inbox->get(_ropen);
    if (c == KEY_CANCEL) { _mode = INBOX; return true; }
    if (c == KEY_UP)   { if (_rscroll > 0) _rscroll--; return true; }
    if (c == KEY_DOWN) { _rscroll++; return true; }
    if (c == KEY_LEFT || c == KEY_RIGHT) {               // the next or previous message
      if (_inbox->n == 0) return false;
      _ropen = c == KEY_RIGHT ? (_ropen + 1) % _inbox->n : (_ropen + _inbox->n - 1) % _inbox->n;
      _isel = _ropen; _rscroll = 0; _inbox->markRead(_ropen);
      return true;
    }
    if (c == KEY_ENTER && e.kind != 0xFF) {
      ComposeTarget t; memset(&t, 0, sizeof(t));
      t.kind = e.kind; memcpy(t.key, e.key, 6); t.chan = e.chan; strncpy(t.name, e.from, sizeof(t.name) - 1);
      openFor(t);
      return true;
    }
    return false;
  }

  // ---- send to ----------------------------------------------------------
  int renderPick(DisplayDriver& d) {
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 0, "Send to:");
    d.fillRect(0, 10, d.width(), 1);
    if (_n == 0) {
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(d.width() / 2, 40, "No contacts or");
      d.drawTextCentered(d.width() / 2, 52, "channels yet");
      return 2000;
    }
    const int ROWS = 10;
    if (_sel < _top) _top = _sel;
    if (_sel >= _top + ROWS) _top = _sel - ROWS + 1;
    char buf[24];
    for (int i = 0; i < ROWS && _top + i < _n; i++) {
      const ComposeTarget& t = _list[_top + i];
      int y = 13 + i * 11;
      snprintf(buf, sizeof(buf), "%s%.19s", t.kind == 1 ? "# " : "", t.name);
      if (_top + i == _sel) { d.setColor(UIColor::primary_txt); d.fillRect(0, y - 1, d.width(), 10); d.setColor(UIColor::window_bkg); }
      else d.setColor(t.kind == 1 ? UIColor::primary_txt : UIColor::secondary_txt);
      d.drawTextLeftAlign(2, y, buf);
    }
    return 2000;
  }

  bool inputPick(char c) {
    if (c == KEY_CANCEL) { _host->composeDone(); return true; }
    if (_n == 0) return c == KEY_ENTER ? (_host->composeDone(), true) : false;
    if (c == KEY_UP)    { _sel = (_sel + _n - 1) % _n; return true; }
    if (c == KEY_DOWN)  { _sel = (_sel + 1) % _n; return true; }
    if (c == KEY_LEFT)  { _sel = _sel >= 10 ? _sel - 10 : 0; return true; }
    if (c == KEY_RIGHT) { _sel = _sel + 10 < _n ? _sel + 10 : _n - 1; return true; }
    if (c == KEY_ENTER) {
      _to = _list[_sel]; _mode = KEYS; _row = 0; _col = 0; _sym = 0; autoShift();
      return true;
    }
    return false;
  }

  // ---- keyboard ---------------------------------------------------------
  void autoShift() {   // capital at the start of the message and after . ? !
    if (_shift == 2) return;
    if (_len == 0) { _shift = 1; return; }
    if (_len >= 2 && _text[_len - 1] == ' ' && strchr(".?!", _text[_len - 2])) _shift = 1;
  }

  void typeChar(char ch) {
    if (_len >= COMPOSE_MAX_LEN) { _host->composeAlert("Message is full", 800); return; }
    _text[_len++] = ch; _text[_len] = 0;
  }

  char keyChar(int row, int col) const {
    char ch = (_sym ? COMPOSE_SYMBOLS : COMPOSE_LETTERS)[row][col];
    if (!_sym && _shift && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
    return ch;
  }

  static int botKeyAt(int x) { for (int k = 0; k < 5; k++) if (x < COMPOSE_BOT_X[k + 1]) return k; return 4; }

  void pressKey() {
    if (_row < 3) {
      typeChar(keyChar(_row, _col));
      if (!_sym && _shift == 1) _shift = 0;
      autoShift();
      return;
    }
    switch (_col) {
      case CK_SHIFT: _shift = (_shift + 1) % 3; break;
      case CK_SYM:   _sym = !_sym; break;
      case CK_SPACE: if (_len > 0 && _text[_len - 1] != ' ') typeChar(' '); autoShift(); break;
      case CK_QUICK: _mode = QUICK; _qsel = 0; break;
      case CK_SEND:
        while (_len > 0 && _text[_len - 1] == ' ') _text[--_len] = 0;   // no trailing spaces
        if (_len == 0) { _host->composeAlert("Nothing to send", 800); break; }
        startSend();
        break;
    }
  }

  bool inputKeys(char c) {
    if (c == KEY_CANCEL) {
      if (_len > 0) { _text[--_len] = 0; if (_shift == 1 && _len > 0) _shift = 0; autoShift(); return true; }
      if (_from_reply) { finish(); return true; }
      open(); return true;        // empty: back to "Send to"
    }
    if (c == KEY_ENTER) { pressKey(); return true; }
    if (c == KEY_LEFT)  { if (_row < 3) _col = (_col + 9) % 10; else _col = (_col + 4) % 5; return true; }
    if (c == KEY_RIGHT) { if (_row < 3) _col = (_col + 1) % 10; else _col = (_col + 1) % 5; return true; }
    if (c == KEY_DOWN || c == KEY_UP) {
      int x = _row < 3 ? CK_LEFT + _col * CK_W + CK_W / 2 : (COMPOSE_BOT_X[_col] + COMPOSE_BOT_X[_col + 1]) / 2;
      _row = (c == KEY_DOWN) ? (_row + 1) % 4 : (_row + 3) % 4;
      if (_row == 3) _col = botKeyAt(x);
      else { int col = (x - CK_LEFT) / CK_W; _col = col < 0 ? 0 : (col > 9 ? 9 : col); }
      return true;
    }
    return false;
  }

  int renderKeys(DisplayDriver& d) {
    char buf[32];
    // header: who to, and characters left
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "%s%.12s", _to.kind == 1 ? "#" : "To:", _to.name);
    d.drawTextLeftAlign(0, 0, buf);
    snprintf(buf, sizeof(buf), "%d", COMPOSE_MAX_LEN - _len);
    d.drawTextRightAlign(d.width(), 0, buf);
    d.fillRect(0, 10, d.width(), 1);

    // message: the last three lines, 21 characters each, with a blinking cursor
    const int PER = 21;
    bool blink = (millis() / 500) % 2 == 0;
    int total = _len + 1;                     // room for the cursor
    int lines = (total + PER - 1) / PER;
    int first = lines > 3 ? lines - 3 : 0;
    d.setColor(UIColor::primary_txt);
    for (int l = 0; l < 3 && first + l < lines; l++) {
      int start = (first + l) * PER;
      int n = _len - start; if (n > PER) n = PER; if (n < 0) n = 0;
      memcpy(buf, _text + start, n); buf[n] = 0;
      if (n > 0) d.drawTextLeftAlign(0, 14 + l * 10, buf);
      if (blink && start <= _len && _len < start + PER) d.fillRect(_len - start == 0 ? 0 : (_len - start) * 6, 14 + l * 10 + 8, 5, 1);
    }
    if (_len == 0) { d.setColor(UIColor::secondary_txt); d.drawTextLeftAlign(8, 14, "type a message"); }

    // keys
    for (int r = 0; r < 3; r++) {
      for (int k = 0; k < 10; k++) {
        int x = CK_LEFT + k * CK_W, y = CK_TOP + r * CK_H;
        bool sel = (_row == r && _col == k);
        d.setColor(UIColor::primary_txt);
        if (sel) { d.fillRect(x, y, CK_W, CK_H); d.setColor(UIColor::window_bkg); }
        buf[0] = keyChar(r, k); buf[1] = 0;
        d.drawTextLeftAlign(x + 3, y + 5, buf);
      }
    }
    static const char* const shift_lbl[3] = { "abc", "Abc", "ABC" };
    const char* bot[5] = { shift_lbl[_shift], _sym ? "abc" : "123", "space", "Quick", "Send" };
    int y = CK_TOP + 3 * CK_H;
    d.setColor(UIColor::secondary_txt);
    d.fillRect(0, y - 1, d.width(), 1);
    for (int k = 0; k < 5; k++) {
      int x0 = COMPOSE_BOT_X[k], w = COMPOSE_BOT_X[k + 1] - x0;
      bool sel = (_row == 3 && _col == k);
      d.setColor(UIColor::primary_txt);
      if (sel) { d.fillRect(x0, y, w, CK_H); d.setColor(UIColor::window_bkg); }
      d.drawTextCentered(x0 + w / 2, y + 5, bot[k]);
    }
    return 500;
  }

  // ---- quick replies ----------------------------------------------------
  int renderQuick(DisplayDriver& d) {
    d.setColor(UIColor::primary_txt);
    d.drawTextLeftAlign(0, 0, "Quick reply:");
    d.fillRect(0, 10, d.width(), 1);
    for (int i = 0; i < COMPOSE_QUICK_N; i++) {
      int y = 16 + i * 13;
      d.setColor(UIColor::primary_txt);
      if (i == _qsel) { d.fillRect(0, y - 2, d.width(), 12); d.setColor(UIColor::window_bkg); }
      d.drawTextLeftAlign(4, y, COMPOSE_QUICK[i]);
    }
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 118, "Press: send now");
    return 2000;
  }

  bool inputQuick(char c) {
    if (c == KEY_CANCEL) { _mode = KEYS; return true; }
    if (c == KEY_UP)   { _qsel = (_qsel + COMPOSE_QUICK_N - 1) % COMPOSE_QUICK_N; return true; }
    if (c == KEY_DOWN) { _qsel = (_qsel + 1) % COMPOSE_QUICK_N; return true; }
    if (c == KEY_ENTER) {
      strncpy(_text, COMPOSE_QUICK[_qsel], COMPOSE_MAX_LEN); _text[COMPOSE_MAX_LEN] = 0; _len = strlen(_text);
      _quick = true;
      startSend();
      return true;
    }
    return false;
  }

  // ---- sending ----------------------------------------------------------
  void startSend() { _attempt = 0; _mode = STATUS; sendNow(); }

  // a message went out: tell the host what kind (trophies count these)
  void noteSent() {
    _host->composeEvent(_to.kind == 1 ? CE_SENT_CHANNEL : CE_SENT_DIRECT);
    if (_quick) _host->composeEvent(CE_QUICK);
    if (_from_reply && !_back_feed) _host->composeEvent(CE_REPLY);
    if (_back_feed && _to.kind == 0) _host->composeEvent(CE_ROOM_POST);
  }

  // your own post goes into the chat too (the mesh never echoes it back)
  void echoPost() {
    if (!_back_feed || !_inbox) return;
    char t[INBOX_TEXT];
    snprintf(t, sizeof(t), "You: %s", _text);
    uint16_t s = _inbox->add(_host->nowSecs(), _to.kind, _to.kind == 0 ? _to.key : NULL, _to.chan, _to.name, t);
    _inbox->markSerialRead(s);
  }

  void sendNow() {
    if (_to.kind == 1) {
      bool ok = _host->sendChannel(_to.chan, _text);
      _state = ok ? ST_CHANNEL : ST_FAILED;
      if (ok) { echoPost(); noteSent(); }
      return;
    }
    uint32_t timeout = 0;
    int r = _host->sendDirect(_to.key, _text, _attempt, timeout);
    if (r == 0) { _state = ST_FAILED; return; }
    if (_attempt == 0) { echoPost(); noteSent(); }
    if (timeout < 3000) timeout = 3000;
    _wait_until = millis() + timeout;
    _state = ST_WAITING;
  }

  int renderStatus(DisplayDriver& d) {
    char buf[32];
    d.setColor(UIColor::secondary_txt);
    snprintf(buf, sizeof(buf), "%s%.17s", _to.kind == 1 ? "#" : "To: ", _to.name);
    d.drawTextLeftAlign(0, 0, buf);
    d.fillRect(0, 10, d.width(), 1);
    d.setColor(UIColor::primary_txt);
    // the message, up to five lines
    for (int l = 0; l < 5 && l * 21 < _len; l++) {
      int n = _len - l * 21; if (n > 21) n = 21;
      memcpy(buf, _text + l * 21, n); buf[n] = 0;
      d.drawTextLeftAlign(0, 16 + l * 10, buf);
    }
    const char* st = "";
    switch (_state) {
      case ST_WAITING:
        snprintf(buf, sizeof(buf), _attempt == 0 ? "Sent, waiting..." : "Retry %d, waiting...", _attempt);
        st = buf; break;
      case ST_DELIVERED:  st = "Delivered!"; break;
      case ST_NO_RECEIPT: st = "No receipt yet"; break;
      case ST_CHANNEL:    st = "Sent to channel"; break;
      case ST_FAILED:     st = "Send failed"; break;
    }
    d.setTextSize(1);
    d.drawTextCentered(d.width() / 2, 90, st);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(d.width() / 2, 118, "Press: done");
    return 500;
  }
};
