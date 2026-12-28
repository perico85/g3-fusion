<script lang="ts">
  import { asset } from "$app/paths";
  import Icon from "#web/components/Icon.svelte";
  import { t, type DictKey } from "#web/i18n.svelte.ts";

  const assetUrl = (p: string) => (asset as (x: string) => string)(p);

  type GestureItem = {
    id: string;
    dirKey: DictKey;
    actKey: DictKey;
    toastKey: DictKey;
    subKey: DictKey;
    tone: "red" | "ok" | "accent" | "amber";
    yaw: string;
  };

  const GESTURES: GestureItem[] = [
    { id: "osmo", dirKey: "osmo_g1_dir", actKey: "osmo_g1_act", toastKey: "osmo_g1_toast", subKey: "osmo_g1_sub", tone: "red", yaw: "+38°" },
    { id: "hud",  dirKey: "osmo_g2_dir", actKey: "osmo_g2_act", toastKey: "osmo_g2_toast", subKey: "osmo_g2_sub", tone: "ok", yaw: "-36°" },
    { id: "dvr",  dirKey: "osmo_g3_dir", actKey: "osmo_g3_act", toastKey: "osmo_g3_toast", subKey: "osmo_g3_sub", tone: "accent", yaw: "P +32°" },
    { id: "cal",  dirKey: "osmo_g4_dir", actKey: "osmo_g4_act", toastKey: "osmo_g4_toast", subKey: "osmo_g4_sub", tone: "amber", yaw: "0°" },
  ];

  let activeGesture = $state<string>("osmo");
  let lightbox = $state<{ src: string; alt: string; caption: string } | null>(null);

  const selectedGesture = $derived(GESTURES.find((g) => g.id === activeGesture) ?? GESTURES[0]);

  function openLightbox(src: string, alt: string, caption: string) {
    lightbox = { src, alt, caption };
  }

  function onWindowKeydown(e: KeyboardEvent) {
    if (e.key === "Escape" && lightbox) lightbox = null;
  }
</script>

<svelte:window onkeydown={onWindowKeydown} />

