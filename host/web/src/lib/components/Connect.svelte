<script lang="ts">
  // Start: connect the goggles. One button; the stages show while it works, and a second
  // click is asked for only when the browser needs a fresh permission for the ADB device.
  import { app, type ConnectStage } from "#web/app.svelte.ts";
  import { resolve } from "$app/paths";
  import { t } from "#web/i18n.svelte.ts";
  import Icon from "./Icon.svelte";
  import UsbClaimNote from "./UsbClaimNote.svelte";

  const ua = typeof navigator !== "undefined" ? navigator.userAgent : "";
  const mobile = /iPhone|iPad|iPod|Android/.test(ua);
  const stages = $derived<[ConnectStage, string][]>([
    ["usb", t("conn_stage_usb")],
    ["waiting", t("conn_stage_wait")],
    ["reading", t("conn_stage_read")],
  ]);
  const at = $derived(stages.findIndex(([k]) => k === app.stage));
  const connecting = $derived(app.screen === "connecting");
</script>

<div class="connect card">
  <div class="head">
    <span class="badge"><Icon name="goggles" size={30} /></span>
    <div class="stack tight">
      <span class="eyebrow">{t("conn_eyebrow")}</span>
      <h2>{app.needClick ? t("conn_one_more") : connecting ? t("conn_connecting") : t("conn_title")}</h2>
    </div>
  </div>

  {#if app.disconnected && !connecting && !app.needClick}
    <div class="note info" role="status">
      <Icon name="unlink" />
      <strong>{t("conn_disconnected_title")}</strong>
      <span>{t("conn_disconnected_body")}</span>
    </div>
  {/if}

  {#if app.noneChosen && !connecting}
    <div class="note info" role="status">
      <Icon name="info" />
      <strong>{t("conn_none_title")}</strong>
      <span>{t("conn_none_body")}</span>
    </div>
  {/if}

  {#if app.needClick}
    <p>The goggles restarted their USB connection in a new mode. {mobile ? "Tap" : "Click"} below and choose them in the list once more
      (they may show up under a different name).</p>
  {:else if connecting}
    <ol class="stages" aria-live="polite">
      {#each stages as [key, label], i (key)}
        <li class:done={i < at} class:now={i === at}>
          <span class="mark">{#if i < at}<Icon name="check" size={14} />{/if}</span>{label}
        </li>
      {/each}
    </ol>
  {:else}
    <ol class="how">
      <li>{t("conn_step1")}</li>
      <li>{mobile ? t("conn_step2_mob") : t("conn_step2_pc")}</li>
      <li>{mobile ? t("conn_step3_mob") : t("conn_step3_pc")}</li>
    </ol>
  {/if}

  <div class="row">
    {#if app.needClick}
      <button class="primary big" onclick={app.pickDevice} disabled={!!app.busy}><Icon name="plug" /> {t("conn_btn_choose")}</button>
    {:else}
      <button class="primary big" onclick={app.connect} disabled={!!app.busy}>
        <Icon name="plug" /> {connecting ? t("conn_connecting") : t("conn_btn")}
      </button>
    {/if}
  </div>

  {#if app.claimError !== null && !connecting}<UsbClaimNote />{/if}

  {#if !connecting}
    <div class="help">
      {#if !mobile && app.claimError === null}
        <details>
          <summary>{t("conn_win_summary")}</summary>
          <p class="small">Install the WinUSB driver once: open <a href="https://zadig.akeo.ie">Zadig</a>, Options → List All Devices, choose
            <b>BULK Interface (Interface 4)</b> (USB ID 2CA3 0020 04), WinUSB, Install or Replace Driver. Only interface 4 is needed.
            Then replug the goggles and reload this page.</p>
          <p class="small">Still missing after Connect? Close other programs that use the goggles, e.g. a running <code>adb</code>
            (<code>adb kill-server</code>): on Windows only one program can use them at a time.</p>
        </details>
        <details>
          <summary>{t("conn_linux_summary")}</summary>
          <p class="small">Run these two commands, then replug the goggles:</p>
          <pre class="cmd">echo 'SUBSYSTEM=="usb", ATTR&#123;idVendor&#125;=="2ca3", MODE="0660", TAG+="uaccess"' | sudo tee /etc/udev/rules.d/51-dji-goggles.rules
sudo udevadm control --reload</pre>
        </details>
      {/if}
      <details>
        <summary>{t("conn_what_summary")}</summary>
        <p class="small">{t("conn_what_body")}</p>
      </details>
      <p class="small muted">{t("conn_diag_prompt")}
        <a href={resolve("/app/diagnostics")}>{t("conn_diag_link")}</a></p>
    </div>
  {/if}

  {#if app.lines.length && (app.needClick || app.error)}
    <details><summary>Details</summary><pre class="log">{app.lines.join("\n")}</pre></details>
  {/if}
</div>

<style>
  .connect { max-width: 620px; margin-inline: auto; width: 100%; padding: 28px; gap: 18px; }
  .head { display: flex; gap: 16px; align-items: center; }
  .badge { display: inline-grid; place-items: center; width: 58px; height: 58px; border-radius: 16px; background: var(--accent-soft); color: var(--accent); flex: none; }
  .tight { gap: 4px; }
  .how { margin: 0; padding-left: 22px; display: grid; gap: 6px; color: var(--muted); }
  .how li::marker { color: var(--accent); font-weight: 700; }
  .stages { list-style: none; margin: 0; padding: 0; display: grid; gap: 10px; color: var(--muted); }
  .stages li { display: flex; gap: 12px; align-items: center; }
  .mark { width: 22px; height: 22px; border-radius: 50%; border: 2px solid var(--line-strong); display: inline-grid; place-items: center; flex: none; }
  .done { color: var(--ink); }
  .done .mark { background: var(--ok); border-color: var(--ok); color: var(--surface); }
  .now { color: var(--ink); font-weight: 620; }
  .now .mark { border-color: var(--accent); border-top-color: transparent; animation: spin 0.9s linear infinite; }
  @keyframes spin { to { transform: rotate(360deg); } }
  .help { display: grid; gap: 4px; border-top: 1px solid var(--line); padding-top: 12px; }
  .help p { padding: 6px 0 4px; }
  .cmd { margin: 6px 0 2px; padding: 8px 10px; border: 1px solid var(--line); border-radius: 8px; background: var(--surface-2); font-size: 12px; line-height: 1.5; white-space: pre-wrap; overflow-wrap: anywhere; max-width: 100%; }
  @media (max-width: 600px) { .connect { padding: 20px; } .connect .big { width: 100%; } }
</style>
