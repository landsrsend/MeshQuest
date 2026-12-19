#include "UITask.h"
#ifdef SCREEN_MIRROR
#include <helpers/ui/ScreenMirror.h>
#endif
#include <helpers/TxtDataHelpers.h>
#include "target.h"
#include <time.h>
#include <RTClib.h>
#ifdef ENABLE_WIFI_INTERFACE
  #include <WiFi.h>
#endif

#ifndef AUTO_OFF_MILLIS
  #define AUTO_OFF_MILLIS     15000   // 15 seconds
#endif
#define BOOT_SCREEN_MILLIS   3000   // 3 seconds

#ifdef PIN_STATUS_LED
#define LED_ON_MILLIS     20
#define LED_ON_MSG_MILLIS 200
#define LED_CYCLE_MILLIS  4000
#endif

#define LONG_PRESS_MILLIS   1200

// Used both for recent adverts and discovered nodes
#ifndef UI_RECENT_LIST_SIZE
  #define UI_RECENT_LIST_SIZE 4
#endif

#if UI_HAS_JOYSTICK || UI_HAS_ROTARY_INPUT
  #define PRESS_LABEL "press Enter"
#else
  #define PRESS_LABEL "long press"
#endif

// Copied from simple_repeater
#define CTL_TYPE_NODE_DISCOVER_REQ      0x80
#define CTL_TYPE_NODE_DISCOVER_RESP     0x90

#include "icons.h"

class SplashScreen : public UIScreen {
  UITask* _task;
  unsigned long dismiss_after;
  char _version_info[12];
  const char* _build_date;

public:
  SplashScreen(UITask* task, const char* ver, const char* build_date) : _task(task) {
    // strip off dash and commit hash by changing dash to null terminator
    // e.g: v1.2.3-abcdef -> v1.2.3
    const char *dash = strchr(ver, '-');

    int len = dash ? dash - ver : strlen(ver);
    if (len >= sizeof(_version_info)) len = sizeof(_version_info) - 1;
    memcpy(_version_info, ver, len);
    _version_info[len] = 0;

    _build_date = build_date;

    dismiss_after = millis() + BOOT_SCREEN_MILLIS;
  }

  int render(DisplayDriver& display) override {
    // meshcore logo
    display.setColor(UIColor::corp_blue);
    int logoWidth = 128;
    display.drawXbm((display.width() - logoWidth) / 2, 3, meshcore_logo, logoWidth, 13);

    // meshcore website
    const char* website = "https://meshcore.io";
    display.setColor(UIColor::primary_txt);
    display.setTextSize(1);
    uint16_t websiteWidth = display.getTextWidth(website);
    display.setCursor((display.width() - websiteWidth) / 2, 22);
    display.print(website);

    // version info
    display.setColor(UIColor::primary_txt);
    display.setTextSize(1);
    display.drawTextCentered(display.width()/2, 35, _version_info);

    display.setColor(UIColor::secondary_txt);
    display.setTextSize(1);
    display.drawTextCentered(display.width()/2, 48, _build_date);

    return 1000;
  }

  void poll() override {
    if (millis() >= dismiss_after) {
      _task->gotoHomeScreen();
    }
  }
};

#if ENV_INCLUDE_GPS == 1
// exact period with the largest unit that divides it: "30s", "5m", "2h"
static void formatGpsPeriod(char* buf, size_t size, uint32_t seconds) {
  if (seconds % 3600 == 0) {
    snprintf(buf, size, "%luh", (unsigned long)(seconds / 3600));
  } else if (seconds % 60 == 0) {
    snprintf(buf, size, "%lum", (unsigned long)(seconds / 60));
  } else {
    snprintf(buf, size, "%lus", (unsigned long)seconds);
  }
}

// age of the last fix, rounded down to a single unit: "45s", "12m", "3h"
static void formatFixAge(char* buf, size_t size, uint32_t seconds) {
  if (seconds < 60) {
    snprintf(buf, size, "%lus", (unsigned long)seconds);
  } else if (seconds < 3600) {
    snprintf(buf, size, "%lum", (unsigned long)(seconds / 60));
  } else {
    snprintf(buf, size, "%luh", (unsigned long)(seconds / 3600));
  }
}
#endif

struct AdvertPath {
  char    name[32];
  uint32_t recv_timestamp;
};

class HomeScreen : public UIScreen {
  enum HomePage {
    FIRST,
#ifdef MESHQUEST
    MQ_PAGE,
#endif
#ifdef UI_COMPOSE
    COMPOSE_PAGE,
#endif
    RECENT,
    RADIO,
#ifdef BLE_PIN_CODE
    BLUETOOTH,
#endif
    ADVERT,
#if ENV_INCLUDE_GPS == 1
    GPS,
#endif
#if UI_SENSORS_PAGE == 1
    SENSORS,
#endif
#if UI_DISCOVER_SCREEN
    DISCOVERY,
#endif
#ifndef UI_NO_HIBERNATE
    SHUTDOWN,
#endif
    Count    // keep as last
  };

  UITask* _task;
  mesh::RTCClock* _rtc;
  SensorManager* _sensors;
  NodePrefs* _node_prefs;
  uint8_t _page;
  bool _shutdown_init;
  int recent_next_idx;
  AdvertPath recent[UI_RECENT_LIST_SIZE];
#if UI_DISCOVER_SCREEN
  DiscoveredNode discovered[DISCOVERED_NODES_TABLE_SIZE]; // not circular, latest discovered nodes are not kept
  uint32_t disc_node_req_tag = 0;
  uint32_t disc_nodes_count = 0;
  uint32_t discovery_req_time = 0;
#endif

  void renderBatteryIndicator(DisplayDriver& display, uint16_t batteryMilliVolts) {
    // Convert millivolts to percentage
#ifndef BATT_MIN_MILLIVOLTS
  #define BATT_MIN_MILLIVOLTS 3000
#endif
#ifndef BATT_MAX_MILLIVOLTS
  #define BATT_MAX_MILLIVOLTS 4200
#endif
    const int minMilliVolts = BATT_MIN_MILLIVOLTS;
    const int maxMilliVolts = BATT_MAX_MILLIVOLTS;
    int batteryPercentage = ((batteryMilliVolts - minMilliVolts) * 100) / (maxMilliVolts - minMilliVolts);
    if (batteryPercentage < 0) batteryPercentage = 0; // Clamp to 0%
    if (batteryPercentage > 100) batteryPercentage = 100; // Clamp to 100%

    // battery icon
    int iconWidth = 24;
    int iconHeight = 10;
    int iconX = display.width() - iconWidth - 5; // Position the icon near the top-right corner
    int iconY = 0;
    display.setColor(UIColor::title_txt);

    // battery outline
    display.drawRect(iconX, iconY, iconWidth, iconHeight);

    // battery "cap"
    display.fillRect(iconX + iconWidth, iconY + (iconHeight / 4), 3, iconHeight / 2);

    // fill the battery based on the percentage
    int fillWidth = (batteryPercentage * (iconWidth - 4)) / 100;
    display.fillRect(iconX + 2, iconY + 2, fillWidth, iconHeight - 4);

    // while charging, show a bolt (or a plug once full) just left of the battery,
    // keeping the fill bar itself clean and uninterrupted
    bool charging = board.isExternalPowered();
    if (charging) {
      // There's no charge-complete signal on most boards, so "full" is a high
      // voltage band rather than an exact 100% (a real pack rarely reads 4.2V).
      const int BATT_FULL_PCT = 95;
      const uint8_t* symbol = (batteryPercentage >= BATT_FULL_PCT) ? plug_icon : charging_icon;
      display.setColor(UIColor::title_txt);
      display.drawXbm(iconX - 9, iconY + 1, symbol, 8, 8);
    }

    // show muted icon if buzzer is muted (shifted further left when the charging
    // icon already occupies the slot immediately left of the battery)
#ifdef PIN_BUZZER
    if (_task->isBuzzerQuiet()) {
      display.setColor(UIColor::warning_txt);
      display.drawXbm(iconX - (charging ? 18 : 9), iconY + 1, muted_icon, 8, 8);
    }
#endif

#if UI_HAS_JOYSTICK
    // show lock icon left of the other icons when buttons are locked
    if (_task->isLocked()) {
      int x = iconX - (charging ? 18 : 9);
  #ifdef PIN_BUZZER
      if (_task->isBuzzerQuiet()) x -= 9;
  #endif
      display.setColor(UIColor::title_txt);
      display.drawXbm(x, iconY + 1, lock_icon, 8, 8);
    }
#endif
  }

  CayenneLPP sensors_lpp;
  int sensors_nb = 0;
  bool sensors_scroll = false;
  int sensors_scroll_offset = 0;
  int next_sensors_refresh = 0;

