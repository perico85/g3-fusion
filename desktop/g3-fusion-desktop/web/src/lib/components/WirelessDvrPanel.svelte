<script lang="ts">
  import {
    buildDvrDownloadUrl,
    discoverWirelessGoggles,
    extractHostIp,
    fetchGogglesDvr,
    fetchGogglesInfo,
    formatBytes,
    formatClipTime,
    type DiscoveredGoggles,
    type DvrClip,
    type GogglesTelemetry,
    type Lang,
  } from "../g3-companion";

  let {
    lang,
    values,
    workerConnected,
    applySettings,
  }: {
    lang: Lang;
    values: Record<string, unknown>;
    workerConnected: boolean;
    applySettings: (next: Record<string, unknown>) => Promise<boolean>;
  } = $props();

  let targetIp = $state("192.168.4.1");
  let httpPort = $state(4178);
  let busy = $state(false);
  let error = $state("");
  let devices = $state<DiscoveredGoggles[]>([]);
  let info = $state<GogglesTelemetry | null>(null);
  let clips = $state<DvrClip[]>([]);
  let downloadingId = $state<number | null>(null);

  $effect(() => {
    const inferred = extractHostIp(values.host);
    if (inferred && typeof values.host === "string" && values.host.trim()) {
      targetIp = inferred;
    }
  });

  async function refreshAll(runDiscover = true) {
    busy = true;
    error = "";
    try {
      if (runDiscover) {
        devices = await discoverWirelessGoggles();
        if (devices.length > 0 && !values.host) {
          targetIp = devices[0].ip;
          httpPort = devices[0].http_port;
        }
      }
      const [telemetry, dvr] = await Promise.all([
        fetchGogglesInfo(targetIp, httpPort),
        fetchGogglesDvr(targetIp, httpPort),
      ]);
      info = telemetry;
      clips = dvr;
    } catch (err) {
      error = err instanceof Error ? err.message : String(err);
    } finally {
      busy = false;
    }
  }

  async function downloadClip(clip: DvrClip) {
    downloadingId = clip.id;
    error = "";
    try {
      const url = await buildDvrDownloadUrl(targetIp, clip.id, httpPort);
      const a = document.createElement("a");
      a.href = url;
      a.download = clip.name;
      document.body.appendChild(a);
      a.click();
      a.remove();
    } catch (err) {
      error = err instanceof Error ? err.message : String(err);
    } finally {
      downloadingId = null;
    }
  }

  const sdPct = $derived(
    info && info.sd_total_mb && info.sd_total_mb > 0 && info.sd_free_mb !== undefined
      ? Math.max(0, Math.min(100, Math.round(((info.sd_total_mb - info.sd_free_mb) / info.sd_total_mb) * 100)))
      : null,
  );
</script>

