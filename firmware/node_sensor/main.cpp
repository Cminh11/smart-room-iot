#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <math.h>
#include <string.h>
#include "config.h"
#include "dht20.h"
#include "../shared/sensor_packet.h"

using smartroom::SensorPacket;
static const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static Dht20 dht20;
static bool espnowReady = false;
static bool sensorReady = false;
static uint32_t sequence = 0;
static unsigned long lastSendMs = 0;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("[sensor] boot");
    if (!sensor_config::MOCK_SENSOR) {
        sensorReady = dht20.begin(sensor_config::I2C_SDA_PIN,
                                  sensor_config::I2C_SCL_PIN);
        Serial.println(sensorReady ? "[sensor] DHT20 detected" :
                        "[sensor] DHT20 unavailable; check GPIO/wiring");
    } else {
        Serial.println("[sensor] MOCK_SENSOR enabled");
    }

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    if (esp_wifi_set_channel(sensor_config::ESPNOW_CHANNEL,
                             WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        Serial.println("[sensor] WiFi channel setup failed");
        return;
    }
    if (esp_now_init() != ESP_OK) {
        Serial.println("[sensor] ESP-NOW init failed");
        return;
    }
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, BROADCAST_MAC, sizeof(BROADCAST_MAC));
    peer.ifidx = WIFI_IF_STA;
    peer.channel = sensor_config::ESPNOW_CHANNEL;
    peer.encrypt = false;
    if (esp_now_add_peer(&peer) != ESP_OK) {
        Serial.println("[sensor] ESP-NOW broadcast peer failed");
        return;
    }
    espnowReady = true;
    lastSendMs = millis() - sensor_config::SEND_INTERVAL_MS;
    Serial.println("[sensor] ESP-NOW ready; channel 1 is configurable");
}

void loop() {
    if (!espnowReady) { delay(500); return; }
    if (millis() - lastSendMs < sensor_config::SEND_INTERVAL_MS) return;
    lastSendMs = millis();

    SensorPacket packet = {};
    packet.magic = smartroom::SENSOR_MAGIC;
    packet.sequence = ++sequence;
    packet.simulated = sensor_config::MOCK_SENSOR ? 1 : 0;
    if (sensor_config::MOCK_SENSOR) {
        packet.temperature = 26.0f + (sequence % 6);
        packet.humidity = 55.0f + (sequence % 10);
        packet.valid = 1;
    } else if (sensorReady && dht20.read(packet.temperature, packet.humidity)) {
        packet.valid = 1;
    } else {
        packet.valid = 0;
        Serial.println("[sensor] DHT20 measurement failed");
    }

    esp_err_t result = esp_now_send(BROADCAST_MAC,
                                    reinterpret_cast<const uint8_t*>(&packet),
                                    sizeof(packet));
    Serial.printf("[sensor] #%lu queued=%s valid=%u mock=%u T=%.1f H=%.1f\n",
                  (unsigned long)packet.sequence, result == ESP_OK ? "yes" : "no",
                  packet.valid, packet.simulated,
                  packet.temperature, packet.humidity);
    // Queued != delivered. Node 2's receive log is proof of ESP-NOW delivery.
}
