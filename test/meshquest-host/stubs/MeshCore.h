#pragma once
#include <cstdint>
#define PUB_KEY_SIZE 32
namespace mesh { class RTCClock { public: virtual uint32_t getCurrentTime() = 0; virtual ~RTCClock() {} }; }
