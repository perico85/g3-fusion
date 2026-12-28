export type Lang = "es" | "en";

export interface DiscoveredGoggles {
  name: string;
  ip: string;
  stream_port: number;
  http_port: number;
  host_port: string;
  source: string;
}

export interface GogglesTelemetry {
  model?: string;
  suite?: string;
  stream_port?: number;
  http_port?: number;
  battery?: number;
  cpu_c?: number;
  sd_free_mb?: number;
  sd_total_mb?: number;
}

export interface DvrClip {
  id: number;
  name: string;
  size: number;
  mtime: number;
}

export interface QuickPreset {
  id: string;
  labelEs: string;
  labelEn: string;
  descEs: string;
  descEn: string;
  badge: string;
  settings: Record<string, unknown>;
}

export const G3_PRESETS: QuickPreset[] = [
  {
    id: "fpv_sim",
    labelEs: "Simulador FPV 100 Hz",
    labelEn: "FPV Sim 100 Hz",
    descEs: "100 fps + Head Tracking a OpenTrack (Velocidrone, Liftoff, DCS)",
    descEn: "100 fps + 100 Hz Head Tracking to OpenTrack (Velocidrone, Liftoff, DCS)",
    badge: "100 Hz · IMU",
    settings: { fps: 100, bitrate: "25M", stereo: false, head_tracking: true, opentrack: "127.0.0.1:4242", no_letterbox: false },
  },
  {
    id: "cinema_2d",
    labelEs: "Cine 2D 1080p",
    labelEn: "2D Cinema 1080p",
    descEs: "60 fps · 25 Mbps · Ideal para YouTube, Netflix y películas",
    descEn: "60 fps · 25 Mbps · Crisp cinema mode for YouTube, movies & web",
    badge: "1080p · 60",
    settings: { fps: 60, bitrate: "25M", stereo: false, head_tracking: false, no_letterbox: false },
  },
  {
    id: "cinema_3d",
    labelEs: "Cine 3D SBS Dual OLED",
    labelEn: "3D SBS Dual OLED",
    descEs: "Estéreo 3D Side-by-Side nativo (2560×720, un ojo por OLED)",
    descEn: "Native hardware Stereo 3D Side-by-Side (2560×720 dual OLED)",
    badge: "3D SBS",
    settings: { fps: 60, bitrate: "30M", stereo: true, head_tracking: false, no_letterbox: false },
  },
  {
    id: "desktop",
    labelEs: "Monitor PC / Escritorio",
    labelEn: "PC Monitor / Desk",
    descEs: "60 fps · 20 Mbps · Texto nítido y baja carga de GPU",
    descEn: "60 fps · 20 Mbps · Sharp desktop reading & low GPU load",
    badge: "60 Hz",
    settings: { fps: 60, bitrate: "20M", stereo: false, head_tracking: false, no_letterbox: false },
  },
  {
    id: "wifi_smooth",
    labelEs: "Wi-Fi 5 GHz Fluido",
    labelEn: "Smooth 5 GHz Wi-Fi",
    descEs: "60 fps · 16 Mbps · Auto-reconectar sin cables",
    descEn: "60 fps · 16 Mbps · Cable-free auto-reconnect profile",
    badge: "Wi-Fi 5G",
    settings: { fps: 60, bitrate: "16M", stereo: false, reconnect: true, no_letterbox: false },
  },
];

const LANG_KEY = "g3f.desktop.lang";

export function detectLang(storage?: Storage): Lang {
  try {
    const saved = storage?.getItem(LANG_KEY);
    if (saved === "es" || saved === "en") return saved;
  } catch { /* ignore */ }
  if (typeof navigator !== "undefined" && navigator.language?.toLowerCase().startsWith("es")) {
    return "es";
  }
  return "en";
}

export function saveLang(lang: Lang, storage?: Storage): void {
  try {
    storage?.setItem(LANG_KEY, lang);
  } catch { /* ignore */ }
}