  void refresh_sensors() {
    if (millis() > next_sensors_refresh) {
      sensors_lpp.reset();
      sensors_nb = 0;
      sensors_lpp.addVoltage(TELEM_CHANNEL_SELF, (float)board.getBattMilliVolts() / 1000.0f);
      sensors.querySensors(0xFF, sensors_lpp);
      LPPReader reader (sensors_lpp.getBuffer(), sensors_lpp.getSize());
      uint8_t channel, type;
      while(reader.readHeader(channel, type)) {
        reader.skipData(type);
        sensors_nb ++;
      }
      sensors_scroll = sensors_nb > UI_RECENT_LIST_SIZE;
      if (display.isEink()) // preserve eink displays
        next_sensors_refresh = millis() + 60000; // refresh sensor values every 1 min
      else
        next_sensors_refresh = millis() + 5000; // refresh sensor values every 5 sec
    }
  }

public:
  HomeScreen(UITask* task, mesh::RTCClock* rtc, SensorManager* sensors, NodePrefs* node_prefs)
     : _task(task), _rtc(rtc), _sensors(sensors), _node_prefs(node_prefs), _page(0),
       _shutdown_init(false), sensors_lpp(200)
  {
    memset(recent, 0, sizeof(recent));
    recent_next_idx = 0;
  }

  void addToRecents(ContactInfo &contact) {
    auto p = &recent[recent_next_idx];
    recent_next_idx = (recent_next_idx + 1) % UI_RECENT_LIST_SIZE;

    StrHelper::strncpy(p->name, contact.name, sizeof(p->name));
    p->recv_timestamp = _rtc->getCurrentTime();
  }

#if UI_DISCOVER_SCREEN
  bool sendDiscoverRequest() {
    uint8_t cmd_bytes[6];
    cmd_bytes[0] = CTL_TYPE_NODE_DISCOVER_REQ | 1; // DISCOVER_REQ | prefix only
    cmd_bytes[1] = 0xFF;     // Repeaters
    _task->getMesh()->getRNG()->random((uint8_t *) &disc_node_req_tag, 4);  // generate random tag
    memcpy(&cmd_bytes[2], &disc_node_req_tag, 4);
    disc_nodes_count = 0;
    mesh::Packet* req = _task->getMesh()->createControlData(cmd_bytes, sizeof(cmd_bytes));
    if (req) {
      _task->getMesh()->sendZeroHop(req);
      discovery_req_time = millis();
      return true;
    }
    return false;
  }

  void handleDiscoverResponse(const mesh::Packet* packet) {
    if (disc_nodes_count < DISCOVERED_NODES_TABLE_SIZE && memcmp(&packet->payload[2], &disc_node_req_tag, 4) == 0) {
      auto d = &discovered[disc_nodes_count++];
      memcpy(d->pubkey_prefix, &packet->payload[6], 8);
      d->type = packet->payload[0] & 0xF;
      d->snr_out = ((int8_t)packet->payload[1]) / 4.0;
      d->snr_in = radio_driver.getLastSNR();
      ContactInfo* c = _task->getMesh()->lookupContactByPubKey(&packet->payload[6], 8);
      if (c != NULL) {
        strncpy(d->name, c->name, 32);
      } else {
        d->name[0] = 0;
      }
    }
  }
#endif

  void poll() override {
    if (_shutdown_init && !_task->isButtonPressed()) {  // must wait for USR button to be released
      _task->shutdown();
    }
  }

