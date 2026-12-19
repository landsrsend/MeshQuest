#pragma once
#include <cstdio>
#include <cstring>
struct MQRepeater;
class UITask { public: int nrpt = 0; const MQRepeater* rpts = nullptr;
  void showAlert(const char* s, int) { printf("ALERT: %s\n", s); } void gotoHomeScreen() { printf("HOME\n"); } void forceRefresh() {} int sounds = 0; const char* last_sound = nullptr; void playSound(const char* m) { sounds++; last_sound = m; }
  int listRepeaters(MQRepeater* out, int max, bool repeaters_only = true);
  int logins = 0; char last_pw[16] = {0}; bool startRepeaterLogin(const uint8_t*, const char* pw) { logins++; strncpy(last_pw, pw, 15); return true; } };
