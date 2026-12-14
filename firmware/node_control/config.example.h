#pragma once
#include <stdint.h>

// Copy to config.h in this directory if it does not already exist.
// Set a local AP password (8-63 characters); never commit real credentials.
namespace control_config {

constexpr const char* AP_SSID = "SmartRoom-ESP32";
constexpr const char* AP_PASSWORD = "CHANGE_ME_DEMO"; // Placeholder only.
constexpr uint8_t ESPNOW_CHANNEL = 1;
constexpr const char* NODE_ID = "room01";
constexpr unsigned long TELEMETRY_INTERVAL_MS = 5000;
constexpr unsigned long SENSOR_TIMEOUT_MS = 15000;

// Yolo:UNO D8-D7: module with integrated motor driver only.
// Never connect a bare motor directly to GPIO. Disable with FAN_GPIO = -1.
constexpr int FAN_GPIO = 10;
constexpr int FAN_SECOND_GPIO = 17;

// Yolo:UNO D4-D3: 4 addressable RGB LEDs.
constexpr int LIGHT_GPIO = 6; // Set -1 for state-only testing.
constexpr uint16_t LIGHT_LED_COUNT = 4;
constexpr uint8_t LIGHT_BRIGHTNESS = 64;
constexpr bool ACTUATOR_ACTIVE_HIGH = true;

} // namespace control_config
