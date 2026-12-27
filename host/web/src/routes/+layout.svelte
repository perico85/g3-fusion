<script lang="ts">
  import "../app.css";
  import { onMount } from "svelte";
  import { resolve } from "$app/paths";
  import { page } from "$app/state";
  import { app } from "#web/app.svelte.ts";
  import Icon from "#web/components/Icon.svelte";
  import UpdateNotice from "#web/components/UpdateNotice.svelte";
  import { connection } from "#web/connection.svelte.ts";
  import { firmwareWarning } from "#web/firmware.ts";
  import { i18n, LANGS, t, type Lang } from "#web/i18n.svelte.ts";
  import { COLORS, DARK } from "#web/pwa.ts";
  import { DISCORD_URL, IS_DEV, PREVIEW_PR, PREVIEW_TITLE, PREVIEW_URL, REPO_URL, SITE_URL, SOURCE, UPSTREAM_RAVEN_URL, UPSTREAM_TG_URL, VERSION } from "#web/site.ts";
  import { nextThemeMode, themeColorFor, themeLabel } from "#web/theme.ts";
  import { theme } from "#web/theme.svelte.ts";
  import { updates } from "#web/update.svelte.ts";
  let { children } = $props();

  onMount(() => {
    i18n.start();
    const stopTheme = theme.start();
    updates.idle = () => !app.g && !app.busy;   // nothing connected, nothing running: a switch costs nothing
    updates.busy = () => !!app.busy;
    void updates.start();
    return stopTheme;
  });
  const LEAVABLE = ["Connecting", "Reconnecting"];
  $effect(() => {
    if (!app.busy || LEAVABLE.includes(app.busy)) return;
    const guard = (e: BeforeUnloadEvent) => { e.preventDefault(); e.returnValue = ""; };
    addEventListener("beforeunload", guard);
    return () => removeEventListener("beforeunload", guard);
  });
  let explain = $state(typeof matchMedia === "undefined" || matchMedia("(min-width: 600px)").matches);
  let fwNoticeOpen = $state(typeof matchMedia === "undefined" || matchMedia("(min-width: 600px)").matches);
  const fwWarn = $derived(firmwareWarning(connection.fw, connection.connected));
  const here = (p: string) => page.url.pathname.endsWith(p) ? "page" : undefined;
  const running = $derived(connection.connected && app.running && !app.lost);
</script>

