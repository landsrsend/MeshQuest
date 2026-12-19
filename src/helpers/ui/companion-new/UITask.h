#pragma once

#include <MeshCore.h>
#include <helpers/ui/DisplayDriver.h>
#include <helpers/ui/UIScreen.h>
#include <helpers/SensorManager.h>
#include <helpers/BaseChatMesh.h>
#include <helpers/MultiSerialInterface.h>
#include <Arduino.h>
#include <helpers/sensors/LPPDataHelpers.h>

#ifndef LED_STATE_ON
  #define LED_STATE_ON 1
#endif

#ifdef PIN_BUZZER
  #include <helpers/ui/buzzer.h>
#endif
#ifdef PIN_VIBRATION
  #include <helpers/ui/GenericVibration.h>
#endif

#include <helpers/ui/AbstractUITask.h>
#include <helpers/CompanionNodePrefs.h>
#ifdef MESHQUEST
  #include "MeshQuest.h"
#endif
#if defined(MESHQUEST) && defined(MQ_UPDOWN_BUTTONS)
  #define UI_COMPOSE 1      // standalone messaging needs the 4-way d-pad
  #include "Compose.h"
  #define INBOX_FILE "/inbox"
#endif

#ifdef UI_NO_DISCOVER_SCREEN
  #error "UI_NO_DISCOVER_SCREEN is obsolete - use -D UI_DISCOVER_SCREEN=0 instead"
#endif

#ifndef UI_DISCOVER_SCREEN
  #define UI_DISCOVER_SCREEN  1
#endif

#if UI_DISCOVER_SCREEN
  #ifdef UI_RECENT_LIST_SIZE
    #define DISCOVERED_NODES_TABLE_SIZE UI_RECENT_LIST_SIZE
  #else
    #define DISCOVERED_NODES_TABLE_SIZE 4
  #endif

struct DiscoveredNode {
  float snr_in;
  float snr_out;
  uint8_t pubkey_prefix[9];
  uint8_t type;
  char name[32];
};
#endif

class UITask : public AbstractUITask {
  DisplayDriver* _display;
  SensorManager* _sensors;
  BaseChatMesh* the_mesh;
  uint32_t _ble_pin;
#ifdef PIN_BUZZER
  genericBuzzer buzzer;
#endif
#ifdef PIN_VIBRATION
  GenericVibration vibration;
#endif
  unsigned long _next_refresh, _auto_off;
  NodePrefs* _node_prefs;
  char _alert[80];
  unsigned long _alert_expiry;
  int _msgcount;
  unsigned long ui_started_at, next_batt_chck;
  unsigned long next_backlight_btn_check = 0;
  unsigned long _backlight_off = 0;
  unsigned long _last_input = 0;
#ifdef PIN_STATUS_LED
  int led_state = 0;
  int next_led_change = 0;
  int last_led_increment = 0;
#endif

#ifdef PIN_USER_BTN_ANA
  unsigned long _analogue_pin_read_millis = millis();
#endif
#if UI_HAS_JOYSTICK
  bool _locked = false;
  unsigned long _unlock_until = 0;
#endif

  UIScreen* splash;
  UIScreen* home;
  UIScreen* msg_preview;
  UIScreen* curr;
#ifdef MESHQUEST
  MeshQuest _mq;
  UIScreen* mq_screen;
#endif
#ifdef UI_COMPOSE
  UIScreen* compose_screen;
  ComposeHost* _compose_host;
  MsgInbox _inbox;                 // received messages, kept through a restart
#endif

  void userLedHandler();

  // Button action handlers
  char checkDisplayOn(char c);
  char handleLongPress(char c);
  char handleDoubleClick(char c);
  char handleTripleClick(char c);
#if UI_HAS_JOYSTICK
  int handleLocked(int ev, char key);
  void lockButtons(bool lock);
#endif

  void setCurrScreen(UIScreen* c);

public:
  NodePrefs* nodePrefs() const { return _node_prefs; }

  UITask(mesh::MainBoard* board, DisplayDriver* display = NULL) : AbstractUITask(board), _display(display), _sensors(NULL) {
    next_batt_chck = _next_refresh = 0;
    ui_started_at = 0;
    curr = NULL;
  }
  void begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs, MultiSerialInterface* serial,
             BaseChatMesh* mesh, uint32_t ble_pin, const char* ver, const char* build_date);

  void gotoHomeScreen() { setCurrScreen(home); }
#ifdef MESHQUEST
  void gotoMeshQuest();
  MeshQuest* getMeshQuest() { return &_mq; }
  int listRepeaters(MQRepeater* out, int max, bool repeaters_only);   // contacts (or just repeaters)
  bool startRepeaterLogin(const uint8_t* key, const char* password);
#endif
#ifdef UI_COMPOSE
  void gotoCompose();
  void replyTo(const ComposeTarget& t);
  void inboxMarkRead(uint16_t serial);
  void inboxSaveIfDue();
  int  inboxUnread() const { return _inbox.unreadCount(); }
#endif
  void showAlert(const char* text, int duration_millis);
  void forceRefresh() { _next_refresh = 0; }
  void playSound(const char* melody) {   // game sounds; the buzzer's own mute still applies
#ifdef PIN_BUZZER
    if (!buzzer.isQuiet()) buzzer.play(melody);
#else
    (void)melody;
#endif
  }
  int  getMsgCount() const { return _msgcount; }
  bool hasDisplay() const { return _display != NULL; }
  bool isButtonPressed() const;
#if UI_HAS_JOYSTICK
  bool isLocked() const { return _locked; }
#endif

  BaseChatMesh* getMesh() const { return the_mesh; }
  uint32_t getBLEPin() const  { return _ble_pin; }

  bool isBuzzerQuiet() { 
#ifdef PIN_BUZZER
    return buzzer.isQuiet();
#else
    return true;
#endif
  }

  void toggleBuzzer();
  bool getGPSState();
  void toggleGPS();
  void triggerGPS();

  // MeshEventListener
  void onMessageRecv(mesh::Packet *pkt, const ContactInfo &from, uint8_t txt_type, uint32_t sender_timestamp, const char* text) override;
  void onChannelMessageRecv(mesh::Packet *pkt, ChannelDetails& channel_details, const char* text) override;
  void onQueueSizeChanged(int offline_queue_size) override;
  void onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t* path) override;
  void onControlDataRecv(const mesh::Packet* pkt) override;
#ifdef MESHQUEST
  void onPacketHeard(const mesh::Packet* pkt) override;
  void onMessageDelivered(const ContactInfo &contact) override;
  void onLoginResult(const ContactInfo &contact, bool ok, bool is_admin) override;
#endif

  // from AbstractUITask
  void notify(UIEventType t = UIEventType::none) override;
  void loop() override;

  void shutdown(bool restart = false);
};