  int render(DisplayDriver& display) override {
    display.setColor(UIColor::title_bkg);
    display.fillRect(0, 0, display.width(), 12);
    char tmp[80];
    // node name
    display.setTextSize(1);
    display.setColor(UIColor::title_txt);
    char filtered_name[sizeof(_node_prefs->node_name)];
    display.translateUTF8ToBlocks(filtered_name, _node_prefs->node_name, sizeof(filtered_name));
    display.setCursor(0, 2);
    display.print(filtered_name);

    // battery voltage
    renderBatteryIndicator(display, _task->getBattMilliVolts());
#ifdef MESHQUEST
    {   // icons for waiting mini-games, just left of the battery (and its charging/muted marks)
      int right = display.width() - 24 - 5 - 2;
      if (board.isExternalPowered()) right -= 9;
  #ifdef PIN_BUZZER
      if (_task->isBuzzerQuiet()) right -= 9;
  #endif
      _task->getMeshQuest()->drawWaitingIcons(display, right, 0);
    }
#endif

    // curr page indicator
    if (UIColor::title_bkg == UIColor::window_bkg) {
      display.setColor(UIColor::title_txt);
    } else {
      display.setColor(UIColor::title_bkg);
    }
    int y = 14;
    int x = display.width() / 2 - 5 * (HomePage::Count-1);
    for (uint8_t i = 0; i < HomePage::Count; i++, x += 10) {
      if (i == _page) {
        display.fillRect(x-1, y-1, 4, 4);
      } else {
        display.fillRect(x, y, 2, 2);
      }
    }

    if (_page == HomePage::FIRST) {
      static constexpr uint32_t MIN_VALID_RTC_EPOCH = 1735689600UL; // 2025-01-01 00:00:00 UTC
      uint32_t raw_now = _rtc->getCurrentTime();
      bool rtc_valid = (raw_now >= MIN_VALID_RTC_EPOCH);
      const bool compact_screen = (display.height() < 120);

      char time_str[8] = "--:--";
      char date_str[12] = "";
      if (_node_prefs->ui_show_clock) {
        if (rtc_valid) {
          uint32_t local_now = (uint32_t)((int64_t)raw_now + (int64_t)(_node_prefs->tz_offset * 3600.0f));
          DateTime dt (local_now);
          snprintf(time_str, sizeof(time_str), "%02d:%02d", dt.hour(), dt.minute());
          if (compact_screen) {
            snprintf(date_str, sizeof(date_str), "%02d/%02d/%02d", dt.day(), dt.month(), dt.year() % 100);
          } else {
            snprintf(date_str, sizeof(date_str), "%02d/%02d/%d", dt.day(), dt.month(), dt.year());
          }
        } else {
          strcpy(date_str, compact_screen ? "--/--/--" : "--/--/----");
        }
      }

      if (_node_prefs->ui_show_clock && compact_screen) {
        display.setColor(UIColor::primary_txt);
        display.setTextSize(1);
        snprintf(tmp, sizeof(tmp), "MSG:%d", _task->getMsgCount());
        display.drawTextLeftAlign(0, 19, tmp);
        display.setColor(UIColor::secondary_txt);
        display.drawTextRightAlign(display.width() - 1, 19, date_str);

        display.setColor(UIColor::primary_txt);
        #ifdef ENABLE_WIFI_INTERFACE
        display.setTextSize(1);
        display.drawTextCentered(display.width() / 2, 29, time_str);
        IPAddress ip = WiFi.localIP();
        snprintf(tmp, sizeof(tmp), "IP: %d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
        display.drawTextCentered(display.width() / 2, 40, tmp);
        #else
        display.setTextSize(2);
        display.drawTextCentered(display.width() / 2, 30, time_str);
        #endif

        if (_task->hasConnection()) {
          display.setColor(UIColor::warning_txt);
          display.setTextSize(1);
          display.drawTextCentered(display.width() / 2, 51, "< Connected >");
        } else if (_task->getBLEPin() != 0) { // BT pin
          display.setColor(UIColor::warning_txt);
          display.setTextSize(1);
          snprintf(tmp, sizeof(tmp), "Pin:%lu", (unsigned long)_task->getBLEPin());
          display.drawTextCentered(display.width() / 2, 51, tmp);
        }
      } else {
        display.setColor(UIColor::primary_txt);
        #ifdef ENABLE_WIFI_INTERFACE
        // smaller unread message ui for wifi variants
        display.setTextSize(1);
        sprintf(tmp, "Unread Msg: %d", _task->getMsgCount());
        display.drawTextCentered(display.width() / 2, 22, tmp);
        #else
        // larger unread message ui for non wifi variants
        display.setTextSize(2);
        sprintf(tmp, "MSG: %d", _task->getMsgCount());
        display.drawTextCentered(display.width() / 2, 22, tmp);
        #endif
        if (_node_prefs->ui_show_clock) {
          display.setTextSize(3);
          display.drawTextCentered(display.width() / 2, 60, time_str);
          display.setTextSize(1);
          display.drawTextCentered(display.width() / 2, 80, date_str);
        }
        #ifdef ENABLE_WIFI_INTERFACE
          IPAddress ip = WiFi.localIP();
          snprintf(tmp, sizeof(tmp), "IP: %d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
          display.setTextSize(1);
          display.drawTextCentered(display.width() / 2, 32, tmp);
        #endif
        if (_task->hasConnection()) {
          display.setColor(UIColor::warning_txt);
          display.setTextSize(1);
          if (_node_prefs->ui_show_clock)
            display.drawTextCentered(display.width() / 2, 110, "< Connected >");
          else
            display.drawTextCentered(display.width() / 2, 43, "< Connected >");
        } else if (_task->getBLEPin() != 0) { // BT pin
          display.setColor(UIColor::warning_txt);
          sprintf(tmp, "Pin:%lu", (unsigned long)_task->getBLEPin());
          if (_node_prefs->ui_show_clock) {
            display.setTextSize(1);
            display.drawTextCentered(display.width() / 2, 110, tmp);
          } else {
            display.setTextSize(2);
            display.drawTextCentered(display.width() / 2, 43, tmp);
          }
        }
      }
#ifdef MESHQUEST
    } else if (_page == HomePage::MQ_PAGE) {
      MeshQuest* mq = _task->getMeshQuest();
      mq->renderHomePage(display, 18);
      return mq->homeRefreshMs();   // the avatar animates while it's on screen
#endif
#ifdef UI_COMPOSE
    } else if (_page == HomePage::COMPOSE_PAGE) {
      display.setColor(UIColor::primary_txt);
      display.setTextSize(2);
      display.drawTextCentered(display.width() / 2, 34, "Messages");
      display.setTextSize(1);
      int unread = _task->inboxUnread();
      if (unread) {
        char nb[20];
        snprintf(nb, sizeof(nb), "%d new in Inbox", unread);
        display.setColor(UIColor::primary_txt);
        display.drawTextCentered(display.width() / 2, 62, nb);
      } else {
        display.setColor(UIColor::secondary_txt);
        display.drawTextCentered(display.width() / 2, 62, "Inbox, rooms, new");
      }
      display.setColor(UIColor::secondary_txt);
      display.drawTextCentered(display.width() / 2, 98, "Press: open");
#endif
    } else if (_page == HomePage::RECENT) {
      display.setColor(UIColor::primary_txt);
      int y = 20;
      for (int i = 0, k = recent_next_idx; i < UI_RECENT_LIST_SIZE; i++, k = (k + 1) % UI_RECENT_LIST_SIZE) {
        auto a = &recent[k];
        if (a->name[0] == 0) continue;  // empty slot
        int secs = _rtc->getCurrentTime() - a->recv_timestamp;
        if (secs < 60) {
          sprintf(tmp, "%ds", secs);
        } else if (secs < 60*60) {
          sprintf(tmp, "%dm", secs / 60);
        } else {
          sprintf(tmp, "%dh", secs / (60*60));
        }

        int timestamp_width = display.getTextWidth(tmp);
        int max_name_width = display.width() - timestamp_width - 1;

        char filtered_recent_name[sizeof(a->name)];
        display.translateUTF8ToBlocks(filtered_recent_name, a->name, sizeof(filtered_recent_name));
        display.drawTextEllipsized(0, y, max_name_width, filtered_recent_name);
        display.setCursor(display.width() - timestamp_width - 1, y);
        display.print(tmp);
        y += 11;
      }
      if (y == 20) {
        display.drawTextCentered(display.width() / 2, 32, "No recent adverts");
      }
    } else if (_page == HomePage::RADIO) {
      display.setColor(UIColor::primary_txt);
      display.setTextSize(1);
      // freq / sf
      display.setCursor(0, 20);
      sprintf(tmp, "FQ: %06.3f   SF: %d", _node_prefs->freq, _node_prefs->sf);
      display.print(tmp);

      display.setCursor(0, 31);
      sprintf(tmp, "BW: %03.2f     CR: %d", _node_prefs->bw, _node_prefs->cr);
      display.print(tmp);

      // tx power,  noise floor
      display.setCursor(0, 42);
      sprintf(tmp, "TX: %ddBm", _node_prefs->tx_power_dbm);
      display.print(tmp);
      display.setCursor(0, 53);
      sprintf(tmp, "Noise floor: %d", radio_driver.getNoiseFloor());
      display.print(tmp);
#ifdef BLE_PIN_CODE
    } else if (_page == HomePage::BLUETOOTH) {
      display.setColor(UIColor::corp_blue);
      display.drawXbm((display.width() - 32) / 2, 18,
          _task->isBluetoothEnabled() ? bluetooth_on : bluetooth_off,
          32, 32);
      display.setColor(UIColor::secondary_txt);
      display.setTextSize(1);
      display.drawTextCentered(display.width() / 2, 64 - 11, "toggle: " PRESS_LABEL);
#endif
    } else if (_page == HomePage::ADVERT) {
      display.setColor(UIColor::corp_blue);
      display.drawXbm((display.width() - 32) / 2, 18, advert_icon, 32, 32);
      display.setColor(UIColor::secondary_txt);
      display.drawTextCentered(display.width() / 2, 64 - 11, "advert: " PRESS_LABEL);
#if ENV_INCLUDE_GPS == 1
    } else if (_page == HomePage::GPS) {
      LocationProvider* nmea = sensors.getLocationProvider();
      char buf[50];
      int y = 18;
      bool gps_state = _task->getGPSState();
      bool hw_gps_state = nmea != NULL && nmea->isHardwareEnabled();
      uint32_t period = nmea != NULL ? nmea->getGpsPeriod() : 0;
      char fix_buf[12] = "";
      bool hasFix = false;
      if (nmea != NULL) {
        uint32_t fix_age = nmea->getLastFixAge();
        if (fix_age == UINT32_MAX) {
          strcpy(fix_buf, "no fix");
        } else {
          formatFixAge(fix_buf, sizeof(fix_buf), fix_age);
          hasFix = true;
        }
      }
      if (nmea != NULL && nmea->hasHardwareEnableState() && gps_state != hw_gps_state) {
        strcpy(buf, gps_state ? "gps off(hw)" : "gps off(sw)");
      } else if (!gps_state) {
        strcpy(buf, "gps off");
      } else if (period == 0) {
        strcpy(buf, "gps on");
      } else {
        char per[12];
        formatGpsPeriod(per, sizeof(per), period);
        snprintf(buf, sizeof(buf), "%s (%s)", nmea != NULL && nmea->isActive() ? "active" : "sleep", per);
      }
      display.setColor(UIColor::primary_txt);
      display.drawTextLeftAlign(0, y, buf);
      if (nmea == NULL) {
        y = y + 12;
        display.setColor(UIColor::secondary_txt);
        display.drawTextLeftAlign(0, y, "Can't access GPS");
      } else {
        display.setColor(UIColor::primary_txt);
        display.drawTextRightAlign(display.width()-1, y, fix_buf);
        y = y + 12;
        display.setColor(UIColor::secondary_txt);
        display.drawTextLeftAlign(0, y, "sat");
        display.setColor(UIColor::primary_txt);
        sprintf(buf, "%d", nmea->satellitesCount());
        display.drawTextRightAlign(display.width()-1, y, buf);
        if (!hasFix) return 5000;
        y = y + 12;
        display.setColor(UIColor::secondary_txt);
        display.drawTextLeftAlign(0, y, "pos");
        display.setColor(UIColor::primary_txt);
        sprintf(buf, "%.4f %.4f",
          nmea->getLatitude()/1000000., nmea->getLongitude()/1000000.);
        display.drawTextRightAlign(display.width()-1, y, buf);
        y = y + 12;
        display.setColor(UIColor::secondary_txt);
        display.drawTextLeftAlign(0, y, "alt");
        display.setColor(UIColor::primary_txt);
        sprintf(buf, "%.2f", nmea->getAltitude()/1000.);
        display.drawTextRightAlign(display.width()-1, y, buf);
        y = y + 12;
      }
#endif
#if UI_SENSORS_PAGE == 1
    } else if (_page == HomePage::SENSORS) {
      int y = 18;
      refresh_sensors();
      if (sensors_nb == 0) {
        display.setColor(UIColor::primary_txt);
        display.drawTextCentered(display.width() / 2, 32, "No sensor readings");
        return 5000;
      }
      char buf[30];
      char name[30];
      LPPReader r(sensors_lpp.getBuffer(), sensors_lpp.getSize());

      for (int i = 0; i < sensors_scroll_offset; i++) {
        uint8_t channel, type;
        r.readHeader(channel, type);
        r.skipData(type);
      }

      for (int i = 0; i < (sensors_scroll?UI_RECENT_LIST_SIZE:sensors_nb); i++) {
        uint8_t channel, type;
        if (!r.readHeader(channel, type)) { // reached end, reset
          r.reset();
          r.readHeader(channel, type);
        }

        display.setCursor(0, y);
        float v;
        switch (type) {
          case LPP_GPS: // GPS
            float lat, lon, alt;
            r.readGPS(lat, lon, alt);
            strcpy(name, "gps"); sprintf(buf, "%.4f %.4f", lat, lon);
            break;
          case LPP_VOLTAGE:
            r.readVoltage(v);
            strcpy(name, "voltage"); sprintf(buf, "%6.2f", v);
            break;
          case LPP_CURRENT:
            r.readCurrent(v);
            strcpy(name, "current"); sprintf(buf, "%.3f", v);
            break;
          case LPP_TEMPERATURE:
            r.readTemperature(v);
            strcpy(name, "temperature"); sprintf(buf, "%.2f", v);
            break;
          case LPP_RELATIVE_HUMIDITY:
            r.readRelativeHumidity(v);
            strcpy(name, "humidity"); sprintf(buf, "%.2f", v);
            break;
          case LPP_BAROMETRIC_PRESSURE:
            r.readPressure(v);
            strcpy(name, "pressure"); sprintf(buf, "%.2f", v);
            break;
          case LPP_ALTITUDE:
            r.readAltitude(v);
            strcpy(name, "altitude"); sprintf(buf, "%.0f", v);
            break;
          case LPP_POWER:
            r.readPower(v);
            strcpy(name, "power"); sprintf(buf, "%6.2f", v);
            break;
          default:
            r.skipData(type);
            strcpy(name, "unk"); sprintf(buf, "");
        }
        display.setCursor(0, y);
        display.setColor(UIColor::secondary_txt);
        display.print(name);
        display.setColor(UIColor::primary_txt);
        display.setCursor(
          display.width()-display.getTextWidth(buf)-1, y
        );
        display.print(buf);
        y = y + 12;
      }
      if (sensors_scroll) sensors_scroll_offset = (sensors_scroll_offset+1)%sensors_nb;
      else sensors_scroll_offset = 0;
#endif
#if UI_DISCOVER_SCREEN
    } else if (_page == HomePage::DISCOVERY) {
      int count = disc_nodes_count;
      display.setColor(UIColor::primary_txt);
      int y = 20;
      for (int i = 0; i < count; i++, y += 11) {
        char name[32];
        auto a = &discovered[i];
        if ((a->name[0] == 0) || !_node_prefs->ui_nd_name) {
          mesh::Utils::toHex(name, a->pubkey_prefix, 4);
        } else {
          strncpy(name, a->name, 32);
        }
        char filtered_name[sizeof(name)];
        char snr_s[12];
        if (strlen(name) <= 8) { // display snr_o
          sprintf(snr_s, "%02.1f>%02.1f", a->snr_out, a->snr_in);
        } else {
          sprintf(snr_s, "%02.1f", a->snr_in);
        }
        int snr_width = display.getTextWidth(snr_s);
        int max_name_width = display.width() - snr_width - 1;
        display.translateUTF8ToBlocks(filtered_name, name, sizeof(filtered_name));
        display.drawTextEllipsized(0, y, max_name_width, filtered_name);
        display.setCursor(display.width() - snr_width - 1, y);
        display.print(snr_s);
      }
      if (millis() < discovery_req_time + 5000) {
        return 1000; // more frequent updates just after req
      } else if (count < DISCOVERED_NODES_TABLE_SIZE -1) { // show only 5 sec after last disc
        y = 10 + 11 * DISCOVERED_NODES_TABLE_SIZE;
        display.drawTextCentered(display.width() / 2, y, "discover: " PRESS_LABEL);
      }
#endif
#ifndef UI_NO_HIBERNATE
    } else if (_page == HomePage::SHUTDOWN) {
      display.setColor(UIColor::corp_blue);
      display.setTextSize(1);
      if (_shutdown_init) {
        display.setColor(UIColor::warning_txt);
        display.drawTextCentered(display.width() / 2, 34, "hibernating...");
      } else {
        display.setColor(UIColor::secondary_txt);
        display.drawXbm((display.width() - 32) / 2, 18, power_icon, 32, 32);
        display.drawTextCentered(display.width() / 2, 64 - 11, "hibernate:" PRESS_LABEL);
      }
#endif
    }
    return 5000;   // next render after 5000 ms
  }

  bool handleInput(char c) override {
    if (c == KEY_LEFT || c == KEY_PREV) {
      _page = (_page + HomePage::Count - 1) % HomePage::Count;
      return true;
    }
    if (c == KEY_NEXT || c == KEY_RIGHT) {
      _page = (_page + 1) % HomePage::Count;
      if (_page == HomePage::RECENT) {
        _task->showAlert("Recent adverts", 800);
      }
#if UI_DISCOVER_SCREEN
      if (_page == HomePage::DISCOVERY) {
        _task->showAlert("Repeater disc", 800);
      }
#endif
      return true;
    }
#ifdef BLE_PIN_CODE
    if (c == KEY_ENTER && _page == HomePage::BLUETOOTH) {
      if (_task->isBluetoothEnabled()) {  // toggle Bluetooth on/off
        _task->disableBluetooth();
      } else {
        _task->enableBluetooth();
      }
      return true;
    }
#endif
#ifdef UI_COMPOSE
    if (c == KEY_ENTER && _page == HomePage::COMPOSE_PAGE) {
      _task->gotoCompose();
      return true;
    }
#endif
#ifdef MESHQUEST
    if (c == KEY_ENTER && _page == HomePage::MQ_PAGE) {
      _task->gotoMeshQuest();
      return true;
    }
#endif
    if (c == KEY_ENTER && _page == HomePage::ADVERT) {
      _task->notify(UIEventType::ack);

      mesh::Packet* pkt;
      if (_node_prefs->advert_loc_policy == ADVERT_LOC_NONE) {
        pkt = _task->getMesh()->createSelfAdvert(_node_prefs->node_name);
      } else {
        pkt = _task->getMesh()->createSelfAdvert(_node_prefs->node_name, sensors.node_lat, sensors.node_lon);
      }
      if (pkt) {
        _task->getMesh()->sendZeroHop(pkt);
        _task->showAlert("Advert sent!", 1000);
      } else {
        _task->showAlert("Advert failed..", 1000);
      }
      return true;
    }
#if ENV_INCLUDE_GPS == 1
    if (c == KEY_ENTER && _page == HomePage::GPS) {
      if (_node_prefs->ui_gps_action == 1) _task->triggerGPS(); else _task->toggleGPS();
      return true;
    }
#endif
#if UI_SENSORS_PAGE == 1
    if (c == KEY_ENTER && _page == HomePage::SENSORS) {
      _task->toggleGPS();
      next_sensors_refresh=0;
      return true;
    }
#endif
#if UI_DISCOVER_SCREEN
    if (c == KEY_ENTER && _page == HomePage::DISCOVERY) {
      if (millis() > discovery_req_time + 5000) { // rate limiter
        sendDiscoverRequest();
      }
      return true;
    }
    if (c == KEY_SELECT && _page == HomePage::DISCOVERY) {
      _node_prefs->ui_nd_name = !_node_prefs->ui_nd_name;
      return true;
    }
#endif
#ifndef UI_NO_HIBERNATE
    if (c == KEY_ENTER && _page == HomePage::SHUTDOWN) {
      _shutdown_init = true;  // need to wait for button to be released
      return true;
    }
#endif
    return false;
  }
};

#ifndef UI_MSG_PREVIEW_SIZE
  #define UI_MSG_PREVIEW_SIZE 78
#endif

class MsgPreviewScreen : public UIScreen {
  UITask* _task;
  mesh::RTCClock* _rtc;

  struct MsgEntry {
    uint32_t timestamp;
    char origin[62];
    char msg[UI_MSG_PREVIEW_SIZE];
#ifdef UI_COMPOSE
    ComposeTarget reply;     // who a Reply goes to (kind 0xFF: cannot reply)
    uint16_t serial;         // its entry in the inbox
#endif
  };
  #define MAX_UNREAD_MSGS   32
  int num_unread;
  int head = MAX_UNREAD_MSGS - 1; // index of latest unread message
  MsgEntry unread[MAX_UNREAD_MSGS];

public:
  MsgPreviewScreen(UITask* task, mesh::RTCClock* rtc) : _task(task), _rtc(rtc) { num_unread = 0; }

  void addPreview(uint8_t path_count, const char* from_name, const char* msg, const void* reply = NULL, uint16_t serial = 0) {
    head = (head + 1) % MAX_UNREAD_MSGS;
    if (num_unread < MAX_UNREAD_MSGS) num_unread++;

    auto p = &unread[head];
#ifdef UI_COMPOSE
    if (reply) p->reply = *(const ComposeTarget*)reply; else { memset(&p->reply, 0, sizeof(p->reply)); p->reply.kind = 0xFF; }
    p->serial = serial;
#endif
    p->timestamp = _rtc->getCurrentTime();
    if (path_count == 0xFF) {
      snprintf(p->origin, sizeof(p->origin), "(D) %s:", from_name);
    } else {
      snprintf(p->origin, sizeof(p->origin), "(%d) %s:", (uint32_t) path_count, from_name);
    }
    StrHelper::strncpy(p->msg, msg, sizeof(p->msg));
  }

  int render(DisplayDriver& display) override {
    char tmp[16];
    display.setCursor(0, 0);
    display.setTextSize(1);
    display.setColor(UIColor::corp_blue);
    sprintf(tmp, "Unread: %d", num_unread);
    display.print(tmp);

    auto p = &unread[head];

    int secs = _rtc->getCurrentTime() - p->timestamp;
    if (secs < 60) {
      sprintf(tmp, "%ds", secs);
    } else if (secs < 60*60) {
      sprintf(tmp, "%dm", secs / 60);
    } else {
      sprintf(tmp, "%dh", secs / (60*60));
    }
    display.setCursor(display.width() - display.getTextWidth(tmp) - 2, 0);
    display.print(tmp);

    display.drawRect(0, 11, display.width(), 1);  // horiz line

    display.setCursor(0, 14);
    display.setColor(UIColor::secondary_txt);
    char filtered_origin[sizeof(p->origin)];
    display.translateUTF8ToBlocks(filtered_origin, p->origin, sizeof(filtered_origin));
    display.print(filtered_origin);

    display.setCursor(0, 25);
    display.setColor(UIColor::primary_txt);
    char filtered_msg[sizeof(p->msg)];
    display.translateUTF8ToBlocks(filtered_msg, p->msg, sizeof(filtered_msg));
    display.printWordWrap(filtered_msg, display.width());
#ifdef UI_COMPOSE
    if (p->reply.kind != 0xFF) {
      display.setColor(UIColor::secondary_txt);
      display.drawTextCentered(display.width() / 2, 118, "Up: reply");
    }
#endif

    return display.isEink() ? 10000 : 1000; // 10 s for eink
  }

  bool handleInput(char c) override {
#ifdef UI_COMPOSE
    if (c == KEY_UP && num_unread > 0 && unread[head].reply.kind != 0xFF) {
      ComposeTarget t = unread[head].reply;
      _task->inboxMarkRead(unread[head].serial);
      num_unread = 0;
      _task->replyTo(t);
      return true;
    }
    if (c == KEY_ENTER) {               // clearing the pop-ups marks them read; they stay in the inbox
      for (int i = 0; i < num_unread; i++) _task->inboxMarkRead(unread[(head + MAX_UNREAD_MSGS - i) % MAX_UNREAD_MSGS].serial);
    }
    if ((c == KEY_NEXT || c == KEY_RIGHT) && num_unread > 0) _task->inboxMarkRead(unread[head].serial);
#endif
    if (c == KEY_NEXT || c == KEY_RIGHT) {
      head = (head + MAX_UNREAD_MSGS - 1) % MAX_UNREAD_MSGS;
      num_unread--;
      if (num_unread == 0) {
        _task->gotoHomeScreen();
      }
      return true;
    }
    if (c == KEY_ENTER) {
      num_unread = 0;  // clear unread queue
      _task->gotoHomeScreen();
      return true;
    }
    return false;
  }
};

static bool mqClashCheck(void* ctx, const uint8_t* mine, const uint8_t* hash, uint8_t sz);

#ifdef UI_COMPOSE
class UIComposeHost : public ComposeHost {
  UITask* _task;
public:
  UIComposeHost(UITask* task) : _task(task) { }
  int listTargets(ComposeTarget* out, int max) override {
    BaseChatMesh* mesh = _task->getMesh();
    int n = 0;
    for (int i = 0; i < MAX_GROUP_CHANNELS && n < max; i++) {
      ChannelDetails ch;
      if (!mesh->getChannel(i, ch) || ch.name[0] == 0) continue;
      memset(&out[n], 0, sizeof(out[n]));
      out[n].kind = 1; out[n].chan = i; StrHelper::strncpy(out[n].name, ch.name, sizeof(out[n].name));
      n++;
    }
    int first_contact = n;
    ContactInfo c;
    ContactsIterator it = mesh->startContactsIterator();
    while (it.hasNext(mesh, c)) {
      if (c.type != ADV_TYPE_CHAT || c.name[0] == 0) continue;
      ComposeTarget t; memset(&t, 0, sizeof(t));
      t.kind = 0; memcpy(t.key, c.id.pub_key, 6); StrHelper::strncpy(t.name, c.name, sizeof(t.name)); t.lastmod = c.lastmod;
      // keep the most recently heard contacts, newest first
      int pos = n;
      while (pos > first_contact && out[pos - 1].lastmod < t.lastmod) pos--;
      if (pos >= max) continue;
      int last = n < max ? n : max - 1;
      for (int k = last; k > pos; k--) out[k] = out[k - 1];
      out[pos] = t;
      if (n < max) n++;
    }
    return n;
  }
  // channels first (like # Public), then room servers, most recently heard first
  int listRooms(ComposeTarget* out, int max) override {
    BaseChatMesh* mesh = _task->getMesh();
    int n = 0;
    for (int i = 0; i < MAX_GROUP_CHANNELS && n < max; i++) {
      ChannelDetails ch;
      if (!mesh->getChannel(i, ch) || ch.name[0] == 0) continue;
      memset(&out[n], 0, sizeof(out[n]));
      out[n].kind = 1; out[n].chan = i; StrHelper::strncpy(out[n].name, ch.name, sizeof(out[n].name));
      n++;
    }
    int first_room = n;
    ContactInfo c;
    ContactsIterator it = mesh->startContactsIterator();
    while (it.hasNext(mesh, c)) {
      if (c.type != ADV_TYPE_ROOM || c.name[0] == 0) continue;
      ComposeTarget t; memset(&t, 0, sizeof(t));
      t.kind = 0; memcpy(t.key, c.id.pub_key, 6); StrHelper::strncpy(t.name, c.name, sizeof(t.name)); t.lastmod = c.lastmod;
      int pos = n;
      while (pos > first_room && out[pos - 1].lastmod < t.lastmod) pos--;
      if (pos >= max) continue;
      int last = n < max ? n : max - 1;
      for (int k = last; k > pos; k--) out[k] = out[k - 1];
      out[pos] = t;
      if (n < max) n++;
    }
    return n;
  }
  int sendDirect(const uint8_t* key, const char* text, uint8_t attempt, uint32_t& timeout_ms) override {
    return _task->getMesh()->uiSendText(key, text, attempt, timeout_ms);
  }
  bool sendChannel(uint8_t idx, const char* text) override { return _task->getMesh()->uiSendChannel(idx, text); }
  void composeAlert(const char* text, int ms) override { _task->showAlert(text, ms); }
  void composeDone() override { _task->gotoHomeScreen(); }
  uint32_t nowSecs() override { return rtc_clock.getCurrentTime(); }
  int32_t localOffset() override { NodePrefs* p = _task->nodePrefs(); return p ? (int32_t)(p->tz_offset * 3600.0f) : 0; }
  void composeEvent(uint8_t ev) override {
#ifdef MESHQUEST
    static const uint8_t MAP[] = { 0, MQ_DEV_SENT_DIRECT, MQ_DEV_SENT_CHANNEL, MQ_DEV_QUICK, MQ_DEV_REPLY,
                                   MQ_DEV_ROOM_POST, MQ_DEV_DELIVERED, MQ_DEV_CLEARED };
    if (ev < sizeof(MAP)) _task->getMeshQuest()->deviceEvent(MAP[ev]);
#else
    (void)ev;
#endif
  }
};

void UITask::inboxMarkRead(uint16_t serial) { _inbox.markSerialRead(serial); }

void UITask::inboxSaveIfDue() {
  // a new message is saved straight away; read marks wait a few seconds
  if (_inbox.dirty && (_inbox.changed == 0 || millis() - _inbox.changed > 5000)) {
    MeshQuest::fileSave(INBOX_FILE, &_inbox, MsgInbox::savedSize());
    _inbox.dirty = false;
  }
}

void UITask::gotoCompose() {
  ((ComposeScreen *) compose_screen)->openMenu();
  setCurrScreen(compose_screen);
}

void UITask::replyTo(const ComposeTarget& t) {
  ((ComposeScreen *) compose_screen)->openFor(t);
  setCurrScreen(compose_screen);
}
#endif

void UITask::begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs, MultiSerialInterface* serial,
                   BaseChatMesh* mesh, uint32_t ble_pin, const char* ver, const char* build_date)
{
  _display = display;
  _sensors = sensors;
  _interfaceManager = serial;
  the_mesh = mesh;
  _ble_pin = ble_pin;

#if defined(PIN_USER_BTN)
  user_btn.begin();
#endif
#if defined(PIN_USER_BTN_ANA)
  analog_btn.begin();
#endif
#if defined(BACKLIGHT_BTN)
  backlight_btn.begin();
#endif

  _node_prefs = node_prefs;
  _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;
  _backlight_off = millis() + _node_prefs->ui_backlight_delay * 1000;

  if (_display != NULL) {
    _display->turnOn(_node_prefs->ui_max_partial);
  }

#ifdef PIN_BUZZER
  buzzer.begin();
  buzzer.quiet(_node_prefs->buzzer_quiet);
  buzzer.startup();
#endif

#ifdef PIN_VIBRATION
  vibration.begin();
#endif

  ui_started_at = millis();
  _alert_expiry = 0;

  splash = new SplashScreen(this, ver, build_date);
  home = new HomeScreen(this, &rtc_clock, sensors, node_prefs);
  msg_preview = new MsgPreviewScreen(this, &rtc_clock);
#ifdef MESHQUEST
  _mq.begin(&rtc_clock, sensors, node_prefs, mesh->self_id.pub_key);
  _mq.setClashCheck(mqClashCheck, mesh);
  mq_screen = new MeshQuestScreen(this, &_mq);
#endif
#ifdef UI_COMPOSE
  _compose_host = new UIComposeHost(this);
  compose_screen = new ComposeScreen(_compose_host, &_inbox);
  if (!MeshQuest::fileLoad(INBOX_FILE, &_inbox, MsgInbox::savedSize()) || !_inbox.valid()) _inbox.clear();
  _inbox.dirty = false;
#endif
  setCurrScreen(splash);
}

void UITask::showAlert(const char* text, int duration_millis) {
  strcpy(_alert, text);
  _alert_expiry = millis() + duration_millis;
}

void UITask::notify(UIEventType t) {
#if defined(PIN_BUZZER)
switch(t){
  case UIEventType::contactMessage:
    // gemini's pick
    buzzer.play("MsgRcv3:d=4,o=6,b=200:32e,32g,32b,16c7");
    break;
  case UIEventType::channelMessage:
    buzzer.play("kerplop:d=16,o=6,b=120:32g#,32c#");
    break;
  case UIEventType::ack:
    buzzer.play("ack:d=32,o=8,b=120:c");
    break;
  case UIEventType::roomMessage:
  case UIEventType::newContactMessage:
  case UIEventType::none:
  default:
    break;
}
#endif

#ifdef PIN_VIBRATION
  // Trigger vibration for all UI events except none
  if (t != UIEventType::none) {
    vibration.trigger();
  }
#endif
}

void UITask::onMessageRecv(mesh::Packet *pkt, const ContactInfo &from, uint8_t txt_type, uint32_t sender_timestamp, const char* text) {
  // we only want to show text messages on display, not cli data
  if (!(txt_type == TXT_TYPE_PLAIN || txt_type == TXT_TYPE_SIGNED_PLAIN)) return;

  uint8_t path_count = pkt->isRouteFlood() ? pkt->getPathHashCount() : 0xFF;
#ifdef UI_COMPOSE
  ComposeTarget rt; memset(&rt, 0, sizeof(rt));
  rt.kind = 0; memcpy(rt.key, from.id.pub_key, 6); StrHelper::strncpy(rt.name, from.name, sizeof(rt.name));
  uint16_t serial = _inbox.add(rtc_clock.getCurrentTime(), 0, from.id.pub_key, 0, from.name, text);
  ((MsgPreviewScreen *) msg_preview)->addPreview(path_count, from.name, text, &rt, serial);
#else
  ((MsgPreviewScreen *) msg_preview)->addPreview(path_count, from.name, text);
#endif
  setCurrScreen(msg_preview);

  if (_display != NULL) {
    if (!_display->isOn() && !hasConnection()) {
      _display->turnOn(_node_prefs->ui_max_partial);
    }
    if (_display->isOn()) {
      _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;  // extend the auto-off timer
      _next_refresh = 100;  // trigger refresh
      if (_node_prefs->ui_backlight_on_msgs) {
        _backlight_off = millis() + _node_prefs->ui_backlight_delay * 1000;
      }
    }
  }

  if (!hasConnection()) {
    notify(UIEventType::contactMessage);
  }
}

void UITask::onChannelMessageRecv(mesh::Packet *pkt, ChannelDetails& channel_details, const char* text) {
  uint8_t path_count = pkt->isRouteFlood() ? pkt->getPathHashCount() : 0xFF;
#ifdef UI_COMPOSE
  ComposeTarget rt; memset(&rt, 0, sizeof(rt));
  int ci = the_mesh->findChannelIdx(channel_details.channel);
  rt.kind = ci >= 0 ? 1 : 0xFF; rt.chan = ci >= 0 ? ci : 0; StrHelper::strncpy(rt.name, channel_details.name, sizeof(rt.name));
  uint16_t serial = _inbox.add(rtc_clock.getCurrentTime(), rt.kind, NULL, rt.chan, channel_details.name, text);
  ((MsgPreviewScreen *) msg_preview)->addPreview(path_count, channel_details.name, text, &rt, serial);
#else
  ((MsgPreviewScreen *) msg_preview)->addPreview(path_count, channel_details.name, text);
#endif
  setCurrScreen(msg_preview);

  if (_display != NULL) {
    if (!_display->isOn() && !hasConnection()) {
      _display->turnOn(_node_prefs->ui_max_partial);
    }
    if (_display->isOn()) {
    _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;  // extend the auto-off timer
    _next_refresh = 100;  // trigger refresh
    }
  }

  if (!hasConnection()) {
    notify(UIEventType::channelMessage);
  }
}

void UITask::onQueueSizeChanged(int msgcount) {
  _msgcount = msgcount;
  if (msgcount == 0) {
    gotoHomeScreen();
  }
}

void UITask::onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t* path) {
  if (!hasConnection()) {
    notify(UIEventType::newContactMessage);
  }

  ((HomeScreen *) home)->addToRecents(contact);
#ifdef MESHQUEST
  _mq.onAdvert(contact, path_len, radio_driver.getLastSNR());
#endif
}

