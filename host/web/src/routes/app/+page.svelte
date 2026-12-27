<script lang="ts">
  import { onMount } from "svelte";
  import { afterNavigate } from "$app/navigation";
  import { resolve } from "$app/paths";
  import { app } from "#web/app.svelte.ts";
  import UsbClaimNote from "#web/components/UsbClaimNote.svelte";
  import Connect from "#web/components/Connect.svelte";
  import DeviceDialog from "#web/components/DeviceDialog.svelte";
  import FirmwareDialog from "#web/components/FirmwareDialog.svelte";
  import RiskDialog from "#web/components/RiskDialog.svelte";
  import Icon from "#web/components/Icon.svelte";
  import Install from "#web/components/Install.svelte";
  import MarketplaceInstall from "#web/components/MarketplaceInstall.svelte";
  import Message from "#web/components/Message.svelte";
  import Overview from "#web/components/Overview.svelte";
  import UpdateRequired from "#web/components/UpdateRequired.svelte";
  import Working from "#web/components/Working.svelte";
  import ReportButtons from "#web/components/ReportButtons.svelte";
  import ErrorNote from "#web/components/ErrorNote.svelte";
  import { WRITE_UNKNOWN } from "#web/app.svelte.ts";
  import { t } from "#web/i18n.svelte.ts";
  import { REPO_URL } from "#web/site.ts";

  onMount(() => {
    app.appOpen = true;
    return () => { app.appOpen = false; };
  });

  const ua = typeof navigator !== "undefined" ? navigator.userAgent : "";
  const webusb = typeof navigator !== "undefined" && "usb" in navigator && window.isSecureContext;
  // every iOS browser is Safari underneath (iPadOS also says "Macintosh", but has touch)
  const ios = /iPhone|iPad|iPod/.test(ua) || (/Macintosh/.test(ua) && navigator.maxTouchPoints > 1);

  // a press on a control an operation disabled points at its progress, so the wait does not look
  // like a dead button (Chromium sends pointer events to disabled controls, no clicks)
  const blockedPress = (e: PointerEvent) => {
    if (app.busy && e.target instanceof Element && e.target.closest("button:disabled, input:disabled")) app.nudges++;
  };

  const demo = import.meta.env.DEV && typeof location !== "undefined" && location.search.includes("demo=");
  if (demo)
    void import("#web/demo.ts").then((m) => m.demo(new URLSearchParams(location.search).get("demo") ?? ""));

  afterNavigate((nav) => {
    if (!demo && nav.to?.route.id === "/app" && app.status?.installed &&
        (app.screen === "install" || app.screen === "marketplace")) {
      app.screen = "overview";
    }
  });
</script>

<svelte:head><title>{t("app_title")}</title></svelte:head>

<svelte:document onpointerdowncapture={blockedPress} />

<section class="wrap stack page">
  {#if app.writeUnknown}
    <ErrorNote title="The goggles may still be writing" text={WRITE_UNKNOWN}>
      <div class="row"><button onclick={() => void app.checkWrite()}><Icon name="refresh" size={16} /> Check status</button></div>
      {#if app.writeCheckError}<p role="alert" style="color: var(--bad)">{app.writeCheckError}</p>{/if}
    </ErrorNote>
  {/if}
  <!-- the marketplace page shows it beside its buttons -->
  <!-- the N3 needs that interface for every install and start, not only to connect (Connect shows its own) -->
  {#if app.claimError !== null && app.screen === "overview"}<UsbClaimNote scroll />{/if}
  {#if app.error && app.screen !== "working" && app.screen !== "marketplace"}
    <div class="note bad" role="alert">
      <Icon name="alert" />
      <strong>{t("err_wrong")}</strong>
      <Message text={app.error} />
      <div class="row"><button class="link" onclick={() => (app.error = null)}>{t("err_dismiss")}</button> <ReportButtons /> <a class="small" href={resolve("/app/diagnostics")}>{t("err_diag")}</a></div>
    </div>
  {/if}

  {#if !webusb && !app.g}
    <div class="stack unsupported">
      <span class="ico bad"><Icon name="unlink" size={24} /></span>
      {#if ios}
        <h1>{t("usb_ios_h1")}</h1>
        <p class="lead">{t("usb_ios_lead")}</p>
      {:else if typeof window !== "undefined" && !window.isSecureContext}
        <h1>{t("usb_https_h1")}</h1>
        <p class="lead">{t("usb_https_lead")}</p>
      {:else}
        <h1>{t("usb_no_h1")}</h1>
        <p class="lead">{t("usb_no_lead")}</p>
      {/if}

      <h2>{t("usb_alt_h2")}</h2>
      <p class="muted">{t("usb_alt_text")}</p>

      <h2>{t("usb_cli_h2")}</h2>
      <p class="muted">You can also install from <a href={REPO_URL}>GitHub</a> with Node.js 24+ and <code>adb</code>:</p>
      <pre class="cmd">git clone {REPO_URL}.git
cd g3-fusion
./build-and-try-g3.sh build
node bin/tg.js install --bundle=out/release-g3/tinkerglass-0.5.0-fusion.zip</pre>
    </div>
  {:else if app.screen === "start" || app.screen === "connecting"}
    <Connect />
  {:else if app.screen === "working"}
    <Working />
  {:else if app.outdated}
    <UpdateRequired />
  {:else if app.screen === "install"}
    <Install />
  {:else if app.screen === "marketplace"}
    <MarketplaceInstall />
  {:else}
    <Overview />
  {/if}
</section>

{#if app.riskQuestion}<RiskDialog />{/if}
{#if app.deviceQuestion}<DeviceDialog />{/if}
{#if app.fwQuestion}<FirmwareDialog />{/if}

<style>
  .page { padding-block: 28px 40px; }
  .unsupported { max-width: 680px; gap: 14px; }
  .lead { font-size: 1.05rem; margin: 0; }
  .unsupported h2 { margin: 14px 0 0; font-size: 1.1rem; }
  .unsupported p { margin: 0; }
  .cmd { margin: 0; padding: 14px 16px; border: 1px solid var(--line); border-radius: 10px; background: var(--surface-2); overflow-x: auto; font-size: 0.9rem; line-height: 1.6; }
  .ico { display: inline-grid; place-items: center; width: 48px; height: 48px; border-radius: 14px; }
  .ico.bad { background: var(--bad-soft); color: var(--bad); }
</style>
