#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <math.h>
#include <string.h>
#include "config.h"
#include "../shared/sensor_packet.h"

using smartroom::SensorPacket;
static WebServer server(80);
static QueueHandle_t packetQueue = nullptr;
static SensorPacket latest = {};
static bool hasSensor = false;
static unsigned long lastSensorMs = 0;
static unsigned long lastTelemetryMs = 0;
static bool fanOn = false;
static bool lightOn = false;
static String serialLine;

static bool sensorFresh() {
    return hasSensor && latest.valid &&
           (millis() - lastSensorMs <= control_config::SENSOR_TIMEOUT_MS);
}

static void writeOutput(int pin, bool enabled) {
    if (pin < 0) return; // No hardware fitted yet
    digitalWrite(pin, enabled == control_config::ACTUATOR_ACTIVE_HIGH ? HIGH : LOW);
}

static void applyControl(bool changeFan, bool nextFan,
                         bool changeLight, bool nextLight) {
    if (changeFan) { fanOn = nextFan; writeOutput(control_config::FAN_GPIO, fanOn); }
    if (changeLight) { lightOn = nextLight; writeOutput(control_config::LIGHT_GPIO, lightOn); }
}

static void sendSerialJson(JsonDocument& doc) {
    serializeJson(doc, Serial);
    Serial.println();  // exactly one JSON object per line for Dev 2
}

static void sendAck(bool ok, const char* error = nullptr) {
    JsonDocument doc;
    doc["type"] = "ack";
    doc["target"] = control_config::NODE_ID;
    doc["fan"] = fanOn;
    doc["light"] = lightOn;
    doc["ok"] = ok;
    if (error) doc["error"] = error;
    sendSerialJson(doc);
}

static void sendTelemetry() {
    JsonDocument doc;
    doc["type"] = "telemetry";
    doc["node"] = control_config::NODE_ID;
    if (sensorFresh()) {
        doc["temperature"] = latest.temperature;
        doc["humidity"] = latest.humidity;
        doc["sequence"] = latest.sequence;
    } else {
        doc["temperature"] = nullptr;
        doc["humidity"] = nullptr;
        doc["sequence"] = hasSensor ? latest.sequence : 0;
    }
    doc["fan"] = fanOn;
    doc["light"] = lightOn;
    doc["sensor_ok"] = sensorFresh();
    doc["simulated"] = hasSensor && latest.simulated != 0;
    sendSerialJson(doc);
}

static void receiveEspNow(const esp_now_recv_info_t *info,
                          const uint8_t *bytes, int len) {
    (void)info;
    if (!packetQueue || len != (int)sizeof(SensorPacket)) return;
    SensorPacket packet = {};
    memcpy(&packet, bytes, sizeof(packet));
    if (packet.magic != smartroom::SENSOR_MAGIC) return;
    // This callback is in the Wi-Fi task: no Serial, WebServer, or long operations here.
    xQueueSend(packetQueue, &packet, 0);
}

static void handleStatus() {
    JsonDocument doc;
    doc["node"] = control_config::NODE_ID;
    if (sensorFresh()) {
        doc["temperature"] = latest.temperature;
        doc["humidity"] = latest.humidity;
    } else {
        doc["temperature"] = nullptr;
        doc["humidity"] = nullptr;
    }
    doc["sensor_ok"] = sensorFresh();
    doc["simulated"] = hasSensor && latest.simulated != 0;
    doc["fan"] = fanOn;
    doc["light"] = lightOn;
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
}

static String htmlPage() {
    String html = R"HTML(<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="refresh" content="5"><title>Smart Room</title>
<style>body{font:16px system-ui;max-width:620px;margin:40px auto;padding:0 20px;background:#f6fafb;color:#172b39}h1{font-size:26px}.card{background:white;border:1px solid #d8e1e5;border-radius:12px;padding:20px;margin:14px 0}button{padding:10px 16px;margin:4px;border:0;border-radius:8px;background:#137e8a;color:white;cursor:pointer}.muted{color:#60717a}</style>
</head><body><h1>Smart Room Monitoring</h1>
<section class="card"><p>Temperature: <b>{TEMP} &deg;C</b></p>
<p>Humidity: <b>{HUM} %</b></p><p class="muted">Sensor: {SENSOR}</p></section>
<section class="card"><p>Fan: <b>{FAN}</b></p>
<form method="post" action="/api/control"><button name="fan" value="on">Fan ON</button><button name="fan" value="off">Fan OFF</button></form>
<p>Light: <b>{LIGHT}</b></p><form method="post" action="/api/control"><button name="light" value="on">Light ON</button><button name="light" value="off">Light OFF</button></form></section>
<p class="muted">Local demo AP. Outputs are simulated until GPIOs are configured.</p></body></html>)HTML";
    html.replace("{TEMP}", sensorFresh() ? String(latest.temperature, 1) : "--");
    html.replace("{HUM}", sensorFresh() ? String(latest.humidity, 1) : "--");
    html.replace("{SENSOR}", sensorFresh() ? (latest.simulated ? "MOCK" : "LIVE") : "OFFLINE");
    html.replace("{FAN}", fanOn ? "ON" : "OFF");
    html.replace("{LIGHT}", lightOn ? "ON" : "OFF");
    return html;
}