#ifdef MESHQUEST
void UITask::onPacketHeard(const mesh::Packet* pkt) {
  _mq.onPacketHeard(pkt, radio_driver.getLastSNR(), radio_driver.getLastRSSI());
}

void UITask::onMessageDelivered(const ContactInfo &contact) {
  _mq.onMessageDelivered(contact);
#ifdef UI_COMPOSE
  ((ComposeScreen *) compose_screen)->onDelivered(contact.id.pub_key);
#endif
}

// another repeater or room server in contacts sharing the route hash of one of ours?
static bool mqClashCheck(void* ctx, const uint8_t* mine, const uint8_t* hash, uint8_t sz) {
  BaseChatMesh* mesh = (BaseChatMesh*)ctx;
  if (!mesh) return false;
  ContactInfo c;
  ContactsIterator it = mesh->startContactsIterator();
  while (it.hasNext(mesh, c)) {
    if (c.type != ADV_TYPE_REPEATER && c.type != ADV_TYPE_ROOM) continue;
    if (memcmp(c.id.pub_key, hash, sz) == 0 && memcmp(c.id.pub_key, mine, 6) != 0) return true;
  }
  return false;
}

int UITask::listRepeaters(MQRepeater* out, int max, bool repeaters_only) {
  int n = 0;
  ContactInfo c;
  ContactsIterator it = the_mesh->startContactsIterator();
  while (n < max && it.hasNext(the_mesh, c)) {
    if (repeaters_only && c.type != ADV_TYPE_REPEATER) continue;
    memcpy(out[n].key, c.id.pub_key, 6);
    StrHelper::strncpy(out[n].name, c.name, sizeof(out[n].name));
    n++;
  }
  return n;
}

