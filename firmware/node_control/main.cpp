#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <Adafruit_NeoPixel.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <cstring>
#include "config.h"
#include "../shared/room_state.h"

using smartroom::SensorPacket;

static WebServer server(80);
static QueueHandle_t packetQueue = nullptr;
static smartroom::RoomState state;

// ==================== RGB LED ====================

static Adafruit_NeoPixel roomLight(
    control_config::LIGHT_LED_COUNT,
    control_config::LIGHT_GPIO,
    NEO_GRB + NEO_KHZ800
);

// ==================== SYSTEM STATE ====================

static uint32_t receivedPackets = 0;
static uint32_t rejectedPackets = 0;
static volatile uint32_t overflowPackets = 0;
static uint32_t lastTelemetryMs = 0;

static String serialLine;
static bool serialOverflow = false;
static constexpr size_t MAX_SERIAL_LINE = 255;

static bool fresh() {
    return state.sensorFresh(
        millis(),
        control_config::SENSOR_TIMEOUT_MS
    );
}

// ==================== ACTUATORS ====================

static void writeOutput(int pin, bool on) {
    if (pin < 0) return;

    digitalWrite(
        pin,
        on == control_config::ACTUATOR_ACTIVE_HIGH
            ? HIGH
            : LOW
    );
}

static void writeLight(bool on) {
    if (control_config::LIGHT_GPIO < 0) return;

    if (on) {
        roomLight.fill(roomLight.Color(255, 255, 255));
    } else {
        roomLight.clear();
    }

    roomLight.show();
}

static void applyControl(bool changeFan, bool nextFan,
                         bool changeLight, bool nextLight) {
    state.setControl(
        changeFan,
        nextFan,
        changeLight,
        nextLight
    );

    if (changeFan) {
        writeOutput(
            control_config::FAN_GPIO,
            state.fanOn()
        );
    }

    if (changeLight) {
        writeLight(state.lightOn());
    }
}

// ==================== SERIAL JSON ====================

static void serialJson(JsonDocument& doc) {
    serializeJson(doc, Serial);
    Serial.println();
}

static void ack(bool ok, const char* error = nullptr) {
    JsonDocument doc;

    doc["type"] = "ack";
    doc["target"] = control_config::NODE_ID;
    doc["fan"] = state.fanOn();
    doc["light"] = state.lightOn();
    doc["ok"] = ok;

    if (error) {
        doc["error"] = error;
    }

    serialJson(doc);
}

static void populateStatus(JsonDocument& doc) {
    bool online = fresh();

    doc["node"] = control_config::NODE_ID;

    if (online) {
        doc["temperature"] = state.temperature();
        doc["humidity"] = state.humidity();
    } else {
        doc["temperature"] = nullptr;
        doc["humidity"] = nullptr;
    }

    doc["sensor_ok"] = online;
    doc["simulated"] = state.sensorSimulated();
    doc["sequence"] = state.sequence();

    doc["fan"] = state.fanOn();
    doc["light"] = state.lightOn();

    doc["rx_count"] = receivedPackets;
    doc["rx_rejected"] = rejectedPackets;
}

static void telemetry() {
    JsonDocument doc;

    doc["type"] = "telemetry";

    populateStatus(doc);
    serialJson(doc);
}

// ==================== ESP-NOW ====================

static void onEspNow(
    const esp_now_recv_info_t* info,
    const uint8_t* bytes,
    int len
) {
    (void)info;

    if (!packetQueue ||
        !bytes ||
        len != (int)sizeof(SensorPacket)) {
        return;
    }

    SensorPacket packet = {};

    memcpy(&packet, bytes, sizeof(packet));

    // Callback runs in Wi-Fi task.
    // Enqueue only, no Serial/JSON/WebServer work.
    if (xQueueSend(packetQueue, &packet, 0) != pdTRUE) {
        ++overflowPackets;
    }
}

// ==================== WEB SERVER ====================

static void statusHttp() {
    JsonDocument doc;

    populateStatus(doc);

    String response;
    serializeJson(doc, response);

    server.send(
        200,
        "application/json",
        response
    );
}

