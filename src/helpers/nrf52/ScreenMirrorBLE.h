#pragma once
// Included once, by SerialBLEInterface.cpp (that file is what the BLE builds compile).
// Screen mirror over Bluetooth (nRF52 / Bluefruit). Shares the connection the
// MeshCore app uses, and needs the same PIN pairing, so only a phone you have
// paired can see the screen or press buttons.
#ifdef SCREEN_MIRROR

#include <Arduino.h>
#include <bluefruit.h>
#include <helpers/ui/ScreenMirror.h>

ScreenMirror g_mirror;

// 6d710000-6d69-7272-6f72-4d6573685100 ... "mirror" "MeshQ"
static const uint8_t SVC_UUID[16]   = { 0x00, 0x51, 0x68, 0x73, 0x65, 0x4D, 0x72, 0x6F, 0x72, 0x72, 0x69, 0x6D, 0x00, 0x00, 0x71, 0x6D };
static const uint8_t FRAME_UUID[16] = { 0x00, 0x51, 0x68, 0x73, 0x65, 0x4D, 0x72, 0x6F, 0x72, 0x72, 0x69, 0x6D, 0x01, 0x00, 0x71, 0x6D };
static const uint8_t KEY_UUID[16]   = { 0x00, 0x51, 0x68, 0x73, 0x65, 0x4D, 0x72, 0x6F, 0x72, 0x72, 0x69, 0x6D, 0x02, 0x00, 0x71, 0x6D };

static BLEService        s_svc(SVC_UUID);
static BLECharacteristic s_frame(FRAME_UUID);
static BLECharacteristic s_keys(KEY_UUID);
static uint16_t          s_conn = BLE_CONN_HANDLE_INVALID;
static unsigned long     s_next;

static void onSubscribe(uint16_t conn_hdl, BLECharacteristic* chr, uint16_t value) {
  (void)chr;
  if (value & BLE_GATT_HVX_NOTIFICATION) { s_conn = conn_hdl; g_mirror.start(); }
  else { g_mirror.stop(); }
}

static void onKey(uint16_t conn_hdl, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  (void)conn_hdl; (void)chr;
  for (int i = 0; i < len; i++) g_mirror.pushKey((char)data[i]);
}

void mirrorBleBegin() {
  s_svc.begin();
  s_frame.setProperties(CHR_PROPS_NOTIFY);
  s_frame.setPermission(SECMODE_ENC_WITH_MITM, SECMODE_NO_ACCESS);
  s_frame.setMaxLen(244);
  s_frame.setCccdWriteCallback(onSubscribe);
  s_frame.begin();
  s_keys.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
  s_keys.setPermission(SECMODE_NO_ACCESS, SECMODE_ENC_WITH_MITM);
  s_keys.setMaxLen(8);
  s_keys.setWriteCallback(onKey);
  s_keys.begin();
}

// Send changed pieces of the screen, a few at a time so the radio stays responsive.
void mirrorPump() {
  if (!g_mirror.active) return;
  if (s_conn == BLE_CONN_HANDLE_INVALID || !Bluefruit.connected(s_conn) || !s_frame.notifyEnabled(s_conn)) {
    g_mirror.stop();
    return;
  }
  unsigned long now = millis();
  if ((long)(now - s_next) < 0) return;
  s_next = now + 30;
  BLEConnection* c = Bluefruit.Connection(s_conn);
  int mtu = c ? c->getMtu() : 23;
  uint8_t pkt[244];
  for (int i = 0; i < 4; i++) {
    int n = g_mirror.nextPiece(mtu - 3 - 2, pkt);
    if (n == 0) break;
    if (!s_frame.notify(s_conn, pkt, n)) break;     // radio busy: try again next time
    g_mirror.pieceSent(pkt, n);
  }
}

#endif