bool UITask::startRepeaterLogin(const uint8_t* key, const char* password) {
  return the_mesh->uiStartLogin(key, password);
}

void UITask::onLoginResult(const ContactInfo &contact, bool ok, bool is_admin) {
  _mq.onLoginResult(contact, ok, is_admin);
  if (_mq.takeRepeaterAdded() && curr != mq_screen) {     // proven from the phone app
    char msg[32];
    snprintf(msg, sizeof(msg), "Yours: %s", contact.name);
    showAlert(msg, 2000);
  }
}

void UITask::gotoMeshQuest() {
  ((MeshQuestScreen *) mq_screen)->open();
  setCurrScreen(mq_screen);
}
#endif

void UITask::onControlDataRecv(const mesh::Packet* packet) {
#if UI_DISCOVER_SCREEN
  if (packet->payload_len >= 14 && (packet->payload[0] & 0xF0) == CTL_TYPE_NODE_DISCOVER_RESP) {
    ((HomeScreen *) home)->handleDiscoverResponse(packet);
  }
#endif
}

void UITask::userLedHandler() {
#ifdef PIN_STATUS_LED
  int cur_time = millis();
#ifdef MESHQUEST
  // an encounter is waiting: a quick urgent flash for bandits, a slow pulse for the merchant
  uint8_t enc = _mq.encounter();
  if (enc) {
    uint32_t period = enc == MQ_ENC_BANDITS ? 400 : 2000, on = enc == MQ_ENC_BANDITS ? 120 : 700;
    digitalWrite(PIN_STATUS_LED, ((uint32_t)cur_time % period < on) == LED_STATE_ON);
    return;
  }
#endif
  if (cur_time > next_led_change) {
    if (led_state == 0) {
      led_state = 1;
      if (_msgcount > 0) {
        last_led_increment = LED_ON_MSG_MILLIS;
      } else {
        last_led_increment = LED_ON_MILLIS;
      }
      next_led_change = cur_time + last_led_increment;
    } else {
      led_state = 0;
      next_led_change = cur_time + LED_CYCLE_MILLIS - last_led_increment;
    }
    digitalWrite(PIN_STATUS_LED, led_state == LED_STATE_ON);
  }
#endif
}

