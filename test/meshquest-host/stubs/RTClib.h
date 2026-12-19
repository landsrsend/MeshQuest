#pragma once
#include <cstdint>
#include <ctime>
class DateTime { struct tm t; public: DateTime(uint32_t s) { time_t tt = s; gmtime_r(&tt, &t); }
  uint16_t year() const { return t.tm_year + 1900; } uint8_t month() const { return t.tm_mon + 1; }
  uint8_t day() const { return t.tm_mday; } uint8_t hour() const { return t.tm_hour; } uint8_t minute() const { return t.tm_min; } };
