# CoreIOT configuration

These exports were supplied by Dev2. The dashboard is the revised post-demo export; the firmware and gateway remain frozen.

| File | Purpose |
| --- | --- |
| smart_room_dashboard.json | Four widgets: room climate, temperature/humidity history, fan and light RPC. ON/OFF request timeout: 8000 ms. |
| default_device_profile.json | Default device profile; no profile-level alarm rules. |
| root_rule_chain.json | Root Rule Chain export with 15 nodes and 18 connections. |
| smart_room_notification_template.json | High Temperature alarm notification template, WEB and EMAIL enabled. |

## Restore configuration

1. Import or configure the device profile, create/select a device named smart-room-gateway and obtain its access token locally.
2. Import the dashboard and rebind its Smart Room Gateway alias to the new device.
3. Verify temperature/humidity telemetry, CLIENT_SCOPE fan_state/light_state attributes, and setFan/setLight RPC with integer 0/1 parameters.
4. Import the RuleChain carefully in a test tenant; the export has root=false, so ensure incoming device messages are routed to the intended chain. Do not overwrite an unrelated tenant root chain.
5. Import the notification template where supported. Configure the alarm notification rule and recipients separately; those exports were not supplied. Email delivery also requires working mail configuration.

## RuleChain behavior

The active JavaScript hot filter checks POST_TELEMETRY_REQUEST and temperature > 29. The cool filter checks POST_TELEMETRY_REQUEST, device name smart-room-gateway, finite numeric temperature and temperature <= 28. The hot path creates a CRITICAL High Temperature alarm; its Created relation sends setFan(1). The cool path clears that alarm; its Cleared relation sends setFan(0). Between thresholds neither path triggers. The hot filter is not scoped to a particular device, unlike the cool filter; use an isolated project tenant or review scope before deployment.

The notification template enables WEB and EMAIL, subject Hot Day. Template settings alone do not establish notification delivery. Actual notification rule/recipient settings and runtime evidence must be supplied separately.

All four files were checked for JSON syntax. Import and hardware/cloud execution were not rerun after export. No credentials should be committed. See the [root README](../README.md) for setup.
