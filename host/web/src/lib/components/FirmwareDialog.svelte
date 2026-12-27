<script lang="ts">
  import { app } from "#web/app.svelte.ts";
  import { platformName } from "#core/contract.ts";
  import { t } from "#web/i18n.svelte.ts";
  import Icon from "./Icon.svelte";
  const q = $derived(app.fwQuestion!);
</script>

<div class="scrim" role="presentation">
  <div class="card dialog" role="alertdialog" aria-labelledby="fw-title" aria-describedby="fw-body" aria-modal="true">
    <span class="ico"><Icon name="alert" size={28} /></span>
    <h2 id="fw-title">{q.fw.version ? `Firmware ${q.fw.version} ${t("fw_dlg_untested")}` : t("fw_dlg_unknown")}</h2>
    <div id="fw-body" class="stack tight">
      {#if q.fw.latest}
        <p>{t("fw_dlg_body_latest")} <strong>{q.fw.latest}</strong> {t("fw_dlg_body_rest")}</p>
        {#if q.fw.platform === "zv902"}
          <p><strong>{t("fw_dlg_no1700")}</strong></p>
        {:else}
          <p><strong>{t("fw_dlg_safe")} {q.fw.latest} {t("fw_dlg_safe_end")}</strong></p>
        {/if}
      {:else}
        <p>{t("fw_dlg_body_latest")} <strong>{platformName(q.fw.platform)}</strong> {t("fw_dlg_body_rest")}</p>
      {/if}
      <p class="small muted">{q.when === "connect" ? t("fw_dlg_connect_hint") : t("fw_dlg_install_hint")}</p>
    </div>
    <div class="row">
      <button class="primary" onclick={() => app.answerFirmware(false)}>{t("fw_dlg_stop")}</button>
      <button class="danger" onclick={() => app.answerFirmware(true)}>{q.when === "connect" ? t("fw_dlg_cont_connect") : t("fw_dlg_cont_install")}</button>
    </div>
  </div>
</div>

<style>
  .scrim { position: fixed; inset: 0; background: color-mix(in srgb, var(--bg) 60%, rgb(0 0 0 / 0.45)); backdrop-filter: blur(4px); display: grid; padding: 16px; z-index: 20; overflow-y: auto; }
  .dialog { margin: auto; max-width: 560px; box-shadow: var(--shadow-lg); border-top: 5px solid var(--warn); padding: 26px; }
  .tight { gap: 8px; }
  .ico { display: inline-grid; place-items: center; width: 52px; height: 52px; border-radius: 14px; background: var(--warn-soft); color: var(--warn); }
</style>