static void handleRoot() { server.send(200, "text/html; charset=utf-8", htmlPage()); }

static void handleHttpControl() {
    bool changeFan = false, changeLight = false;
    bool nextFan = fanOn, nextLight = lightOn;
    bool jsonRequest = server.hasArg("plain") && server.arg("plain").length() > 0;
    if (jsonRequest) {
        JsonDocument doc;
        if (deserializeJson(doc, server.arg("plain"))) {
            server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_json\"}"); return;
        }
        if (!doc["fan"].isNull()) {
            if (!doc["fan"].is<bool>()) { server.send(400, "text/plain", "fan must be boolean"); return; }
            changeFan = true; nextFan = doc["fan"].as<bool>();
        }
        if (!doc["light"].isNull()) {
            if (!doc["light"].is<bool>()) { server.send(400, "text/plain", "light must be boolean"); return; }
            changeLight = true; nextLight = doc["light"].as<bool>();
        }
    } else {
        if (server.hasArg("fan")) {
            String val = server.arg("fan");
            if (val != "on" && val != "off") { server.send(400, "text/plain", "bad fan value"); return; }
            changeFan = true; nextFan = val == "on";
        }
        if (server.hasArg("light")) {
            String val = server.arg("light");
            if (val != "on" && val != "off") { server.send(400, "text/plain", "bad light value"); return; }
            changeLight = true; nextLight = val == "on";
        }
    }
    if (!changeFan && !changeLight) { server.send(400, "text/plain", "no control key"); return; }
    applyControl(changeFan, nextFan, changeLight, nextLight);
    sendAck(true); // Notify PC Gateway about local UI changes too
    if (!jsonRequest) { server.sendHeader("Location", "/"); server.send(303, "text/plain", ""); }
    else { server.send(200, "application/json", String("{\"ok\":true,\"fan\":") + (fanOn ? "true" : "false") + ",\"light\":" + (lightOn ? "true}" : "false}")); }
}

static void handleSerialLine(const String& line) {
    JsonDocument doc;
    if (deserializeJson(doc, line)) { sendAck(false, "invalid_json"); return; }
    const char* type = doc["type"] | "";
    const char* target = doc["target"] | "";
    if (strcmp(type, "command") != 0 || strcmp(target, control_config::NODE_ID) != 0) {
        sendAck(false, "invalid_type_or_target"); return;
    }
    bool changeFan = !doc["fan"].isNull();
    bool changeLight = !doc["light"].isNull();
    if ((!changeFan && !changeLight) || (changeFan && !doc["fan"].is<bool>()) ||
        (changeLight && !doc["light"].is<bool>())) {
        sendAck(false, "invalid_control"); return;
    }
    applyControl(changeFan, doc["fan"].as<bool>(), changeLight, doc["light"].as<bool>());
    sendAck(true);
}

static void handleSerial() {
    while (Serial.available()) {
        char ch = (char)Serial.read();
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (!serialLine.isEmpty()) handleSerialLine(serialLine);
            serialLine = "";
        } else if (serialLine.length() >= 255) {
            serialLine = "";
            sendAck(false, "line_too_long");
        } else {
            serialLine += ch;
        }
    }
}

void setup() {
    Serial.begin(115200);
    serialLine.reserve(256);
    packetQueue = xQueueCreate(10, sizeof(SensorPacket));
    if (!packetQueue) return;
    if (control_config::FAN_GPIO >= 0) {
        pinMode(control_config::FAN_GPIO, OUTPUT);
        writeOutput(control_config::FAN_GPIO, false);
    }
    if (control_config::LIGHT_GPIO >= 0) {
        pinMode(control_config::LIGHT_GPIO, OUTPUT);
        writeOutput(control_config::LIGHT_GPIO, false);
    }
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);
    if (!WiFi.softAP(control_config::AP_SSID, control_config::AP_PASSWORD,
                     control_config::ESPNOW_CHANNEL)) return;
    if (esp_now_init() != ESP_OK) return;
    esp_now_register_recv_cb(receiveEspNow);
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/control", HTTP_POST, handleHttpControl);
    server.begin();
    lastTelemetryMs = millis() - control_config::TELEMETRY_INTERVAL_MS;
}

void loop() {
    SensorPacket packet = {};
    while (packetQueue && xQueueReceive(packetQueue, &packet, 0) == pdTRUE) {
        if (packet.magic != smartroom::SENSOR_MAGIC) continue;
        if (packet.valid && (!isfinite(packet.temperature) || !isfinite(packet.humidity) ||
            packet.temperature < -40 || packet.temperature > 85 ||
            packet.humidity < 0 || packet.humidity > 100)) continue;
        latest = packet;
        hasSensor = true;
        lastSensorMs = millis();
    }
    handleSerial();
    server.handleClient();
    if (millis() - lastTelemetryMs >= control_config::TELEMETRY_INTERVAL_MS) {
        lastTelemetryMs = millis();
        sendTelemetry();
    }
    delay(10);
}
