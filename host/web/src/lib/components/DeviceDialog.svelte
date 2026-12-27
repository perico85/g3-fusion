<script lang="ts">
  import { onMount } from "svelte";
  import { app } from "#web/app.svelte.ts";
  import { platformName } from "#core/contract.ts";
  import { t } from "#web/i18n.svelte.ts";
  import Icon from "./Icon.svelte";
  const q = $derived(app.deviceQuestion!);
  let dlg = $state<HTMLDialogElement>();
  let stop = $state<HTMLButtonElement>();
  onMount(() => {
    const back = document.activeElement instanceof HTMLElement ? document.activeElement : null;
    dlg?.showModal();
    stop?.focus();
    return () => {
      app.answerDevice(false);
      back?.focus();
      if (document.activeElement !== back) {
        const main = document.querySelector("main");
        if (main) { main.tabIndex = -1; main.focus({ preventScroll: true }); }
      }
    };
  });
</script>

<dialog bind:this={dlg} class="card dialog" role="alertdialog" aria-labelledby="dev-title" aria-describedby="dev-body"
  oncancel={(e) => { e.preventDefault(); app.answerDevice(false); }}>
    <span class="ico"><Icon name="alert" size={28} /></span>
    <h2 id="dev-title">{t("dev_dlg_title")}</h2>
    <div id="dev-body" class="stack tight">
      <p>
        {#if q.id.raw}{t("dev_dlg_ident")} <strong>{q.id.raw}</strong>, {t("dev_dlg_unknown_model")}{:else}{t("dev_dlg_no_model")}{/if}
        {t("dev_dlg_warn")} <strong>{platformName(q.id.assumedPlatform)}</strong> {t("dev_dlg_warn_end")}
      </p>
      <p><strong>{t("dev_dlg_safe")}</strong></p>
      <p class="small muted">{t("dev_dlg_hint")}</p>
    </div>
    <div class="row">
      <button class="primary" bind:this={stop} onclick={() => app.answerDevice(false)}>{t("fw_dlg_stop")}</button>
      <button class="danger" onclick={() => app.answerDevice(true)}>{t("fw_dlg_cont_connect")}</button>
    </div>
</dialog>

<style>
  dialog::backdrop { background: color-mix(in srgb, var(--bg) 60%, rgb(0 0 0 / 0.45)); backdrop-filter: blur(4px); }
  .dialog { margin: auto; width: min(560px, calc(100% - 32px)); max-height: calc(100dvh - 32px); overflow-y: auto; color: inherit; box-shadow: var(--shadow-lg); border-top: 5px solid var(--warn); padding: 26px; }
  .dialog[open] { display: grid; }
  .tight { gap: 8px; }
  .ico { display: inline-grid; place-items: center; width: 52px; height: 52px; border-radius: 14px; background: var(--warn-soft); color: var(--warn); }
</style>
