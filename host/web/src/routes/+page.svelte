<script lang="ts">
  import { asset, resolve } from "$app/paths";
  import FeatureShowcasePair from "#web/components/FeatureShowcasePair.svelte";
  import GogglesPreview from "#web/components/GogglesPreview.svelte";
  import Icon, { type IconName } from "#web/components/Icon.svelte";
  import LauncherShowcase from "#web/components/LauncherShowcase.svelte";
  import OsmoGesturesSpotlight from "#web/components/OsmoGesturesSpotlight.svelte";
  import { i18n, t } from "#web/i18n.svelte.ts";
  import { compareModNames } from "#web/mod-catalog.ts";
  import { HAS_CAST_APK, REPO_URL } from "#web/site.ts";

  const assetUrl = (p: string) => (asset as (x: string) => string)(p);

  type ModCategory = "all" | "cockpit" | "video" | "media" | "style";
  let headset = $state<"g3" | "n3">("g3");
  let category = $state<ModCategory>("all");

  type ModSpec = {
    icon: IconName;
    id: string;
    name: string;
    version: string;
    tag: string;
    desc: string;
    cat: Exclude<ModCategory, "all">;
    g3: boolean;
    n3: boolean;
    highlight?: boolean;
  };

  // Complete catalog of all 18 bundled G3 Fusion modules (sorted alphabetically via compareModNames).
  const MODS = $derived<ModSpec[]>([
    { icon: "plane",   id: "aircraft_list",    name: t("mod_aircraft_name"),   version: "v1.1.2", tag: "CLEAN MENU",                 desc: t("mod_aircraft_desc"),   cat: "cockpit", g3: true, n3: false },
    { icon: "radio",   id: "analog",           name: t("mod_analog_name"),     version: "v0.9.1", tag: "5.8 GHz MRC · CSV LOG",      desc: t("mod_analog_desc"),     cat: "video",   g3: true, n3: false, highlight: true },
    { icon: "image",   id: "background",       name: t("mod_bg_name"),         version: "v4.7.0", tag: "1920×1080 · G3 + N3",        desc: t("mod_bg_desc"),         cat: "style",   g3: true, n3: true },
    { icon: "bolt",    id: "kb_headphones",    name: t("mod_headphones_name"), version: "v0.6.1", tag: "BT A2DP · AVRCP + BLE COEX", desc: t("mod_headphones_desc"), cat: "media",   g3: true, n3: false, highlight: true },
    { icon: "play",    id: "cinema_player",    name: t("mod_cinema_name"),     version: "v0.1.1", tag: "microSD · 2D / 3D SBS",      desc: t("mod_cinema_desc"),     cat: "media",   g3: true, n3: false },
    { icon: "radio",   id: "fpvos",            name: t("mod_fpvos_name"),      version: "v0.1.1", tag: "BETAFPV P1 · 100 FPS · CSV", desc: t("mod_fpvos_desc"),      cat: "video",   g3: true, n3: false, highlight: true },
    { icon: "play",    id: "cockpit_launcher", name: t("mod_launcher_name"),   version: "v0.1.6", tag: "BOOT HOME · 7 TABS",         desc: t("mod_launcher_desc"),   cat: "cockpit", g3: true, n3: false, highlight: true },
    { icon: "goggles", id: "head_gestures",    name: t("mod_gestures_name"),   version: "v0.1.7", tag: "IMU 100 Hz · OSMO + MUSIC",  desc: t("mod_gestures_desc"),   cat: "cockpit", g3: true, n3: false, highlight: true },
    { icon: "play",    id: "music_player",     name: t("mod_music_name"),      version: "v0.1.1", tag: "QUICK DRAWER · O4+P1 DVR",   desc: t("mod_music_desc"),      cat: "media",   g3: true, n3: false, highlight: true },
    { icon: "wifi",    id: "network",          name: t("mod_network_name"),    version: "v0.3.1", tag: "2.4 / 5 GHz HOTSPOT",        desc: t("mod_network_desc"),    cat: "video",   g3: true, n3: false },
    { icon: "type",    id: "osd_fonts",        name: t("mod_osd_name"),        version: "v0.4.0", tag: "BETAFLIGHT / INAV",          desc: t("mod_osd_desc"),        cat: "style",   g3: true, n3: false },
    { icon: "camera",  id: "osmo_action",      name: t("mod_osmo_name"),       version: "v0.1.8", tag: "NATIVE BLE · BT COEX",       desc: t("mod_osmo_desc"),       cat: "media",   g3: true, n3: false, highlight: true },
    { icon: "radio",   id: "twotoz_analog",    name: t("mod_raven_name"),      version: "QUADFUSION", tag: "5.8 GHz ALT",            desc: t("mod_raven_desc"),      cat: "video",   g3: true, n3: false },
    { icon: "goggles", id: "realview_wide",    name: t("mod_realview_name"),   version: "v0.6.0", tag: "WIDE 54°×43° FOV",           desc: t("mod_realview_desc"),   cat: "video",   g3: true, n3: false },
    { icon: "monitor", id: "pcdisplay",        name: t("mod_pc_name"),         version: "v0.8.4", tag: "5 GHz CAST APK · 100 Hz",    desc: t("mod_pc_desc"),         cat: "media",   g3: true, n3: false, highlight: true },
    { icon: "cast",    id: "screencast",       name: t("mod_cast_name"),       version: "v0.5.1", tag: "USB / WI-FI STREAM",         desc: t("mod_cast_desc"),       cat: "video",   g3: true, n3: false },
    { icon: "bolt",    id: "sounds",           name: t("mod_sounds_name"),     version: "v1.4.0", tag: "9 PACKS · 5 CHIMES",         desc: t("mod_sounds_desc"),     cat: "style",   g3: true, n3: false },
    { icon: "sparkle", id: "themes",           name: t("mod_themes_name"),     version: "v1.2.0", tag: "14 OLED · G3 + N3",          desc: t("mod_themes_desc"),     cat: "style",   g3: true, n3: true },
  ]);

  const headsetMods = $derived(MODS.filter((m) => (headset === "g3" ? m.g3 : m.n3)));

  const visibleMods = $derived(
    headsetMods
      .filter((m) => category === "all" || m.cat === category)
      .sort((a, b) => compareModNames(a.name, b.name, i18n.lang) || a.id.localeCompare(b.id)),
  );

  const CATEGORIES = $derived<{ id: ModCategory; label: string }[]>([
    { id: "all",     label: t("hw_cat_all") },
    { id: "media",   label: t("hw_cat_media") },
    { id: "cockpit", label: t("hw_cat_cockpit") },
    { id: "video",   label: t("hw_cat_video") },
    { id: "style",   label: t("hw_cat_style") },
  ]);

  function selectHeadset(next: "g3" | "n3") {
    headset = next;
    category = "all";
  }

  const safety = $derived<{ icon: IconName; title: string; text: string }[]>([
    { icon: "shield", title: t("safe1_title"), text: t("safe1_text") },
    { icon: "power", title: t("safe2_title"), text: t("safe2_text") },
    { icon: "refresh", title: t("safe3_title"), text: t("safe3_text") },
    { icon: "trash", title: t("safe4_title"), text: t("safe4_text") },
  ]);