<svelte:head>
  <title>G3 Fusion</title>
  {#if theme.mode === "system"}
    <meta name="theme-color" media="(prefers-color-scheme: light)" content={SOURCE === "preview" ? COLORS.warnSoft : COLORS.bg} />
    <meta name="theme-color" media="(prefers-color-scheme: dark)" content={SOURCE === "preview" ? DARK.warnSoft : DARK.bg} />
  {:else}
    <meta name="theme-color" content={themeColorFor(theme.mode, SOURCE === "preview")} />
  {/if}
</svelte:head>

<div class="banners">
  {#if SOURCE === "preview"}
    <div class="preview" role="alert">
      <div class="wrap">
        <div class="pv-top"><Icon name="alert" size={18} /><span class="pv-head">
          {#if IS_DEV}
            <strong>Development build: latest branch, not a release.</strong>
          {:else}
            <strong>Unchecked code: a preview of
              {#if PREVIEW_URL}<a href={PREVIEW_URL} target="_blank" rel="noopener">pull request #{PREVIEW_PR}</a>{:else}a pull request{PREVIEW_PR ? ` (#${PREVIEW_PR})` : ""}{/if}.</strong>
            {#if PREVIEW_TITLE}<span class="pv-title" title={PREVIEW_TITLE}>{PREVIEW_TITLE}</span>{/if}
          {/if}
        </span></div>
        <span class="pv-body">Use <a href={SITE_URL}>g3fusion.pedritapps.com</a> for normal use. "Try" runs in RAM until the goggles restart.</span>
      </div>
    </div>
  {/if}
  <div class="fw-advisory" role="alert" data-testid="fw-1700-warning">
    <details class="wrap fw-advisory-in" bind:open={fwNoticeOpen}>
      <summary><Icon name="alert" size={20} /><strong>{t("fw1700_title")}</strong><span class="why">{t("fw1700_why")}</span></summary>
      <span class="fw-advisory-body">{t("fw1700_body")}</span>
    </details>
  </div>
  {#if fwWarn}
    <div class="fw" role="alert" data-testid="fw-warning">
      <details class="wrap fw-in" bind:open={explain}>
        <summary><Icon name="alert" size={24} /><strong>{fwWarn.title}: {t("fw_warn_suffix")}</strong><span class="why">{t("fw1700_why")}</span></summary>
        <span>{fwWarn.body}</span>
      </details>
    </div>
  {/if}
</div>

<header class="top">
  <div class="wrap top-in">
    <a class="brand" href={resolve("/")}>
      <svg viewBox="66 132 380 248" width="46" height="30" aria-hidden="true"><defs><linearGradient id="brand" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="var(--accent)"/><stop offset="1" stop-color="var(--accent-2)"/></linearGradient></defs><circle cx="190" cy="256" r="104" fill="none" stroke="url(#brand)" stroke-width="40"/><circle cx="190" cy="256" r="38" fill="var(--accent)"/><circle cx="322" cy="256" r="104" fill="none" stroke="url(#brand)" stroke-width="40" opacity="0.45"/></svg>
      G3 Fusion
    </a>
    <a class="app" href={resolve("/app")} aria-current={here("/app/") || here("/app/install/")}>
      <Icon name={connection.connected ? "monitor" : "plug"} size={18} /> {t("nav_app")}
      {#if running}<span class="dot live" title={t("nav_running")}></span><span class="sr">({t("nav_running")})</span>{/if}
    </a>
    <nav class="row">
      <a href={resolve("/mods")} aria-current={here("/mods/")}>{t("nav_mods")}</a>
      <a class="hide-xs" href={resolve("/about")} aria-current={here("/about/")}>{t("nav_about")}</a>
      <label class="lang-wrap" aria-label={t("nav_lang_aria")}>
        <Icon name="globe" size={15} />
        <select
          class="lang-select"
          aria-label={t("nav_lang_aria")}
          value={i18n.lang}
          onchange={(e) => i18n.set(e.currentTarget.value as Lang)}
        >
          {#each LANGS as l (l.code)}
            <option value={l.code}>{l.label}</option>
          {/each}
        </select>
      </label>
      <button
        type="button"
        class="theme-btn ghost"
        onclick={() => theme.cycle()}
        aria-label={`Theme: ${themeLabel(theme.mode)} (switch to ${themeLabel(nextThemeMode(theme.mode))})`}
        title={`Theme: ${themeLabel(theme.mode)} (switch to ${themeLabel(nextThemeMode(theme.mode))})`}
      >
        <Icon name={theme.mode === "light" ? "sun" : theme.mode === "dark" ? "moon" : "contrast"} size={18} />
      </button>
    </nav>
  </div>
</header>

<main>{@render children()}</main>

<footer>
  <div class="wrap foot">
    <div class="cols">
      <div class="col">
        <h3>{t("foot_project")}</h3>
        <ul>
          <li><a href={resolve("/app")}>{t("nav_app")}</a></li>
          <li><a href={resolve("/mods")}>{t("nav_mods")}</a></li>
          <li><a href={resolve("/about")}>{t("foot_about")}</a></li>
        </ul>
      </div>
      <div class="col">
        <h3>{t("foot_source")}</h3>
        <ul>
          <li><a href={REPO_URL}>g3-fusion <span class="muted">· {t("foot_repo_desc")}</span></a></li>
          <li><a href="https://github.com/tinkerglass-org/eyepiece-pc">eyepiece-pc <span class="muted">· {t("foot_eyepiece_desc")}</span></a></li>
          <li><a href={UPSTREAM_TG_URL}>tinkerglass</a> &amp; <a href={UPSTREAM_RAVEN_URL}>raven</a> <span class="muted">· {t("foot_upstream_desc")}</span></li>
        </ul>
      </div>
      <div class="col">
        <h3>{t("foot_community")}</h3>
        <ul>
          <li><a class="ext" href={DISCORD_URL}><Icon name="discord" size={16} /> Discord <span class="muted">· {t("foot_discord_desc")}</span></a></li>
          <li><a class="ext" href="{REPO_URL}/issues"><Icon name="github" size={16} /> Issues <span class="muted">· {t("foot_issues_desc")}</span></a></li>
        </ul>
      </div>
    </div>
    <!-- toolya's attribution must stay in the footer (AGPL section 7(b), see NOTICE) -->
    <p class="fine muted">
      <span>
        G3 Fusion ({VERSION}) <a class="plain" href="{REPO_URL}/blob/main/LICENSE">{t("foot_fine_pre")}</a>
        <a class="plain" href={UPSTREAM_TG_URL}>tinkerglass</a> &amp; <a class="plain" href={UPSTREAM_RAVEN_URL}>raven</a>,
        {t("foot_fine_mid")} - <a class="plain" href="https://toolya.dev">https://toolya.dev</a> and
        <a class="plain" href="https://github.com/grom-labs/natartos">natartos</a>,
        {t("foot_fine_post")}
      </span>
    </p>
  </div>
</footer>

<UpdateNotice />

<style>
  .banners { position: sticky; top: 0; z-index: 10; }
  .preview { background: var(--warn-soft); color: var(--ink); font-size: 15px; padding-block: 8px; border-bottom: 3px solid var(--warn); }
  .preview a { color: inherit; text-decoration: underline; }
  .preview .pv-top { padding-block: 4px; display: flex; gap: 8px; align-items: center; color: var(--ink); }
  .preview .pv-top :global(svg) { color: var(--warn); flex: none; }
  .preview span { display: block; padding-bottom: 4px; }
  .preview .pv-body { padding-left: 26px; }
  .preview .pv-head { display: flex; flex-direction: column; min-width: 0; padding-bottom: 0; }
  .preview .pv-title { padding-bottom: 0; font-size: 0.93em; color: var(--muted); overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .fw { background: var(--warn); color: var(--surface); padding-block: 12px; box-shadow: 0 4px 14px rgb(0 0 0 / 0.15); }
  .fw summary { display: flex; gap: 12px; align-items: center; font-weight: inherit; list-style: none; }
  .fw summary::-webkit-details-marker { display: none; }
  .fw summary :global(svg) { flex: none; }
  .fw .why { margin-left: auto; padding: 0 0 0 8px; font-size: 13.5px; text-decoration: underline; }
  .fw details[open] .why { display: none; }
  .fw strong { font-size: 16.5px; }
  .fw span { display: block; font-size: 14px; max-width: 90ch; padding: 4px 0 2px 36px; }
  .fw-advisory { background: var(--bad-soft); color: var(--ink); font-size: 14.5px; padding-block: 10px; border-bottom: 3px solid var(--bad); }
  .fw-advisory summary { display: flex; gap: 10px; align-items: center; font-weight: inherit; list-style: none; }
  .fw-advisory summary::-webkit-details-marker { display: none; }
  .fw-advisory summary :global(svg) { color: var(--bad); flex: none; }
  .fw-advisory .why { margin-left: auto; padding: 0 0 0 8px; font-size: 13.5px; text-decoration: underline; color: var(--bad); }
  .fw-advisory details[open] .why { display: none; }
  .fw-advisory strong { font-size: 15.5px; }
  .fw-advisory-body { display: block; font-size: 14px; max-width: 90ch; padding: 4px 0 2px 30px; }
  .top { border-bottom: 1px solid var(--line); background: color-mix(in srgb, var(--surface) 82%, transparent); backdrop-filter: blur(10px) saturate(1.4); }
  .top-in { display: grid; grid-template-columns: 1fr auto 1fr; align-items: center; gap: 16px; padding-block: 12px; }
  .brand { display: inline-flex; gap: 10px; align-items: center; font-weight: 760; font-size: 19px; color: var(--ink); text-decoration: none; letter-spacing: -0.02em; justify-self: start; white-space: nowrap; }
  nav { gap: 4px; justify-self: end; flex-wrap: nowrap; }
  nav a { color: var(--muted); text-decoration: none; font-weight: 600; padding: 8px 10px; border-radius: 8px; transition: background-color 0.15s, color 0.15s; white-space: nowrap; }
  nav a:hover { color: var(--ink); background: var(--accent-soft); }
  nav a[aria-current="page"] { color: var(--accent); background: var(--accent-soft); }
  .lang-wrap { display: inline-flex; align-items: center; gap: 4px; padding: 0 6px 0 8px; height: 34px; border-radius: 8px; border: 1px solid var(--line); background: var(--surface-2); color: var(--muted); }
  .lang-select { border: none; background: transparent; color: var(--ink); font: 650 12.5px/1 var(--f-ui); padding: 2px 2px 2px 0; min-height: 0; cursor: pointer; }
  .lang-select:focus-visible { outline: none; }
  .lang-wrap:has(.lang-select:focus-visible) { outline: 2px solid var(--accent); outline-offset: 1px; }
  .theme-btn { width: 36px; height: 36px; min-height: 0; padding: 0; border-radius: 8px; color: var(--muted); }
  .app { position: relative; display: inline-flex; align-items: center; gap: 8px; padding: 10px 24px; border-radius: 999px; font-weight: 720; font-size: 16px; text-decoration: none;
    background: var(--accent) var(--grad); color: var(--accent-ink); box-shadow: inset 0 1px 0 rgb(255 255 255 / 0.2), var(--glow);
    transition: box-shadow 0.2s, transform 0.15s, filter 0.15s; white-space: nowrap; }
  .app:hover { filter: brightness(1.08) saturate(1.1); transform: translateY(-1px); }
  .app:active { transform: translateY(0); }
  .app[aria-current="page"] { box-shadow: 0 0 0 3px var(--surface), 0 0 0 5px var(--accent), var(--glow); }
  .app .dot { position: absolute; top: 3px; right: 3px; color: var(--live-dot); width: 10px; height: 10px; outline: 2px solid rgb(255 255 255 / 0.9); }
  .sr { position: absolute; width: 1px; height: 1px; overflow: hidden; clip-path: inset(50%); white-space: nowrap; }
  main { min-height: 62vh; }
  footer { border-top: 1px solid var(--line); margin-top: 56px; background: linear-gradient(180deg, var(--surface-2), var(--bg) 70%); position: relative; }
  footer::before { content: ""; position: absolute; inset: -1px 0 auto; height: 2px; background: var(--grad); opacity: 0.7; }
  .foot { padding-block: 32px 36px; display: grid; gap: 24px; }
  .cols { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(210px, 100%), 1fr)); gap: 24px; }
  .col h3 { font-size: 12px; letter-spacing: 0.1em; text-transform: uppercase; color: var(--muted); font-weight: 650; margin-bottom: 10px; }
  .col ul { list-style: none; margin: 0; padding: 0; display: grid; gap: 6px; }
  .col a { text-decoration: none; font-weight: 580; }
  .col a:hover { text-decoration: underline; }
  .col .muted { font-weight: 400; }
  .col .ext { display: inline-flex; align-items: center; gap: 7px; }
  .fine a.plain { color: inherit; text-decoration: none; }
  .fine a.plain:hover { text-decoration: underline; }
  .fine { width: 100%; max-width: none; font-size: 12.5px; padding-top: 16px; border-top: 1px solid var(--line); }
  .fine > span { display: block; max-width: 90ch; margin-inline: auto; text-align: center; }
  @media (max-width: 680px) {
    .preview { font-size: 14px; padding-block: 4px; }
    .fw { padding-block: 10px; }
    .fw strong { font-size: 15px; }
    .fw span { font-size: 13.5px; }
    .fw summary { min-height: 44px; }
    .fw-advisory { padding-block: 6px; }
    .fw-advisory strong { font-size: 14.5px; }
    .fw-advisory-body { font-size: 13.5px; }
    .fw-advisory summary { min-height: 44px; }
    .top-in { padding-block: 8px; gap: 8px; }
    .brand, nav a, .app { min-height: 42px; display: inline-flex; align-items: center; }
    .brand { font-size: 0; gap: 0; }
    nav a { padding-inline: 8px; }
    .theme-btn { width: 40px; height: 40px; }
    .app { padding-inline: 16px; font-size: 15px; }
  }
  @media (max-width: 460px) { .hide-xs { display: none !important; } }
</style>
