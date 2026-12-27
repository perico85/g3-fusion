<script lang="ts">
  import { resolve } from "$app/paths";
  import Icon, { type IconName } from "#web/components/Icon.svelte";
  import { t } from "#web/i18n.svelte.ts";
  import { DISCORD_URL, REPO_URL } from "#web/site.ts";

  const features = $derived<{ icon: IconName; title: string; text: string }[]>([
    { icon: "radio", title: t("feat_analog_title"), text: t("feat_analog_text") },
    { icon: "monitor", title: t("feat_pc_title"), text: t("feat_pc_text") },
    { icon: "sparkle", title: t("feat_themes_title"), text: t("feat_themes_text") },
    { icon: "image", title: t("feat_bg_title"), text: t("feat_bg_text") },
    { icon: "bolt", title: t("feat_sounds_title"), text: t("feat_sounds_text") },
    { icon: "cast", title: t("feat_cast_title"), text: t("feat_cast_text") },
  ]);

  const safety = $derived<{ icon: IconName; title: string; text: string }[]>([
    { icon: "shield", title: t("safe1_title"), text: t("safe1_text") },
    { icon: "refresh", title: t("safe2_title"), text: t("safe2_text") },
    { icon: "power", title: t("safe3_title"), text: t("safe3_text") },
    { icon: "trash", title: t("safe4_title"), text: t("safe4_text") },
  ]);
</script>

<svelte:head>
  <title>{t("home_title")}</title>
  <meta name="description" content={t("home_desc")} />
</svelte:head>

<section class="hero">
  <div class="wrap hero-in">
    <div class="copy">
      <span class="eyebrow">{t("hero_eyebrow")}</span>
      <h1>{t("hero_h1_pre")}<span class="grad-text">{t("hero_h1_grad")}</span></h1>
      <p class="lede">{t("hero_lede")}</p>
      <div class="row cta">
        <a class="btn primary big" href={resolve("/app")}><Icon name="plug" /> {t("hero_cta_app")}</a>
        <a class="btn big" href={resolve("/mods")}>{t("hero_cta_mods")}</a>
      </div>
      <p class="small muted">{t("hero_browsers")} <a href={REPO_URL}>{t("hero_oss")}</a>.</p>
    </div>
    <div class="art" aria-hidden="true">
      <svg viewBox="0 0 360 260" width="100%">
        <defs>
          <linearGradient id="lens" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stop-color="var(--accent)" />
            <stop offset="1" stop-color="var(--accent-2)" stop-opacity="0.85" />
          </linearGradient>
        </defs>
        <rect x="18" y="58" width="324" height="140" rx="58" fill="var(--surface)" stroke="var(--line-strong)" stroke-width="2" />
        <path d="M150 198c8-16 18-24 30-24s22 8 30 24" fill="var(--bg)" stroke="var(--line-strong)" stroke-width="2" />
        <rect class="lens" x="44" y="82" width="120" height="92" rx="40" fill="url(#lens)" />
        <rect class="lens" x="196" y="82" width="120" height="92" rx="40" fill="url(#lens)" />
        <g fill="var(--accent-ink)" opacity="0.95">
          <rect x="70" y="106" width="68" height="8" rx="4" />
          <rect x="70" y="122" width="48" height="8" rx="4" opacity="0.7" />
          <rect x="70" y="138" width="58" height="8" rx="4" opacity="0.5" />
        </g>
        <circle class="ring" cx="256" cy="128" r="22" fill="none" stroke="var(--accent-ink)" stroke-width="6" />
        <circle cx="256" cy="128" r="8" fill="var(--accent-ink)" />
        <rect x="170" y="20" width="20" height="40" rx="6" fill="var(--surface-2)" stroke="var(--line-strong)" stroke-width="2" />
        <path d="M180 20V6" stroke="var(--line-strong)" stroke-width="4" stroke-linecap="round" />
      </svg>
    </div>
  </div>
</section>

