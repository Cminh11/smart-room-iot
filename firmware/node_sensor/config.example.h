#pragma once
#include <stdint.h>

// Copy to config.h in this directory if it does not already exist.
// config.h is intentionally ignored by Git.
namespace sensor_config {

// Yolo:UNO I2C1, verified with DHT20 on the project kit.
constexpr int I2C_SDA_PIN = 11;
constexpr int I2C_SCL_PIN = 12;

// Use real DHT20 readings by default. Set true only for simulated tests.
constexpr bool MOCK_SENSOR = false;
constexpr uint8_t ESPNOW_CHANNEL = 1; // Must match Node Control.
constexpr unsigned long SEND_INTERVAL_MS = 5000;

} // namespace sensor_config
