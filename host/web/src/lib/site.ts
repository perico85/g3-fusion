// Build-time site metadata for G3 Fusion.
import type { Source } from "#core/bundle.ts";

export const VERSION: string = import.meta.env.VITE_TG_VERSION;
export const SOURCE: Source = import.meta.env.VITE_TG_SOURCE === "preview" ? "preview" : "official";
export const IS_DEV = SOURCE === "preview" && import.meta.env.VITE_TG_DEV === "1";
export const PREVIEW_PR: string | undefined = import.meta.env.VITE_TG_PR || undefined;
export const PREVIEW_TITLE: string | undefined = import.meta.env.VITE_TG_PR_TITLE?.trim() || undefined;
export const SOURCE_URL: string | undefined = import.meta.env.VITE_TG_REPO || undefined;
export const PREVIEW_URL: string | undefined = PREVIEW_PR && SOURCE_URL ? `${SOURCE_URL}/pull/${PREVIEW_PR}` : undefined;

export const BUNDLES: Record<string, { path: string; sha256: string }> = JSON.parse(import.meta.env.VITE_TG_BUNDLES || "{}");
export const HAS_RAVEN_ZIP = import.meta.env.VITE_G3F_HAS_RAVEN_ZIP === "1";
export const HAS_CAST_APK = import.meta.env.VITE_G3F_HAS_CAST_APK === "1";
export const HAS_DESKTOP_WIN = import.meta.env.VITE_G3F_HAS_DESKTOP_WIN === "1";
export const HAS_DESKTOP_LINUX = import.meta.env.VITE_G3F_HAS_DESKTOP_LINUX === "1";

export const SITE_URL = "https://g3fusion.pedritapps.com";
export const CASA_URL = "https://g3fusion.casa.pedritapps.com";
export const REPO_URL = "https://github.com/perico85/g3-fusion";
export const UPSTREAM_TG_URL = "https://github.com/tinkerglass-org/tinkerglass";
export const UPSTREAM_RAVEN_URL = "https://github.com/raven-analog/raven";
