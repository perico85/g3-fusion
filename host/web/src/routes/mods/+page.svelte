<script lang="ts">
  import { onMount } from "svelte";
  import { asset, resolve } from "$app/paths";
  import { app, localMods } from "#web/app.svelte.ts";
  import { isAlpha, isCore, modMaturity } from "#core/mod/manifest.ts";
  import Icon from "#web/components/Icon.svelte";
  import ModCatalog from "#web/components/ModCatalog.svelte";
  import { i18n, t } from "#web/i18n.svelte.ts";
  import { compareModNames } from "#web/mod-catalog.ts";
  import { modIcon } from "#web/mod-icons.ts";
  import { getModuleGuide } from "#web/module-guides.ts";
  import { BUNDLES, HAS_CAST_APK, HAS_DESKTOP_LINUX, HAS_DESKTOP_WIN, HAS_RAVEN_ZIP } from "#web/site.ts";

  const FEATURED_OPEN = new Set(["fpvos", "music_player", "osmo_action", "pcdisplay", "analog", "cockpit_launcher"]);

  let loading = $state(true);
  let loadError = $state("");

  const bundledMods = $derived(
    (app.bundle?.meta.mods ?? [])
      .map((m) => m.manifest)
      .filter((m) => !isCore(m.id) && !isAlpha(m))
      .sort((a, b) => compareModNames(a.name, b.name, i18n.lang) || a.id.localeCompare(b.id)),
  );

  const locals = $derived(
    localMods.map(({ id, directory }) => ({
      id,
      directory,
      manifest: app.bundle?.meta.mods.find((mod) => mod.manifest.id === id)?.manifest,
    })),
  );

  async function loadBundled() {
    loading = true;
    loadError = "";
    try {
      await app.loadBundle();
    } catch (e) {
      loadError = e instanceof Error ? e.message : String(e);
    } finally {
      loading = false;
    }
  }

  async function hardReload() {
    try {
      if ("serviceWorker" in navigator) {
        const regs = await navigator.serviceWorker.getRegistrations();
        await Promise.all(regs.map((r) => r.unregister().catch(() => {})));
      }
      if ("caches" in window) {
        const keys = await caches.keys();
        await Promise.all(keys.map((k) => caches.delete(k).catch(() => {})));
      }
      sessionStorage.removeItem("g3f.bundle_reload");
    } catch { /* ignore */ }
    location.reload();
  }

  onMount(() => {
    void loadBundled();
  });

  const g3Bundle = BUNDLES.zv902?.sha256 ? BUNDLES.zv902.path : null;
  const n3Bundle = BUNDLES.zv300?.sha256 ? BUNDLES.zv300.path : null;
  const assetUrl = (p: string) => (asset as (x: string) => string)(p);
</script>

<svelte:head><title>{t("mods_title")}</title></svelte:head>

