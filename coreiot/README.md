# CoreIOT configuration and export status

The hardware demo used a live CoreIOT configuration. This folder does not yet contain every final cloud-side export.

| Item | Repository status |
| --- | --- |
| smart_room_dashboard.json | Existing export: current/historical temperature and humidity, motor/light RPC controls, sensor status. Final live threshold settings not verified. |
| Device Profile and template | Final export or setup details pending from Dev2. |
| RuleChain | Final export pending from Dev2. |
| Notification configuration | Final export or setup instructions pending from Dev2. |

## Import the existing dashboard

1. Create/select the gateway device in your CoreIOT tenant.
2. Import smart_room_dashboard.json.
3. Edit the Smart Room Gateway entity alias to reference your device, not the original device ID.
4. Verify telemetry and client-side attribute sources: temperature, humidity, sensor_ok, simulated, fan_state, light_state and node_online as applicable.
5. Configure RPC setFan and setLight with boolean or integer 0/1 parameters. The gateway publishes fan_state and light_state as integers 0/1.
6. Restore the actual final RuleChain, thresholds, template/profile and notification configuration from the team. Do not assume this dashboard export alone recreates the live demo.

See the [root README](../README.md) for gateway startup and validation. Keep device access tokens, credentials and private notification recipients out of version control. When the final exports arrive, archive them as configuration/evidence without modifying the frozen firmware or gateway.