void UITask::setCurrScreen(UIScreen* c) {
  curr = c;
  _next_refresh = 100;
}

/*
  hardware-agnostic pre-shutdown activity should be done here
*/
void UITask::shutdown(bool restart){

  #ifdef PIN_BUZZER
  /* note: we have a choice here -
     we can do a blocking buzzer.loop() with non-deterministic consequences
     or we can set a flag and delay the shutdown for a couple of seconds
     while a non-blocking buzzer.loop() plays out in UITask::loop()
  */
  buzzer.shutdown();
  uint32_t buzzer_timer = millis(); // fail-safe shutdown
  while (buzzer.isPlaying() && (millis() - 2500) < buzzer_timer)
    buzzer.loop();

  #endif // PIN_BUZZER

  if (restart) {
    _board->reboot();
  } else {
    if (_display->isEink()) {
      _display->turnOff(true);
    }
    // Power off board including radio, display, GPS and components
    _board->powerOff();
  }
}

bool UITask::isButtonPressed() const {
#ifdef PIN_USER_BTN
  return user_btn.isPressed();
#else
  return false;
#endif
}

// Quick presses of the user button power the Muzi off; outside the home screen that
// button is busy typing and playing, so the board only counts them on the home screen.
bool ui_power_clicks_allowed = true;

