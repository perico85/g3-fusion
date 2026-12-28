# Osmo Action 6 BLE (`mods/osmo_action`)

Direct Bluetooth LE control of your **DJI Osmo Action 6** (also compatible with Osmo Action 4, Action 5 Pro, and Osmo 360) straight from **DJI Goggles 3** (`zv902`), using raw Linux `AF_BLUETOOTH` sockets (`BTPROTO_HCI` + `BTPROTO_L2CAP` ATT CID 4) and the DJI R SDK protocol — zero extra hardware on the quad.

## Features
- **On-Goggles Scan & Pair (`More → G3 Fusion → Mods → Osmo Action 6`):** scan nearby DJI cameras over BLE, pair once (confirming on the Action 6 touchscreen), and save the MAC automatically to `config/osmo_action.conf`.
- **Hands-Free Head Gestures Trigger:** in `Head Gestures`, assign **`Osmo Action 6 REC`** to Turn Left, Turn Right, or Tilt Up. A deliberate head gesture before takeoff wakes a sleeping Action 6 (via public-MAC `WKP` beacon) and toggles recording with a live OLED toast showing `ACTION 6 REC ON` / `ACTION 6 STOPPED`, battery %, and free microSD space.
- **Zero Flight RF Contention:** BLE connects only for ~1–2 s on demand when you trigger an action, then closes immediately.
- **Safe Hardware Probe:** includes a read-only `Probe Goggles Bluetooth Adapter (hci0)` check in the UI.
