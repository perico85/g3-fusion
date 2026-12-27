# Cinema Player (`cinema_player`) — MicroSD H.264 / HEVC Movie Player

Standalone movie player for **DJI Goggles 3** (`zv902`, firmware `01.00.1600`) that decodes `.mp4`, `.mov`, and `.m4v` files directly from your microSD card using the goggles' **Verisilicon VC8000D** hardware decoder with zero-copy `VIDEO0` scan-out.

## How to Use

1. Copy H.264 (`avc1`) or HEVC (`hvc1` / `hev1`) movies into `/Movies`, `/Cinema`, or `/DCIM/100MEDIA` on your microSD card.
   - **2D movies:** up to `1920×1080` (center-aligned on the OLED panel).
   - **3D Side-by-Side movies:** `2560×720` SBS (switch **Display Mode → 3D SBS (Hardware)** inside Cinema Settings to activate dual-VOP 3D OLED timing).
2. On the goggles, open **More → G3 Fusion → Mods → Cinema Player** (or launch from **G3 Boot Launcher**).
3. Select a movie and press **OK**.

## Controls During Playback

| Button | Action |
| :--- | :--- |
| **OK** | Pause / Resume |
| **LEFT / RIGHT** | Seek backward / forward (`10 s` or `30 s`, snapping cleanly to the nearest IDR keyframe) |
| **UP** | Restart movie from `0:00` |
| **BACK** | Stop playback, restore DJI GUI, and return to the Movie Browser |

## Important Audio Note (DJI Goggles 3 Hardware)

DJI Goggles 3 have **no built-in speakers** and **do not support Bluetooth audio headphones** (their Bluetooth 5.0 chip is only used by DJI Fly / Motion Controllers). Therefore, `cinema_player` outputs **video only**.

> **Want to watch movies WITH your Bluetooth earbuds?**
> Use **PC Display → Cinema · Local Video (Phone & PC)** at `https://g3fusion.pedritapps.com`: plug your Android phone into Goggles 3 over USB-C, pair your Bluetooth earbuds to your **phone**, pick any movie on your phone, and stream 1080p 2D or hardware 3D SBS video to the goggles while your phone plays synchronized stereo audio straight to your earbuds!