static String page() {
    String html = R"HTML(<!doctype html>
<html lang="en">
<head>

<meta charset="utf-8">
<meta name="viewport"
      content="width=device-width,initial-scale=1">
<meta http-equiv="refresh" content="5">

<title>Smart Room</title>

<style>
body{
    font:16px system-ui;
    max-width:640px;
    margin:35px auto;
    padding:0 20px;
    background:#f4f8fa;
    color:#173044
}

h1{
    font-size:26px
}

.card{
    background:white;
    border:1px solid #d5e0e5;
    border-radius:12px;
    padding:20px;
    margin:14px 0
}

button{
    padding:10px 14px;
    margin:4px;
    border:0;
    border-radius:8px;
    background:#137e8a;
    color:white;
    cursor:pointer
}

small{
    color:#647782
}
</style>

</head>

<body>

<h1>Smart Room Monitoring</h1>

<div class="card">

    <p>
        Temperature:
        <b>{TEMP} &deg;C</b>
    </p>

    <p>
        Humidity:
        <b>{HUM} %</b>
    </p>

    <small>
        Sensor: {SENSOR} | Seq: {SEQ}
    </small>

</div>

<div class="card">

    <p>Fan: <b>{FAN}</b></p>

    <form method="post" action="/api/control">

        <button name="fan" value="on">
            Fan ON
        </button>

        <button name="fan" value="off">
            Fan OFF
        </button>

    </form>

    <p>Light: <b>{LIGHT}</b></p>

    <form method="post" action="/api/control">

        <button name="light" value="on">
            Light ON
        </button>

        <button name="light" value="off">
            Light OFF
        </button>

    </form>

</div>

<small>
Local demo; RGB light and motor outputs configured.
</small>

</body>
</html>)HTML";

    html.replace(
        "{TEMP}",
        fresh() ? String(state.temperature(), 1) : "--"
    );

    html.replace(
        "{HUM}",
        fresh() ? String(state.humidity(), 1) : "--"
    );

    html.replace(
        "{SENSOR}",
        fresh()
            ? (state.sensorSimulated() ? "MOCK" : "LIVE")
            : "OFFLINE"
    );

    html.replace(
        "{SEQ}",
        String(state.sequence())
    );

    html.replace(
        "{FAN}",
        state.fanOn() ? "ON" : "OFF"
    );

    html.replace(
        "{LIGHT}",
        state.lightOn() ? "ON" : "OFF"
    );

    return html;
}

static void httpError(const char* reason) {
    JsonDocument doc;

    doc["ok"] = false;
    doc["error"] = reason;

    String response;
    serializeJson(doc, response);

    server.send(
        400,
        "application/json",
        response
    );
}

static void controlHttp() {
    bool changeFan = false;
    bool changeLight = false;

    bool nextFan = state.fanOn();
    bool nextLight = state.lightOn();

    const bool jsonRequest =
        server.hasArg("plain") &&
        server.arg("plain").length() > 0;

    if (jsonRequest) {
        JsonDocument doc;

        if (deserializeJson(doc, server.arg("plain")) ||
            !doc.is<JsonObject>()) {

            httpError("invalid_json");
            return;
        }

        if (!doc["fan"].isNull()) {

            if (!doc["fan"].is<bool>()) {
                httpError("invalid_fan");
                return;
            }

            changeFan = true;
            nextFan = doc["fan"].as<bool>();
        }

        if (!doc["light"].isNull()) {

            if (!doc["light"].is<bool>()) {
                httpError("invalid_light");
                return;
            }

            changeLight = true;
            nextLight = doc["light"].as<bool>();
        }

    } else {

        if (server.hasArg("fan")) {
            const String v = server.arg("fan");

            if (v != "on" && v != "off") {
                httpError("invalid_fan");
                return;
            }

            changeFan = true;
            nextFan = v == "on";
        }

        if (server.hasArg("light")) {
            const String v = server.arg("light");

            if (v != "on" && v != "off") {
                httpError("invalid_light");
                return;
            }

            changeLight = true;
            nextLight = v == "on";
        }
    }

    if (!changeFan && !changeLight) {
        httpError("no_control_key");
        return;
    }

    applyControl(
        changeFan,
        nextFan,
        changeLight,
        nextLight
    );

    // Report local Web UI changes to Gateway.
    ack(true);

    if (!jsonRequest) {

        server.sendHeader("Location", "/");
        server.send(303, "text/plain", "");

    } else {

        JsonDocument response;

        response["ok"] = true;
        response["fan"] = state.fanOn();
        response["light"] = state.lightOn();

        String body;
        serializeJson(response, body);

        server.send(
            200,
            "application/json",
            body
        );
    }
}

