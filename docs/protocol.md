# Proposed device–gateway protocol (draft)

Transport (initial plan): **USB Serial** between ESP32-S3 Node 2 and the PC Gateway. Use **one JSON object per line** (UTF-8, newline-terminated). The ESP-NOW packet format between Node 1 and Node 2 will be agreed separately.

### Node 2 → PC Gateway (telemetry)

```json
{"type":"telemetry","node":"room01","temperature":30.5,"humidity":65.0,"fan":false}
```

### PC Gateway → Node 2 (control command)

```json
{"type":"command","target":"room01","fan":true}
```

### Node 2 → PC Gateway (acknowledgement)

```json
{"type":"ack","target":"room01","fan":true,"ok":true}
```

Key names and control paths should match the CoreIOT telemetry and RPC model chosen during integration.
