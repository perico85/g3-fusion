<script lang="ts">
  import {
    discoverWirelessGoggles,
    G3_PRESETS,
    presetMatches,
    type DiscoveredGoggles,
    type Lang,
    type QuickPreset,
  } from "../g3-companion";

  let {
    lang,
    values,
    workerConnected,
    applySettings,
    onFoundWifi,
  }: {
    lang: Lang;
    values: Record<string, unknown>;
    workerConnected: boolean;
    applySettings: (next: Record<string, unknown>) => Promise<boolean>;
    onFoundWifi?: (devices: DiscoveredGoggles[]) => void;
  } = $props();

  let scanning = $state(false);
  let scanNote = $state("");
  let discovered = $state<DiscoveredGoggles[]>([]);
  let manualIp = $state("192.168.4.1");

  const isWifi = $derived(typeof values.host === "string" && values.host.trim().length > 0);
  const currentHost = $derived(typeof values.host === "string" ? values.host : "");

  async function selectUsb() {
    scanNote = "";
    await applySettings({ host: null, no_launch: false });
  }

  async function connectWifi(hostPort: string) {
    scanNote = "";
    await applySettings({ host: hostPort, reconnect: true });
  }

  async function scanWifi() {
    scanning = true;
    scanNote = "";
    try {
      const devices = await discoverWirelessGoggles();
      discovered = devices;
      onFoundWifi?.(devices);
      if (devices.length === 1) {
        manualIp = devices[0].ip;
        await connectWifi(devices[0].host_port);
        scanNote =
          lang === "es"
            ? `Conectado a ${devices[0].name} (${devices[0].host_port})`
            : `Selected ${devices[0].name} (${devices[0].host_port})`;
      } else if (devices.length === 0) {
        scanNote =
          lang === "es"
            ? "No se encontraron gafas por Wi-Fi. Abre 'Remote Display' en las gafas y conéctate a su Wi-Fi (192.168.4.1)."
            : "No goggles found over Wi-Fi. Open 'Remote Display' on the goggles and join their Wi-Fi (192.168.4.1).";
      }
    } catch (err) {
      scanNote = err instanceof Error ? err.message : String(err);
    } finally {
      scanning = false;
    }
  }

  async function applyPreset(preset: QuickPreset) {
    const next = { ...preset.settings };
    if (preset.id === "wifi_smooth" && !isWifi) {
      next.host = `${manualIp.trim() || "192.168.4.1"}:4175`;
    }
    await applySettings(next);
  }
</script>

