# G3 Fusion Desktop

Native PC companion for **G3 Fusion Remote Display** on **DJI Goggles 3** (Windows x64 & Linux x64).

Built on top of upstream AGPL-3.0 [`eyepiece-pc`](https://github.com/tinkerglass-org/eyepiece-pc) (by Zuim / Tinkerglass) and enhanced specifically for the **G3 Fusion** suite:

## What G3 Fusion Desktop Adds Over Upstream `eyepiece-pc`

- **Dual Transport (USB-C + 5 GHz Wi-Fi Auto-Discovery):** Stream over **USB-C (~13 ms DXGI/KMS + NVENC/QSV/AMF/VAAPI)** OR click **Auto-Find Wi-Fi 5 GHz** (`UDP :4176 G3CAST?` + direct `192.168.4.1:4178` hotspot fallback) for cable-free streaming over TCP `:4175`!
- **1-Click Flight & Cinema Presets:** Instant switching between **FPV Sim 100 Hz (OpenTrack UDP `:4242`)**, **2D Cinema 1080p**, **3D SBS Dual OLED (`2560×720`)**, **PC Monitor**, and **Smooth 5 GHz Wi-Fi**.
- **Live Goggles Telemetry & microSD DVR Manager:** Dedicated **Wi-Fi & DVR** tab reading Goggles 3 battery %, SoC temperature, microSD free space, and listing/downloading recorded `DJI_*.MP4` / `.MOV` flight clips straight to your PC (`HTTP :4178`).
- **Bilingual Spanish / English Control Center:** Local loopback UI (`http://127.0.0.1:4174/`) with Windows/Linux system tray icon, zero telemetry, and CORS discovery (`GET /api/hello`) integrated directly with `https://g3fusion.pedritapps.com`.

## Quick Start (Windows)

1. Download **`G3FusionDesktop-windows-x86_64.zip`** from [Releases](https://github.com/perico85/g3-fusion/releases) or `https://g3fusion.pedritapps.com/downloads/G3FusionDesktop-windows-x86_64.zip`.
2. Unzip and double-click **`g3-fusion-desktop.exe`** (no installation needed — opens `http://127.0.0.1:4174/` and adds a tray icon).
3. **Over USB-C:** plug in your DJI Goggles 3 (with G3 Fusion installed and USB mode active) and click **Start Stream**.
4. **Over Wi-Fi 5 GHz:** enable `Network → Hotspot` and open `Remote Display` on your Goggles 3, connect your PC to `G3Fusion`, click **Buscar Wi-Fi 5 GHz**, and click **Start Stream**.

## License

AGPL-3.0-or-later. See [LICENSE](LICENSE). Derived from `eyepiece-pc` (Tinkerglass / Zuim).
