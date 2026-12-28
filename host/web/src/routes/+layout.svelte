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
  import { CASA_URL, IS_DEV, PREVIEW_PR, PREVIEW_TITLE, PREVIEW_URL, REPO_URL, SITE_URL, SOURCE, UPSTREAM_RAVEN_URL, UPSTREAM_TG_URL, VERSION } from "#web/site.ts";
  import { nextThemeMode, themeColorFor, themeLabel } from "#web/theme.ts";
  import { theme } from "#web/theme.svelte.ts";
  import { updates } from "#web/update.svelte.ts";
  let { children } = $props();

  onMount(() => {
    i18n.start();
    // Default first-time visitors to dark cockpit mode unless they explicitly picked light/system
    try {
      if (!localStorage.getItem("tg.theme")) {
        document.documentElement.dataset.theme = "dark";
        theme.mode = "dark";
      }
    } catch { /* private mode */ }
    const stopTheme = theme.start();
    updates.idle = () => !app.g && !app.busy;
    updates.busy = () => !!app.busy;
    const stopUpdates = updates.start();
    return () => { stopTheme(); stopUpdates(); };
  });

  const LEAVABLE = ["Connecting", "Reconnecting"];
  $effect(() => {
    if (!app.busy || LEAVABLE.includes(app.busy)) return;
    const guard = (e: BeforeUnloadEvent) => { e.preventDefault(); e.returnValue = ""; };
    addEventListener("beforeunload", guard);
    return () => removeEventListener("beforeunload", guard);
  });

  let explain = $state(typeof matchMedia === "undefined" || matchMedia("(min-width: 600px)").matches);
  let fwNoticeOpen = $state(false);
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
      <div class="wrap pv-row">
        <Icon name="alert" size={16} />
        <strong>{IS_DEV ? "Dev build" : `Preview #${PREVIEW_PR ?? ""}`}{PREVIEW_TITLE ? `: ${PREVIEW_TITLE}` : ""}</strong>
        {#if PREVIEW_URL}<a href={PREVIEW_URL} target="_blank" rel="noopener">PR</a>{/if}
        <span class="muted">· Production: <a href={SITE_URL}>g3fusion.pedritapps.com</a></span>
      </div>
    </div>
  {/if}
  <div class="fw-advisory" role="alert" data-testid="fw-1700-warning">
    <details class="wrap fw-advisory-in" bind:open={fwNoticeOpen}>
      <summary>
        <Icon name="alert" size={16} />
        <strong>{t("fw1700_title")}</strong>
        <span class="why mono">{t("fw1700_why")}</span>
      </summary>
      <span class="fw-advisory-body">{t("fw1700_body")}</span>
    </details>
  </div>
  {#if fwWarn}
    <div class="fw" role="alert" data-testid="fw-warning">
      <details class="wrap fw-in" bind:open={explain}>
        <summary><Icon name="alert" size={20} /><strong>{fwWarn.title}: {t("fw_warn_suffix")}</strong><span class="why">{t("fw1700_why")}</span></summary>
        <span>{fwWarn.body}</span>
      </details>
    </div>
  {/if}
</div>

<header class="top">
  <div class="wrap top-in">
    <a class="brand" href={resolve("/")}>
      <svg class="mark" viewBox="0 0 64 40" width="38" height="24" aria-hidden="true">
        <defs>
          <linearGradient id="g3mark" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stop-color="var(--accent)" />
            <stop offset="1" stop-color="var(--accent-2)" />
          </linearGradient>
        </defs>
        <rect x="2" y="4" width="60" height="32" rx="13" fill="none" stroke="url(#g3mark)" stroke-width="4" />
        <path d="M24 36c3-6 5-8 8-8s5 2 8 8" fill="none" stroke="var(--accent)" stroke-width="3.5" stroke-linecap="round" />
        <rect x="11" y="13" width="16" height="10" rx="5" fill="url(#g3mark)" />
        <rect x="37" y="13" width="16" height="10" rx="5" fill="url(#g3mark)" opacity="0.32" />
        <circle cx="45" cy="18" r="2.6" fill="var(--accent-2)" />
      </svg>
      <span class="brand-text">G3 <span>FUSION</span></span>
    </a>

    <nav class="nav-right">
      <a class="nav-link" href={resolve("/mods")} aria-current={here("/mods/")}>{t("nav_mods")}</a>
      <a class="nav-link hide-xs" href={resolve("/about")} aria-current={here("/about/")}>{t("nav_about")}</a>

      <div class="lang-pills" role="group" aria-label={t("nav_lang_aria")}>
        {#each LANGS as l (l.code)}
          <button
            type="button"
            class="lang-pill"
            class:on={i18n.lang === l.code}
            onclick={() => i18n.set(l.code as Lang)}
            aria-pressed={i18n.lang === l.code}
            title={l.name}
          >{l.label}</button>
        {/each}
      </div>

      <button
        type="button"
        class="theme-btn ghost"
        onclick={() => theme.cycle()}
        aria-label={`Theme: ${themeLabel(theme.mode)} (switch to ${themeLabel(nextThemeMode(theme.mode))})`}
        title={`Theme: ${themeLabel(theme.mode)}`}
      >
        <Icon name={theme.mode === "light" ? "sun" : theme.mode === "dark" ? "moon" : "contrast"} size={17} />
      </button>

      <a class="flash-cta" href={resolve("/app")} aria-current={here("/app/") || here("/app/install/")}>
        <Icon name={connection.connected ? "monitor" : "plug"} size={16} />
        <span>{t("nav_app")}</span>
        {#if running}<span class="dot live" title={t("nav_running")}></span>{/if}
      </a>
    </nav>
  </div>
</header>

<main>{@render children()}</main>

<footer>
  <div class="wrap foot">
    <div class="foot-top">
      <div class="foot-brand">
        <span class="brand-text">G3 <span>FUSION</span></span>
        <span class="mono small muted">{VERSION}</span>
      </div>
      <div class="foot-links">
        <a href={resolve("/app")}>{t("nav_app")}</a>
        <a href={resolve("/mods")}>{t("nav_mods")}</a>
        <a href={resolve("/about")}>{t("foot_about")}</a>
        <a href={REPO_URL} class="ext"><Icon name="github" size={15} /> GitHub</a>
        <a href="{REPO_URL}/releases/tag/desktop-v1.0.0">G3 Fusion Desktop</a>
        <a href={CASA_URL}>{t("foot_casa_desc")}</a>
      </div>
    </div>
    <!-- AGPL-3.0 section 7(b) upstream attribution (toolya / natartos / Tinkerglass / Raven) -->
    <p class="fine muted">
      {t("foot_fine_pre")} ({VERSION}) <a class="plain" href="{REPO_URL}/blob/main/LICENSE">{t("foot_fine_mid")}</a>
      (<a class="plain" href="https://toolya.dev">https://toolya.dev</a>),
      <a class="plain" href={UPSTREAM_TG_URL}>Tinkerglass</a>,
      <a class="plain" href={UPSTREAM_RAVEN_URL}>Raven</a>,
      <a class="plain" href="https://github.com/grom-labs/natartos">natartos</a> — {t("foot_fine_post")}
    </p>
  </div>
</footer>

<UpdateNotice />

<style>
  .banners { position: sticky; top: 0; z-index: 20; }
  .preview { background: var(--warn-soft); color: var(--ink); font-size: 13.5px; padding-block: 6px; border-bottom: 1px solid var(--warn); }
  .pv-row { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; }
  .fw { background: var(--warn); color: var(--surface); padding-block: 10px; }
  .fw summary { display: flex; gap: 10px; align-items: center; list-style: none; }
  .fw summary::-webkit-details-marker { display: none; }
  .fw .why { margin-left: auto; font-size: 12.5px; text-decoration: underline; }
  .fw span { display: block; font-size: 13.5px; padding: 4px 0 0 30px; }

  .fw-advisory { background: var(--bad-soft); color: var(--ink); font-size: 13px; padding-block: 7px; border-bottom: 1px solid color-mix(in srgb, var(--bad) 45%, transparent); }
  .fw-advisory summary { display: flex; gap: 8px; align-items: center; list-style: none; }
  .fw-advisory summary::-webkit-details-marker { display: none; }
  .fw-advisory summary :global(svg) { color: var(--bad); flex: none; }
  .fw-advisory .why { margin-left: auto; font-size: 11.5px; color: var(--bad); text-decoration: underline; }
  .fw-advisory details[open] .why { display: none; }
  .fw-advisory-body { display: block; font-size: 13px; color: var(--muted); padding: 4px 0 2px 24px; max-width: 85ch; }

  .top { border-bottom: 1px solid var(--line); background: color-mix(in srgb, var(--bg) 86%, transparent); backdrop-filter: blur(12px); }
  .top-in { display: flex; align-items: center; justify-content: space-between; gap: 12px; padding-block: 11px; }
  .brand { display: inline-flex; gap: 10px; align-items: center; color: var(--ink); text-decoration: none; flex: none; }
  .brand-text { font-weight: 850; font-size: 17px; letter-spacing: 0.04em; text-transform: uppercase; }
  .brand-text span { color: var(--accent); }
  .nav-right { display: flex; align-items: center; gap: 6px; flex-wrap: nowrap; }
  .nav-link { color: var(--muted); text-decoration: none; font-weight: 620; font-size: 14px; padding: 7px 10px; border-radius: 7px; white-space: nowrap; }
  .nav-link:hover { color: var(--ink); background: var(--surface-2); }
  .nav-link[aria-current="page"] { color: var(--accent); background: var(--accent-soft); }

  .lang-pills { display: inline-flex; background: var(--surface-2); border: 1px solid var(--line); border-radius: 7px; padding: 2px; gap: 2px; }
  .lang-pill { min-height: 26px; padding: 0 7px; border: none; background: transparent; color: var(--muted); font: 700 11px/1 var(--f-mono); border-radius: 5px; }
  .lang-pill:hover { color: var(--ink); }
  .lang-pill.on { background: var(--surface); color: var(--accent); box-shadow: 0 1px 2px rgb(0 0 0 / 0.25); }

  .theme-btn { width: 34px; height: 34px; min-height: 0; padding: 0; border-radius: 7px; color: var(--muted); }
  .flash-cta {
    position: relative;
    display: inline-flex;
    align-items: center;
    gap: 7px;
    padding: 8px 16px;
    border-radius: 8px;
    font-weight: 740;
    font-size: 14px;
    text-decoration: none;
    background: var(--accent) var(--grad);
    color: var(--accent-ink);
    box-shadow: var(--glow);
    white-space: nowrap;
    transition: transform 0.14s, filter 0.14s;
  }
  .flash-cta:hover { filter: brightness(1.07); transform: translateY(-1px); color: var(--accent-ink); }
  .flash-cta[aria-current="page"] { box-shadow: 0 0 0 2px var(--bg), 0 0 0 4px var(--accent); }
  .flash-cta .dot { width: 8px; height: 8px; color: var(--live-dot); }

  main { min-height: 66vh; }
  footer { border-top: 1px solid var(--line); margin-top: 64px; background: var(--surface); }
  .foot { padding-block: 26px 30px; display: grid; gap: 16px; }
  .foot-top { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 14px 24px; }
  .foot-brand { display: flex; align-items: baseline; gap: 10px; }
  .foot-links { display: flex; flex-wrap: wrap; gap: 10px 18px; align-items: center; font-size: 13.5px; }
  .foot-links a { color: var(--muted); text-decoration: none; font-weight: 580; }
  .foot-links a:hover { color: var(--accent); }
  .foot-links .ext { display: inline-flex; align-items: center; gap: 5px; }
  .fine { font-size: 12px; padding-top: 14px; border-top: 1px solid var(--line); line-height: 1.55; }
  .fine a.plain { color: inherit; text-decoration: underline; text-decoration-color: var(--line-strong); }
  .fine a.plain:hover { color: var(--ink); }

  @media (max-width: 720px) {
    .brand-text { font-size: 15px; }
    .lang-pill { padding: 0 5px; font-size: 10.5px; }
    .flash-cta { padding: 8px 12px; font-size: 13.5px; }
  }
  @media (max-width: 520px) {
    .hide-xs { display: none !important; }
    .brand-text { display: none; }
    .top-in { gap: 6px; padding-block: 9px; }
    .nav-right { gap: 4px; }
    .nav-link { font-size: 13px; padding: 6px 6px; }
    .lang-pill { padding: 0 4px; font-size: 10px; min-height: 24px; }
    .theme-btn { width: 30px; height: 30px; }
    .flash-cta { padding: 7px 10px; font-size: 12.5px; gap: 5px; }
  }
</style>
