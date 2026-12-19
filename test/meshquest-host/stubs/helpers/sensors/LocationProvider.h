#pragma once
#include <cstdint>
class LocationProvider { public: bool valid=false; long lat=0, lon=0, sats=7; uint32_t period=0; bool gps_on=true;
  bool isValid() { return valid; } long getLatitude() { return lat; } long getLongitude() { return lon; } long satellitesCount() { return sats; }
  uint32_t getGpsPeriod() const { return period; } void setGpsPeriod(uint32_t s) { period = s; }
  bool isGpsOn() const { return gps_on; } void setGpsOn(bool on) { gps_on = on; } };
