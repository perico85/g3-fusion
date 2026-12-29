<script lang="ts">
  import { asset } from "$app/paths";
  import Icon from "#web/components/Icon.svelte";
  import { t, type DictKey } from "#web/i18n.svelte.ts";

  type Screen = {
    id: string;
    file: string;
    theme: string;
    titleKey: DictKey;
    descKey: DictKey;
  };

  const SCREENS: Screen[] = [
    { id: "launch", file: "showcase/01-launch.webp", theme: "Fusion Emerald", titleKey: "sc_s1_title", descKey: "sc_s1_desc" },
    { id: "pers", file: "showcase/02-personalize-ps5.webp", theme: "PlayStation PS5", titleKey: "sc_s2_title", descKey: "sc_s2_desc" },
    { id: "picker", file: "showcase/03-theme-picker.webp", theme: "Antigravity", titleKey: "sc_s3_title", descKey: "sc_s3_desc" },
    { id: "retro", file: "showcase/04-retro95.webp", theme: "Retro 95 Bevel", titleKey: "sc_s4_title", descKey: "sc_s4_desc" },
    { id: "timer", file: "showcase/05-laptimer.webp", theme: "macOS Sequoia", titleKey: "sc_s5_title", descKey: "sc_s5_desc" },
    { id: "check", file: "showcase/06-checklist.webp", theme: "Material You", titleKey: "sc_s6_title", descKey: "sc_s6_desc" },
    { id: "spec", file: "showcase/07-spectrum.webp", theme: "Tactical Amber", titleKey: "sc_s7_title", descKey: "sc_s7_desc" },
    { id: "media", file: "showcase/08-media.webp", theme: "VisionOS Glass", titleKey: "sc_s8_title", descKey: "sc_s8_desc" },
    { id: "sys", file: "showcase/09-system.webp", theme: "Steam Deck", titleKey: "sc_s9_title", descKey: "sc_s9_desc" },
    { id: "osmo", file: "showcase/osmo_action_ble.png", theme: "Osmo BLE 5.0", titleKey: "sc_s10_title", descKey: "sc_s10_desc" },
    { id: "gest", file: "showcase/head_gestures_osmo.png", theme: "100 Hz IMU", titleKey: "sc_s11_title", descKey: "sc_s11_desc" },
    { id: "music", file: "showcase/music_player_quickbar.png", theme: "O4 DVR Mix", titleKey: "sc_s12_title", descKey: "sc_s12_desc" },
    { id: "fpvos", file: "showcase/fpvos_p1_quickbar.png", theme: "BetaFPV P1", titleKey: "sc_s13_title", descKey: "sc_s13_desc" },
  ];

  let viewMode = $state<"video" | "gallery">("video");
  let activeIndex = $state(0);

  const assetUrl = (p: string) => (asset as (x: string) => string)(p);
  const current = $derived(SCREENS[activeIndex]);

  function openScreen(i: number) {
    activeIndex = i;
    viewMode = "gallery";
  }

  function stepScreen(delta: number) {
    activeIndex = (activeIndex + delta + SCREENS.length) % SCREENS.length;
    viewMode = "gallery";
  }
</script>

