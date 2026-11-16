
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Wi-Fi Access Point
const char* AP_SSID = "SmartRoom-ESP32";
const char* AP_PASSWORD = "smartroom123";
const uint8_t WIFI_CHANNEL = 1;

WebServer server(80);

struct SensorData {
    uint32_t sequence;
    float temperature;
    float humidity;
};

QueueHandle_t dataQueue;

SensorData latestData = {};
bool dataAvailable = false;

// Simulated actuator states
bool fanOn = false;
bool lightOn = false;

// ESP-NOW receive callback
void onDataReceived(
    const esp_now_recv_info_t* info,
    const uint8_t* incomingData,
    int len
) {
    if (len != sizeof(SensorData)) return;

    SensorData received;
    memcpy(&received, incomingData, sizeof(received));

    xQueueSend(dataQueue, &received, 0);
}

// Local web dashboard
void handleRoot() {
    String html = R"HTML(
<!DOCTYPE html>
<html>
<head>
    <meta name="viewport"
          content="width=device-width, initial-scale=1">
    <meta http-equiv="refresh" content="5">
    <title>Smart Room</title>
</head>
<body>
    <h2>Smart Room Monitoring</h2>

    <p>Temperature: {TEMP} C</p>
    <p>Humidity: {HUM} %</p>

    <hr>

    <p>Fan: {FAN}</p>
    <form method="POST" action="/api/control">
        <button name="fan" value="on">Fan ON</button>
        <button name="fan" value="off">Fan OFF</button>
    </form>

    <p>Light: {LIGHT}</p>
    <form method="POST" action="/api/control">
        <button name="light" value="on">Light ON</button>
        <button name="light" value="off">Light OFF</button>
    </form>
</body>
</html>
)HTML";

    html.replace(
        "{TEMP}",
        dataAvailable ? String(latestData.temperature, 1) : "--"
    );

    html.replace(
        "{HUM}",
        dataAvailable ? String(latestData.humidity, 1) : "--"
    );

    html.replace("{FAN}", fanOn ? "ON" : "OFF");
    html.replace("{LIGHT}", lightOn ? "ON" : "OFF");

    server.send(200, "text/html", html);
}

// Control endpoint
void handleControl() {
    if (server.hasArg("fan")) {
        fanOn = (server.arg("fan") == "on");
        Serial.printf("Fan: %s\n", fanOn ? "ON" : "OFF");
    }

    if (server.hasArg("light")) {
        lightOn = (server.arg("light") == "on");
        Serial.printf("Light: %s\n", lightOn ? "ON" : "OFF");
    }

    server.sendHeader("Location", "/");
    server.send(303, "text/plain", "");
}

// JSON status for future Gateway integration
void handleStatus() {
    String json = "{\"temperature\":";

    json += dataAvailable
        ? String(latestData.temperature, 1) : "null";

    json += ",\"humidity\":";
    json += dataAvailable
        ? String(latestData.humidity, 1) : "null";

    json += ",\"fan\":";
    json += fanOn ? "true" : "false";

    json += ",\"light\":";
    json += lightOn ? "true" : "false";

    json += "}";

    server.send(200, "application/json", json);
}

void setup() {
    Serial.begin(115200);

    dataQueue = xQueueCreate(10, sizeof(SensorData));

    if (dataQueue == nullptr) {
        Serial.println("Queue creation failed!");
        return;
    }

    // AP + STA for local web and ESP-NOW
    WiFi.mode(WIFI_AP_STA);

    if (!WiFi.softAP(AP_SSID, AP_PASSWORD, WIFI_CHANNEL)) {
        Serial.println("Wi-Fi AP failed!");
        return;
    }

    if (esp_wifi_set_channel(
            WIFI_CHANNEL,
            WIFI_SECOND_CHAN_NONE
        ) != ESP_OK) {
        Serial.println("Wi-Fi channel setup failed!");
        return;
    }

    Serial.print("Web Server IP: ");
    Serial.println(WiFi.softAPIP());

    // ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW init failed!");
        return;
    }

    esp_now_register_recv_cb(onDataReceived);

    // HTTP routes
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/control", HTTP_POST, handleControl);

    server.begin();

    Serial.println("Smart Room Control Node ready");
}

void loop() {
    SensorData received;

    while (xQueueReceive(dataQueue, &received, 0) == pdTRUE) {
        latestData = received;
        dataAvailable = true;

        Serial.printf(
            "Received #%lu | Temp: %.1f C | Hum: %.1f %%\n",
            (unsigned long)received.sequence,
            received.temperature,
            received.humidity
        );
    }

    server.handleClient();
    delay(10);
}
