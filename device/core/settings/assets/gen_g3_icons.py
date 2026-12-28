#!/usr/bin/env python3
"""Generate G3 Fusion 104x104 NC01 RGBA menu icons for DJI Goggles 3 & N3.

Replaces upstream Tinkerglass ring icons with custom G3 Fusion branding:
  - device/core/settings/assets/settings-icon.rgba  (G3 Fusion Settings / More menu)
  - mods/pcdisplay/assets/icon.rgba                 (Remote Display: USB + Wi-Fi 5 GHz)
  - mods/screencast/assets/icon.rgba                (Screen Cast: Live FPV Broadcast)

Format: 12-byte header ("NC01" + uint32 LE width + uint32 LE height) + W*H*4 RGBA bytes.
"""
import math
import pathlib
import struct
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[4]
SIZE = 104
SS = 4  # 4x supersampling for razor-sharp antialiasing on OLED
S = SIZE * SS

CYAN = (75, 227, 210)
TEAL_DEEP = (10, 26, 32)
AMBER = (245, 184, 85)
WHITE = (242, 250, 252)
SLATE = (34, 62, 70)


def lerp_rgb(c1, c2, t):
    t = max(0.0, min(1.0, t))
    return tuple(int(round(a + (b - a) * t)) for a, b in zip(c1, c2))


def write_nc01(img_hi: Image.Image, out_path: pathlib.Path, preview_path: pathlib.Path | None = None):
    img = img_hi.resize((SIZE, SIZE), Image.Resampling.LANCZOS).convert("RGBA")
    if preview_path is not None:
        img.save(preview_path)
    raw = img.tobytes("raw", "RGBA")
    out_path.write_bytes(b"NC01" + struct.pack("<II", SIZE, SIZE) + raw)
    print(f"wrote {out_path.relative_to(ROOT)} ({12 + len(raw)} bytes)")


def load_bold_font(px_size: int):
    for cand in [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf",
    ]:
        if pathlib.Path(cand).exists():
            return ImageFont.truetype(cand, px_size)
    return ImageFont.load_default()


def gen_g3_fusion_badge() -> Image.Image:
    """G3 Fusion emblem: obsidian squircle, cyan-to-amber neon bezel, visor bar & G3 monogram."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    px = img.load()
    margin = 20
    radius = 96
    ring_w = 22

    # Draw smooth gradient-bordered squircle via signed distance field
    half = S / 2.0
    box = half - margin - radius
    for y in range(S):
        for x in range(S):
            dx = abs(x + 0.5 - half) - box
            dy = abs(y + 0.5 - half) - box
            qx, qy = max(dx, 0.0), max(dy, 0.0)
            sd = math.hypot(qx, qy) + min(max(dx, dy), 0.0) - radius
            if sd <= 1.5:
                alpha = int(max(0.0, min(1.0, 1.0 - sd / 1.5)) * 255)
                if sd >= -ring_w:
                    # Diagonal electric cyan -> warm amber gradient around the outer bezel
                    t = ((x / S) * 0.65 + (y / S) * 0.35)
                    col = lerp_rgb(CYAN, AMBER, t)
                    px[x, y] = (*col, alpha)
                else:
                    # Subtle radial sheen inside obsidian core
                    dist = math.hypot((x - half) / half, (y - half * 0.8) / half)
                    core = lerp_rgb((18, 44, 52), (7, 15, 19), min(1.0, dist * 0.95))
                    px[x, y] = (*core, alpha)

    d = ImageDraw.Draw(img)

    # Subtle stylized goggles horizon bar at top inside the badge
    d.rounded_rectangle([84, 78, S - 84, 108], radius=15, fill=(*CYAN, 58))
    d.rounded_rectangle([118, 86, S - 118, 100], radius=7, fill=(*CYAN, 220))

    # Crisp bold "G3" monogram centered in the emblem
    font = load_bold_font(174)
    text = "G3"
    bbox = d.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    tx = (S - tw) / 2 - bbox[0]
    ty = (S - th) / 2 - bbox[1] + 22
    # Subtle drop shadow
    d.text((tx, ty + 6), text, font=font, fill=(0, 0, 0, 160))
    # Main crisp white-cyan letters
    d.text((tx, ty), text, font=font, fill=(*WHITE, 255))

    # Warm amber accent bar underneath "G3"
    bar_w = 136
    bar_x0 = (S - bar_w) // 2
    d.rounded_rectangle([bar_x0, S - 92, bar_x0 + bar_w, S - 76], radius=8, fill=(*AMBER, 245))
    return img


def gen_remote_display_icon() -> Image.Image:
    """Remote Display icon: sleek wide screen + 5 GHz Wi-Fi wave arcs + cast play glyph."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # Outer screen bezel (cyan gradient simulated via clean layered stroke + dark OLED screen)
    d.rounded_rectangle([32, 92, 344, 304], radius=34, fill=(*TEAL_DEEP, 245), outline=(*CYAN, 255), width=20)
    # Stand neck & sleek base
    d.rounded_rectangle([160, 302, 216, 352], radius=8, fill=(*CYAN, 235))
    d.rounded_rectangle([108, 344, 268, 372], radius=14, fill=(*CYAN, 255))

    # Crisp cast / play triangle inside screen
    tri = [(150, 150), (150, 246), (238, 198)]
    d.polygon(tri, fill=(*WHITE, 250))

    # Amber Wi-Fi 5 GHz arcs emerging cleanly from top-right corner with breathing margin
    cx, cy = 310, 128
    for r in (36, 64, 92):
        bbox = [cx - r, cy - r, cx + r, cy + r]
        d.arc(bbox, start=210, end=330, fill=(*AMBER, 255), width=15)
    d.ellipse([cx - 14, cy - 14, cx + 14, cy + 14], fill=(*AMBER, 255))
    return img


def gen_screencast_icon() -> Image.Image:
    """Screen Cast icon: live FPV goggles broadcast screen with pulsing amber signal waves."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # Broadcast frame
    d.rounded_rectangle([36, 84, 380, 312], radius=36, fill=(*TEAL_DEEP, 245), outline=(*CYAN, 255), width=20)
    # Bottom broadcast stand
    d.rounded_rectangle([126, 332, 290, 360], radius=14, fill=(*SLATE, 255), outline=(*CYAN, 200), width=6)

    # Live FPV eye / lens aperture + signal arcs inside
    cx, cy = 170, 198
    d.ellipse([cx - 56, cy - 56, cx + 56, cy + 56], outline=(*WHITE, 245), width=14)
    d.ellipse([cx - 22, cy - 22, cx + 22, cy + 22], fill=(*AMBER, 255))

    # Outward wireless stream waves on right half of the frame
    for r in (42, 74):
        d.arc([cx - r + 42, cy - r, cx + r + 42, cy + r], start=-48, end=48, fill=(*CYAN, 255), width=14)
    return img


def main():
    write_nc01(
        gen_g3_fusion_badge(),
        ROOT / "device/core/settings/assets/settings-icon.rgba",
        pathlib.Path("/tmp/new_settings_icon.png"),
    )
    write_nc01(
        gen_remote_display_icon(),
        ROOT / "mods/pcdisplay/assets/icon.rgba",
        pathlib.Path("/tmp/new_pcdisplay_icon.png"),
    )
    write_nc01(
        gen_screencast_icon(),
        ROOT / "mods/screencast/assets/icon.rgba",
        pathlib.Path("/tmp/new_screencast_icon.png"),
    )


if __name__ == "__main__":
    main()
