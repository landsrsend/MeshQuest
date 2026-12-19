#pragma once
// Screen mirror: a copy of the 128x128 screen for a phone page over Bluetooth,
// and button presses coming back the other way.
//
// Frame format sent to the page: row-major, 1 bit per pixel, most significant
// bit on the left, 16 bytes per row, 2048 bytes for the whole screen. It goes
// out in pieces, each one [offset low byte, offset high byte, data...]; only
// the pieces that changed since the last send are sent.
//
// Keys from the page are single bytes: U D L R (d-pad), E (center), H (center
// held), B (back).

#include <stdint.h>
#include <string.h>

#define MIRROR_W        128
#define MIRROR_H        128
#define MIRROR_BYTES    (MIRROR_W * MIRROR_H / 8)
#define MIRROR_KEYS     16

class ScreenMirror {
public:
  uint8_t  cur[MIRROR_BYTES];     // latest frame
  uint8_t  sent[MIRROR_BYTES];    // what the page has
  bool     active;                // a page is subscribed
  bool     full;                  // (unused)
  uint16_t scan;                  // where the next change search starts
  char     keys[MIRROR_KEYS];
  uint8_t  kh, kt;

  ScreenMirror() { memset(this, 0, sizeof(*this)); }

  // a page subscribed: treat every byte as changed so the whole screen goes out
  void start() { for (int i = 0; i < MIRROR_BYTES; i++) sent[i] = ~cur[i]; active = true; full = false; scan = 0; kh = kt = 0; }
  void stop()  { active = false; }

  // copy a finished frame; pixel(x, y) says whether a pixel is lit
  template <typename F> void capture(F pixel) {
    for (int y = 0; y < MIRROR_H; y++) {
      for (int bx = 0; bx < MIRROR_W / 8; bx++) {
        uint8_t b = 0;
        for (int i = 0; i < 8; i++) if (pixel(bx * 8 + i, y)) b |= 0x80 >> i;
        cur[y * (MIRROR_W / 8) + bx] = b;
      }
    }
  }

  // The next piece to send, at most max_data bytes of pixels: writes the packet
  // to out and returns its length, or 0 when the page is up to date.
  int nextPiece(int max_data, uint8_t* out) {
    if (max_data < 16) max_data = 16;
    if (max_data > 240) max_data = 240;
    max_data -= max_data % 16;                       // whole rows
    int blocks = (MIRROR_BYTES + max_data - 1) / max_data;
    for (int n = 0; n < blocks; n++) {
      int b = (scan / max_data + n) % blocks;
      int off = b * max_data;
      int len = MIRROR_BYTES - off < max_data ? MIRROR_BYTES - off : max_data;
      if (memcmp(cur + off, sent + off, len) == 0) continue;
      out[0] = off & 0xFF; out[1] = off >> 8;
      memcpy(out + 2, cur + off, len);
      scan = (off + len) % MIRROR_BYTES;
      return len + 2;
    }
    return 0;
  }
  // the piece just returned by nextPiece() reached the page
  void pieceSent(const uint8_t* pkt, int pkt_len) {
    int off = pkt[0] | (pkt[1] << 8);
    memcpy(sent + off, pkt + 2, pkt_len - 2);
  }
  bool upToDate() const { return memcmp(cur, sent, MIRROR_BYTES) == 0; }

  void pushKey(char k) { uint8_t n = (kh + 1) % MIRROR_KEYS; if (n != kt) { keys[kh] = k; kh = n; } }
  char popKey() { if (kt == kh) return 0; char k = keys[kt]; kt = (kt + 1) % MIRROR_KEYS; return k; }
};

extern ScreenMirror g_mirror;

// platform side (Bluetooth): set up the service, and move pieces out
void mirrorBleBegin();
void mirrorPump();