<section class="wrap stack page">
  <div class="row between head">
    <div class="stack tight">
      <h1>{t("mods_h1")}</h1>
      <p class="muted lede">{t("mods_intro")}</p>
    </div>
    <a class="btn primary big" href={resolve("/app")}><Icon name="plug" /> {t("mods_open_installer")}</a>
  </div>

  <div class="card cinema-banner">
    <div class="stack tight">
      <h2>{i18n.lang === "es" ? "Cómo ver películas en DJI Goggles 3 (Móvil + Bluetooth vs microSD)" : "Watching Movies on DJI Goggles 3 (Phone + Bluetooth vs microSD)"}</h2>
      <p class="small muted">
        {#if i18n.lang === "es"}
          Las DJI Goggles 3 <b>no tienen altavoz ni admiten auriculares Bluetooth</b> (su chip Bluetooth 5.0 es solo para DJI Fly/mandos). Por eso G3 Fusion incluye dos soluciones complementarias:
        {:else}
          DJI Goggles 3 have <b>no speaker and no Bluetooth headphone audio</b> (their Bluetooth 5.0 chip is only for DJI Fly/controllers). G3 Fusion therefore provides two complementary cinema paths:
        {/if}
      </p>
    </div>
    <div class="cinema-cols">
        <div class="cinema-box featured-apk">
          <h3>{i18n.lang === "es" ? "★ App Android: G3 Fusion Cast (YouTube / Navegador SIN CABLES + Bluetooth)" : "★ Android App: G3 Fusion Cast (Wireless YouTube / Browser + Bluetooth)"}</h3>
          <p class="small muted">
            {#if i18n.lang === "es"}
              App nativa Android (<code>com.g3fusion.pedritapps</code>) que proyecta toda la pantalla de tu móvil (YouTube, Chrome, VLC, Plex, Stremio, juegos) a tus Goggles 3 por <b>Wi-Fi 5 GHz sin cables</b> (o USB-C) con audio en tus cascos Bluetooth, Cine Virtual 3DoF estilo Vision Pro, Cortina Negra AMOLED, YouTube 3D SBS, calibrador de lip-sync, visor espectador FPV y descarga de DVR a la galería.
            {:else}
              Native Android app (<code>com.g3fusion.pedritapps</code>) mirroring your full phone screen (YouTube, Chrome, VLC, Plex, Stremio, games) to Goggles 3 over <b>5 GHz Wi-Fi wirelessly</b> (or USB-C) with Bluetooth audio on your phone, 3DoF Vision-Pro cinema, AMOLED black curtain, YouTube 3D SBS, lip-sync calibrator, live FPV spectator viewer &amp; 1-tap DVR download to Gallery.
            {/if}
          </p>
          {#if HAS_CAST_APK}
            <div>
              <a class="btn primary" href={assetUrl("downloads/G3FusionCast.apk")} download="G3FusionCast.apk">
                <Icon name="download" size={16} /> {i18n.lang === "es" ? "Descargar G3FusionCast.apk (Android)" : "Download G3FusionCast.apk (Android)"}
              </a>
            </div>
          {/if}
        </div>
        <div class="cinema-box">
          <h3>{i18n.lang === "es" ? "1. Remote Display → Modo Cine desde tu móvil (CON auriculares Bluetooth)" : "1. Remote Display → Phone Cinema Mode (WITH Bluetooth earbuds)"}</h3>
        <p class="small muted">
          {#if i18n.lang === "es"}
            Conecta tu móvil Android a las gafas por USB-C, empareja tus auriculares Bluetooth a tu <b>móvil</b>, abre el panel web de <b>Remote Display</b> → <i>Cinema · Local Video</i> y elige cualquier película (<code>.mp4/.mkv/.webm</code>). El móvil saca el audio estéreo por Bluetooth y envía vídeo 2D 1080p o 3D SBS (2560×720) por hardware WebCodecs + WebUSB a las gafas, con ajuste de sincronía Bluetooth (0–280 ms).
          {:else}
            Plug your Android phone into Goggles 3 via USB-C, pair Bluetooth earbuds to your <b>phone</b>, open <b>Remote Display</b>'s Web Panel → <i>Cinema · Local Video</i> and pick any movie (<code>.mp4/.mkv/.webm</code>). Your phone outputs stereo audio to your earbuds while streaming 2D 1080p or hardware 3D SBS (2560×720) via WebCodecs + WebUSB with adjustable Bluetooth lip-sync (0–280 ms).
          {/if}
        </p>
      </div>
      <div class="cinema-box">
        <h3>{i18n.lang === "es" ? "2. Cinema Player (microSD · sin móvil ni PC)" : "2. Cinema Player (microSD · standalone)"}</h3>
        <p class="small muted">
          {#if i18n.lang === "es"}
            Copia películas H.264/HEVC en <code>/Movies</code> o <code>/Cinema</code> de tu tarjeta microSD y reprodúcelas directamente en el decodificador hardware VC8000D de las gafas en 2D o 3D SBS con control por joystick (OK pausa, Izq/Der salta ±10/30 s). Solo vídeo (sin audio Bluetooth en las gafas).
          {:else}
            Copy H.264/HEVC movies to <code>/Movies</code> or <code>/Cinema</code> on your microSD card and play them natively on the goggles' VC8000D hardware decoder in 2D or hardware 3D SBS using the 5D joystick (OK pause, Left/Right ±10/30 s IDR seek). Video-only on G3 hardware.
          {/if}
        </p>
      </div>
    </div>
  </div>

  {#if loadError}
    <div class="note bad" role="alert">
      <Icon name="alert" />
      <span>{loadError}</span>
      <div><button onclick={loadError.includes("different versions") ? hardReload : loadBundled}>{loadError.includes("different versions") ? (i18n.lang === "es" ? "Recargar nueva versión" : "Reload updated site") : t("mods_retry")}</button></div>
    </div>
  {:else if loading && !bundledMods.length}
    <p class="muted">{t("mods_loading")}</p>
  {:else if bundledMods.length}
    <div class="mod-grid">
      {#each bundledMods as m (m.id)}
        {@const guide = getModuleGuide(m.id, i18n.lang)}
        <article class="card mod-card">
          <div class="mod-top">
            <span class="ico"><Icon name={modIcon(m.id)} size={22} /></span>
            <div class="title-col">
              <div class="row tight-row">
                <h3>{m.name}</h3>
                <span class="ver muted">v{m.version}</span>
              </div>
              <div class="row badges">
                {#if m.default}<span class="pill accent">{t("mods_recommended")}</span>{/if}
                {#if modMaturity(m) !== "stable"}<span class="pill warn">{modMaturity(m).toUpperCase()}</span>{/if}
                {#if m.web?.panel}<span class="pill ok">{t("mods_panel_badge")}</span>{/if}
                {#if m.schema === 3}
                  {#if "zv902" in m.platforms}<span class="pill idle">Goggles 3</span>{/if}
                  {#if "zv300" in m.platforms}<span class="pill idle">Goggles N3</span>{/if}
                {/if}
              </div>
            </div>
          </div>
          <p class="small">{m.summary}</p>
          {#if guide}
            <details class="guide" open={FEATURED_OPEN.has(m.id)}>
              <summary>{i18n.lang === "es" ? "Cómo funciona y guía paso a paso" : "How it works & step-by-step guide"}</summary>
              <div class="guide-body">
                <p class="small muted">{guide.how}</p>
                <ol class="guide-steps">
                  {#each guide.steps as s}
                    <li class="small">{s}</li>
                  {/each}
                </ol>
                {#if guide.controls}
                  <p class="small guide-ctl"><strong>{i18n.lang === "es" ? "Controles / Rendimiento:" : "Controls / Performance:"}</strong> {guide.controls}</p>
                {/if}
                {#if guide.note}
                  <p class="small muted guide-note">{guide.note}</p>
                {/if}
              </div>
            </details>
          {:else if m.description}
            <p class="small muted desc">{m.description}</p>
          {/if}
        </article>
      {/each}
    </div>
  {/if}

  <div class="card downloads">
    <div class="stack tight">
      <h2>{t("mods_downloads_h2")}</h2>
      <p class="small muted">{t("mods_downloads_desc")}</p>
    </div>
    <div class="row dl-links">
      {#if g3Bundle}
        <a class="btn" href={assetUrl(g3Bundle)} download="g3-fusion-zv902.zip"><Icon name="download" size={16} /> {t("mods_dl_g3")}</a>
      {/if}
      {#if n3Bundle}
        <a class="btn" href={assetUrl(n3Bundle)} download="g3-fusion-zv300.zip"><Icon name="download" size={16} /> {t("mods_dl_n3")}</a>
      {/if}
      {#if HAS_CAST_APK}
        <a class="btn primary" href={assetUrl("downloads/G3FusionCast.apk")} download="G3FusionCast.apk"><Icon name="download" size={16} /> {i18n.lang === "es" ? "G3 Fusion Cast (APK Android)" : "G3 Fusion Cast (Android APK)"}</a>
      {/if}
      {#if HAS_DESKTOP_WIN}
        <a class="btn primary" href={assetUrl("downloads/G3FusionDesktop-windows-x86_64.zip")} download="G3FusionDesktop-windows-x86_64.zip"><Icon name="download" size={16} /> {i18n.lang === "es" ? "G3 Fusion Desktop (Windows x64)" : "G3 Fusion Desktop (Windows x64)"}</a>
      {/if}
      {#if HAS_DESKTOP_LINUX}
        <a class="btn" href={assetUrl("downloads/G3FusionDesktop-linux-x86_64.tar.gz")} download="G3FusionDesktop-linux-x86_64.tar.gz"><Icon name="download" size={16} /> {i18n.lang === "es" ? "G3 Fusion Desktop (Linux x64)" : "G3 Fusion Desktop (Linux x64)"}</a>
      {/if}
      {#if HAS_RAVEN_ZIP}
        <a class="btn" href={assetUrl("downloads/raven-g3-standalone.zip")} download="raven-g3-standalone.zip"><Icon name="download" size={16} /> {t("mods_dl_raven")}</a>
      {/if}
    </div>
  </div>

  <details class="community-wrap">
    <summary>{t("mods_community_summary")}</summary>
    <div class="community-body">
      <ModCatalog {locals} browseAllWhenDisconnected />
    </div>
  </details>
</section>

<style>
  .page { padding-block: 32px 48px; gap: 24px; }
  .head { align-items: flex-end; gap: 16px; }
  .tight { gap: 6px; }
  .lede { max-width: 68ch; }
  .mod-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(320px, 100%), 1fr)); gap: 16px; }
  .mod-card { gap: 12px; }
  .mod-top { display: flex; gap: 12px; align-items: flex-start; }
  .ico { display: inline-grid; place-items: center; width: 42px; height: 42px; border-radius: 11px; background: var(--accent-soft); color: var(--accent); flex: none; }
  .title-col { display: grid; gap: 6px; min-width: 0; }
  .tight-row { gap: 8px; align-items: baseline; }
  .ver { font-size: 13px; font-weight: 600; }
  .badges { gap: 6px; }
  .desc { line-height: 1.5; }
  .cinema-banner { gap: 14px; border-color: color-mix(in srgb, var(--accent) 45%, var(--line)); }
  .cinema-cols { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(280px, 100%), 1fr)); gap: 12px; }
  .cinema-box { padding: 12px 14px; border-radius: 10px; background: var(--surface-2, rgba(255,255,255,0.03)); border: 1px solid var(--line); display: grid; gap: 6px; }
  .featured-apk { border-color: color-mix(in srgb, var(--accent) 55%, var(--line)); background: color-mix(in srgb, var(--accent) 8%, transparent); }
  .cinema-box h3 { font-size: 14px; margin: 0; }
  .guide { border-top: 1px solid var(--line); padding-top: 10px; }
  .guide summary { cursor: pointer; font-size: 13px; font-weight: 600; color: var(--accent); list-style: none; }
  .guide summary::-webkit-details-marker { display: none; }
  .guide summary::before { content: "▸ "; }
  .guide[open] summary::before { content: "▾ "; }
  .guide-body { display: grid; gap: 8px; margin-top: 8px; }
  .guide-steps { margin: 0; padding-left: 18px; display: grid; gap: 5px; line-height: 1.45; }
  .guide-ctl { margin: 0; padding: 6px 8px; border-radius: 6px; background: var(--accent-soft); }
  .guide-note { margin: 0; font-style: italic; }
  .downloads { gap: 14px; }
  .dl-links { gap: 10px; }
  .community-wrap { border: 1px solid var(--line); border-radius: var(--r); padding: 16px 20px; background: var(--surface); }
  .community-body { margin-top: 16px; display: grid; gap: 16px; }
</style>
