<script lang="ts">
  // Why the browser could not claim the goggles' USB interface, and what to do about it.
  import { app } from "#web/app.svelte.ts";
  import { t } from "#web/i18n.svelte.ts";
  import Icon from "./Icon.svelte";

  const ua = typeof navigator !== "undefined" ? navigator.userAgent : "";
  const mobile = /iPhone|iPad|iPod|Android/.test(ua);
  let { scroll = false, reason = undefined, ondismiss = undefined }: { scroll?: boolean; reason?: string | null; ondismiss?: () => void } = $props();
  const detail = $derived(reason === undefined ? app.claimError : reason);
  const dismiss = () => (ondismiss ? ondismiss() : (app.claimError = null));
  let note = $state<HTMLElement>();
  $effect(() => { if (scroll) note?.scrollIntoView({ block: "center", behavior: "smooth" }); });
</script>

<div class="note bad" role="alert" bind:this={note}>
  <Icon name="alert" />
  <strong>{t("claim_title")}</strong>
  {#if detail}<span class="small muted">{detail}</span>{/if}
  <ul class="claim-list small">
    {#if !mobile}
      <li><strong>Windows:</strong> {t("claim_win_1")} <a href="https://zadig.akeo.ie" target="_blank" rel="noopener">Zadig</a>,
        {t("claim_win_2")} <b>BULK Interface (Interface 4)</b> (<code>2CA3 0020 04</code>){t("claim_win_3")}<code>adb kill-server</code>{t("claim_win_4")}</li>
      <li><strong>Linux:</strong> {t("conn_linux_intro")}
        <pre class="cmd">echo 'SUBSYSTEM=="usb", ATTR&#123;idVendor&#125;=="2ca3", MODE="0660", TAG+="uaccess"' | sudo tee /etc/udev/rules.d/51-dji-goggles.rules
sudo udevadm control --reload</pre></li>
    {:else}
      <li>{t("claim_mobile")}</li>
    {/if}
  </ul>
  <div><button class="link" onclick={dismiss}>{t("err_dismiss")}</button></div>
</div>

<style>
  .claim-list { margin: 4px 0 0; padding-left: 18px; display: grid; gap: 6px; min-width: 0; }
  .claim-list li { min-width: 0; }
  .cmd { margin: 6px 0 2px; padding: 8px 10px; border: 1px solid var(--line); border-radius: 8px; background: var(--surface-2); font-size: 12px; line-height: 1.5; white-space: pre-wrap; overflow-wrap: anywhere; max-width: 100%; }
</style>
