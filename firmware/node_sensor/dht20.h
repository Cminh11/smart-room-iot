#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <math.h>

// Minimal DHT20 I2C driver: 0x38, measurement 0xAC 0x33 0x00, 7-byte CRC frame.
// Sensor wiring, power and initialization must be verified with the actual kit.
class Dht20 {
public:
    bool begin(int sda, int scl) {
        if (sda < 0 || scl < 0) return false;
        Wire.begin(sda, scl);
        Wire.setClock(100000);
        delay(100);
        Wire.beginTransmission(0x38);
        return Wire.endTransmission() == 0;
    }

    bool read(float &temperature, float &humidity) {
        Wire.beginTransmission(0x38);
        Wire.write((uint8_t)0xAC);
        Wire.write((uint8_t)0x33);
        Wire.write((uint8_t)0x00);
        if (Wire.endTransmission() != 0) return false;
        delay(90);
        uint8_t data[7] = {};
        if (Wire.requestFrom((uint8_t)0x38, (uint8_t)7) != 7) return false;
        for (uint8_t i = 0; i < 7; ++i) {
            if (!Wire.available()) return false;
            data[i] = (uint8_t)Wire.read();
        }
        if ((data[0] & 0x80U) != 0 || crc8(data, 6) != data[6]) return false;
        uint32_t rh = ((uint32_t)data[1] << 12) | ((uint32_t)data[2] << 4) |
                      ((uint32_t)data[3] >> 4);
        uint32_t tc = (((uint32_t)data[3] & 0x0F) << 16) |
                      ((uint32_t)data[4] << 8) | data[5];
        humidity = rh * 100.0f / 1048576.0f;
        temperature = tc * 200.0f / 1048576.0f - 50.0f;
        return isfinite(temperature) && isfinite(humidity) &&
               temperature >= -40.0f && temperature <= 85.0f &&
               humidity >= 0.0f && humidity <= 100.0f;
    }

private:
    static uint8_t crc8(const uint8_t *data, size_t len) {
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