<section class="panel page-panel wireless-dvr">
  <div class="panel-heading">
    <div>
      <span class="eyebrow">G3 FUSION WIRELESS COMPANION · UDP :4176 · HTTP :4178</span>
      <h1>{lang === "es" ? "Wi-Fi 5 GHz y Gestor DVR microSD" : "5 GHz Wi-Fi & microSD DVR Manager"}</h1>
      <p>
        {lang === "es"
          ? "Descubre tus DJI Goggles 3 sin cables, monitoriza batería/temperatura/microSD en tiempo real y descarga tus grabaciones de vuelo directamente al ordenador."
          : "Auto-discover your DJI Goggles 3 wirelessly, monitor live battery/temperature/microSD health, and download flight DVR clips straight to your PC."}
      </p>
    </div>
    <div class="head-actions">
      <button class="primary" disabled={!workerConnected || busy} onclick={() => void refreshAll(true)}>
        {busy
          ? lang === "es"
            ? "Escaneando…"
            : "Scanning…"
          : lang === "es"
            ? "Buscar Gafas y Cargar DVR"
            : "Discover Goggles & Load DVR"}
      </button>
    </div>
  </div>

  <div class="how-to">
    <strong>{lang === "es" ? "Cómo conectar sin cable en 2 pasos:" : "2-step wireless setup:"}</strong>
    <ol>
      <li>
        {lang === "es"
          ? "En tus Goggles 3 activa Network → Hotspot (Wi-Fi G3Fusion) y abre el módulo Remote Display."
          : "On your Goggles 3 enable Network → Hotspot (G3Fusion Wi-Fi) and open Remote Display."}
      </li>
      <li>
        {lang === "es"
          ? "Conecta este PC al Wi-Fi de las gafas (192.168.4.1) o a la misma red Wi-Fi 5 GHz y pulsa Buscar."
          : "Join the goggles Wi-Fi (192.168.4.1) or same 5 GHz LAN from this PC and click Discover."}
      </li>
    </ol>
  </div>

  <div class="connect-bar">
    <label>
      <span>{lang === "es" ? "IP de las Goggles 3" : "Goggles 3 IP"}</span>
      <input type="text" bind:value={targetIp} placeholder="192.168.4.1" />
    </label>
    <label class="port-field">
      <span>HTTP</span>
      <input type="number" min="1024" max="65535" bind:value={httpPort} />
    </label>
    <button class="secondary" disabled={!workerConnected || busy} onclick={() => void refreshAll(false)}>
      {lang === "es" ? "Leer Estado y DVR" : "Refresh Info & DVR"}
    </button>
    <button
      class="secondary accent-btn"
      disabled={!workerConnected}
      onclick={() => void applySettings({ host: `${targetIp.trim()}:4175`, reconnect: true })}
    >
      {lang === "es" ? "Usar esta IP para Remote Display (:4175)" : "Use IP for Remote Display (:4175)"}
    </button>
  </div>

  {#if devices.length > 0}
    <div class="devices-list">
      {#each devices as dev (dev.ip)}
        <div class="device-card">
          <div>
            <strong>{dev.name}</strong>
            <span class="muted"> · {dev.ip} (Stream :{dev.stream_port} · Companion :{dev.http_port})</span>
          </div>
          <button
            class="secondary"
            onclick={() => {
              targetIp = dev.ip;
              httpPort = dev.http_port;
              void applySettings({ host: dev.host_port, reconnect: true });
            }}
          >
            {lang === "es" ? "Conectar Remote Display" : "Connect Remote Display"}
          </button>
        </div>
      {/each}
    </div>
  {/if}

  {#if error}
    <div class="err-box" role="alert">{error}</div>
  {/if}

  {#if info}
    <div class="telemetry-grid">
      <div class="stat-card">
        <span class="eyebrow">{lang === "es" ? "DISPOSITIVO" : "DEVICE"}</span>
        <strong>{info.model ?? "DJI Goggles 3"}</strong>
        <span class="muted">{info.suite ?? "G3 Fusion"} · :{info.stream_port ?? 4175}</span>
      </div>
      <div class="stat-card">
        <span class="eyebrow">{lang === "es" ? "BATERÍA GAFAS" : "GOGGLES BATTERY"}</span>
        <strong>{info.battery !== undefined && info.battery >= 0 ? `${info.battery}%` : "—"}</strong>
        <span class="muted">{lang === "es" ? "Lectura en vivo" : "Live readout"}</span>
      </div>
      <div class="stat-card">
        <span class="eyebrow">{lang === "es" ? "TEMPERATURA SOC" : "SOC TEMP"}</span>
        <strong>{info.cpu_c !== undefined && info.cpu_c >= 0 ? `${info.cpu_c} °C` : "—"}</strong>
        <span class="muted">{lang === "es" ? "Térmica interna" : "Internal thermal"}</span>
      </div>
      <div class="stat-card">
        <span class="eyebrow">MICROSD</span>
        <strong>
          {info.sd_free_mb !== undefined
            ? `${(info.sd_free_mb / 1024).toFixed(1)} GB ${lang === "es" ? "libres" : "free"}`
            : "—"}
        </strong>
        {#if sdPct !== null}
          <div class="sd-bar"><div class="sd-fill" style:width="{sdPct}%"></div></div>
          <span class="muted">{sdPct}% {lang === "es" ? "usado" : "used"}</span>
        {/if}
      </div>
    </div>
  {/if}

  <div class="dvr-section">
    <div class="dvr-head">
      <h2>{lang === "es" ? `Grabaciones DVR en microSD (${clips.length})` : `microSD DVR Recordings (${clips.length})`}</h2>
    </div>
    {#if clips.length === 0}
      <p class="muted">
        {info
          ? lang === "es"
            ? "No se encontraron archivos .MP4/.MOV en la tarjeta microSD."
            : "No .MP4/.MOV clips found on the microSD card."
          : lang === "es"
            ? "Pulsa «Buscar Gafas y Cargar DVR» con Remote Display abierto en tus gafas para listar los vídeos."
            : "Click 'Discover Goggles & Load DVR' while Remote Display is open on your goggles to list recordings."}
      </p>
    {:else}
      <div class="table-wrap">
        <table>
          <thead>
            <tr>
              <th>{lang === "es" ? "Archivo" : "Filename"}</th>
              <th>{lang === "es" ? "Tamaño" : "Size"}</th>
              <th>{lang === "es" ? "Fecha" : "Date"}</th>
              <th>{lang === "es" ? "Acción" : "Action"}</th>
            </tr>
          </thead>
          <tbody>
            {#each clips as clip (clip.id)}
              <tr>
                <td><strong>{clip.name}</strong></td>
                <td>{formatBytes(clip.size)}</td>
                <td>{formatClipTime(clip.mtime)}</td>
                <td>
                  <button
                    class="secondary"
                    disabled={downloadingId === clip.id}
                    onclick={() => void downloadClip(clip)}
                  >
                    {downloadingId === clip.id
                      ? lang === "es"
                        ? "Preparando…"
                        : "Preparing…"
                      : lang === "es"
                        ? "Descargar MP4"
                        : "Download MP4"}
                  </button>
                </td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    {/if}
  </div>
</section>

<style>
  .wireless-dvr {
    display: grid;
    gap: 16px;
  }
  .how-to {
    padding: 12px 14px;
    border-radius: 10px;
    border: 1px solid #26393e;
    background: #0d1619;
    font-size: 13px;
    color: #c2d4d6;
  }
  .how-to ol {
    margin: 6px 0 0;
    padding-left: 20px;
    display: grid;
    gap: 4px;
    color: #93a9ad;
  }
  .connect-bar {
    display: flex;
    flex-wrap: wrap;
    align-items: end;
    gap: 10px;
  }
  .connect-bar label {
    display: grid;
    gap: 5px;
    font-size: 11px;
    color: #8fa6aa;
  }
  .port-field input {
    width: 96px;
  }
  .accent-btn {
    border-color: rgba(75, 227, 210, 0.45);
    color: #99f3e8;
  }
  .devices-list {
    display: grid;
    gap: 8px;
  }
  .device-card {
    display: flex;
    align-items: center;
    justify-content: space-between;
    flex-wrap: wrap;
    gap: 10px;
    padding: 11px 14px;
    border-radius: 10px;
    border: 1px solid rgba(75, 227, 210, 0.35);
    background: rgba(75, 227, 210, 0.07);
  }
  .err-box {
    padding: 10px 13px;
    border-radius: 9px;
    border: 1px solid #74443b;
    background: #271715;
    color: #ffc1b0;
    font-size: 13px;
  }
  .telemetry-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(185px, 1fr));
    gap: 12px;
  }
  .stat-card {
    display: grid;
    gap: 6px;
    padding: 14px;
    border-radius: 12px;
    border: 1px solid #26393e;
    background: #0c1417;
  }
  .stat-card strong {
    font-size: 20px;
    color: #ebf6f7;
  }
  .sd-bar {
    height: 6px;
    border-radius: 999px;
    background: #1a2a2f;
    overflow: hidden;
  }
  .sd-fill {
    height: 100%;
    background: linear-gradient(90deg, #4be3d2, #f5b855);
  }
  .dvr-section {
    display: grid;
    gap: 10px;
  }
  .dvr-head h2 {
    margin: 0;
    font-size: 16px;
  }
  .muted {
    color: #82989c;
    font-size: 12px;
  }
</style>
