
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

// ESP-NOW broadcast address
const uint8_t receiverAddress[] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

const uint8_t WIFI_CHANNEL = 1;
const unsigned long SEND_INTERVAL = 5000;

// Data packet shared between two nodes
struct SensorData {
    uint32_t sequence;
    float temperature;
    float humidity;
};

SensorData sensorData;
uint32_t counter = 0;
unsigned long lastSend = 0;

void setup() {
    Serial.begin(115200);

    WiFi.mode(WIFI_STA);
    esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);

    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW initialization failed!");
        return;
    }

    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, receiverAddress, 6);
    peerInfo.channel = WIFI_CHANNEL;
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("Failed to add ESP-NOW peer!");
        return;
    }

    Serial.println("Sensor Node initialized");
}

void loop() {
    if (millis() - lastSend >= SEND_INTERVAL) {
        lastSend = millis();

        // Mock sensor data
        sensorData.sequence = ++counter;
        sensorData.temperature = 25.0f + (counter % 5);
        sensorData.humidity = 60.0f + (counter % 10);

        esp_err_t result = esp_now_send(
            receiverAddress,
            (uint8_t*)&sensorData,
            sizeof(sensorData)
        );

        if (result == ESP_OK) {
            Serial.printf(
                "Packet #%lu queued: %.1f C, %.1f %%\n",
                (unsigned long)sensorData.sequence,
                sensorData.temperature,
                sensorData.humidity
            );
        } else {
            Serial.println("ESP-NOW send error!");
        }
    }
}