</script>

<svelte:head>
  <title>{t("home_title")}</title>
  <meta name="description" content={t("home_desc")} />
</svelte:head>

<section class="hero">
  <div class="wrap hero-grid">
    <div class="hero-copy">
      <span class="eyebrow">{t("hero_eyebrow")}</span>
      <h1>{t("hero_h1_pre")}<span class="grad-text">{t("hero_h1_grad")}</span></h1>
      <p class="lede">{t("hero_lede")}</p>

      <div class="spec-pills mono">
        <span class="pill ok">G3 · 01.00.1600 · 18 MODS</span>
        <span class="pill accent">N3 · 01.00.0900 · 2 MODS</span>
        <span class="pill idle">100% REVERSIBLE</span>
      </div>

      <div class="row cta">
        <a class="btn primary big" href={resolve("/app")}><Icon name="plug" size={18} /> {t("hero_cta_app")}</a>
        <a class="btn big" href={resolve("/mods")}>{t("hero_cta_mods")}</a>
        {#if HAS_CAST_APK}
          <a class="btn big apk-btn" href={assetUrl("downloads/G3FusionCast.apk")} download="G3FusionCast.apk">
            <Icon name="download" size={17} /> {t("hero_cta_apk")}
          </a>
        {/if}
      </div>

      <p class="small muted">{t("hero_browsers")} <a href={REPO_URL}>GitHub</a>.</p>
    </div>

    <div class="hero-stage">
      <GogglesPreview />
    </div>
  </div>
</section>

<OsmoGesturesSpotlight />

<LauncherShowcase />

<FeatureShowcasePair />

<section class="wrap block catalog-sec" id="modules">
  <div class="sec-head">
    <div class="stack tight">
      <span class="eyebrow">A → Z · {headsetMods.length} {headset === "g3" ? "G3" : "N3"} {t("nav_mods").toUpperCase()}</span>
      <h2>{t("hw_heading")}</h2>
      <p class="muted lede-sm">{t("hw_sub")}</p>
    </div>
    <div class="hw-tabs" role="tablist" aria-label={t("hw_heading")}>
      <button type="button" role="tab" aria-selected={headset === "g3"} class:active={headset === "g3"} onclick={() => selectHeadset("g3")}>
        <span class="hw-name">DJI Goggles 3</span>
        <span class="mono hw-code">zv902 · 01.00.1600 · 18 mods</span>
      </button>
      <button type="button" role="tab" aria-selected={headset === "n3"} class:active={headset === "n3"} onclick={() => selectHeadset("n3")}>
        <span class="hw-name">DJI Goggles N3</span>
        <span class="mono hw-code">zv300 · 01.00.0900 · 2 mods</span>
      </button>
    </div>
  </div>

  <div class="hw-banner">
    <div class="row">
      <span class="pill {headset === 'g3' ? 'ok' : 'warn'}">{headset === "g3" ? t("hw_g3_tag") : t("hw_n3_tag")}</span>
      <span class="mono small muted">{headset === "g3" ? t("hw_g3_meta") : t("hw_n3_meta")}</span>
    </div>
    <a class="btn primary" href={resolve("/app")}>
      <Icon name="download" size={16} /> {t("hw_flash_btn")} {headset === "g3" ? "Goggles 3" : "Goggles N3"}
    </a>
  </div>

  {#if headset === "g3"}
    <div class="cat-bar" role="tablist" aria-label="Module categories">
      {#each CATEGORIES as c (c.id)}
        {@const count = c.id === "all" ? headsetMods.length : headsetMods.filter((m) => m.cat === c.id).length}
        <button
          type="button"
          role="tab"
          class="cat-pill"
          class:active={category === c.id}
          aria-selected={category === c.id}
          onclick={() => (category = c.id)}
        >
          <span>{c.label}</span>
          <span class="cat-count mono">{count}</span>
        </button>
      {/each}
    </div>
  {/if}

  <div class="mod-matrix">
    {#each visibleMods as m (m.id)}
      <article class="card mod-tile" class:highlighted={m.highlight}>
        <div class="mod-tile-head">
          <span class="ico"><Icon name={m.icon} size={20} /></span>
          <div class="stack micro title-wrap">
            <div class="title-row">
              <h3>{m.name}</h3>
              <span class="ver-tag mono">{m.version}</span>
            </div>
            <span class="mono tag-sm">{m.tag}</span>
          </div>
        </div>
        <p class="small muted mod-desc">{m.desc}</p>
        <div class="mod-foot mono">
          <div class="row hw-badges">
            <span class="hw-chip">G3</span>
            {#if m.n3}<span class="hw-chip n3">N3</span>{/if}
          </div>
          <a class="guide-link" href={resolve("/mods")}>{t("hw_guide_link")} →</a>
        </div>
      </article>
    {/each}
  </div>
</section>

<section class="wrap block">
  <div class="split-info">
    <div class="card flow-card">
      <h2>{t("flow_heading")}</h2>
      <ol class="steps">
        <li><span class="step-num mono">01</span><div><h3>{t("step1_title")}</h3><p class="small muted">{t("step1_text")}</p></div></li>
        <li><span class="step-num mono">02</span><div><h3>{t("step2_title")}</h3><p class="small muted">{t("step2_text")}</p></div></li>
        <li><span class="step-num mono">03</span><div><h3>{t("step3_title")}</h3><p class="small muted">{t("step3_text")}</p></div></li>
      </ol>
    </div>

    <div class="card safety-card">
      <h2>{t("safe_heading")}</h2>
      <div class="safe-grid">
        {#each safety as s (s.icon)}
          <div class="safe-item">
            <span class="safe-ico"><Icon name={s.icon} size={18} /></span>
            <div>
              <h3>{s.title}</h3>
              <p class="small muted">{s.text}</p>
            </div>
          </div>
        {/each}
      </div>
    </div>
  </div>
</section>

<section class="wrap block">
  <div class="card req-card">
    <div class="row between">
      <h3>{t("need_heading")}</h3>
      <a class="small mono" href={REPO_URL}>perico85/g3-fusion ↗</a>
    </div>
    <ul>
      <li>{t("need_1")}</li>
      <li>{t("need_2")}</li>
      <li>{t("need_3_pre")} <b>{t("need_3_mid")}</b> {t("need_3_post")} <a href="https://zadig.akeo.ie">Zadig</a>.</li>
    </ul>
    <p class="small muted fine">{t("disclaimer")}</p>
  </div>
</section>

<style>
  .hero {
    position: relative;
    overflow: hidden;
    border-bottom: 1px solid var(--line);
    background:
      radial-gradient(50% 70% at 88% 15%, var(--hero-glow), transparent 68%),
      radial-gradient(45% 60% at 8% 95%, var(--hero-glow-2), transparent 65%),
      linear-gradient(var(--grid) 1px, transparent 1px),
      linear-gradient(90deg, var(--grid) 1px, transparent 1px);
    background-size: auto, auto, 36px 36px, 36px 36px;
  }
  .hero-grid {
    display: grid;
    grid-template-columns: minmax(0, 0.92fr) minmax(0, 1.08fr);
    gap: 36px;
    align-items: center;
    padding-block: 44px 48px;
  }
  .hero-copy {
    display: grid;
    gap: 18px;
    align-content: start;
  }
  .lede {
    font-size: 16.5px;
    color: var(--muted);
    line-height: 1.58;
    max-width: 52ch;
  }
  .lede-sm { max-width: 68ch; font-size: 15px; line-height: 1.5; }
  .spec-pills {
    display: flex;
    flex-wrap: wrap;
    gap: 7px;
  }
  .cta { gap: 10px; }
  .apk-btn {
    border-color: color-mix(in srgb, var(--ok) 45%, var(--line-strong));
    color: var(--ok);
  }
  .apk-btn:hover {
    border-color: var(--ok);
    background: var(--ok-soft);
    color: var(--ok);
  }
  .hero-stage { min-width: 0; }

  .block { padding-top: 56px; display: grid; gap: 18px; }
  .tight { gap: 5px; }
  .micro { gap: 3px; }
  .sec-head {
    display: flex;
    flex-wrap: wrap;
    align-items: flex-end;
    justify-content: space-between;
    gap: 16px;
  }
  .hw-tabs {
    display: inline-flex;
    background: var(--surface);
    border: 1px solid var(--line-strong);
    border-radius: 10px;
    padding: 4px;
    gap: 4px;
  }
  .hw-tabs button {
    border: none;
    background: transparent;
    color: var(--muted);
    padding: 8px 14px;
    border-radius: 7px;
    min-height: 0;
    display: grid;
    gap: 2px;
    text-align: left;
    justify-items: start;
  }
  .hw-tabs button.active {
    background: var(--accent-soft);
    color: var(--ink);
    box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 55%, transparent);
  }
  .hw-name { font-weight: 740; font-size: 14px; }
  .hw-code { font-size: 11px; color: var(--muted); }
  .hw-tabs button.active .hw-code { color: var(--accent); }

  .hw-banner {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding: 14px 18px;
    border-radius: var(--r);
    border: 1px solid var(--line);
    background: var(--surface);
  }

  .cat-bar {
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
  }
  .cat-pill {
    min-height: 34px;
    padding: 6px 12px;
    border-radius: 999px;
    font-size: 13px;
    font-weight: 650;
    background: var(--surface);
    border: 1px solid var(--line);
    color: var(--muted);
    gap: 7px;
  }
  .cat-pill:hover {
    color: var(--ink);
    border-color: var(--line-strong);
  }
  .cat-pill.active {
    background: var(--accent-soft);
    border-color: var(--accent);
    color: var(--accent);
  }
  .cat-count {
    font-size: 11px;
    padding: 1px 6px;
    border-radius: 999px;
    background: var(--surface-2);
    color: inherit;
  }

  .mod-matrix {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(min(300px, 100%), 1fr));
    gap: 14px;
  }
  .mod-tile {
    padding: 18px;
    gap: 11px;
    display: flex;
    flex-direction: column;
    transition: border-color 0.16s, transform 0.16s;
  }
  .mod-tile.highlighted {
    border-color: color-mix(in srgb, var(--accent) 34%, var(--line));
  }
  .mod-tile:hover {
    border-color: color-mix(in srgb, var(--accent) 60%, var(--line));
    transform: translateY(-2px);
  }
  .mod-tile-head { display: flex; gap: 12px; align-items: flex-start; }
  .title-wrap { flex: 1; min-width: 0; }
  .title-row {
    display: flex;
    align-items: baseline;
    justify-content: space-between;
    gap: 8px;
  }
  .ver-tag {
    font-size: 10.5px;
    color: var(--muted);
    white-space: nowrap;
  }
  .ico {
    display: inline-grid;
    place-items: center;
    width: 38px;
    height: 38px;
    border-radius: 9px;
    background: var(--accent-soft);
    color: var(--accent);
    flex: none;
  }
  .tag-sm { font-size: 10.5px; color: var(--accent); letter-spacing: 0.06em; font-weight: 700; }
  .mod-desc { flex: 1; line-height: 1.5; }
  .mod-foot {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
    padding-top: 10px;
    border-top: 1px solid var(--line);
    font-size: 11px;
  }
  .hw-badges { gap: 5px; }
  .hw-chip {
    padding: 2px 7px;
    border-radius: 5px;
    background: var(--surface-2);
    border: 1px solid var(--line);
    color: var(--muted);
    font-weight: 700;
  }
  .hw-chip.n3 {
    background: var(--ok-soft);
    border-color: color-mix(in srgb, var(--ok) 40%, transparent);
    color: var(--ok);
  }
  .guide-link {
    text-decoration: none;
    font-weight: 680;
    color: var(--muted);
  }
  .mod-tile:hover .guide-link { color: var(--accent); }

  .split-info {
    display: grid;
    grid-template-columns: minmax(0, 0.9fr) minmax(0, 1.1fr);
    gap: 18px;
  }
  .flow-card, .safety-card { padding: 24px; gap: 18px; }
  .steps {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
    gap: 16px;
  }
  .steps li { display: flex; gap: 14px; align-items: flex-start; }
  .step-num {
    display: inline-grid;
    place-items: center;
    width: 32px;
    height: 32px;
    border-radius: 7px;
    background: var(--accent-soft);
    color: var(--accent);
    border: 1px solid color-mix(in srgb, var(--accent) 35%, transparent);
    font-weight: 800;
    font-size: 12.5px;
    flex: none;
  }
  .steps h3 { margin-bottom: 3px; }

  .safe-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(min(210px, 100%), 1fr));
    gap: 14px;
  }
  .safe-item {
    display: flex;
    gap: 11px;
    align-items: flex-start;
    padding: 12px;
    border-radius: var(--r-sm);
    background: var(--surface-2);
    border: 1px solid var(--line);
  }
  .safe-ico {
    display: inline-grid;
    place-items: center;
    width: 32px;
    height: 32px;
    border-radius: 7px;
    background: var(--surface);
    color: var(--accent);
    flex: none;
  }
  .safe-item h3 { font-size: 14.5px; margin-bottom: 3px; }

  .req-card ul { margin: 0; padding-left: 18px; display: grid; gap: 6px; font-size: 14px; }
  .fine { padding-top: 8px; border-top: 1px solid var(--line); }

  @media (max-width: 960px) {
    .hero-grid { grid-template-columns: 1fr; padding-block: 32px 36px; gap: 28px; }
    .split-info { grid-template-columns: 1fr; }
  }
</style>