// ==================== GATEWAY COMMAND ====================

static void serialCommand(const String& line) {
    JsonDocument doc;

    if (deserializeJson(doc, line) ||
        !doc.is<JsonObject>()) {

        ack(false, "invalid_json");
        return;
    }

    const char* type = doc["type"] | "";
    const char* target = doc["target"] | "";

    if (strcmp(type, "command") != 0 ||
        strcmp(target, control_config::NODE_ID) != 0) {

        ack(false, "invalid_type_or_target");
        return;
    }

    const bool updateFan = !doc["fan"].isNull();
    const bool updateLight = !doc["light"].isNull();

    if ((!updateFan && !updateLight) ||
        (updateFan && !doc["fan"].is<bool>()) ||
        (updateLight && !doc["light"].is<bool>())) {

        ack(false, "invalid_control");
        return;
    }

    applyControl(
        updateFan,
        doc["fan"].as<bool>(),
        updateLight,
        doc["light"].as<bool>()
    );

    ack(true);
}

static void pollSerial() {
    // Discard oversized serial lines until newline.

    while (Serial.available()) {

        char ch = static_cast<char>(Serial.read());

        if (ch == '\r') {
            continue;
        }

        if (ch == '\n') {

            if (serialOverflow) {
                ack(false, "line_too_long");
            } else if (!serialLine.isEmpty()) {
                serialCommand(serialLine);
            }

            serialLine = "";
            serialOverflow = false;

            continue;
        }

        if (serialOverflow) {
            continue;
        }

        if (serialLine.length() >= MAX_SERIAL_LINE) {

            serialLine = "";
            serialOverflow = true;

        } else {

            serialLine += ch;
        }
    }
}

// ==================== SETUP ====================

void setup() {

    Serial.begin(115200);

    serialLine.reserve(MAX_SERIAL_LINE + 1);

    packetQueue = xQueueCreate(
        10,
        sizeof(SensorPacket)
    );

    if (!packetQueue) {
        return;
    }

    // ==================== FAN MOTOR ====================

    if (control_config::FAN_GPIO >= 0) {

        // Keep the second motor driver input LOW.
        pinMode(
            control_config::FAN_SECOND_GPIO,
            OUTPUT
        );

        digitalWrite(
            control_config::FAN_SECOND_GPIO,
            LOW
        );

        // Main motor control pin.
        pinMode(
            control_config::FAN_GPIO,
            OUTPUT
        );

        // Motor OFF at startup.
        writeOutput(
            control_config::FAN_GPIO,
            false
        );
    }

    // ==================== RGB LIGHT ====================

    if (control_config::LIGHT_GPIO >= 0) {

        roomLight.begin();

        roomLight.setBrightness(
            control_config::LIGHT_BRIGHTNESS
        );

        // Light OFF at startup.
        roomLight.clear();
        roomLight.show();
    }

    // ==================== WI-FI ====================

    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);

    if (!WiFi.softAP(
            control_config::AP_SSID,
            control_config::AP_PASSWORD,
            control_config::ESPNOW_CHANNEL
        )) {

        return;
    }

    // ==================== ESP-NOW ====================

    if (esp_now_init() != ESP_OK) {
        return;
    }

    esp_now_register_recv_cb(onEspNow);

    // ==================== WEB SERVER ====================

    server.on("/", HTTP_GET, []() {

        server.send(
            200,
            "text/html; charset=utf-8",
            page()
        );
    });

    server.on(
        "/api/status",
        HTTP_GET,
        statusHttp
    );

    server.on(
        "/api/control",
        HTTP_POST,
        controlHttp
    );

    server.begin();

    lastTelemetryMs =
        millis() - control_config::TELEMETRY_INTERVAL_MS;
}

// ==================== MAIN LOOP ====================

void loop() {

    SensorPacket packet = {};

    while (
        packetQueue &&
        xQueueReceive(packetQueue, &packet, 0) == pdTRUE
    ) {

        if (state.acceptSensor(packet, millis(), control_config::SENSOR_TIMEOUT_MS)) {
            ++receivedPackets;
        } else {
            ++rejectedPackets;
        }
    }

    pollSerial();

    server.handleClient();

    if (
        static_cast<uint32_t>(
            millis() - lastTelemetryMs
        ) >= control_config::TELEMETRY_INTERVAL_MS
    ) {

        lastTelemetryMs = millis();

        telemetry();
    }

    delay(10);
}