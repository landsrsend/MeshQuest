#pragma once
#include <cstdint>
#define PAYLOAD_TYPE_REQ 0x00
#define PAYLOAD_TYPE_RESPONSE 0x01
#define PAYLOAD_TYPE_TXT_MSG 0x02
#define PAYLOAD_TYPE_ADVERT 0x04
#define PAYLOAD_TYPE_GRP_TXT 0x05
#define PAYLOAD_TYPE_PATH 0x08
namespace mesh { struct Packet { bool flood = true; uint8_t path_len = 0; uint8_t type = PAYLOAD_TYPE_GRP_TXT;
  uint8_t path[64] = {0}; uint8_t payload[184] = {0}; uint16_t payload_len = 0;
  bool isRouteFlood() const { return flood; } uint8_t getPathHashCount() const { return path_len & 63; }
  uint8_t getPathHashSize() const { return (path_len >> 6) + 1; } uint8_t getPayloadType() const { return type; } }; }
