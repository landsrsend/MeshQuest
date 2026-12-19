#pragma once
#include <cstdint>
#define OUT_PATH_UNKNOWN 0xFF
namespace mesh { struct Identity { uint8_t pub_key[32]; }; }
struct ContactInfo { mesh::Identity id; char name[32]; uint8_t type; uint8_t out_path_len; int32_t gps_lat, gps_lon; };
