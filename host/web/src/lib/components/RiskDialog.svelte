<script lang="ts">
  // The risks, accepted once per browser before ADB is first enabled over DUML.
  import { onMount } from "svelte";
  import { app } from "#web/app.svelte.ts";
  import { t } from "#web/i18n.svelte.ts";
  import { SITE_URL, SOURCE } from "#web/site.ts";

  type Item = { id: string; mark: string; warn: boolean; label: string; detail: string };
  const risks = $derived<Item[]>([
    { id: "r1", mark: "!", warn: true, label: t("risk_1_label"), detail: t("risk_1_detail") },
    { id: "r2", mark: "!", warn: true, label: t("risk_2_label"), detail: t("risk_2_detail") },
    { id: "r3", mark: "!", warn: true, label: t("risk_3_label"), detail: t("risk_3_detail") },
  ]);
  const steps = $derived<Item[]>([
    { id: "s1", mark: "1", warn: false, label: t("risk_s1_label"), detail: t("risk_s1_detail") },
    { id: "s2", mark: "2", warn: false, label: t("risk_s2_label"), detail: t("risk_s2_detail") },
  ]);
  let openId = $state<string | null>(null);
  const open = $derived([...risks, ...steps].find((it) => it.id === openId) ?? null);
  let dlg = $state<HTMLDialogElement>();
  onMount(() => {
    dlg?.showModal();
    return () => app.answerRisks(false);
  });
</script>

{#snippet list(items: Item[])}
  <ul class="items">
    {#each items as item (item.id)}
      <li>
        <button class="item" class:on={openId === item.id} aria-expanded={openId === item.id} aria-controls="risk-detail"
          onclick={() => { openId = openId === item.id ? null : item.id; }}>
          <span class="i" class:warn={item.warn} aria-hidden={item.warn}>{item.mark}</span><span class="label">{item.label}</span>
        </button>
      </li>
    {/each}
  </ul>
{/snippet}

<dialog bind:this={dlg} class="card dialog" role="alertdialog" aria-labelledby="risk-title" aria-describedby="risk-body" data-testid="risk-dialog"
  oncancel={(e) => { e.preventDefault(); app.answerRisks(false); }}>
    <header>
      <svg class="mark" viewBox="0 0 64 40" aria-hidden="true">
        <defs><linearGradient id="risk-mark" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="var(--accent)"/><stop offset="1" stop-color="var(--accent-2)"/></linearGradient></defs>
        <rect x="2" y="4" width="60" height="32" rx="13" fill="none" stroke="url(#risk-mark)" stroke-width="4" />
        <path d="M24 36c3-6 5-8 8-8s5 2 8 8" fill="none" stroke="var(--accent)" stroke-width="3.5" stroke-linecap="round" />
        <rect x="11" y="13" width="16" height="10" rx="5" fill="url(#risk-mark)" />
        <rect x="37" y="13" width="16" height="10" rx="5" fill="url(#risk-mark)" opacity="0.35" />
      </svg>
      <h2 id="risk-title">{t("risk_title")}</h2>
      <p class="muted">{t("risk_sub")}</p>
    </header>
    <div id="risk-body" class="lists">
      {@render list(risks)}
      {@render list(steps)}
    </div>
    {#if open}<p id="risk-detail" class="detail small" class:warn={open.warn}>{open.detail}</p>{/if}
    {#if SOURCE === "preview"}
      <p class="note warn small dev"><span>Preview build — production release: <a href={SITE_URL}>g3fusion.pedritapps.com</a>.</span></p>
    {/if}
    <p class="small muted foot">{t("risk_foot")}</p>
    <div class="row actions">
      <button class="primary" onclick={() => app.answerRisks(true)}>{t("risk_accept")}</button>
      <button onclick={() => app.answerRisks(false)}>{t("inst_btn_cancel")}</button>
    </div>
</dialog>

<style>
  dialog::backdrop { background: color-mix(in srgb, var(--bg) 60%, rgb(0 0 0 / 0.45)); backdrop-filter: blur(4px); }
  .dialog { margin: auto; width: min(540px, calc(100% - 32px)); max-height: calc(100dvh - 32px); overflow-y: auto; color: inherit; box-shadow: var(--shadow-lg); border-top: 5px solid var(--warn); padding: 28px; gap: 18px; }
  .dialog[open] { display: grid; }
  header { display: grid; justify-items: center; gap: 8px; text-align: center; text-wrap: balance; }
  h2 { margin: 4px 0 0; }
  p { margin: 0; }
  .mark { width: 72px; height: 46px; }
  .lists { display: grid; grid-template-columns: max-content max-content; justify-content: center; gap: 10px 36px; }
  @media (max-width: 520px) { .lists { grid-template-columns: max-content; } }
  .items { list-style: none; margin: 0; padding: 0; display: grid; gap: 10px; align-content: start; font-weight: 600; }
  .item { display: inline-flex; align-items: center; gap: 8px; padding: 0; min-height: 0; border: 0; background: none; color: inherit; font: inherit; text-align: left; cursor: pointer; }
  .item .label { text-decoration: underline dotted color-mix(in srgb, var(--muted) 60%, transparent); text-underline-offset: 4px; }
  .item:hover:not(:disabled) { color: var(--accent); }
  .item.on .label { text-decoration: underline solid; }
  .detail { padding: 10px 14px; border-radius: var(--r-sm); background: var(--accent-soft); }
  .detail.warn { background: var(--warn-soft); }
  .i { display: inline-grid; place-items: center; width: 24px; height: 24px; border-radius: 50%; background: var(--accent-soft); color: var(--accent); font-size: 13px; font-weight: 700; }
  .i.warn { background: var(--warn-soft); color: var(--warn); }
  .foot, .dev { text-align: center; }
  .actions { justify-content: center; }
</style>
