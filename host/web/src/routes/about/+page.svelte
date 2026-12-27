<script lang="ts">
  import { t } from "#web/i18n.svelte.ts";
  import { REPO_URL, UPSTREAM_RAVEN_URL, UPSTREAM_TG_URL } from "#web/site.ts";
</script>

<svelte:head><title>{t("about_title")}</title></svelte:head>

<section class="wrap stack page">
  <h1>{t("about_h1")}</h1>
  <p>{t("about_p1")}</p>

  <h2>{t("about_credits_h2")}</h2>
  <ul>
    <li><strong>Tinkerglass</strong> — <a href={UPSTREAM_TG_URL}>{UPSTREAM_TG_URL}</a> (AGPL-3.0-or-later): {t("about_credit_tg")}</li>
    <li><strong>Raven Analog</strong> — <a href={UPSTREAM_RAVEN_URL}>{UPSTREAM_RAVEN_URL}</a> (AGPL-3.0-or-later): {t("about_credit_raven")}</li>
    <li><strong>toolya</strong> — <a href="https://toolya.dev">https://toolya.dev</a>, grom-labs (AGPL-3.0)</li>
    <li><strong>natartos</strong> — <a href="https://github.com/grom-labs/natartos">https://github.com/grom-labs/natartos</a>, grom-labs (AGPL-3.0)</li>
  </ul>
  <p class="small muted">{t("about_credit_notices")}</p>

  <h2>{t("about_license_h2")}</h2>
  <p>
    {t("about_license_p")}
    <a href="https://www.gnu.org/licenses/agpl-3.0.html">GNU AGPL v3</a>.
  </p>
  <p>
    {t("about_source_label")} <a href={REPO_URL}>{REPO_URL}</a>.
  </p>

  <h2>{t("about_trademarks_h2")}</h2>
  <p class="small muted">{t("about_trademarks_p")}</p>
</section>

<style>
  .page { padding-block: 32px 48px; max-width: 78ch; }
  ul { margin: 0; padding-left: 20px; display: grid; gap: 8px; }
</style>