export async function getSessionToken(fetcher: typeof fetch = fetch): Promise<string> {
  const res = await fetcher("/api/session", { cache: "no-store" });
  if (!res.ok) throw new Error(`Session request failed (${res.status})`);
  const data = (await res.json()) as { token?: string };
  if (!data.token) throw new Error("Missing session token");
  return data.token;
}

export async function discoverWirelessGoggles(fetcher: typeof fetch = fetch): Promise<DiscoveredGoggles[]> {
  const token = await getSessionToken(fetcher);
  const res = await fetcher("/api/g3/discover", {
    cache: "no-store",
    headers: { "x-eyepiece-token": token },
  });
  const body = (await res.json().catch(() => ({}))) as { devices?: DiscoveredGoggles[]; error?: string };
  if (!res.ok || body.error) throw new Error(body.error ?? `Discovery failed (${res.status})`);
  return body.devices ?? [];
}

export async function fetchGogglesInfo(
  host: string,
  port = 4178,
  fetcher: typeof fetch = fetch,
): Promise<GogglesTelemetry> {
  const token = await getSessionToken(fetcher);
  const qs = new URLSearchParams({ host: host.trim(), port: String(port) });
  const res = await fetcher(`/api/g3/info?${qs.toString()}`, {
    cache: "no-store",
    headers: { "x-eyepiece-token": token },
  });
  const body = (await res.json().catch(() => ({}))) as GogglesTelemetry & { error?: string };
  if (!res.ok || body.error) throw new Error(body.error ?? `Info request failed (${res.status})`);
  return body;
}

export async function fetchGogglesDvr(
  host: string,
  port = 4178,
  fetcher: typeof fetch = fetch,
): Promise<DvrClip[]> {
  const token = await getSessionToken(fetcher);
  const qs = new URLSearchParams({ host: host.trim(), port: String(port) });
  const res = await fetcher(`/api/g3/dvr?${qs.toString()}`, {
    cache: "no-store",
    headers: { "x-eyepiece-token": token },
  });
  const body = (await res.json().catch(() => ({}))) as { clips?: DvrClip[]; error?: string };
  if (!res.ok || body.error) throw new Error(body.error ?? `DVR list request failed (${res.status})`);
  return body.clips ?? [];
}

export async function buildDvrDownloadUrl(
  host: string,
  clipId: number,
  port = 4178,
  fetcher: typeof fetch = fetch,
): Promise<string> {
  const token = await getSessionToken(fetcher);
  const qs = new URLSearchParams({
    host: host.trim(),
    port: String(port),
    id: String(clipId),
  });
  const res = await fetcher(`/api/g3/dvr/ticket?${qs.toString()}`, {
    cache: "no-store",
    headers: { "x-eyepiece-token": token },
  });
  const body = (await res.json().catch(() => ({}))) as { ticket?: string; url?: string; error?: string };
  if (!res.ok || body.error || !body.ticket) {
    throw new Error(body.error ?? `Download ticket failed (${res.status})`);
  }
  return body.url ?? `/api/g3/dvr/download?ticket=${encodeURIComponent(body.ticket)}`;
}

export function extractHostIp(hostValue: unknown): string {
  if (typeof hostValue !== "string" || !hostValue.trim()) return "192.168.4.1";
  const raw = hostValue.trim();
  const colon = raw.indexOf(":");
  return colon > 0 ? raw.slice(0, colon) : raw;
}

export function formatBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes < 0) return "—";
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  if (bytes < 1024 * 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
  return `${(bytes / (1024 * 1024 * 1024)).toFixed(2)} GB`;
}

export function formatClipTime(mtimeSec: number): string {
  if (!Number.isFinite(mtimeSec) || mtimeSec <= 0) return "—";
  try {
    return new Date(mtimeSec * 1000).toLocaleString();
  } catch {
    return "—";
  }
}

export function presetMatches(preset: QuickPreset, values: Record<string, unknown>): boolean {
  for (const [k, v] of Object.entries(preset.settings)) {
    if (k === "opentrack") continue;
    if (values[k] !== v) return false;
  }
  return true;
}
