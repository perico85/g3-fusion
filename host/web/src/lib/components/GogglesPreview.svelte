<script lang="ts">
  // Interactive live Goggles 3 / N3 OLED cockpit simulator:
  // Preview all 10 real shipped wallpapers, all 8 live OLED UI themes (including Retro 95 bevels),
  // and listen to the exact piezo Hz/ms startup chimes via Web Audio API right in the browser.
  import { asset } from "$app/paths";
  import { t } from "#web/i18n.svelte.ts";
  import Icon from "./Icon.svelte";

  const assetUrl = (p: string) => (asset as (x: string) => string)(p);

  const WALLPAPERS = [
    { name: "Fusion", slug: "fusion" },
    { name: "Cockpit", slug: "cockpit" },
    { name: "Carbon", slug: "carbon" },
    { name: "Cyber", slug: "cyber" },
    { name: "Crimson", slug: "crimson" },
    { name: "Stealth", slug: "stealth" },
    { name: "Aurora", slug: "aurora" },
    { name: "Stars", slug: "stars" },
    { name: "Contours", slug: "contours" },
    { name: "Tinkerglass", slug: "tinkerglass" },
  ] as const;

  type UiTheme = {
    name: string;
    bg: string;
    rail: string;
    card: string;
    edge: string;
    accent: string;
    accent2: string;
    accentInk: string;
    text: string;
    muted: string;
    radius: number;
    bevel?: boolean;
    titleFrom?: string;
    titleTo?: string;
  };

  const THEMES: UiTheme[] = [
    { name: "Fusion Emerald", bg: "#04090a", rail: "#071012", card: "#0a1518", edge: "#1c4642", accent: "#2be6b3", accent2: "#38bdf8", accentInk: "#041c17", text: "#eaf6f4", muted: "#8db3b0", radius: 8 },
    { name: "Raven Crimson", bg: "#090507", rail: "#0f080a", card: "#140b0e", edge: "#4c1e26", accent: "#ff4d5a", accent2: "#ff8a3d", accentInk: "#1a0406", text: "#f7ecee", muted: "#b89298", radius: 6 },
    { name: "Cyberpunk Neon", bg: "#070512", rail: "#0c081b", card: "#110c24", edge: "#4a2370", accent: "#22f3ff", accent2: "#ff3ea5", accentInk: "#061924", text: "#f3ecff", muted: "#a796c9", radius: 4, titleFrom: "#261248", titleTo: "#102c46" },
    { name: "Tactical Amber", bg: "#090703", rail: "#0e0b05", card: "#141008", edge: "#4a3717", accent: "#ffb020", accent2: "#ff7b00", accentInk: "#1e1302", text: "#f9f1df", muted: "#bda882", radius: 5 },
    { name: "OLED Pure Black", bg: "#000000", rail: "#000000", card: "#06080a", edge: "#243038", accent: "#60c5ff", accent2: "#38f2c2", accentInk: "#031826", text: "#f2f7fa", muted: "#93a3ae", radius: 7 },
    { name: "Arctic Blue", bg: "#040914", rail: "#07101d", card: "#0a1526", edge: "#21436b", accent: "#52b2ff", accent2: "#7dd3fc", accentInk: "#041729", text: "#eef6ff", muted: "#94adc7", radius: 8 },
    { name: "Retro 95", bg: "#141c24", rail: "#19222c", card: "#1f2a35", edge: "#6f8296", accent: "#5cd4ff", accent2: "#1c668c", accentInk: "#071d29", text: "#f0f4f8", muted: "#a8b6c4", radius: 0, bevel: true, titleFrom: "#0f3c6b", titleTo: "#1c668c" },
    { name: "Tinkerglass", bg: "#050a0b", rail: "#091113", card: "#0b1315", edge: "#1e3f3d", accent: "#5fd4c4", accent2: "#5ab4f0", accentInk: "#062320", text: "#e8f1f1", muted: "#a3b5b7", radius: 9 },
  ];

  // Exact piezo patterns from mods/sounds/patterns.h: [hz, duty, ms]
  const CHIMES: { name: string; notes: [number, number, number][] }[] = [
    { name: "Fusion rise", notes: [[1976, 8, 30], [2637, 9, 30], [3296, 10, 35], [3951, 9, 65]] },
    { name: "Raven pulse", notes: [[1850, 11, 22], [0, 0, 25], [2400, 12, 22], [0, 0, 25], [3100, 10, 55]] },
    { name: "Retro power-up", notes: [[1568, 9, 20], [2093, 10, 20], [2637, 10, 20], [3136, 11, 24], [4186, 10, 60]] },
    { name: "Cockpit ready", notes: [[2800, 8, 16], [0, 0, 28], [2800, 8, 16], [0, 0, 28], [3800, 9, 45]] },
    { name: "Soft chime", notes: [[2349, 6, 35], [3136, 7, 55]] },
  ];

  let wpSlug = $state<string>("fusion");
  let themeIdx = $state<number>(0);
  let showMenu = $state<boolean>(true);
  let playingChime = $state<string | null>(null);
  let audioCtx: AudioContext | null = null;

  const activeWp = $derived(WALLPAPERS.find((w) => w.slug === wpSlug) ?? WALLPAPERS[0]);
  const activeTheme = $derived(THEMES[themeIdx]);

  function playChime(chime: (typeof CHIMES)[number]) {
    if (typeof window === "undefined") return;
    const Ctor = window.AudioContext || (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
    if (!Ctor) return;
    if (!audioCtx) audioCtx = new Ctor();
    if (audioCtx.state === "suspended") void audioCtx.resume();
    playingChime = chime.name;

    let at = audioCtx.currentTime + 0.02;
    for (const [hz, duty, ms] of chime.notes) {
      const dur = ms / 1000;
      if (hz > 0 && duty > 0) {
        const osc = audioCtx.createOscillator();
        const gain = audioCtx.createGain();
        // Piezo buzzer harmonic timbre: muted square/triangle blend scaled softly for desktop ears
        osc.type = "triangle";
        osc.frequency.setValueAtTime(hz, at);
        const vol = Math.min(0.14, (duty / 18) * 0.11);
        gain.gain.setValueAtTime(0.0001, at);
        gain.gain.linearRampToValueAtTime(vol, at + 0.004);
        gain.gain.setValueAtTime(vol, Math.max(at + 0.005, at + dur - 0.005));
        gain.gain.exponentialRampToValueAtTime(0.0001, at + dur);
        osc.connect(gain);
        gain.connect(audioCtx.destination);
        osc.start(at);
        osc.stop(at + dur + 0.005);
        at += dur + 0.008;
      } else {
        at += dur;
      }
    }
    const totalMs = Math.ceil((at - audioCtx.currentTime) * 1000) + 80;
    setTimeout(() => { if (playingChime === chime.name) playingChime = null; }, totalMs);
  }
</script>

<div class="sim-shell">
  <div class="bezel-head">
    <span class="mono tag"><span class="led"></span> {t("sim_badge")}</span>
    <div class="bezel-actions">
      <button type="button" class="mini-toggle" class:on={showMenu} onclick={() => (showMenu = !showMenu)}>
        {showMenu ? t("sim_hide_ui") : t("sim_show_ui")}
      </button>
    </div>
  </div>

  <div class="viewport" role="region" aria-label={t("sim_aria")}>
    <img class="wp" src={assetUrl(`previews/${activeWp.slug}.jpg`)} alt={activeWp.name} width="640" height="360" />

    <!-- Subtle DJI-style top-right & bottom-right OLED status readouts -->
    <div class="hud-tr mono"><span>5.8G QUAD</span><span class="sep">·</span><span>16.4V</span></div>
    <div class="hud-br mono"><span>OLED 1080p</span><span class="sep">·</span><span>SD 84 GB</span></div>

    {#if showMenu}
      <div
        class="osd-window"
        class:bevel={activeTheme.bevel}
        style="
          --t-bg: {activeTheme.bg};
          --t-rail: {activeTheme.rail};
          --t-card: {activeTheme.card};
          --t-edge: {activeTheme.edge};
          --t-acc: {activeTheme.accent};
          --t-acc2: {activeTheme.accent2};
          --t-ink: {activeTheme.accentInk};
          --t-text: {activeTheme.text};
          --t-muted: {activeTheme.muted};
          --t-r: {activeTheme.radius}px;
        "
      >
        {#if activeTheme.titleFrom}
          <div class="osd-titlebar" style="background: linear-gradient(90deg, {activeTheme.titleFrom}, {activeTheme.titleTo})">
            <span>G3 FUSION CONSOLE</span>
            <span class="mono">v0.5</span>
          </div>
        {/if}
        <div class="osd-body">
          <div class="osd-rail">
            <div class="rail-brand">
              <span class="rail-dot"></span>
              <span>G3 Fusion</span>
            </div>
            <div class="rail-row">Analog FPV</div>
            <div class="rail-row">PC Display</div>
            <div class="rail-row active">UI Themes</div>
            <div class="rail-row">Background</div>
            <div class="rail-row">Sounds</div>
          </div>
          <div class="osd-pane">
            <div class="pane-head">
              <span class="pane-title">{activeTheme.name}</span>
              <span class="pane-pill">LIVE</span>
            </div>
            <div class="pane-row">
              <span>Wallpaper</span>
              <strong class="mono">{activeWp.name}</strong>
            </div>
            <div class="pane-row">
              <span>Startup chime</span>
              <strong class="mono">{playingChime ?? "Fusion rise"}</strong>
            </div>
            <div class="pane-row">
              <span>4-Ant M2M4</span>
              {#if activeTheme.bevel}
                <span class="retro-check">✓</span>
              {:else}
                <span class="osd-switch"></span>
              {/if}
            </div>
            <div class="pane-slider">
              <span class="slider-track"><span class="slider-fill"></span><span class="slider-thumb"></span></span>
            </div>
          </div>
        </div>
      </div>
    {/if}
  </div>

  <div class="controls">
    <div class="ctrl-group">
      <span class="ctrl-label mono"><Icon name="image" size={13} /> {t("sim_wp_label")}</span>
      <div class="chips" role="radiogroup" aria-label={t("sim_wp_label")}>
        {#each WALLPAPERS as w (w.slug)}
          <button
            type="button"
            class="chip-btn"
            class:active={wpSlug === w.slug}
            role="radio"
            aria-checked={wpSlug === w.slug}
            onclick={() => (wpSlug = w.slug)}
          >{w.name}</button>
        {/each}
      </div>
    </div>

    <div class="ctrl-group">
      <span class="ctrl-label mono"><Icon name="sparkle" size={13} /> {t("sim_theme_label")}</span>
      <div class="chips" role="radiogroup" aria-label={t("sim_theme_label")}>
        {#each THEMES as th, i (th.name)}
          <button
            type="button"
            class="chip-btn swatch-chip"
            class:active={themeIdx === i}
            role="radio"
            aria-checked={themeIdx === i}
            onclick={() => { themeIdx = i; showMenu = true; }}
          >
            <span class="dot-sw" style="background: {th.accent}; box-shadow: 0 0 0 1px {th.edge}"></span>
            {th.name}
          </button>
        {/each}
      </div>
    </div>

    <div class="ctrl-group">
      <span class="ctrl-label mono"><Icon name="bolt" size={13} /> {t("sim_sound_label")}</span>
      <div class="chips">
        {#each CHIMES as c (c.name)}
          <button
            type="button"
            class="chip-btn sound-chip"
            class:playing={playingChime === c.name}
            onclick={() => playChime(c)}
          >
            <Icon name="play" size={11} /> {c.name}
          </button>
        {/each}
      </div>
    </div>
  </div>
</div>

<style>
  .sim-shell {
    background: var(--surface);
    border: 1px solid var(--line-strong);
    border-radius: 14px;
    padding: 14px;
    display: grid;
    gap: 12px;
    box-shadow: var(--shadow-lg);
  }
  .bezel-head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
    padding-inline: 2px;
  }
  .tag {
    display: inline-flex;
    align-items: center;
    gap: 7px;
    font-size: 11px;
    letter-spacing: 0.08em;
    text-transform: uppercase;
    color: var(--muted);
    font-weight: 700;
  }
  .led {
    width: 7px;
    height: 7px;
    border-radius: 50%;
    background: var(--ok);
    box-shadow: 0 0 8px var(--ok);
  }
  .mini-toggle {
    min-height: 26px;
    padding: 4px 10px;
    font: 650 11.5px/1 var(--f-mono);
    border-radius: 6px;
    background: var(--surface-2);
    border: 1px solid var(--line);
    color: var(--muted);
  }
  .mini-toggle.on {
    color: var(--ink);
    border-color: var(--line-strong);
  }
  .viewport {
    position: relative;
    aspect-ratio: 16 / 9;
    width: 100%;
    border-radius: 10px;
    overflow: hidden;
    background: #020406;
    border: 1px solid rgb(255 255 255 / 0.12);
    box-shadow: inset 0 0 0 1px rgb(0 0 0 / 0.8), 0 10px 30px rgb(0 0 0 / 0.45);
  }
  .wp {
    position: absolute;
    inset: 0;
    width: 100%;
    height: 100%;
    object-fit: cover;
    display: block;
    transition: opacity 0.2s ease;
  }
  .hud-tr, .hud-br {
    position: absolute;
    right: 10px;
    font-size: 10px;
    color: rgb(255 255 255 / 0.78);
    text-shadow: 0 1px 4px rgb(0 0 0 / 0.9);
    display: flex;
    gap: 5px;
    letter-spacing: 0.05em;
    pointer-events: none;
  }
  .hud-tr { top: 8px; }
  .hud-br { bottom: 8px; }
  .sep { opacity: 0.45; }

  .osd-window {
    position: absolute;
    inset: 11% 8% 12% 8%;
    background: color-mix(in srgb, var(--t-bg) 88%, transparent);
    border: 1px solid var(--t-edge);
    border-radius: var(--t-r);
    color: var(--t-text);
    display: grid;
    grid-template-rows: auto 1fr;
    overflow: hidden;
    backdrop-filter: blur(4px);
    box-shadow: 0 12px 32px rgb(0 0 0 / 0.65);
    transition: border-radius 0.18s ease, border-color 0.18s ease;
  }
  .osd-window.bevel {
    border: 2px solid var(--t-edge);
    box-shadow: inset 1px 1px 0 rgb(255 255 255 / 0.35), inset -1px -1px 0 rgb(0 0 0 / 0.85), 0 12px 30px rgb(0 0 0 / 0.65);
  }
  .osd-titlebar {
    display: flex;
    justify-content: space-between;
    align-items: center;
    padding: 4px 9px;
    font-size: 10px;
    font-weight: 750;
    letter-spacing: 0.08em;
    color: #fff;
  }
  .osd-body {
    display: grid;
    grid-template-columns: 36% 1fr;
    min-height: 0;
  }
  .osd-rail {
    background: color-mix(in srgb, var(--t-rail) 94%, transparent);
    border-right: 1px solid var(--t-edge);
    padding: 8px 6px;
    display: grid;
    gap: 3px;
    align-content: start;
  }
  .rail-brand {
    display: flex;
    align-items: center;
    gap: 5px;
    font-size: 10.5px;
    font-weight: 750;
    padding: 2px 6px 6px;
    color: var(--t-text);
  }
  .rail-dot {
    width: 6px;
    height: 6px;
    border-radius: 50%;
    background: var(--t-acc);
  }
  .rail-row {
    font-size: 10px;
    padding: 4px 6px;
    border-radius: calc(var(--t-r) * 0.6);
    color: var(--t-muted);
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
  }
  .rail-row.active {
    background: var(--t-acc);
    color: var(--t-ink);
    font-weight: 750;
  }
  .osd-pane {
    padding: 9px 11px;
    display: grid;
    gap: 6px;
    align-content: start;
    background: color-mix(in srgb, var(--t-card) 82%, transparent);
  }
  .pane-head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 6px;
    padding-bottom: 4px;
    border-bottom: 1px solid color-mix(in srgb, var(--t-edge) 70%, transparent);
  }
  .pane-title {
    font-size: 11.5px;
    font-weight: 750;
    color: var(--t-text);
  }
  .pane-pill {
    font: 700 9px/1 var(--f-mono);
    padding: 3px 6px;
    border-radius: calc(var(--t-r) * 0.5);
    background: linear-gradient(90deg, var(--t-acc), var(--t-acc2));
    color: var(--t-ink);
  }
  .pane-row {
    display: flex;
    align-items: center;
    justify-content: space-between;
    font-size: 10px;
    color: var(--t-muted);
  }
  .pane-row strong {
    color: var(--t-text);
    font-weight: 650;
  }
  .osd-switch {
    width: 22px;
    height: 11px;
    border-radius: 99px;
    background: var(--t-acc);
    position: relative;
  }
  .osd-switch::after {
    content: "";
    position: absolute;
    right: 2px;
    top: 2px;
    width: 7px;
    height: 7px;
    border-radius: 50%;
    background: var(--t-ink);
  }
  .retro-check {
    width: 13px;
    height: 13px;
    display: inline-grid;
    place-items: center;
    background: var(--t-bg);
    border: 1px solid var(--t-edge);
    color: var(--t-acc);
    font-size: 9px;
    font-weight: 800;
  }
  .pane-slider {
    padding-top: 3px;
  }
  .slider-track {
    display: block;
    position: relative;
    height: 5px;
    border-radius: calc(var(--t-r) * 0.5);
    background: color-mix(in srgb, var(--t-edge) 70%, transparent);
  }
  .slider-fill {
    display: block;
    width: 68%;
    height: 100%;
    border-radius: inherit;
    background: linear-gradient(90deg, var(--t-acc), var(--t-acc2));
  }
  .slider-thumb {
    position: absolute;
    left: 66%;
    top: -3px;
    width: 9px;
    height: 11px;
    border-radius: calc(var(--t-r) * 0.4);
    background: var(--t-text);
    border: 1px solid var(--t-bg);
  }

  .controls {
    display: grid;
    gap: 10px;
  }
  .ctrl-group {
    display: grid;
    gap: 6px;
  }
  .ctrl-label {
    display: inline-flex;
    align-items: center;
    gap: 5px;
    font-size: 11px;
    text-transform: uppercase;
    letter-spacing: 0.08em;
    color: var(--muted);
    font-weight: 700;
  }
  .chips {
    display: flex;
    flex-wrap: wrap;
    gap: 5px;
  }
  .chip-btn {
    min-height: 28px;
    padding: 5px 9px;
    font-size: 12px;
    font-weight: 600;
    border-radius: 7px;
    background: var(--surface-2);
    border: 1px solid var(--line);
    color: var(--muted);
    gap: 5px;
  }
  .chip-btn:hover {
    color: var(--ink);
    border-color: var(--line-strong);
  }
  .chip-btn.active {
    background: var(--accent-soft);
    border-color: var(--accent);
    color: var(--accent);
  }
  .chip-btn.playing {
    background: var(--accent);
    border-color: var(--accent);
    color: var(--accent-ink);
  }
  .dot-sw {
    width: 8px;
    height: 8px;
    border-radius: 50%;
    flex: none;
  }
  @media (max-width: 520px) {
    .osd-window { inset: 8% 5% 10% 5%; }
    .osd-rail { padding: 5px 4px; }
    .osd-pane { padding: 6px 8px; }
    .rail-row, .pane-row { font-size: 9px; }
  }
</style>