<section class="wrap block">
  <h2>{t("feat_heading")}</h2>
  <div class="grid three">
    {#each features as f (f.icon)}
      <div class="card feature">
        <span class="ico"><Icon name={f.icon} size={22} /></span>
        <h3>{f.title}</h3>
        <p class="muted">{f.text}</p>
      </div>
    {/each}
  </div>
</section>

<section class="wrap block">
  <h2>{t("steps_heading")}</h2>
  <ol class="steps">
    <li><span class="n">1</span><div><h3>{t("step1_title")}</h3><p class="muted">{t("step1_text")}</p></div></li>
    <li><span class="n">2</span><div><h3>{t("step2_title")}</h3><p class="muted">{t("step2_text")}</p></div></li>
    <li><span class="n">3</span><div><h3>{t("step3_title")}</h3><p class="muted">{t("step3_text")}</p></div></li>
  </ol>
</section>

<section class="wrap block">
  <h2>{t("safe_heading")}</h2>
  <div class="grid two">
    {#each safety as f (f.icon)}
      <div class="safe">
        <span class="ico"><Icon name={f.icon} size={20} /></span>
        <div><h3>{f.title}</h3><p class="muted">{f.text}</p></div>
      </div>
    {/each}
  </div>
</section>

<section class="wrap block">
  <div class="card community">
    <div>
      <h2>{t("comm_heading")}</h2>
      <p class="muted">{t("comm_text")}</p>
    </div>
    <div class="row cta">
      <a class="btn primary big" href={REPO_URL}><Icon name="github" /> {t("comm_github")}</a>
      <a class="btn big" href={DISCORD_URL}><Icon name="discord" /> {t("comm_discord")}</a>
    </div>
  </div>
</section>

<section class="wrap block">
  <div class="card need">
    <h3>{t("need_heading")}</h3>
    <ul>
      <li>{t("need_1")}</li>
      <li>{t("need_2")}</li>
      <li>{t("need_3_pre")} <b>{t("need_3_mid")}</b> {t("need_3_post")} <a href="https://zadig.akeo.ie">Zadig</a>.</li>
    </ul>
  </div>
  <p class="small muted fine">{t("disclaimer")}</p>
</section>

<style>
  .hero::before { content: ""; position: absolute; inset: 0; pointer-events: none;
    background-image: linear-gradient(var(--grid) 1px, transparent 1px), linear-gradient(90deg, var(--grid) 1px, transparent 1px);
    background-size: 44px 44px; -webkit-mask-image: radial-gradient(70% 90% at 70% 40%, #000, transparent 75%); mask-image: radial-gradient(70% 90% at 70% 40%, #000, transparent 75%); }
  .hero-in { position: relative; }
  .hero { position: relative; overflow: hidden; border-bottom: 1px solid var(--line);
    background: radial-gradient(55% 75% at 80% 30%, var(--hero-glow), transparent 70%), radial-gradient(45% 60% at 100% 100%, var(--hero-glow-2), transparent 70%),
      radial-gradient(40% 60% at 0% 100%, var(--hero-glow-2), transparent 70%), radial-gradient(50% 50% at 10% 0%, var(--hero-glow), transparent 70%); }
  .hero-in { display: grid; grid-template-columns: 1.15fr 0.85fr; gap: 40px; align-items: center; padding-block: 64px 56px; }
  .copy { display: grid; gap: 20px; }
  .lede { font-size: 18.5px; color: var(--muted); line-height: 1.55; }
  .cta { gap: 12px; }
  .art svg { display: block; max-width: 420px; margin-inline: auto; filter: drop-shadow(0 24px 40px var(--hero-glow)); animation: float 6s ease-in-out infinite; }
  .art :global(.lens) { filter: drop-shadow(0 0 10px var(--hero-glow)); }
  .art :global(.ring) { transform-box: fill-box; transform-origin: center; animation: pulse 3s ease-in-out infinite; }
  @keyframes float { 50% { transform: translateY(-8px); } }
  @keyframes pulse { 50% { transform: scale(1.12); opacity: 0.75; } }
  .block { padding-top: 56px; display: grid; gap: 20px; }
  .block > h2::before { content: ""; display: block; width: 36px; height: 4px; border-radius: 4px; background: var(--grad); margin-bottom: 12px; }
  .grid { display: grid; gap: 16px; }
  .three { grid-template-columns: repeat(auto-fit, minmax(min(270px, 100%), 1fr)); }
  .two { grid-template-columns: repeat(auto-fit, minmax(min(340px, 100%), 1fr)); gap: 24px 32px; }
  .ico { display: inline-grid; place-items: center; width: 40px; height: 40px; border-radius: 11px; background: var(--accent-soft); color: var(--accent); flex: none; }
  .feature .ico { background: var(--accent) var(--grad); color: var(--accent-ink); box-shadow: var(--glow); }
  .feature { gap: 10px; transition: transform 0.2s, box-shadow 0.2s, border-color 0.2s; position: relative; overflow: hidden; }
  .feature::after { content: ""; position: absolute; inset: -40% -20% auto auto; width: 160px; height: 160px; border-radius: 50%; pointer-events: none;
    background: radial-gradient(circle, var(--hero-glow), transparent 70%); opacity: 0; transition: opacity 0.3s; }
  .feature:hover { transform: translateY(-3px); box-shadow: var(--shadow-lg); border-color: color-mix(in srgb, var(--accent) 45%, var(--line)); }
  .feature:hover::after { opacity: 1; }
  .safe { padding: 14px; border-radius: var(--r-sm); border: 1px solid var(--line); background: var(--surface); transition: border-color 0.2s; display: flex; gap: 14px; align-items: flex-start; }
  .safe:hover { border-color: color-mix(in srgb, var(--accent) 45%, var(--line)); }
  .steps { list-style: none; margin: 0; padding: 0; display: grid; grid-template-columns: repeat(auto-fit, minmax(min(250px, 100%), 1fr)); gap: 16px; }
  .steps li { display: flex; gap: 14px; align-items: flex-start; }
  .n { display: inline-grid; place-items: center; width: 34px; height: 34px; border-radius: 50%; background: var(--accent) var(--grad); color: var(--accent-ink); font-weight: 750; flex: none; box-shadow: var(--glow); }
  .steps h3 { margin-bottom: 4px; }
  .safe h3 { margin-bottom: 2px; }
  .community { position: relative; overflow: hidden; display: flex; flex-wrap: wrap; gap: 20px 32px; align-items: center; justify-content: space-between;
    padding: 28px 32px; border-color: color-mix(in srgb, var(--accent) 35%, var(--line));
    background: radial-gradient(60% 120% at 100% 0%, var(--hero-glow), transparent 70%), radial-gradient(50% 120% at 0% 100%, var(--hero-glow-2), transparent 70%), var(--surface); }
  .community > div:first-child { flex: 1 1 380px; display: grid; gap: 8px; }
  .community p { max-width: 60ch; }
  ul { margin: 0; padding-left: 18px; display: grid; gap: 6px; }
  .fine { padding-top: 8px; }
  @media (max-width: 800px) {
    .hero-in { grid-template-columns: 1fr; padding-block: 36px 28px; gap: 24px; }
    .art { order: -1; }
    .art svg { max-width: 210px; }
    .block { padding-top: 40px; }
    .community { padding: 22px 20px; }
  }
</style>
