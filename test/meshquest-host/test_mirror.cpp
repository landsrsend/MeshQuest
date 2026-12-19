#include "ScreenMirror.h"
#include <cstdio>
#include <cstdlib>
#include <cassert>
ScreenMirror g_mirror;
static uint8_t page[MIRROR_BYTES];
static int drain(int maxd, int drop_every = 0) {   // send until up to date; returns packets
  uint8_t pkt[260]; int n, count = 0, tries = 0;
  while ((n = g_mirror.nextPiece(maxd, pkt)) > 0) {
    assert(n <= maxd + 2 && n >= 3);
    tries++;
    if (drop_every && tries % drop_every == 0) continue;  // radio busy: not sent
    int off = pkt[0] | pkt[1] << 8;
    memcpy(page + off, pkt + 2, n - 2);
    g_mirror.pieceSent(pkt, n);
    count++;
    assert(tries < 10000);
  }
  return count;
}
int main() {
  srand(1);
  bool img[128][128];
  for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) img[y][x] = rand() & 1;
  g_mirror.capture([&](int x, int y) { return img[y][x]; });
  memset(page, 0, sizeof page);
  g_mirror.start();
  int c = drain(242);
  printf("full screen: %d packets\n", c);
  assert(c == 9 && memcmp(page, g_mirror.cur, MIRROR_BYTES) == 0);
  // pixel check: bit order MSB left
  for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++)
    assert(((page[y * 16 + x / 8] >> (7 - x % 8)) & 1) == img[y][x]);
  // no change -> nothing
  g_mirror.capture([&](int x, int y) { return img[y][x]; });
  assert(drain(242) == 0);
  // one pixel change -> one packet
  img[70][5] = !img[70][5];
  g_mirror.capture([&](int x, int y) { return img[y][x]; });
  c = drain(242); printf("one pixel: %d packet\n", c); assert(c == 1);
  assert(memcmp(page, g_mirror.cur, MIRROR_BYTES) == 0);
  // small MTU and dropped sends still end up exact
  for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) img[y][x] = (x ^ y) & 4;
  g_mirror.capture([&](int x, int y) { return img[y][x]; });
  c = drain(18, 3); printf("small MTU with drops: %d packets\n", c);
  assert(memcmp(page, g_mirror.cur, MIRROR_BYTES) == 0);
  // reconnect with a blank page sends everything even if the screen matches
  memset(page, 0, sizeof page); g_mirror.start(); c = drain(242);
  assert(c == 9 && memcmp(page, g_mirror.cur, MIRROR_BYTES) == 0);
  // keys
  for (int i = 0; i < 20; i++) g_mirror.pushKey('U');
  int k = 0; while (g_mirror.popKey()) k++;
  printf("keys kept: %d\n", k); assert(k == MIRROR_KEYS - 1);
  puts("mirror tests passed");
}
