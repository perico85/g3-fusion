# G3 Boot Launcher (`cockpit_launcher`)

Console-style boot launcher and all-in-one FPV cockpit dashboard for **DJI Goggles 3 (`zv902`, fw `01.00.1600`)**.

## How It Works Safely

- DJI's underlying firmware (`dji_glasses`, thermal fan control, battery telemetry, OLED protection, and O4 radio) stays completely intact and untouched.
- When `open_on_boot` is enabled, `cockpit_launcher` opens once automatically right after `dji_glasses` draws its first frames (skipped automatically if an O4 aircraft reports motors armed).
- Select **Fly Digital (O4 / O3)** or press **`BACK`** at any time to close the launcher in `< 100 ms` and drop straight into DJI's normal flight view.

## Sections Included

1. **Launch** — Quick console tiles for **Fly Digital (O4 / O3)**, **Analog FPV / Raven QuadFusion**, **PC Display (1080p OLED)**, **Screen Cast**, **ELRS Backpack (Boxer / Nomad)**, **Head Gestures**, **Wi-Fi Network**, and **Tinkerglass Settings** (auto-detected based on installed mods).
2. **Personalize (Live on the Goggles)** — Change all **14 UI Themes** (the launcher re-skins live in real time!), **4 Widget Shapes**, **10 OLED Wallpapers**, **9 Sound Packs + 5 Boot Chimes + Volume**, **12 HD Betaflight/INAV OSD Fonts + Icons + Goggles Readout Font**, and **Head Gestures** directly from the goggles without touching a computer.
3. **Lap Timer** — Interactive FPV stopwatch with split lap history, fastest lap badge, delta vs best, and session average.
4. **Checklist** — Pre-flight FPV checklist combining automatic hardware checks (goggles battery ≥ 30 %, microSD free ≥ 2 GB) with 6 pilot checks.
5. **5.8 GHz Spectrum** — Visual RF signal strength meters parsed from `Analog FPV`'s real `scan-results.txt` (with one-click launch to Analog band scan + Raceband frequency reference).
6. **Media** — MicroSD DVR recording browser (`/mnt/media_rw/sdcard0/DCIM`) listing recent `DJI_*.MOV` / `*.MP4` files with sizes and timestamps.
7. **System** — Live battery %, pack temp, SoC CPU & RF temperature, cooling fan RPM/%, RAM, uptime, and quick Reload UI action.

## Bench Testing Recommendation

Marked `beta`. Test first via **Try in RAM** on DJI Goggles 3 (`01.00.1600`) before enabling persistent auto-start.
