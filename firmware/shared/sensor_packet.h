#pragma once
#include <stdint.h>

namespace smartroom {
constexpr uint32_t SENSOR_MAGIC = 0x524D3031UL; // "RM01"
struct SensorPacket {
    uint32_t magic;
    uint32_t sequence;
    float temperature;
    float humidity;
    uint8_t valid;
    uint8_t simulated;
    uint16_t reserved;
};
static_assert(sizeof(SensorPacket) == 20, "ESP-NOW packet layout changed");
}  // namespace smartroom
