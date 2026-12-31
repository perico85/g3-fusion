# G3 Fusion — Unified Mod Suite & Web Installer for DJI Goggles 3 & N3

[![License: AGPL v3](https://img.shields.io/badge/License-AGPL%20v3-blue.svg)](LICENSE)
[![Live Web Installer](https://img.shields.io/badge/Web%20Installer-g3fusion.pedritapps.com-0a7266.svg)](https://g3fusion.pedritapps.com)

**G3 Fusion** is a unified, open-source mod distribution and browser-based WebUSB installer for **DJI Goggles 3** (`zv902`, firmware `01.00.1600`) and **DJI Goggles N3** (`zv300`, firmware `01.00.0900`).

It brings together the best modular architecture, USB tooling, and native UI apps of [**Tinkerglass**](https://github.com/tinkerglass-org/tinkerglass) with the high-sensitivity 5.8 GHz analog DSP & RF work of [**Raven**](https://github.com/raven-analog/raven) — plus new on-goggle customization and cockpit mods (**14 live OLED UI themes**, **10 OLED dark wallpapers**, **boot startup chimes & 9 buzzer sound packs**, **100 Hz IMU Head Gestures**, **PC Display with head tracking**, **Screen Cast**, **HD OSD Fonts**, and a **multilingual EN/ES/DE/FR browser installer**).

> **Live Web Installer (no downloads required):** **[https://g3fusion.pedritapps.com](https://g3fusion.pedritapps.com)**
> *(Direct fallback mirror: [https://g3fusion.casa.pedritapps.com](https://g3fusion.casa.pedritapps.com))*

> [!WARNING]
> **Do NOT update DJI Goggles 3 to firmware `01.00.1700` yet.**
> G3 Fusion is verified for **DJI Goggles 3 firmware `01.00.1600`** and **DJI Goggles N3 firmware `01.00.0900`** only. Stay on `01.00.1600` and do not update via DJI Fly or DJI Assistant 2.

---

## G3 Boot Launcher — Live Showcase

Your own console-style cockpit, opening at power-on before DJI's interface. Every frame below is rendered by the real on-goggle UI code (`mods/cockpit_launcher/cockpit_app.c` + `device/lib/ui`, built for the host with `-DTG_HOST`), not a mock-up.

[![G3 Boot Launcher walkthrough — click for the full HD video](docs/showcase/g3-boot-launcher-preview.gif)](https://g3fusion.pedritapps.com/showcase/g3-boot-launcher.mp4)

▶ **Full HD video (1280×720, 30 fps, 33 s):** [watch online](https://g3fusion.pedritapps.com/showcase/g3-boot-launcher.mp4) · [download from this repo](host/web/static/showcase/g3-boot-launcher.mp4)

| | | |
| :---: | :---: | :---: |
| ![Launch](host/web/static/showcase/01-launch.webp) | ![Personalize](host/web/static/showcase/02-personalize-ps5.webp) | ![Theme picker](host/web/static/showcase/03-theme-picker.webp) |
| **Launch** · Fusion Emerald | **Personalize** · PlayStation PS5 | **14 live themes** · Antigravity |
| ![Retro 95](host/web/static/showcase/04-retro95.webp) | ![Lap Timer](host/web/static/showcase/05-laptimer.webp) | ![Checklist](host/web/static/showcase/06-checklist.webp) |
| **Retro 95** bevel style | **FPV Lap Timer** · macOS Sequoia | **Pre-Flight Checklist** · Material You |
| ![Spectrum](host/web/static/showcase/07-spectrum.webp) | ![Media](host/web/static/showcase/08-media.webp) | ![System](host/web/static/showcase/09-system.webp) |
| **5.8 GHz Spectrum** · Tactical Amber | **MicroSD DVR browser** · VisionOS Glass | **Live System telemetry** · Steam Deck |
| ![Osmo Action 6 BLE](host/web/static/showcase/osmo_action_ble.png) | ![Head Gestures Osmo](host/web/static/showcase/head_gestures_osmo.png) | ![Music Player Quick Drawer](host/web/static/showcase/music_player_quickbar.png) |
| **Osmo Action 6 BLE** · Zero-PIN 1 s | **Head Gestures → Osmo REC** · 100 Hz IMU | **Music Player Quick Drawer** · O4 DVR Mix |

---

## Supported Hardware & Firmware

| Goggles Model | Platform ID | Firmware | Install Layout | Support Status |
| :--- | :--- | :--- | :--- | :--- |
| **DJI Goggles 3** | `zv902` | `01.00.1600` | Versioned `/vendor/tinkerglass` + RAM Try mode | Full suite (all 18 mods + Web Panels) |
| **DJI Goggles N3** | `zv300` | `01.00.0900` | Flat `/vendor/tg_*` (`dji_blackbox` channel) | Experimental (Core + Backgrounds + UI Themes) |

---

## Included Mods & Enhancements

Every mod below is pre-compiled and bundled directly into the G3 Fusion web installer — installable in one click over USB-C from Chrome, Edge, or Brave (Windows, macOS, Linux, or Android), and removable just as cleanly.

| Mod | Version | Platforms | Default | Highlights |
| :--- | :---: | :---: | :---: | :--- |
| **fpvOS — BetaFPV P1 Digital HD** (`fpvos`) | `0.1.1` | G3 | Optional (`BETA`) | **NEW (`bkleiner/tinkerglass-mod-fpvos v0.1.0` + G3 Fusion Quick Bar & CSV Logger):** Direct 5.8 GHz 4-antenna digital HD reception of **BetaFPV P1** / **Caddx Ascent** (`fpvOS` / `Open8030`) directly on Goggles 3's Sparrow2 DSP (unmodified SLSA-verified v0.1.0 RF firmware — zero external VRX, up to `720p 100 fps` / `1080p 60 fps` HEVC, Betaflight HD OSD, microSD DVR), enhanced with a floating **Joystick-UP Quick Bar**, 1-click **BetaFPV P1 presets** (`Whoop 720p100`, `HD 1080p60`, `Range 10M`, `Bench 25 mW`), thermal reminder & 1 Hz `/G3FUSION/FPVOS_*.CSV` RF flight logger. |
| **G3 Boot Launcher** (`cockpit_launcher`) | `0.1.6` | G3 | Optional (`BETA`) | Console-style cockpit launcher opening automatically on boot over DJI's UI (`Fullscreen` or `Overlay card`; press `BACK` or pick *Fly Digital* anytime). Features a unified live **Personalize** tab (change all 14 UI themes, 10 wallpapers, 9 sound packs, 5 boot chimes, 12 Betaflight/INAV HD OSD fonts & Head Gestures directly on the goggles), **FPV Lap Timer**, **Pre-Flight Checklist**, **5.8 GHz Scan Spectrum**, **MicroSD DVR Browser**, alphabetically sorted mods, and live hardware telemetry. |
| **Music Player & O4 DVR Soundtrack** (`music_player`) | `0.1.0` | G3 | Optional (`BETA`) | **NEW:** Floating translucent **Quick Music Drawer** over live FPV (**Joystick DOWN ×2 or Hold 0.5 s**, keeping DJI's stock `Down ×1` shortcut bar intact!) scanning `/Music` A–Z (`.m4a`, `.mp3`, `.aac`, `.wav`), streaming via **Bluetooth Headphones (`kb_headphones`)** or zero-interference **USB-C Audio**, **lossless MP4/MOV O4 DVR soundtrack muxing** (bit-for-bit H.264/HEVC video copy, `DJI_nnnn_MUSIC.MP4` safe copy or atomic replace), plus optional **headphone button → Osmo Action 6 REC** trigger! |
| **Bluetooth Headphones** (`kb_headphones`) | `0.6.1` | G3 | Optional (`BETA`) | **NEW (by Kristian-Buriasco, AGPL-3.0-or-later):** Direct Bluetooth Classic A2DP audio + AVRCP button support for AirPods and Bluetooth earbuds on DJI Goggles 3 (Music Player, DJI Album clips, goggles beeps), enhanced in G3 Fusion with **simultaneous BLE coexistence (`MGMT_LE`)** for Osmo Action 6 REC and automatic 2.4 GHz RF shutoff on drone link. |
| **PC Display & Phone Cinema** (`pcdisplay`) | `0.7.0` | G3 | Yes | **ENHANCED:** 1080p OLED monitor for your PC over USB-C with **100 Hz IMU head tracking**, **PLUS Phone Cinema Mode** — play local `.mp4`/`.mkv`/`.webm` movies directly from your **Android phone** in 2D 1080p or hardware 3D SBS (`2560×720` dual-VOP) with theater zoom & Bluetooth lip-sync while stereo audio plays straight to your phone's Bluetooth earbuds! |
| **Cinema Player — microSD** (`cinema_player`) | `0.1.0` | G3 | Optional (`BETA`) | **NEW:** Standalone H.264/HEVC `.mp4`/`.mov` movie player running directly on Goggles 3 via **VC8000D** hardware decode onto `VIDEO0` (2D Cinema & hardware 3D SBS, joystick play/pause & ±10/30 s IDR keyframe seek; video-only due to G3 hardware lacking speaker/BT audio). |
| **Head Gestures** (`head_gestures`) | `0.1.6` | G3 | Optional (`BETA`) | **ENHANCED:** Hands-free 100 Hz IMU cockpit gestures (`core.hub`) — safe double-turn left shows a translucent, theme-aware **Telemetry HUD**; double-turn right toggles **1080p DVR recording** (with in-flight armed stop guard), **Osmo Action 6 REC** over BLE, **Music Play/Pause**, or **Music Next Track**, plus **Calibrate Head Center (0°)**, **Invert L/R**, **Quick Mute** (auto-unmutes on stop/unassign), **Real View** (fail-closed armed guard retained across link loss), and **Open Console**. Runs all DJI calls on UI thread and communicates over an owner-only (`0600`) RAM socket (zero flash wear). |
| **Osmo Action 6 BLE** (`osmo_action`) | `0.1.7` | G3 | Optional (`BETA`) | **ENHANCED:** Direct zero-PIN Bluetooth LE control of **DJI Osmo Action 6** (Action 4 / 5 Pro / 6 / Osmo 360) from Goggles 3 raw Linux `AF_BLUETOOTH` sockets — **clean radio & `hciattach` teardown on every exit/signal**, strictly read-only `probe`, `bluetoothd` conflict guard, strict ATT GATT validation, **simultaneous BT Classic + BLE coexistence** (`kb_headphones`), Wake-on-BLE, Sleep, session-pinned Home status, live Battery % / microSD readout, Head Gestures & headphone AVRCP triggers. |
| **Real View Wide** (`realview_wide`) | `0.6.0` | G3 | Optional (`BETA`) | **NEW:** Expands DJI Goggles 3 front camera Real View from ~39°×22° to **~54°×43°** (2×2 binned full-width sensor readout, centered & flicker-free, 100% in-memory). |
| **UI Themes** (`themes`) | `1.2.0` | G3, N3 | Yes | **ENHANCED:** Live color palette & widget shape engine (`TG_PALETTE_VERSION_STYLED`) **PLUS live EW11 native DJI menu theming (`stock_menus` toggle)** on Goggles 3! **14 curated interfaces**: **Fusion Emerald**, **Material You**, **Antigravity**, **macOS Sequoia**, **PlayStation PS5**, **VisionOS Glass**, **Steam Deck**, **Raven Crimson**, **Cyberpunk Neon**, **Tactical Amber**, **OLED Pure Black**, **Arctic Blue**, **Retro 95** (beveled 3D panels, checkboxes & trackbars), and stock **Tinkerglass**, plus Rounded / Sharp / Retro Bevel overrides and live Web Panel. |
| **Background** (`background`) | `4.7.0` | G3, N3 | Yes | **ENHANCED:** **10 OLED-calibrated dark 1920×1080 wallpapers** (`tinkerglass`, `Fusion`, `Cockpit`, `Carbon`, `Cyber`, `Crimson`, `Stealth`, `Aurora`, `Stars`, `Contours`), strict hardware-JPEG compliance & dark menu contrast zones, plus custom image upload straight from your browser. |
| **Sounds** (`sounds`) | `1.4.0` | G3 | Yes | **ENHANCED:** **9 piezo button sound packs** (`Soft click`, `Chime`, `Bubble`, `Wood`, `Tick`, plus new `Fusion`, `Cyber`, `Retro`, `Tactical`), **5 custom startup/boot chimes** (`Fusion rise`, `Raven pulse`, `Retro power-up`, `Cockpit ready`, `Soft chime`) played asynchronously on startup, and live 10–200% buzzer volume scaling. |
| **Analog FPV** (`analog`) | `0.9.1` | G3, N3 | Optional (`STABLE`) | **UPGRADED (`tinkerglass-mod-analog` main + G3 Fusion CSV Logger):** Real per-antenna noise-weighted 4-antenna MRC (`conj(h)/N_i`, 4× unrolled CP offload), weak-signal FM carrier recovery (`follow.c` / `weak_recovery`), phase-impulse click filter + 6 MHz channel filter (+3.1 dB measured on weak links), sync flywheel & lost-line hold, live Quick Bar **Picture** controls (brightness/contrast/colour for 4 cameras), Small `1024×768` shape, external DVR trigger (`rec-toggle` for ELRS Backpack), fractional panel clock trim, Goggles N3 (`zv300`) support, plus G3 Fusion's **non-blocking SD CSV Flight Logger** (`/G3FUSION/*.CSV` paired with DJI DVR clips). |
| **Raven Analog — Standalone** (`twotoz_analog`) | `0.2.1` | G3 | Optional (`BETA`) | Standalone Raven v0.1.16-fusion QuadFusion build including Raven's SD CSV Flight Logger (`/RAVEN/*.CSV`) & ±3% MOV DVR retiming, kept as an optional alternative. |
| **Screen Cast** (`screencast`) | `0.5.0` | G3 | Optional (`BETA`) | Stream live goggles video (drone feed + OSD or clean camera) over USB or Wi-Fi to your PC or browser. |
| **OSD Fonts** (`osd_fonts`) | `0.4.0` | G3 | Optional | High-definition MSP DisplayPort OSD font packs for Betaflight, INAV, ArduPilot, and Kiss with live browser upload panel. |
| **Aircraft List** (`aircraft_list`) | `1.1.2` | G3 | Optional | Hide aircraft you don't fly from DJI's *Select Aircraft* menu (live toggle per model). |
| **Network** (`network`) | `0.3.0` | G3 | Optional (`BETA`) | Configure a 2.4/5 GHz Wi-Fi hotspot on the goggles or join an existing Wi-Fi network for wireless Screen Cast & debugging. |

---

## Unified Analog Decoder (Tinkerglass + Raven) — Synthetic A/B Benchmark

Rather than forcing pilots to choose between Tinkerglass and Raven, **`analog` (`0.4.0`)** merges the strongest DSP stages of both open-source projects into **one unified receiver** (keeping Tinkerglass's open-source Sparrow2 C hooks, 7-tap NEON I/Q filter, 2-line NEON comb filter, OSD-aware cubic scaler & beam-chasing, and fusing in Raven's M2M4 4×4 covariance combiner, continuous `media0_pll` clock trim, peak-memory FastGain, SmartColor + 2nd-order Burst Flywheel, SNR-adaptive 7-tap Gaussian PQ, Auto 0/7.5 IRE NTSC setup, Field IQM steady black, plus a new Dual-Stage Hybrid click+impulse suppressor).

Verified on every CI run by [`mods/analog/test/fusion_bench_test.c`](mods/analog/test/fusion_bench_test.c):

| Synthetic RF Scenario | Baseline (Tinkerglass) | Merged **G3 Fusion (`analog` 0.4.0)** | Measured Gain |
| :--- | :--- | :--- | :--- |
| **Mixed 2π FM clicks + phase impulses** | `30.96 dB` PSNR (`1453` bad px) | **`46.33 dB` PSNR (`80` bad px)** | **`+15.38 dB`**, 18× fewer glitches (0 false edits on clean) |
| **NTSC burst corruption (1 in 8 lines)** | `11.4%` grey lines, RMSE `58.59` | **`0.0%` grey lines, RMSE `5.10`** | **Zero grey flicker**, 11.5× lower colour error |
| **PAL burst corruption (1 in 8 lines)** | `11.0%` grey lines, RMSE `40.51` | **`0.0%` grey lines, RMSE `5.45`** | **Zero grey flicker**, 7.4× lower colour error |
| **Modern 0 IRE FPV camera (3 & 6 IRE bars)** | `0 / 0` (shadows crushed at fixed 7.5 IRE) | **`7 / 15`** (auto-detected `0.0005`) | Shadow detail preserved without user setup |
| **Low-SNR RF link (~15 dB)** | `17.09 dB` PSNR (fixed sharp LPF) | **`21.69 dB` PSNR** (`0` filter on clean 47 dB) | **`+4.60 dB`** weak-link gain, zero clean softening |
| **30-line one-sided back-porch burst** | `9.28` luma ripple | **`0.28` luma ripple** | **33× reduction** via Field IQM blank & span clamp |
| **4-antenna 120° fading handoff (`mrc4.c`)** | Reference jump on 2× power switch | **Max seam `2 / 256` turn** | Phase-continuous M2M4 + 4×4 covariance on ARM64 too |

> *Note: synthetic host tests verify DSP math and regressions; always validate first on physical hardware with **Just try it (RAM)** before enabling auto-start.*

### Analog Latency Breakdown (`analog` 0.4.0)

- **Camera → Eye total latency on DJI Goggles 3:** **~27 ms** (240 fps camera measurement on Tinkerglass G3 vs ~21 ms on a dedicated Skyzone 04X Pro OLED analog goggle — broken down into VTX/camera ~1–2 ms, Sparrow2 CP 4-antenna offload 0.46 ms, USB + 7-tap `iqlp` 0.2 µs, line decode + OSD-aware cubic scaling, beam-chasing OLED lead ~1 ms, and 60 Hz panel scanout).
- **Algorithmic latency added by the merged G3 Fusion DSP:** **`+0.065 µs` (1 extra sample lookahead @ 15.36 MSPS for `CVBS_CLICK_HYBRID`; `0 µs` for SmartColor, Auto NTSC Setup, Field IQM Steady Black, and 0-phase Gaussian PQ)** — **zero extra frames of delay**.
- **Software E2E pipeline measurement (36 full NTSC fields, 15.36 MSPS → 1440×1080 NV12, 16.68 ms budget):** Clean `13.00 → 13.60 ms/field` (single-threaded scalar C on x86_64; on Goggles 3 ARM64, decode & scale run on two parallel cores with 128-bit NEON!).

---

## Complete Module-by-Module Guide (How Every Module Works)

### 1. Remote Display — Wireless Android Cast (`G3 Fusion Cast` APK), Phone Cinema & PC Monitor (`pcdisplay` v0.8.1)
Turns DJI Goggles 3 into a sharp 1080p OLED display using the goggles' hardware **VC8000D** H.264/HEVC decoder and zero-copy `VIDEO0` scan-out over **5 GHz Wi-Fi (`TCP :4175` + `UDP :4176` auto-discovery + `HTTP :4178` DVR/Telemetry companion)** or **USB-C**:
- **Mode A — `G3 Fusion Cast` Android App (`com.g3fusion.pedritapps` · Wireless Miracast for YouTube / Browser + Bluetooth Earbuds!):**
  - Source code in [`android/g3-fusion-cast/`](android/g3-fusion-cast/) · Signed APK download on **[g3fusion.pedritapps.com/mods](https://g3fusion.pedritapps.com/mods/)** & GitHub Releases.
  - Mirrors your **full Android screen** (**YouTube, Chrome/Brave, VLC, Plex, Stremio, Kodi, games**) wirelessly over Goggles 3's **5 GHz Wi-Fi hotspot** (`Network` mod) via Android `MediaProjection` + hardware `MediaCodec` H.264 while your phone plays stereo audio to your **Bluetooth earbuds**.
  - Features: **0.7 s OLED splash**, 1-tap guided permissions opening the exact Android Settings screen, **3DoF "Vision Pro" floating cinema** (OpenGL ES 2.0 driven by G3's 100 Hz IMU `Pose`), **AMOLED Black Curtain** battery saver, **YouTube 3D SBS (`2560×720`)**, **5 s Beep-Flash Bluetooth lip-sync calibrator (`0–280 ms`)**, **double-nod Play/Pause**, plus an **FPV Field Companion tab** (live `screencast` spectator viewer + **1-tap microSD DVR download straight to Android Gallery**).
  - *Honest DRM note:* YouTube, browsers, VLC, Plex, Stremio & games mirror cleanly; strict Widevine L1 DRM apps (official Netflix/Prime apps) show a black screen under Android `MediaProjection`.
- **Mode B — WebUSB Phone Cinema Mode (Local Files in Browser, No APK Needed):**
  1. Pair Bluetooth earbuds to your **Android phone**, plug USB-C into Goggles 3, and open **[https://g3fusion.pedritapps.com](https://g3fusion.pedritapps.com)** in Chrome → **PC Display → Open Panel → `Cinema · Local Video`**.
  2. Pick any `.mp4`/`.mkv`/`.webm` in **2D Cinema (1920×1080)** or **3D SBS (2560×720 hardware dual-VOP 3D)** with theater zoom (`90%` / `78%`) and **Bluetooth lip-sync (`0–280 ms`)**.
- **Mode C — Desktop PC Monitor + 100 Hz Head Tracking:**
  - Connect a Windows/macOS/Linux PC over USB-C, switch to **`Desktop Screen Share (PC)`** (60 or 100 fps, optional 100 Hz IMU head tracking) — or run [`eyepiece-pc`](https://github.com/tinkerglass-org/eyepiece-pc) (`http://127.0.0.1:4174/`) for lowest-latency flight sims and `opentrack`.

### 2. Cinema Player — microSD (`cinema_player` v0.1.0 · BETA)
Standalone microSD H.264/HEVC movie player — no phone or PC needed:
1. Copy `.mp4` / `.mov` / `.m4v` files into `/Movies`, `/Cinema`, or `/DCIM/100MEDIA` on your microSD card.
2. Open **More → G3 Fusion → Mods → Cinema Player** (or launch from **G3 Boot Launcher**).
3. Select **2D Cinema** or **3D SBS (Hardware)** in Settings and press **OK** on any movie.
- **Controls:** `OK` = Pause/Resume · `LEFT`/`RIGHT` = Seek `±10 s` / `±30 s` (snaps cleanly to nearest IDR keyframe) · `UP` = Restart · `BACK` = Exit & restore DJI UI.
- **Audio note:** Video-only on Goggles 3 hardware (no speaker/BT audio); use **PC Display Phone Cinema** above when you want Bluetooth earbud audio.

### 3. G3 Boot Launcher (`cockpit_launcher` v0.1.0 · BETA)
Console-style cockpit home opening automatically on boot over DJI's UI (`Fullscreen` or `Overlay card`, skipped if O4 armed; press `BACK` or **Fly Digital** anytime):
- **7 Tabs:** `Launch` (O4/O3, Analog, PC Display, Cinema Player, Screen Cast, ELRS Backpack, Head Gestures, Wi-Fi), `Personalize` (live switcher for all 14 UI themes, shapes, 10 wallpapers, 9 sound packs, 5 boot chimes, 12 OSD fonts & Head Gestures), `Timer` (FPV Lap Timer), `Checks` (8-item Pre-Flight Checklist with live battery/SD), `5.8G Spectrum` (reads `scan-results.txt`), `Media` (microSD DVR browser), `System` (live Battery, CPU/RF temp, Fan RPM, RAM, Reload UI).

### 4. Analog FPV (`analog` v0.9.1 · STABLE — Goggles 3 & N3)
Single unified 5.8 GHz 4-antenna analog receiver fusing Tinkerglass + Raven DSP (see benchmark & latency above). Select **ANALOG** inside DJI's stock *Select Aircraft* menu; push joystick **UP** over live video for the Quick Bar.

### 5. Head Gestures (`head_gestures` v0.1.0 · BETA)
100 Hz IMU hands-free controls (`core.hub`): safe **Double gesture** default — double-turn left shows the translucent **Telemetry HUD** (battery, CPU/RF temp, fan, SD free, armed & flight timer); double-turn right toggles **1080p DVR recording**; also supports **Quick Mute**, **Real View** (disarmed only), and **Open Console** (disarmed only). Disable before using Avata 2 native Head Tracking.

### 6. UI Themes (`themes` v1.1.0 · G3 + N3)
Live palette & widget style engine (`TG_PALETTE_VERSION_STYLED`) with **14 curated OLED interfaces** (Fusion Emerald, Material You, Antigravity, macOS Sequoia, PlayStation PS5, VisionOS Glass, Steam Deck, Raven Crimson, Cyberpunk Neon, Tactical Amber, OLED Pure Black, Arctic Blue, Retro 95 beveled 3D, Tinkerglass) — switches instantly with zero restart.

### 7. Background (`background` v4.7.0 · G3 + N3)
**10 OLED-calibrated dark 1920×1080 home wallpapers** plus browser photo upload (converted client-side to strict DJI hardware-JPEG 4:4:4). Leaves stock DJI wallpapers untouched.

### 8. Sounds (`sounds` v1.4.0 · G3)
**9 piezo button sound packs**, **5 asynchronous startup melodies**, and live **10–200% buzzer volume** scaling — all previewable live on the goggles.

### 9. Screen Cast (`screencast` v0.5.0 · BETA)
Streams live goggles video (drone feed + OSD or clean camera) over USB-C or Wi-Fi to a PC or browser for spectators.

### 10. OSD Fonts (`osd_fonts` v0.4.0)
**12 HD MSP DisplayPort OSD font packs** for Betaflight, INAV, ArduPilot, and Kiss + goggles readout fonts + custom browser upload.

### 11. Aircraft List (`aircraft_list` v1.1.2)
Hide unused DJI aircraft models from the *Select Aircraft* menu so only the rigs you actually fly (and ANALOG) appear.

### 12. Network (`network` v0.3.0 · BETA)
Creates a 2.4/5 GHz Wi-Fi hotspot directly on the goggles or joins an existing Wi-Fi network for wireless Screen Cast, debugging, and wireless casting.

---

## Core Platform & Safety Upgrades

- **Never touches `/system`:** G3 Fusion installs strictly alongside DJI's firmware (`/vendor/tinkerglass` on G3; `/vendor/tg_*` on N3) and modifies zero stock system files.
- **Hardened `BACK` boot bypass (`tgd`):** Skipping mods during power-on requires **holding `BACK` for ≥ 1.0 s** or **pressing `BACK` twice within 1.5 s** — preventing accidental single bumps from skipping auto-start.
- **Automatic crash recovery & watchdog:** If any mod crashes or fails its health checks, `tgd` automatically falls back to the stock DJI UI and identifies the suspect mod in the web app.
- **Goggles N3 loopback TCP stream fallback + `tg_ui_key_or_fd`:** Extends the C SDK so stream-based mods can communicate cleanly on `zv300` without losing event-driven input latency.
- **One-click uninstall:** Restore your goggles to 100% stock anytime from the browser (optionally keeping your settings and custom wallpapers).

---

## Quick Start (Browser — Recommended)

1. Open **[https://g3fusion.pedritapps.com](https://g3fusion.pedritapps.com)** in **Chrome, Edge, or Brave** (desktop or Android) and choose your language (`EN` / `ES` / `DE` / `FR`).
2. Power on your **DJI Goggles 3** (`01.00.1600`) or **Goggles N3** (`01.00.0900`) and plug them in via a USB-C data cable.
   - *Windows (first time only):* Install the WinUSB driver for **BULK Interface (Interface 4)** (`2CA3:0020`) using [Zadig](https://zadig.akeo.ie).
   - *Linux (first time only):* Add a udev rule for vendor `2ca3` (shown directly in the Connect screen).
3. Click **Open Installer → Connect Goggles**, select the mods you want, and click:
   - **Just try it (RAM · until restart)** on G3 to test everything non-destructively in RAM first, or
   - **Install** for a persistent installation (you can toggle **Start at power-on** independently afterward).
4. On the goggles, navigate to **More → G3 Fusion** to switch themes, wallpapers, boot chimes, analog receivers, and mod settings live.

---

## Building & Testing from Source

### Prerequisites
- **Node.js 24+** and **pnpm 12** (`npx pnpm@12.23.0`)
- **Android NDK r25+** (`ANDROID_NDK_HOME` set to your NDK root)
- **Host C compiler** (`cc` / `gcc` / `clang`) for host unit tests

### Helper Script (`build-and-try-g3.sh`)

```bash
# Run TypeScript typecheck + host C/TS test suites (tgd, sdk, analog, background, themes, sounds)
./build-and-try-g3.sh test

# Build complete Goggles 3 (zv902) bundle with all 15 mods + embedded web panels
./build-and-try-g3.sh build-g3

# Build Goggles N3 (zv300) bundle (Core + Background + UI Themes)
./build-and-try-g3.sh build-n3

# Build the static multilingual Web Installer into host/web/build/
./build-and-try-g3.sh build-web

# Try Analog Fusion Pro non-destructively in RAM on connected DJI Goggles 3
./build-and-try-g3.sh adb
./build-and-try-g3.sh push

# Or try Raven QuadFusion non-destructively in RAM
./build-and-try-g3.sh push-raven
```

### Self-Hosting the Web Installer (Docker)

A ready-to-run Nginx static container configuration is provided in [`deploy/`](deploy/):

```bash
./build-and-try-g3.sh build-web
cd deploy && docker compose up -d
```

Note: WebUSB requires **HTTPS** (or `http://localhost`). Place the container behind a TLS reverse proxy such as Caddy, Cloudflare Tunnel, or Nginx.

---

## Verification Status

| Component | Verification |
| :--- | :--- |
| TypeScript & SvelteKit (`pnpm typecheck`, `vite build`, service worker) | Verified passing (0 errors) |
| Host C & TS unit suites (`tgd`, `sdk`, `analog`, `background`, `themes`, `sounds`, `head_gestures`, `web`) | Verified passing on x86_64 host (including strict DJI baseline 4:4:4 JPEG decoder, OLED luma contrast, WCAG theme contrast, piezo physics, 100 Hz IMU gesture DSP/anti-false-positive suite, and analog combiner tests) |
| Cross-compilation (`aarch64-linux-android28` + `armv7em` Cortex-M7 hooks) | Verified clean builds for both `zv902` (G3) and `zv300` (N3) |
| Live RF / OLED flight validation on physical hardware | Recommended to verify first via **Try in RAM** (`push` / *Just try it*) before enabling **Start at power-on** |

---

## Credits & License

G3 Fusion is free software licensed under the **GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`)** — see [`LICENSE`](LICENSE), [`NOTICE`](NOTICE), and [`THIRD-PARTY-NOTICES`](THIRD-PARTY-NOTICES).

This project stands on the shoulders of extraordinary open-source work:
- [**Tinkerglass**](https://github.com/tinkerglass-org/tinkerglass) (AGPL-3.0-or-later) — core runtime (`tgd`, `loader`, `tg-usbd`, `core.*`), WebUSB/WebADB installer, PC Display, Screen Cast, OSD Fonts, Sounds, Background, Aircraft List, Network, and Analog FPV.
- [**Raven**](https://github.com/raven-analog/raven) by Twotoz & C5VRX contributors (AGPL-3.0-or-later) — QuadFusion 4-antenna 5.8 GHz analog receiver, Sparrow2 RF/CP hooks, SmartColor, and Tinkerglass mod packaging.
- [**toolya**](https://toolya.dev) and [**natartos**](https://github.com/grom-labs/natartos) by grom-labs (AGPL-3.0) — foundational Goggles 3 research and hooks.
- **OpenDJI** and the wider FPV modding community.

> **Disclaimer:** Not affiliated with, authorized, or endorsed by DJI. DJI, Goggles 3, and Goggles N3 are trademarks of SZ DJI Technology Co., Ltd. Enabling ADB and running third-party software on your own hardware is done strictly at your own risk and comes without warranty.
