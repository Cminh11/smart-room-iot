#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <cmath>

// DHT20/AHT20-family I2C driver (0x38). This path still requires hardware validation.
// Uses power-on status, calibration enable, trigger measurement and CRC8.
class Dht20 {
public:
    bool begin(int sda, int scl) {
        if (sda < 0 || scl < 0) return false;
        if (!Wire.begin(sda, scl)) return false;
        Wire.setClock(100000);
        delay(120); // Datasheet power-on settling
        uint8_t status = 0;
        if (!readStatus(status)) return false;
        if ((status & 0x08U) == 0) {
            // Calibration initialization used by the AHT20/DHT20 family.
            Wire.beginTransmission(ADDRESS);
            Wire.write((uint8_t)0xBE);
            Wire.write((uint8_t)0x08);
            Wire.write((uint8_t)0x00);
            if (Wire.endTransmission() != 0) return false;
            delay(20);
            if (!readStatus(status)) return false;
        }
        return (status & 0x08U) != 0;
    }

    bool read(float& temperature, float& humidity) {
        Wire.beginTransmission(ADDRESS);
        Wire.write((uint8_t)0xAC);
        Wire.write((uint8_t)0x33);
        Wire.write((uint8_t)0x00);
        if (Wire.endTransmission() != 0) return false;
        delay(90);
        uint8_t data[7] = {};
        if (Wire.requestFrom(ADDRESS, (uint8_t)7) != 7) return false;
        for (uint8_t i = 0; i < 7; ++i) {
            if (!Wire.available()) return false;
            data[i] = (uint8_t)Wire.read();
        }
        if ((data[0] & 0x80U) != 0 || (data[0] & 0x08U) == 0 ||
            crc8(data, 6) != data[6]) return false;
        uint32_t rh = (uint32_t(data[1]) << 12) | (uint32_t(data[2]) << 4) |
                      (uint32_t(data[3]) >> 4);
        uint32_t tc = ((uint32_t(data[3]) & 0x0F) << 16) |
                      (uint32_t(data[4]) << 8) | data[5];
        float next_humidity = rh * 100.0f / 1048576.0f;
        float next_temperature = tc * 200.0f / 1048576.0f - 50.0f;
        if (!std::isfinite(next_temperature) || !std::isfinite(next_humidity) ||
            next_temperature < -40.0f || next_temperature > 85.0f ||
            next_humidity < 0.0f || next_humidity > 100.0f) return false;
        temperature = next_temperature;
        humidity = next_humidity;
        return true;
    }

private:
    static constexpr uint8_t ADDRESS = 0x38;

    bool readStatus(uint8_t& status) {
        if (Wire.requestFrom(ADDRESS, (uint8_t)1) != 1 || !Wire.available())
            return false;
        status = (uint8_t)Wire.read();
        return true;
    }

    static uint8_t crc8(const uint8_t* data, size_t len) {
        uint8_t crc = 0xFF;
        for (size_t i = 0; i < len; ++i) {
            crc ^= data[i];
            for (uint8_t bit = 0; bit < 8; ++bit) {
                crc = (crc & 0x80U) ? (uint8_t)((crc << 1) ^ 0x31U)
                                    : (uint8_t)(crc << 1);
            }
        }
        return crc;
    }
};
