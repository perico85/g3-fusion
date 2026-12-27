<script lang="ts">
  import { onMount } from "svelte";
  import { asset, resolve } from "$app/paths";
  import { app, localMods } from "#web/app.svelte.ts";
  import { isAlpha, isCore, modMaturity } from "#core/mod/manifest.ts";
  import Icon from "#web/components/Icon.svelte";
  import ModCatalog from "#web/components/ModCatalog.svelte";
  import { t } from "#web/i18n.svelte.ts";
  import { modIcon } from "#web/mod-icons.ts";
  import { BUNDLES, HAS_RAVEN_ZIP } from "#web/site.ts";

  let loading = $state(true);
  let loadError = $state("");

  const bundledMods = $derived(
    (app.bundle?.meta.mods ?? [])
      .map((m) => m.manifest)
      .filter((m) => !isCore(m.id) && !isAlpha(m)),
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

  {#if loadError}
    <div class="note bad" role="alert">
      <Icon name="alert" />
      <span>{loadError}</span>
      <div><button onclick={loadBundled}>{t("mods_retry")}</button></div>
    </div>
  {:else if loading && !bundledMods.length}
    <p class="muted">{t("mods_loading")}</p>
  {:else if bundledMods.length}
    <div class="mod-grid">
      {#each bundledMods as m (m.id)}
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
          {#if m.description}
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
  .downloads { gap: 14px; }
  .dl-links { gap: 10px; }
  .community-wrap { border: 1px solid var(--line); border-radius: var(--r); padding: 16px 20px; background: var(--surface); }
  .community-body { margin-top: 16px; display: grid; gap: 16px; }
</style>
