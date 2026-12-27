// Installable app: the web app manifest and its icons (G3 Fusion).
import { encodePng } from "#core/png.ts";

/** Tokens from app.css (:root, light scheme) and its dark scheme; pwa.test.ts keeps them equal. */
export const COLORS = {
  bg: "#f4f3ef",
  accent: "#c9460d",
  accentInk: "#ffffff",
  warn: "#8f5600",
  warnSoft: "#fbf0db",
} as const;
export const DARK = { bg: "#0a0c10", warnSoft: "#2e230d" } as const;

export const ICONS = [
  { file: "icon-192.png", size: 192, purpose: "any" },
  { file: "icon-512.png", size: 512, purpose: "any" },
  { file: "maskable-512.png", size: 512, purpose: "maskable" },
] as const;
export type Icon = (typeof ICONS)[number];

export interface SiteKind {
  preview: boolean;
  pr?: string;
  dev?: boolean;
}

export interface WebManifest {
  name: string;
  short_name: string;
  description: string;
  start_url: string;
  scope: string;
  display: "standalone";
  background_color: string;
  theme_color: string;
  icons: { src: string; sizes: string; type: "image/png"; purpose: Icon["purpose"] }[];
}

export function webManifest(site: SiteKind): WebManifest {
  const pr = site.pr ? ` #${site.pr}` : "";
  return {
    name: site.preview ? site.dev ? "G3 Fusion development (unstable)" : `G3 Fusion preview${pr}` : "G3 Fusion",
    short_name: site.preview ? site.dev ? "G3F dev" : `G3F #${site.pr ?? "pr"}` : "G3 Fusion",
    description: "FPV mod suite & WebUSB installer for DJI Goggles 3 & N3.",
    start_url: "app/",
    scope: "./",
    display: "standalone",
    background_color: DARK.bg,
    theme_color: site.preview ? COLORS.warnSoft : COLORS.bg,
    icons: ICONS.map((i) => ({ src: `icons/${i.file}`, sizes: `${i.size}x${i.size}`, type: "image/png", purpose: i.purpose })),
  };
}

const rgb = (hex: string) => [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16));
const cover = (sd: number) => Math.min(1, Math.max(0, 0.5 - sd));

/** Visor geometry units for the G3 Fusion mark (kept within safe circle for maskable icons). */
export const MARK = { lens: 66, ring: 104, half: 20, dot: 38, back: 0.45, edge: 190 } as const;

export function iconRgba(size: number, purpose: Icon["purpose"], preview = false): Uint8Array {
  const [fr, fg, fb] = rgb(preview ? COLORS.warn : COLORS.accent);
  const [mr, mg, mb] = rgb(COLORS.accentInk);
  const k = markScale(size, purpose);
  const lens = MARK.lens * k, ring = MARK.ring * k, half = MARK.half * k, dot = MARK.dot * k;
  const c = size / 2, corner = 0.19 * size, inner = c - corner;
  const out = new Uint8Array(size * size * 4);
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const px = x + 0.5 - c, py = y + 0.5 - c;
      const qx = Math.abs(px) - inner, qy = Math.abs(py) - inner;
      const square = purpose === "maskable" ? 1
        : cover(Math.hypot(Math.max(qx, 0), Math.max(qy, 0)) + Math.min(Math.max(qx, qy), 0) - corner);
      const df = Math.hypot(px + lens, py), db = Math.hypot(px - lens, py);
      const front = Math.max(cover(Math.abs(df - ring) - half), cover(df - dot));
      const mark = front + (1 - front) * MARK.back * cover(Math.abs(db - ring) - half);
      const o = (y * size + x) * 4;
      out[o] = Math.round(fr + (mr - fr) * mark);
      out[o + 1] = Math.round(fg + (mg - fg) * mark);
      out[o + 2] = Math.round(fb + (mb - fb) * mark);
      out[o + 3] = Math.round(255 * square);
    }
  }
  return out;
}

export const markScale = (size: number, purpose: Icon["purpose"]) => ((purpose === "maskable" ? 0.33 : 0.36) * size) / MARK.edge;

export const iconPng = (icon: Icon, preview = false) => encodePng(icon.size, icon.size, iconRgba(icon.size, icon.purpose, preview));
