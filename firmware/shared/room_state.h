#pragma once

// Pure C++ state/validation logic shared by ESP32 firmware and native tests.
// This header deliberately has no Arduino dependency.
#include <cmath>
#include <cstdint>
#include "sensor_packet.h"

namespace smartroom {

class RoomState {
public:
    // Reject corrupt packets and duplicate/out-of-order packets while the link is fresh.
    bool acceptSensor(const SensorPacket& packet, uint32_t now_ms,
                      uint32_t resync_timeout_ms = 15000) {
        if (packet.magic != SENSOR_MAGIC || packet.valid > 1 ||
            packet.simulated > 1 || packet.reserved != 0 ||
            packet.sequence == 0) {
            return false;
        }
        if (packet.valid &&
            (!std::isfinite(packet.temperature) ||
             !std::isfinite(packet.humidity) ||
             packet.temperature < -40.0f || packet.temperature > 85.0f ||
             packet.humidity < 0.0f || packet.humidity > 100.0f)) {
            return false;
        }
        // A restarted sensor begins again at sequence 1. After a receive timeout,
        // establish a new baseline rather than waiting for the old sequence.
        // Rejected packets must not extend this timeout. Unsigned age handles millis wrap.
        const bool link_fresh = seen_ &&
            static_cast<uint32_t>(now_ms - received_at_ms_) < resync_timeout_ms;
        if (link_fresh && static_cast<int32_t>(packet.sequence - last_.sequence) <= 0) {
            return false;
        }
        last_ = packet;
        received_at_ms_ = now_ms;
        seen_ = true;
        return true;
    }

    bool sensorFresh(uint32_t now_ms, uint32_t timeout_ms) const {
        return seen_ && last_.valid == 1 &&
               static_cast<uint32_t>(now_ms - received_at_ms_) <= timeout_ms;
    }

    bool hasSensorPacket() const { return seen_; }
    bool sensorSimulated() const { return seen_ && last_.simulated == 1; }
    uint32_t sequence() const { return seen_ ? last_.sequence : 0; }
    float temperature() const { return last_.temperature; }
    float humidity() const { return last_.humidity; }
    uint32_t ageMs(uint32_t now_ms) const {
        return seen_ ? static_cast<uint32_t>(now_ms - received_at_ms_) : 0;
    }
    bool fanOn() const { return fan_on_; }
    bool lightOn() const { return light_on_; }

    void setControl(bool update_fan, bool fan, bool update_light, bool light) {
        if (update_fan) fan_on_ = fan;
        if (update_light) light_on_ = light;
    }

private:
    SensorPacket last_ = {};
    uint32_t received_at_ms_ = 0;
    bool seen_ = false;
    bool fan_on_ = false;
    bool light_on_ = false;
};

} // namespace smartroom
