<script lang="ts">
  import { asset, resolve } from "$app/paths";
  import Icon from "#web/components/Icon.svelte";
  import { t } from "#web/i18n.svelte.ts";
  import { HAS_CAST_APK, HAS_DESKTOP_LINUX, HAS_DESKTOP_WIN } from "#web/site.ts";

  const assetUrl = (p: string) => (asset as (x: string) => string)(p);
  let lightbox = $state<{ src: string; alt: string; caption: string } | null>(null);

  function onKeydown(e: KeyboardEvent) {
    if (e.key === "Escape" && lightbox) lightbox = null;
  }
</script>

<svelte:window onkeydown={onKeydown} />

<section class="wrap block flagship-sec">
  <div class="sec-head">
    <div class="stack tight">
      <span class="eyebrow">{t("flag_eyebrow")}</span>
      <h2>{t("flag_heading")}</h2>
      <p class="muted lede-sm">{t("flag_sub")}</p>
    </div>
    <a class="btn" href={resolve("/mods")}>
      <Icon name="file" size={16} /> {t("flag_inspect_mods")}
    </a>
  </div>

  <div class="flag-grid">
    <article class="card flag-card">
      <div class="flag-top mono">
        <span class="pill accent">{t("flag_analog_tag")}</span>
        <span class="muted">R4 · 5769 MHz · CSV LOG</span>
      </div>
      <button
        type="button"
        class="shot-btn"
        onclick={() => (lightbox = { src: assetUrl("showcase/analog_fpv_v091.png"), alt: t("flag_analog_title"), caption: t("flag_analog_desc") })}
        aria-label={`${t("flag_analog_title")} — ${t("osmo_zoom_hint")}`}
      >
        <img
          src={assetUrl("showcase/analog_fpv_v091.png")}
          alt={t("flag_analog_title")}
          width="1920"
          height="1080"
          loading="lazy"
        />
        <span class="zoom-tag mono">1920×1080 ↗</span>
      </button>
      <div class="flag-body">
        <h3><Icon name="radio" size={18} /> {t("flag_analog_title")}</h3>
        <p class="small muted">{t("flag_analog_desc")}</p>
        <div class="spec-chips mono">
          <span class="pill idle">Weak Recovery</span>
          <span class="pill idle">4-Cam Quick Bar</span>
          <span class="pill ok">/G3FUSION/*.CSV</span>
        </div>
      </div>
    </article>

    <article class="card flag-card">
      <div class="flag-top mono">
        <span class="pill ok">{t("flag_remote_tag")}</span>
        <span class="muted">1080p60 · ~13 ms</span>
      </div>
      <button
        type="button"
        class="shot-btn"
        onclick={() => (lightbox = { src: assetUrl("showcase/remote_display_cast.png"), alt: t("flag_remote_title"), caption: t("flag_remote_desc") })}
        aria-label={`${t("flag_remote_title")} — ${t("osmo_zoom_hint")}`}
      >
        <img
          src={assetUrl("showcase/remote_display_cast.png")}
          alt={t("flag_remote_title")}
          width="1920"
          height="1080"
          loading="lazy"
        />
        <span class="zoom-tag mono">1920×1080 ↗</span>
      </button>
      <div class="flag-body">
        <h3><Icon name="monitor" size={18} /> {t("flag_remote_title")}</h3>
        <p class="small muted">{t("flag_remote_desc")}</p>
        <div class="row dl-row">
          {#if HAS_CAST_APK}
            <a class="btn primary sm-btn" href={assetUrl("downloads/G3FusionCast.apk")} download="G3FusionCast.apk">
              <Icon name="download" size={15} /> {t("flag_dl_apk")}
            </a>
          {/if}
          {#if HAS_DESKTOP_WIN}
            <a class="btn sm-btn" href={assetUrl("downloads/G3FusionDesktop-windows-x86_64.zip")} download="G3FusionDesktop-windows-x86_64.zip">
              <Icon name="download" size={15} /> {t("flag_dl_win")}
            </a>
          {/if}
          {#if HAS_DESKTOP_LINUX}
            <a class="btn sm-btn" href={assetUrl("downloads/G3FusionDesktop-linux-x86_64.tar.gz")} download="G3FusionDesktop-linux-x86_64.tar.gz">
              <Icon name="download" size={15} /> {t("flag_dl_linux")}
            </a>
          {/if}
        </div>
      </div>
    </article>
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
      <p class="small muted">{lightbox.caption}</p>
    </div>
  </div>
{/if}

<style>
  .flagship-sec {
    padding-top: 56px;
    display: grid;
    gap: 20px;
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

  .flag-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 20px;
  }
  .flag-card {
    padding: 16px;
    gap: 14px;
    transition: border-color 0.16s, transform 0.16s;
  }
  .flag-card:hover {
    border-color: color-mix(in srgb, var(--accent) 45%, var(--line-strong));
    transform: translateY(-2px);
  }
  .flag-top {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
    font-size: 11px;
  }
  .shot-btn {
    position: relative;
    display: block;
    width: 100%;
    padding: 0;
    min-height: 0;
    border-radius: 10px;
    border: 1px solid var(--line-strong);
    overflow: hidden;
    background: #06090e;
    cursor: zoom-in;
  }
  .shot-btn img {
    display: block;
    width: 100%;
    height: auto;
    aspect-ratio: 16 / 9;
    object-fit: cover;
    transition: transform 0.24s ease;
  }
  .shot-btn:hover img { transform: scale(1.015); }
  .zoom-tag {
    position: absolute;
    right: 8px;
    bottom: 8px;
    padding: 3px 8px;
    border-radius: 5px;
    background: rgba(5, 8, 12, 0.85);
    border: 1px solid rgba(255, 255, 255, 0.18);
    color: #eef5fc;
    font-size: 10px;
    font-weight: 700;
  }

  .flag-body {
    display: grid;
    gap: 10px;
  }
  .flag-body h3 {
    display: inline-flex;
    align-items: center;
    gap: 8px;
    font-size: 17px;
  }
  .flag-body h3 :global(svg) { color: var(--accent); }
  .spec-chips {
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
  }
  .dl-row { gap: 7px; }
  .sm-btn {
    min-height: 36px;
    padding: 7px 11px;
    font-size: 12.5px;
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

  @media (max-width: 900px) {
    .flag-grid { grid-template-columns: 1fr; }
  }
</style>