void UITask::loop() {
  char c = 0;
  ui_power_clicks_allowed = (curr == home);
#ifdef UI_COMPOSE
  inboxSaveIfDue();
#endif
#if UI_HAS_JOYSTICK
  int ev = user_btn.check();
  if (_locked) ev = handleLocked(ev, KEY_ENTER);
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_ENTER);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_ENTER);  // REVISIT: could be mapped to different key code
  }
  ev = joystick_left.check();
  if (_locked) ev = handleLocked(ev, KEY_LEFT);
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_LEFT);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_LEFT);
  }
  ev = joystick_right.check();
  if (_locked) ev = handleLocked(ev, KEY_RIGHT);
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_RIGHT);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_RIGHT);
  }
#if defined(MESHQUEST) && defined(MQ_UPDOWN_BUTTONS)
  ev = joystick_up.check();
  if (_locked) ev = handleLocked(ev, KEY_UP);
  if (ev == BUTTON_EVENT_CLICK) c = checkDisplayOn(KEY_UP);
  ev = joystick_down.check();
  if (_locked) ev = handleLocked(ev, KEY_DOWN);
  if (ev == BUTTON_EVENT_CLICK) c = checkDisplayOn(KEY_DOWN);
#endif
  ev = back_btn.check();
  if (_locked && ev != BUTTON_EVENT_NONE
      && ev != BUTTON_EVENT_TRIPLE_CLICK) {   // buzzer toggle still works while locked
    checkDisplayOn(0);
    if (ev == BUTTON_EVENT_DOUBLE_CLICK) {   // unlock needs a joystick press within 3 sec
      _unlock_until = millis() + 3000;
      showAlert("Now press joystick", 3000);
    } else {
      showAlert("Locked: Menu x2", 1200);
    }
#ifdef UI_COMPOSE
  } else if (curr == compose_screen && (ev == BUTTON_EVENT_DOUBLE_CLICK || ev == BUTTON_EVENT_TRIPLE_CLICK)) {
    // typing: quick taps on Back delete several letters instead of locking the buttons
    checkDisplayOn(0);
    curr->handleInput(KEY_CANCEL);
    if (ev == BUTTON_EVENT_TRIPLE_CLICK && curr == compose_screen) curr->handleInput(KEY_CANCEL);
    c = (curr == compose_screen) ? KEY_CANCEL : 0;
#endif
  } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
    lockButtons(true);
  } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
    c = handleTripleClick(KEY_SELECT);
#ifdef MESHQUEST
  } else if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_CANCEL);   // Back: leave the MeshQuest screen
#endif
  }
#elif defined(PIN_USER_BTN)
  int ev = user_btn.check();
  #ifdef UI_HAS_NAV_INPUT
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_ENTER);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    display.turnOff(true);
  } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
    c = handleDoubleClick(KEY_SELECT);
  } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
    c = handleTripleClick(KEY_SELECT);
  }
  #else
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_NEXT);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_ENTER);
  } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
    c = handleDoubleClick(KEY_PREV);
  } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
    c = handleTripleClick(KEY_SELECT);
  }
  #endif  
#endif
#if defined(UI_HAS_ROTARY_INPUT)
  RotaryInputEvent rotaryEv = rotary_input.poll();
  if (c == 0 && _display != NULL) {
    if (rotaryEv == RotaryInputEvent::Next) {
      c = checkDisplayOn(KEY_NEXT);
    } else if (rotaryEv == RotaryInputEvent::Prev) {
      c = checkDisplayOn(KEY_PREV);
    }
  }
#endif
#if defined(PIN_USER_BTN_ANA)
  if (abs(millis() - _analogue_pin_read_millis) > 10) {
    int ev = analog_btn.check();
    if (ev == BUTTON_EVENT_CLICK) {
      c = checkDisplayOn(KEY_NEXT);
    } else if (ev == BUTTON_EVENT_LONG_PRESS) {
      c = handleLongPress(KEY_ENTER);
    } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
      c = handleDoubleClick(KEY_PREV);
    } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
      c = handleTripleClick(KEY_SELECT);
    }
    _analogue_pin_read_millis = millis();
  }
#endif
#if defined(DISP_BACKLIGHT) || defined(EXP_PIN_BACKLIGHT)
#if defined(BACKLIGHT_BTN)
  if (millis() > next_backlight_btn_check) {
    if (backlight_btn.isPressed()) {
      if (!_display->isOn()) {
        _display->turnOn(_node_prefs->ui_max_partial);
        _next_refresh = 0;
      }
      _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;   // extend auto-off timer
      _backlight_off = millis() + _node_prefs->ui_backlight_delay * 1000; // extend auto_off for backlight
    }
    next_backlight_btn_check = millis() + 100;
  }
  int bev = backlight_btn.check();
  if (bev == BUTTON_EVENT_DOUBLE_CLICK) {
    _display->forceFullRefresh();
  } else if (bev == BUTTON_EVENT_TRIPLE_CLICK) {
    _display->turnOff(true);
    _backlight_off = 0;
  }
#endif

  bool backlight_state;
  if (_node_prefs->ui_backlight_delay == -1) {
    backlight_state = true;
  } else if (_node_prefs->ui_backlight_delay < -1) {
    backlight_state = false;
  } else if (_node_prefs->ui_backlight_delay == 0) {
    backlight_state = false;
    #ifdef BACKLIGHT_BTN
      backlight_state = backlight_btn.isPressed();
    #endif
  } else {
    backlight_state = (millis() < _backlight_off);
  }

#if defined(DISP_BACKLIGHT)
  digitalWrite(DISP_BACKLIGHT, backlight_state);
#elif defined(EXP_PIN_BACKLIGHT)
  expander.digitalWrite(EXP_PIN_BACKLIGHT, backlight_state);
#endif
#endif

#ifdef SCREEN_MIRROR
  mirrorPump();
  if (c == 0) {   // a button pressed on the phone page
    char k = g_mirror.popKey();
    switch (k) {
      case 'U': c = KEY_UP; break;
      case 'D': c = KEY_DOWN; break;
      case 'L': c = KEY_LEFT; break;
      case 'R': c = KEY_RIGHT; break;
      case 'E': c = KEY_ENTER; break;
      case 'B': c = KEY_CANCEL; break;
      case 'H': c = handleLongPress(KEY_ENTER); break;
    }
    if (c) _last_input = millis();
    if (c && _locked) lockButtons(false);
  }
#endif

  if (c != 0 && curr) {
    curr->handleInput(c);
    _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;   // extend auto-off timer
    _next_refresh = 100;  // trigger refresh
  }

  userLedHandler();

#ifdef MESHQUEST
  _mq.loop();
  uint8_t rank_up = _mq.takeRankUp();
  if (rank_up) {
    char msg[32];
    snprintf(msg, sizeof(msg), "Rank up: %s!", MeshQuest::rankName(rank_up - 1));
    showAlert(msg, 2500);
    notify(UIEventType::ack);
    _next_refresh = 0;
  } else if (_mq.takeEncounterPopup()) {     // an encounter: show it on whatever screen you're on
    gotoMeshQuest();
    ((MeshQuestScreen *) mq_screen)->openEncounter();
    if (!_mq.encounterAtNight()) {            // at night it waits quietly: no beep, screen stays dark
      if (_display != NULL && !_display->isOn()) _display->turnOn();
      _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;
      notify(UIEventType::ack);
    }
    _next_refresh = 0;
  } else if (millis() > _alert_expiry) {      // a newly earned token or trophy, once no other pop-up is showing
    uint8_t token = _mq.takeTokenUp();
    uint8_t trophy = token ? 0 : _mq.takeTrophyUp();
    if (token) {
      char msg[32];
      snprintf(msg, sizeof(msg), "Token: %s!", MeshQuest::tokenName(token - 1));
      showAlert(msg, 2500);
      _next_refresh = 0;
    } else if (trophy) {
      char msg[40];
      snprintf(msg, sizeof(msg), "Trophy!\n%s", MeshQuest::trophyName(trophy - 1));
      showAlert(msg, 2500);
      _next_refresh = 0;
    }
  }
  static unsigned long next_contacts = 0;      // Social Butterfly: count the saved contacts now and then
  if ((long)(millis() - next_contacts) >= 0) {
    next_contacts = millis() + 60000;
    int n = 0; ContactInfo ci;
    ContactsIterator it = the_mesh->startContactsIterator();
    while (it.hasNext(the_mesh, ci)) if (ci.name[0]) n++;
    _mq.noteContacts(n);
  }