<section class="spotlight-band">
  <div class="wrap spotlight-in">
    <div class="spot-header">
      <div class="stack tight">
        <span class="eyebrow">{t("osmo_eyebrow")}</span>
        <h2>{t("osmo_heading")}</h2>
        <p class="muted spot-lede">{t("osmo_sub")}</p>
      </div>
      <div class="proof-pills mono">
        <span class="pill ok"><span class="dot live"></span> {t("osmo_pill_1")}</span>
        <span class="pill accent">{t("osmo_pill_2")}</span>
        <span class="pill idle">{t("osmo_pill_3")}</span>
        <span class="pill idle">{t("osmo_pill_4")}</span>
      </div>
    </div>

    <div class="dual-stage">
      <article class="oled-frame">
        <div class="frame-bar mono">
          <span class="led emerald"></span>
          <span>{t("osmo_card1_tag")}</span>
          <span class="frame-right">4C:43:F6:DC:1E:C8 · 92%</span>
        </div>
        <button
          type="button"
          class="frame-img-btn"
          onclick={() => openLightbox(assetUrl("showcase/osmo_action_ble.png"), t("osmo_card1_title"), t("osmo_card1_desc"))}
          aria-label={`${t("osmo_card1_title")} — ${t("osmo_zoom_hint")}`}
        >
          <img
            src={assetUrl("showcase/osmo_action_ble.png")}
            alt={t("osmo_card1_title")}
            width="1920"
            height="1080"
            loading="eager"
          />
          <span class="zoom-badge mono">{t("osmo_zoom_hint")} ↗</span>
        </button>
        <div class="frame-copy">
          <div class="row between">
            <h3><Icon name="camera" size={18} /> {t("osmo_card1_title")}</h3>
            <span class="pill ok mono">ZERO-PIN</span>
          </div>
          <p class="small muted">{t("osmo_card1_desc")}</p>
        </div>
      </article>

      <article class="oled-frame featured-rec">
        <div class="frame-bar mono">
          <span class="led crimson"></span>
          <span>{t("osmo_card2_tag")}</span>
          <span class="frame-right">IMU 100 Hz · YAW +38°</span>
        </div>
        <button
          type="button"
          class="frame-img-btn"
          onclick={() => openLightbox(assetUrl("showcase/head_gestures_osmo.png"), t("osmo_card2_title"), t("osmo_card2_desc"))}
          aria-label={`${t("osmo_card2_title")} — ${t("osmo_zoom_hint")}`}
        >
          <img
            src={assetUrl("showcase/head_gestures_osmo.png")}
            alt={t("osmo_card2_title")}
            width="1920"
            height="1080"
            loading="eager"
          />
          <span class="zoom-badge mono">{t("osmo_zoom_hint")} ↗</span>
        </button>
        <div class="frame-copy">
          <div class="row between">
            <h3><Icon name="goggles" size={18} /> {t("osmo_card2_title")}</h3>
            <span class="pill bad mono">● REC</span>
          </div>
          <p class="small muted">{t("osmo_card2_desc")}</p>
        </div>
      </article>
    </div>

    <div class="gesture-console">
      <div class="gesture-head">
        <span class="mono flow-lbl">{t("osmo_flow_label")}</span>
        <div class="oled-toast-preview tone-{selectedGesture.tone}" role="status" aria-live="polite">
          <span class="toast-dot"></span>
          <div class="toast-text">
            <strong class="mono">{t(selectedGesture.toastKey)}</strong>
            <span class="mono">{t(selectedGesture.subKey)}</span>
          </div>
          <span class="toast-yaw mono">{selectedGesture.yaw}</span>
        </div>
      </div>

      <div class="gesture-grid" role="radiogroup" aria-label={t("osmo_flow_label")}>
        {#each GESTURES as g (g.id)}
          <button
            type="button"
            class="gesture-btn tone-{g.tone}"
            class:active={activeGesture === g.id}
            role="radio"
            aria-checked={activeGesture === g.id}
            onclick={() => (activeGesture = g.id)}
          >
            <span class="g-dir mono">{t(g.dirKey)}</span>
            <span class="g-act">{t(g.actKey)}</span>
          </button>
        {/each}
      </div>
    </div>
  </div>
</section>

{#if lightbox}
  <!-- svelte-ignore a11y_click_events_have_key_events -->
  <!-- svelte-ignore a11y_no_static_element_interactions -->
  <div class="lightbox" onclick={() => (lightbox = null)}>
    <div class="lightbox-in" onclick={(e) => e.stopPropagation()}>
      <div class="lb-head">
        <strong>{lightbox.alt}</strong>
        <button type="button" class="lb-close" onclick={() => (lightbox = null)} aria-label="Close">
          <Icon name="close" size={18} />
        </button>
      </div>
      <img src={lightbox.src} alt={lightbox.alt} />
      <p class="small muted lb-cap">{lightbox.caption}</p>
    </div>
  </div>
{/if}

<style>
  .spotlight-band {
    position: relative;
    padding-block: 56px;
    border-bottom: 1px solid var(--line);
    background:
      radial-gradient(55% 65% at 18% 12%, color-mix(in srgb, var(--ok) 11%, transparent), transparent 66%),
      radial-gradient(50% 60% at 88% 20%, color-mix(in srgb, var(--bad) 12%, transparent), transparent 64%),
      var(--surface);
  }
  .spotlight-in {
    display: grid;
    gap: 24px;
  }
  .tight { gap: 6px; }
  .spot-header {
    display: grid;
    gap: 14px;
  }
  .spot-lede {
    max-width: 76ch;
    font-size: 15.5px;
    line-height: 1.56;
  }
  .proof-pills {
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
  }

  .dual-stage {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 20px;
  }
  .oled-frame {
    display: grid;
    align-content: start;
    border-radius: 14px;
    border: 1px solid var(--line-strong);
    background: var(--bg);
    overflow: hidden;
    box-shadow: var(--shadow-lg);
    transition: border-color 0.18s ease, transform 0.18s ease;
  }
  .oled-frame:hover {
    border-color: color-mix(in srgb, var(--accent) 55%, var(--line-strong));
    transform: translateY(-2px);
  }
  .oled-frame.featured-rec {
    border-color: color-mix(in srgb, var(--bad) 42%, var(--line-strong));
  }
  .frame-bar {
    display: flex;
    align-items: center;
    gap: 8px;
    padding: 9px 14px;
    font-size: 10.5px;
    letter-spacing: 0.06em;
    color: #a9b8c8;
    background: #0a0e14;
    border-bottom: 1px solid rgba(255, 255, 255, 0.08);
  }
  .frame-right { margin-left: auto; color: #dbe6f2; }
  .led {
    width: 8px;
    height: 8px;
    border-radius: 50%;
    flex: none;
  }
  .led.emerald { background: #2be6b3; box-shadow: 0 0 8px #2be6b3; }
  .led.crimson { background: #ff4d5a; box-shadow: 0 0 8px #ff4d5a; }

  .frame-img-btn {
    position: relative;
    display: block;
    width: 100%;
    padding: 0;
    border: none;
    border-radius: 0;
    background: #04070a;
    overflow: hidden;
    min-height: 0;
    cursor: zoom-in;
  }
  .frame-img-btn img {
    display: block;
    width: 100%;
    height: auto;
    aspect-ratio: 16 / 9;
    object-fit: cover;
    transition: transform 0.25s ease;
  }
  .frame-img-btn:hover img { transform: scale(1.015); }
  .zoom-badge {
    position: absolute;
    right: 10px;
    bottom: 10px;
    padding: 4px 9px;
    border-radius: 6px;
    font-size: 10px;
    font-weight: 700;
    background: rgba(6, 10, 15, 0.86);
    color: #eef5fc;
    border: 1px solid rgba(255, 255, 255, 0.2);
    opacity: 0.88;
    transition: opacity 0.16s, border-color 0.16s;
  }
  .frame-img-btn:hover .zoom-badge {
    opacity: 1;
    border-color: var(--accent);
    color: var(--accent-2);
  }

  .frame-copy {
    padding: 16px 18px 18px;
    display: grid;
    gap: 8px;
  }
  .frame-copy .row.between {
    flex-wrap: nowrap;
    align-items: flex-start;
    gap: 10px;
  }
  .frame-copy h3 {
    display: inline-flex;
    align-items: center;
    gap: 8px;
    font-size: 16px;
    line-height: 1.25;
  }
  .frame-copy h3 :global(svg) { color: var(--accent); flex: none; }

  .gesture-console {
    border-radius: 14px;
    border: 1px solid var(--line-strong);
    background: var(--bg);
    padding: 16px 18px;
    display: grid;
    gap: 14px;
  }
  .gesture-head {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
  }
  .flow-lbl {
    font-size: 11px;
    letter-spacing: 0.08em;
    color: var(--muted);
    font-weight: 700;
  }
  .oled-toast-preview {
    display: flex;
    align-items: center;
    gap: 12px;
    padding: 9px 14px;
    border-radius: 10px;
    background: #0c1219;
    border: 1px solid rgba(255, 255, 255, 0.14);
    color: #f3f8fc;
    max-width: 100%;
  }
  .oled-toast-preview.tone-red { border-color: rgba(255, 77, 90, 0.7); background: #1c0d11; }
  .oled-toast-preview.tone-ok { border-color: rgba(43, 230, 179, 0.65); background: #0a1b18; }
  .oled-toast-preview.tone-accent { border-color: rgba(56, 189, 248, 0.65); background: #0a1622; }
  .oled-toast-preview.tone-amber { border-color: rgba(255, 174, 52, 0.65); background: #1c1509; }

  .toast-dot {
    width: 11px;
    height: 11px;
    border-radius: 50%;
    flex: none;
  }
  .tone-red .toast-dot { background: #ff4d5a; box-shadow: 0 0 10px #ff4d5a; }
  .tone-ok .toast-dot { background: #2be6b3; box-shadow: 0 0 10px #2be6b3; }
  .tone-accent .toast-dot { background: #38bdf8; box-shadow: 0 0 10px #38bdf8; }
  .tone-amber .toast-dot { background: #ffae34; box-shadow: 0 0 10px #ffae34; }

  .toast-text {
    display: grid;
    gap: 2px;
    min-width: 0;
  }
  .toast-text strong { font-size: 12.5px; letter-spacing: 0.04em; }
  .toast-text span { font-size: 11px; color: #b7c8d8; }
  .toast-yaw {
    padding: 3px 8px;
    border-radius: 6px;
    background: rgba(255, 255, 255, 0.08);
    font-size: 11px;
    font-weight: 700;
    color: #fff;
    white-space: nowrap;
  }

  .gesture-grid {
    display: grid;
    grid-template-columns: repeat(4, minmax(0, 1fr));
    gap: 10px;
  }
  .gesture-btn {
    padding: 11px 13px;
    min-height: 0;
    border-radius: 10px;
    border: 1px solid var(--line);
    background: var(--surface);
    display: grid;
    gap: 4px;
    justify-items: start;
    text-align: left;
    transition: border-color 0.15s, background-color 0.15s, transform 0.12s;
  }
  .gesture-btn:hover {
    border-color: var(--line-strong);
    color: var(--ink);
  }
  .gesture-btn.active {
    background: var(--surface-2);
    border-color: var(--accent);
    box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 45%, transparent);
  }
  .gesture-btn.active.tone-red { border-color: #ff4d5a; box-shadow: inset 0 0 0 1px rgba(255, 77, 90, 0.45); }
  .gesture-btn.active.tone-ok { border-color: #2be6b3; box-shadow: inset 0 0 0 1px rgba(43, 230, 179, 0.45); }
  .gesture-btn.active.tone-amber { border-color: #ffae34; box-shadow: inset 0 0 0 1px rgba(255, 174, 52, 0.45); }

  .g-dir {
    font-size: 10.5px;
    font-weight: 750;
    text-transform: uppercase;
    letter-spacing: 0.06em;
    color: var(--accent);
  }
  .tone-red .g-dir { color: #ff636e; }
  .tone-ok .g-dir { color: var(--ok); }
  .tone-amber .g-dir { color: var(--warn); }
  .g-act {
    font-size: 13.5px;
    font-weight: 700;
    color: var(--ink);
  }

  .lightbox {
    position: fixed;
    inset: 0;
    z-index: 100;
    background: rgba(4, 6, 10, 0.88);
    backdrop-filter: blur(8px);
    display: grid;
    place-items: center;
    padding: 20px;
  }
  .lightbox-in {
    width: min(1180px, 100%);
    background: var(--surface);
    border: 1px solid var(--line-strong);
    border-radius: 14px;
    padding: 14px;
    display: grid;
    gap: 10px;
    box-shadow: 0 30px 90px rgba(0, 0, 0, 0.75);
  }
  .lb-head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
  }
  .lb-close {
    width: 34px;
    height: 34px;
    min-height: 0;
    padding: 0;
    border-radius: 8px;
  }
  .lightbox-in img {
    display: block;
    width: 100%;
    height: auto;
    border-radius: 8px;
    border: 1px solid var(--line);
  }
  .lb-cap { padding-inline: 4px; }

  @media (max-width: 920px) {
    .dual-stage { grid-template-columns: 1fr; }
    .gesture-grid { grid-template-columns: repeat(2, minmax(0, 1fr)); }
  }
  @media (max-width: 560px) {
    .spotlight-band { padding-block: 38px; }
    .gesture-grid { grid-template-columns: 1fr; }
  }
</style>