<section class="cockpit-bar" aria-label={lang === "es" ? "Conexión rápida y perfiles" : "Quick transport and presets"}>
  <div class="cockpit-col transport-col">
    <div class="col-head">
      <span class="eyebrow">{lang === "es" ? "CONEXIÓN A GAFAS" : "GOGGLES LINK"}</span>
      <span class="mode-pill" class:wifi={isWifi}>
        {isWifi ? `Wi-Fi 5 GHz · ${currentHost}` : lang === "es" ? "USB-C Directo (~13 ms)" : "USB-C Direct (~13 ms)"}
      </span>
    </div>
    <div class="transport-actions">
      <button
        type="button"
        class="mode-btn"
        class:active={!isWifi}
        disabled={!workerConnected}
        onclick={selectUsb}
      >
        USB-C
      </button>
      <button
        type="button"
        class="mode-btn"
        class:active={isWifi}
        disabled={!workerConnected || scanning}
        onclick={scanWifi}
      >
        {scanning
          ? lang === "es"
            ? "Buscando Wi-Fi…"
            : "Scanning Wi-Fi…"
          : lang === "es"
            ? "Buscar Wi-Fi 5 GHz"
            : "Auto-Find Wi-Fi 5 GHz"}
      </button>
      <form
        class="manual-wifi"
        onsubmit={(e) => {
          e.preventDefault();
          const ip = manualIp.trim() || "192.168.4.1";
          void connectWifi(ip.includes(":") ? ip : `${ip}:4175`);
        }}
      >
        <input
          type="text"
          aria-label={lang === "es" ? "IP Wi-Fi de las gafas" : "Goggles Wi-Fi IP"}
          bind:value={manualIp}
          placeholder="192.168.4.1"
        />
        <button type="submit" class="secondary small-btn" disabled={!workerConnected}>
          {lang === "es" ? "Usar IP" : "Use IP"}
        </button>
      </form>
    </div>
    {#if discovered.length > 1}
      <div class="found-row">
        {#each discovered as d (d.ip)}
          <button type="button" class="chip-btn" onclick={() => connectWifi(d.host_port)}>
            {d.name} · {d.host_port}
          </button>
        {/each}
      </div>
    {/if}
    {#if scanNote}<p class="scan-note">{scanNote}</p>{/if}
  </div>

  <div class="cockpit-col presets-col">
    <div class="col-head">
      <span class="eyebrow">{lang === "es" ? "PERFILES 1-CLIC" : "1-CLICK PRESETS"}</span>
      <span class="muted-hint">
        {lang === "es" ? "Ajuste instantáneo según uso" : "Instant tuned profiles"}
      </span>
    </div>
    <div class="preset-grid">
      {#each G3_PRESETS as preset (preset.id)}
        {@const active = presetMatches(preset, values)}
        <button
          type="button"
          class="preset-card"
          class:active
          disabled={!workerConnected}
          title={lang === "es" ? preset.descEs : preset.descEn}
          onclick={() => void applyPreset(preset)}
        >
          <span class="preset-top">
            <strong>{lang === "es" ? preset.labelEs : preset.labelEn}</strong>
            <span class="badge">{preset.badge}</span>
          </span>
          <span class="preset-desc">{lang === "es" ? preset.descEs : preset.descEn}</span>
        </button>
      {/each}
    </div>
  </div>
</section>

<style>
  .cockpit-bar {
    display: grid;
    grid-template-columns: minmax(290px, 0.95fr) minmax(380px, 1.45fr);
    gap: 14px;
    margin-top: 16px;
  }
  .cockpit-col {
    display: grid;
    gap: 10px;
    align-content: start;
    padding: 15px 16px;
    border: 1px solid #25363a;
    border-radius: 14px;
    background: linear-gradient(145deg, #10191d, #0c1215);
  }
  .col-head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
    flex-wrap: wrap;
  }
  .mode-pill {
    padding: 3px 9px;
    border-radius: 999px;
    font-size: 11px;
    font-weight: 650;
    background: rgba(75, 227, 210, 0.14);
    border: 1px solid rgba(75, 227, 210, 0.35);
    color: #8bf2e6;
  }
  .mode-pill.wifi {
    background: rgba(245, 184, 85, 0.15);
    border-color: rgba(245, 184, 85, 0.42);
    color: #f8d28c;
  }
  .muted-hint {
    color: #7c9094;
    font-size: 11px;
  }
  .transport-actions {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 8px;
  }
  .mode-btn {
    padding: 8px 13px;
    border-radius: 9px;
    border: 1px solid #2e4246;
    background: #142024;
    color: #c5d6d8;
    font-size: 12px;
    font-weight: 650;
  }
  .mode-btn.active {
    border-color: #4be3d2;
    background: rgba(75, 227, 210, 0.16);
    color: #e2fbf8;
  }
  .manual-wifi {
    display: flex;
    gap: 6px;
    flex: 1;
    min-width: 170px;
  }
  .manual-wifi input {
    flex: 1;
    padding: 6px 9px;
    font-size: 12px;
  }
  .small-btn {
    padding: 6px 10px;
    font-size: 12px;
    white-space: nowrap;
  }
  .found-row {
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
  }
  .chip-btn {
    padding: 4px 10px;
    border-radius: 999px;
    border: 1px solid #355054;
    background: #132125;
    color: #a9e5de;
    font-size: 11px;
  }
  .scan-note {
    margin: 0;
    font-size: 12px;
    color: #e8c78a;
    line-height: 1.4;
  }
  .preset-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(150px, 1fr));
    gap: 8px;
  }
  .preset-card {
    display: grid;
    gap: 4px;
    text-align: left;
    padding: 9px 11px;
    border-radius: 10px;
    border: 1px solid #25363a;
    background: #0d1518;
    color: #dce9eb;
    transition: border-color 120ms ease, background 120ms ease;
  }
  .preset-card:not(:disabled):hover {
    border-color: #487e84;
    background: #132126;
  }
  .preset-card.active {
    border-color: #4be3d2;
    background: rgba(75, 227, 210, 0.12);
  }
  .preset-top {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 6px;
    font-size: 12px;
  }
  .badge {
    padding: 2px 6px;
    border-radius: 6px;
    background: #19292e;
    color: #8ce7dc;
    font-size: 10px;
    font-weight: 700;
    white-space: nowrap;
  }
  .preset-desc {
    color: #82989c;
    font-size: 11px;
    line-height: 1.3;
  }
  @media (max-width: 980px) {
    .cockpit-bar {
      grid-template-columns: 1fr;
    }
  }
</style>