#endif

#ifdef PIN_BUZZER
  if (buzzer.isQuiet() != (bool)_node_prefs->buzzer_quiet) buzzer.quiet(_node_prefs->buzzer_quiet);
  if (buzzer.isPlaying())  buzzer.loop();
#endif

  if (curr) curr->poll();

#ifdef SCREEN_MIRROR
  bool drawing = _display != NULL && (_display->isOn() || g_mirror.active);
#else
  bool drawing = _display != NULL && _display->isOn();
#endif
  if (drawing) {
    if (millis() >= _next_refresh && curr) {
      _display->startFrame();
      int delay_millis = curr->render(*_display);
      if (millis() < _alert_expiry) {  // render alert popup
        _display->setTextSize(1);
        int y = _display->height() / 3;
        int p = _display->height() / 32;
        _display->setColor(UIColor::popup_bkg);
        _display->fillRect(p, y, _display->width() - p*2, y);
        _display->setColor(UIColor::popup_txt);  // draw box border
        _display->drawRect(p, y, _display->width() - p*2, y);
        const char* nl = strchr(_alert, '\n');           // two lines when the text asks for it
        if (nl) {
          char top[40]; int n = nl - _alert; if (n > 39) n = 39;
          memcpy(top, _alert, n); top[n] = 0;
          _display->drawTextCentered(_display->width() / 2, y + p*3 - 5, top);
          _display->drawTextCentered(_display->width() / 2, y + p*3 + 7, nl + 1);
        } else {
          _display->drawTextCentered(_display->width() / 2, y + p*3, _alert);
        }
        _next_refresh = _alert_expiry;   // will need refresh when alert is dismissed
      } else {
        _next_refresh = millis() + delay_millis;
      }
      _display->endFrame();
    }
    if (_node_prefs->ui_auto_off_delay > 0) {
#ifdef KEEP_DISPLAY_ON_USB
      // Opt-in: refresh the auto-off deadline while externally powered, so the
      // timer counts from the moment external power is removed. Off by default
      // because OLED panels burn in quickly; only enable for LCD targets or
      // where the display is replaceable.
      if (board.isExternalPowered()) {
        _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;
      }
#endif
#ifdef MESHQUEST
      // stay on while a mini-game is played or the Scrying Orb is open, until
      // half an hour passes without a button press
      if (curr == mq_screen && ((MeshQuestScreen *) mq_screen)->keepAwake()
          && millis() - _last_input < MQ_AWAKE_MAX_MILLIS) {
        _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;
      }
#endif
      if (millis() > _auto_off && _display->isOn()) {
        if (_node_prefs->ui_auto_off_blank &&
              !(_node_prefs->ui_auto_off_keep_msgs 
                          && curr == msg_preview)) { 
            // don't blank if messages are waiting
            _display->turnOff(true);
        } else {
          _display->turnOff();
        }
      }
    }
  }

#ifdef PIN_VIBRATION
  vibration.loop();
#endif

#ifdef AUTO_SHUTDOWN_MILLIVOLTS
  if (millis() > next_batt_chck) {
    uint16_t milliVolts = getBattMilliVolts();
    if (milliVolts > 0 && milliVolts < AUTO_SHUTDOWN_MILLIVOLTS) {
      if(!board.isExternalPowered()) {
        if (_display != NULL) {
          _display->startFrame();
          _display->setTextSize(2);
          _display->setColor(UIColor::warning_txt);
          _display->drawTextCentered(_display->width() / 2, 20, "Low Battery.");
          _display->drawTextCentered(_display->width() / 2, 40, "Shutting Down!");
          _display->endFrame();
          if (_display->isEink() == false) { delay(3000); }
        }
        shutdown();
      }
    }
    next_batt_chck = millis() + 8000;
  }
#endif
}

char UITask::checkDisplayOn(char c) {
  _last_input = millis();
  if (_display != NULL) {
    if (!_display->isOn()) {
      _display->turnOn(_node_prefs->ui_max_partial);   // turn display on and consume event
      c = 0;
    }
    _auto_off = millis() + _node_prefs->ui_auto_off_delay * 1000;   // extend auto-off timer
    if (_node_prefs->ui_backlight_on_keys) {
      _backlight_off = millis() + _node_prefs->ui_backlight_delay * 1000;
    }
    _next_refresh = 0;  // trigger refresh
  }
  return c;
}

char UITask::handleLongPress(char c) {
  if (millis() - ui_started_at < 8000) {   // long press in first 8 seconds since startup -> CLI/rescue
    the_mesh->enterCLIRescue();
    c = 0;   // consume event
  }
#ifdef UI_COMPOSE
  else if (c == KEY_ENTER && curr == compose_screen) {
    checkDisplayOn(0);
    c = KEY_CONTEXT_MENU;                  // messages: a long press offers to delete
  }
#endif
  return c;
}

char UITask::handleDoubleClick(char c) {
  MESH_DEBUG_PRINTLN("UITask: double-click triggered");
  checkDisplayOn(c);
  return c;
}

char UITask::handleTripleClick(char c) {
  MESH_DEBUG_PRINTLN("UITask: triple click triggered");
  checkDisplayOn(c);
  toggleBuzzer();
  c = 0;
  return c;
}

#if UI_HAS_JOYSTICK
// buttons locked: ignore the joystick, except a press just after Menu double-click (unlock)
int UITask::handleLocked(int ev, char key) {
  if (ev == BUTTON_EVENT_NONE) return ev;
  if (ev == BUTTON_EVENT_LONG_PRESS && millis() - ui_started_at < 8000) return ev;  // keep CLI/rescue

  if (_display != NULL && _display->isOn()) {   // if screen is off, leave it off
    if (key == KEY_ENTER && ev == BUTTON_EVENT_CLICK && millis() < _unlock_until) {
      lockButtons(false);
    } else {
      checkDisplayOn(0);
      showAlert("Locked: Menu x2", 1200);
    }
  }
  return BUTTON_EVENT_NONE;
}

void UITask::lockButtons(bool lock) {
  _locked = lock;
  _unlock_until = 0;
  checkDisplayOn(0);
  showAlert(lock ? "Keys locked" : "Unlocked", 800);
}
#endif

bool UITask::getGPSState() {
  if (_sensors != NULL) {
    int num = _sensors->getNumSettings();
    for (int i = 0; i < num; i++) {
      if (strcmp(_sensors->getSettingName(i), "gps") == 0) {
        return !strcmp(_sensors->getSettingValue(i), "1");
      }
    }
  }
  return false;
}

void UITask::toggleGPS() {
    if (_sensors != NULL) {
    // toggle GPS on/off
    int num = _sensors->getNumSettings();
    for (int i = 0; i < num; i++) {
      if (strcmp(_sensors->getSettingName(i), "gps") == 0) {
        if (strcmp(_sensors->getSettingValue(i), "1") == 0) {
          _node_prefs->getGpsPrefs()->setGpsEnabled(*_sensors, false);
          notify(UIEventType::ack);
        } else {
          _node_prefs->getGpsPrefs()->setGpsEnabled(*_sensors, true);
          notify(UIEventType::ack);
        }
        the_mesh->savePrefs();
        showAlert(_node_prefs->getGpsPrefs()->isGpsEnabled() ? "GPS: Enabled" : "GPS: Disabled", 800);
        _next_refresh = 0;
        break;
      }
    }
  }
}

void UITask::triggerGPS() {
  LocationProvider* location = _sensors != NULL ? _sensors->getLocationProvider() : NULL;
  if (location != NULL && !(location->hasHardwareEnableState() && !location->isHardwareEnabled())
      && location->startOnce()) {
    notify(UIEventType::ack);
  }
  _next_refresh = 0;
}

void UITask::toggleBuzzer() {
    // Toggle buzzer quiet mode
  #ifdef PIN_BUZZER
    if (buzzer.isQuiet()) {
      buzzer.quiet(false);
      notify(UIEventType::ack);
    } else {
      buzzer.quiet(true);
    }
    _node_prefs->buzzer_quiet = buzzer.isQuiet();
    the_mesh->savePrefs();
    showAlert(buzzer.isQuiet() ? "Buzzer: OFF" : "Buzzer: ON", 800);
    _next_refresh = 0;  // trigger refresh
  #endif
}
