<script lang="ts">
  // Live UI Themes panel: visual swatch cards for each goggles theme + widget shape selector.
  import { onDestroy } from "svelte";
  import type { PanelClient } from "#tg/panel";

  type Swatch = { name: string; bg: string; card: string; accent: string; accent2: string; text: string; bevel?: boolean };
  const SWATCHES: Swatch[] = [
    { name: "Fusion Emerald",  bg: "#04090a", card: "#0a1518", accent: "#2be6b3", accent2: "#38bdf8", text: "#eaf6f4" },
    { name: "Material You",    bg: "#111318", card: "#1b1f27", accent: "#a8c7fa", accent2: "#d0bcff", text: "#e8ecf4" },
    { name: "Antigravity",     bg: "#060913", card: "#0e1426", accent: "#66b2ff", accent2: "#a78bfa", text: "#f0f5ff" },
    { name: "macOS Sequoia",   bg: "#141518", card: "#1f2127", accent: "#409cff", accent2: "#64d2ff", text: "#f5f5f7" },
    { name: "PlayStation PS5", bg: "#050a1c", card: "#0c1736", accent: "#4ca6ff", accent2: "#80d0ff", text: "#f2f6ff" },
    { name: "VisionOS Glass",  bg: "#101216", card: "#1b1e25", accent: "#eef3ff", accent2: "#b8c7e0", text: "#f6f8fc" },
    { name: "Steam Deck",      bg: "#0d1219", card: "#17202c", accent: "#4db8ff", accent2: "#2ce0c8", text: "#edf4fc" },
    { name: "Raven Crimson",   bg: "#090507", card: "#140b0e", accent: "#ff4d5a", accent2: "#ff8a3d", text: "#f7ecee" },
    { name: "Cyberpunk Neon",  bg: "#070512", card: "#110c24", accent: "#22f3ff", accent2: "#ff3ea5", text: "#f3ecff" },
    { name: "Tactical Amber",  bg: "#090703", card: "#141008", accent: "#ffb020", accent2: "#ff7b00", text: "#f9f1df" },
    { name: "OLED Pure Black", bg: "#000000", card: "#06080a", accent: "#60c5ff", accent2: "#38f2c2", text: "#f2f7fa" },
    { name: "Arctic Blue",     bg: "#040914", card: "#0a1526", accent: "#52b2ff", accent2: "#7dd3fc", text: "#eef6ff" },
    { name: "Retro 95",        bg: "#141c24", card: "#1f2a35", accent: "#5cd4ff", accent2: "#1c668c", text: "#f0f4f8", bevel: true },
    { name: "Tinkerglass",     bg: "#050a0b", card: "#0b1315", accent: "#5fd4c4", accent2: "#5ab4f0", text: "#e8f1f1" },
  ];

  let { client }: { client: PanelClient } = $props();
  const manifest = client.manifest;
  const shapes = $derived(manifest.config?.shape?.options ?? ["Theme default", "Rounded", "Sharp", "Retro bevel"]);

  let theme = $state<string>(String(manifest.config?.theme?.default ?? "Fusion Emerald"));
  let shape = $state<string>(String(manifest.config?.shape?.default ?? "Theme default"));
  let busy = $state(false);
  let error = $state("");

  let alive = true;
  async function refresh() {
    try {
      const cfg = await client.getConfig();
      if (!alive || busy) return;
      if (cfg.theme) theme = cfg.theme;
      if (cfg.shape) shape = cfg.shape;
    } catch (e) {
      if (alive) error = e instanceof Error ? e.message : String(e);
    }
  }
  void refresh();
  const timer = setInterval(() => void refresh(), 5000);
  onDestroy(() => { alive = false; clearInterval(timer); });

  async function set(patch: Record<string, string>) {
    busy = true;
    error = "";
    try {
      await client.setConfig(patch);
      if (patch.theme) theme = patch.theme;
      if (patch.shape) shape = patch.shape;
    } catch (e) {
      error = e instanceof Error ? e.message : String(e);
    } finally {
      busy = false;
    }
  }
</script>

<div class="stack tight">
  <div class="swatches" role="radiogroup" aria-label="Color theme">
    {#each SWATCHES as s (s.name)}
      <button
        type="button"
        class="swatch"
        class:on={theme === s.name}
        role="radio"
        aria-checked={theme === s.name}
        disabled={busy}
        onclick={() => set({ theme: s.name })}
      >
        <span class="preview" class:bevel={s.bevel} style="background:{s.bg}">
          <span class="rail" style="background:{s.card}; border-color:{s.accent}44">
            <span class="bar" style="background:linear-gradient(90deg,{s.accent},{s.accent2})"></span>
            <span class="line" style="background:{s.text}bb"></span>
            <span class="line short" style="background:{s.text}55"></span>
          </span>
        </span>
        <span class="small label">{s.name}</span>
      </button>
    {/each}
  </div>

  <div class="shapes" role="radiogroup" aria-label="Widget shape">
    <span class="small muted">Widget shape:</span>
    {#each shapes as opt (opt)}
      <button
        type="button"
        class="pill-btn"
        class:on={shape === opt}
        role="radio"
        aria-checked={shape === opt}
        disabled={busy}
        onclick={() => set({ shape: opt })}
      >{opt}</button>
    {/each}
  </div>

  <p class="small muted">Applies live on the goggles' mod console and menus. Also selectable on the goggles: More → tinkerglass → Mods → UI Themes.</p>
  {#if error}<p class="small" role="alert">{error}</p>{/if}
</div>

<style>
  .tight { gap: 10px; }
  .swatches { display: grid; grid-template-columns: repeat(auto-fill, minmax(116px, 1fr)); gap: 8px; }
  .swatch { display: grid; gap: 5px; padding: 5px; text-align: center; background: var(--surface-2); border: 2px solid transparent; border-radius: 10px; min-height: 0; }
  .swatch.on { border-color: var(--accent); }
  .preview { display: block; padding: 6px; border-radius: 6px; aspect-ratio: 16 / 9; }
  .preview.bevel { border-radius: 0; box-shadow: inset 1px 1px 0 #ffffff44, inset -1px -1px 0 #00000099; }
  .rail { display: grid; gap: 4px; padding: 6px; height: 100%; border-radius: 4px; border: 1px solid transparent; align-content: center; }
  .preview.bevel .rail { border-radius: 0; }
  .bar { height: 6px; width: 65%; border-radius: 3px; }
  .line { height: 4px; width: 85%; border-radius: 2px; }
  .line.short { width: 55%; }
  .label { font-weight: 560; line-height: 1.2; }
  .shapes { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; }
  .pill-btn { padding: 6px 11px; min-height: 32px; font-size: 13px; border-radius: 999px; }
  .pill-btn.on { background: var(--accent); color: var(--accent-ink); border-color: var(--accent); }
</style>