<section class="wrap block showcase-sec">
  <div class="sec-head">
    <div class="stack tight">
      <span class="eyebrow">{t("sc_eyebrow")}</span>
      <h2>{t("sc_heading")}</h2>
      <p class="muted lede-sm">{t("sc_sub")}</p>
    </div>
    <div class="mode-tabs" role="tablist" aria-label={t("sc_heading")}>
      <button type="button" role="tab" aria-selected={viewMode === "video"} class:active={viewMode === "video"} onclick={() => (viewMode = "video")}>
        <Icon name="play" size={14} /> {t("sc_tab_video")}
      </button>
      <button type="button" role="tab" aria-selected={viewMode === "gallery"} class:active={viewMode === "gallery"} onclick={() => (viewMode = "gallery")}>
        <Icon name="image" size={14} /> {t("sc_tab_gallery")}
      </button>
    </div>
  </div>

  <div class="stage-shell">
    <div class="stage-bar mono">
      <span class="live-dot"></span>
      <span>{viewMode === "video" ? t("sc_video_badge") : `${current.theme} · ${t(current.titleKey)}`}</span>
      <span class="stage-right">
        {#if viewMode === "gallery"}
          {activeIndex + 1} / {SCREENS.length}
        {:else}
          1280×720 · 30 FPS
        {/if}
      </span>
    </div>

    <div class="stage-viewport">
      {#if viewMode === "video"}
        <video
          class="stage-media"
          src={assetUrl("showcase/g3-boot-launcher.mp4")}
          poster={assetUrl("showcase/poster.webp")}
          controls
          autoplay
          muted
          loop
          playsinline
          preload="metadata"
        ></video>
      {:else}
        <img
          class="stage-media"
          src={assetUrl(current.file)}
          alt={`${t(current.titleKey)} — ${current.theme}`}
          width="1280"
          height="720"
        />
        <div class="stage-caption">
          <div class="cap-copy">
            <span class="pill accent mono">{current.theme}</span>
            <strong>{t(current.titleKey)}</strong>
            <span class="small muted">{t(current.descKey)}</span>
          </div>
          <div class="cap-nav">
            <button type="button" class="nav-btn" aria-label="Previous" onclick={() => stepScreen(-1)}>‹</button>
            <button type="button" class="nav-btn" aria-label="Next" onclick={() => stepScreen(1)}>›</button>
          </div>
        </div>
      {/if}
    </div>
  </div>

  <div class="thumb-grid" role="list" aria-label={t("sc_tab_gallery")}>
    {#each SCREENS as s, i (s.id)}
      <button
        type="button"
        class="thumb-card"
        class:active={viewMode === "gallery" && activeIndex === i}
        onclick={() => openScreen(i)}
      >
        <div class="thumb-img-wrap">
          <img src={assetUrl(s.file)} alt={t(s.titleKey)} loading="lazy" width="320" height="180" />
          <span class="thumb-theme mono">{s.theme}</span>
        </div>
        <div class="thumb-meta">
          <span class="thumb-title">{t(s.titleKey)}</span>
          <span class="thumb-desc">{t(s.descKey)}</span>
        </div>
      </button>
    {/each}
  </div>
</section>

<style>
  .showcase-sec {
    padding-top: 52px;
    display: grid;
    gap: 18px;
  }
  .tight { gap: 5px; }
  .lede-sm { max-width: 68ch; font-size: 15px; line-height: 1.5; }
  .sec-head {
    display: flex;
    flex-wrap: wrap;
    align-items: flex-end;
    justify-content: space-between;
    gap: 16px;
  }
  .mode-tabs {
    display: inline-flex;
    background: var(--surface);
    border: 1px solid var(--line-strong);
    border-radius: 10px;
    padding: 4px;
    gap: 4px;
  }
  .mode-tabs button {
    border: none;
    background: transparent;
    color: var(--muted);
    padding: 8px 14px;
    border-radius: 7px;
    min-height: 0;
    font-size: 13px;
    font-weight: 700;
    display: inline-flex;
    align-items: center;
    gap: 6px;
  }
  .mode-tabs button.active {
    background: var(--accent-soft);
    color: var(--ink);
    box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 55%, transparent);
  }

  .stage-shell {
    border-radius: 14px;
    border: 1px solid var(--line-strong);
    background: #080a0e;
    overflow: hidden;
    box-shadow: 0 22px 54px -26px rgba(0, 0, 0, 0.72);
  }
  .stage-bar {
    display: flex;
    align-items: center;
    gap: 8px;
    padding: 9px 14px;
    font-size: 11px;
    letter-spacing: 0.06em;
    text-transform: uppercase;
    color: #94a3b8;
    background: #0d1118;
    border-bottom: 1px solid rgba(255, 255, 255, 0.08);
  }
  .live-dot {
    width: 8px;
    height: 8px;
    border-radius: 50%;
    background: var(--accent);
    box-shadow: 0 0 8px var(--accent);
    flex: none;
  }
  .stage-right { margin-left: auto; opacity: 0.8; }

  .stage-viewport {
    position: relative;
    background: #04060a;
  }
  .stage-media {
    display: block;
    width: 100%;
    aspect-ratio: 16 / 9;
    object-fit: contain;
    background: #04060a;
  }
  .stage-caption {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding: 12px 16px;
    background: #0d1118;
    border-top: 1px solid rgba(255, 255, 255, 0.08);
    color: #f1f5f9;
  }
  .cap-copy {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 10px;
  }
  .cap-copy strong { font-size: 14.5px; }
  .cap-nav { display: inline-flex; gap: 6px; }
  .nav-btn {
    width: 34px;
    height: 34px;
    min-height: 0;
    padding: 0;
    border-radius: 8px;
    border: 1px solid rgba(255, 255, 255, 0.16);
    background: rgba(255, 255, 255, 0.06);
    color: #f8fafc;
    font-size: 20px;
    line-height: 1;
    display: inline-grid;
    place-items: center;
  }
  .nav-btn:hover {
    border-color: var(--accent);
    color: var(--accent);
  }

  .thumb-grid {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(min(220px, 100%), 1fr));
    gap: 12px;
  }
  .thumb-card {
    padding: 0;
    min-height: 0;
    border-radius: 10px;
    border: 1px solid var(--line);
    background: var(--surface);
    overflow: hidden;
    display: grid;
    align-content: start;
    text-align: left;
    transition: border-color 0.16s, transform 0.16s, box-shadow 0.16s;
  }
  .thumb-card:hover {
    border-color: color-mix(in srgb, var(--accent) 55%, var(--line));
    transform: translateY(-2px);
  }
  .thumb-card.active {
    border-color: var(--accent);
    box-shadow: 0 0 0 2px color-mix(in srgb, var(--accent) 30%, transparent);
  }
  .thumb-img-wrap {
    position: relative;
    background: #06080d;
    aspect-ratio: 16 / 9;
    overflow: hidden;
  }
  .thumb-img-wrap img {
    display: block;
    width: 100%;
    height: 100%;
    object-fit: cover;
  }
  .thumb-theme {
    position: absolute;
    right: 6px;
    bottom: 6px;
    font-size: 9.5px;
    font-weight: 700;
    padding: 2px 6px;
    border-radius: 4px;
    background: rgba(6, 9, 14, 0.85);
    color: #f8fafc;
    border: 1px solid rgba(255, 255, 255, 0.16);
  }
  .thumb-meta {
    padding: 9px 11px 11px;
    display: grid;
    gap: 3px;
  }
  .thumb-title {
    font-size: 13px;
    font-weight: 720;
    color: var(--ink);
  }
  .thumb-desc {
    font-size: 11.5px;
    color: var(--muted);
    line-height: 1.38;
  }
</style>
