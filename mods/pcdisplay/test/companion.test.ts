// Host tests for mods/pcdisplay/bridge/companion.h:
// - Real DJI Goggles 3 battery (/blackbox/system/system.log) + SoC thermal monitor median
// - Scanning >64 clips across multiple DCIM subdirs retains the 64 newest sorted descending
// - Content-Disposition filename sanitization prevents HTTP header injection
// - Non-blocking async DVR download keeps /api/info and UDP G3CAST? responsive concurrently
import assert from "node:assert/strict";
import { execFileSync, spawn, type ChildProcess } from "node:child_process";
import dgram from "node:dgram";
import { mkdirSync, rmSync, utimesSync, writeFileSync } from "node:fs";
import net from "node:net";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";
import { killAll, tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = linuxC;

const REPO = resolve(dirname(fileURLToPath(import.meta.url)), "../../..");
const TMP = tmpDir("pcd-companion-");
const BIN = join(TMP, "companion_harness");
const procs: ChildProcess[] = [];

async function freePort(): Promise<number> {
  return await new Promise((resolvePort, reject) => {
    const s = net.createServer();
    s.listen(0, "127.0.0.1", () => {
      const addr = s.address();
      if (!addr || typeof addr === "string") return reject(new Error("no port"));
      const port = addr.port;
      s.close(() => resolvePort(port));
    });
    s.on("error", reject);
  });
}

async function httpGetRaw(port: number, path: string): Promise<{ status: number; headers: string; body: Buffer }> {
  return await new Promise((res, rej) => {
    const sock = net.connect(port, "127.0.0.1", () => {
      sock.write(`GET ${path} HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n`);
    });
    const chunks: Buffer[] = [];
    sock.on("data", (c) => chunks.push(c));
    sock.on("error", rej);
    sock.on("end", () => {
      const all = Buffer.concat(chunks);
      const sep = all.indexOf("\r\n\r\n");
      const headers = all.subarray(0, sep).toString("utf8");
      const status = parseInt(headers.split(" ")[1] ?? "0", 10);
      res({ status, headers, body: all.subarray(sep + 4) });
    });
  });
}

async function udpDiscover(port: number): Promise<string> {
  return await new Promise((res, rej) => {
    const sock = dgram.createSocket("udp4");
    const timer = setTimeout(() => { sock.close(); rej(new Error("UDP discovery timeout")); }, 1500);
    sock.on("message", (msg) => {
      clearTimeout(timer);
      sock.close();
      res(msg.toString("utf8"));
    });
    sock.send(Buffer.from("G3CAST?"), port, "127.0.0.1");
  });
}

before(() => {
  const src = join(TMP, "harness.c");
  writeFileSync(src, `
#include <signal.h>
#include <unistd.h>
#include "tg_contract.h"
#include "companion.h"
static volatile sig_atomic_t g_exit = 0;
static void on_sig(int s) { (void)s; g_exit = 1; }
int main(void) {
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    g3_companion_start(4175, &g_exit);
    while (!g_exit) usleep(20000);
    return 0;
}
`);
  execFileSync("cc", [
    "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-format-truncation", "-std=gnu11",
    "-I", join(REPO, "device/sdk"),
    "-I", join(REPO, "mods/pcdisplay/bridge"),
    "-o", BIN, src, "-lpthread",
  ], { stdio: "inherit" });
});

after(async () => {
  await killAll(procs);
  rmSync(TMP, { recursive: true, force: true });
});

test("companion serves real G3 battery/SoC telemetry, newest 64 clips across subdirs, sanitized headers & async downloads", async () => {
  const root = join(TMP, "tgroot");
  const bb = join(root, "blackbox/system");
  const soc = join(root, "sys/devices/platform/soc/f8100000.apb/f8046000.omc");
  const dcim100 = join(root, "mnt/media_rw/sdcard0/DCIM/100MEDIA");
  const dcim101 = join(root, "mnt/media_rw/sdcard0/DCIM/101MEDIA");
  mkdirSync(bb, { recursive: true });
  mkdirSync(soc, { recursive: true });
  mkdirSync(dcim100, { recursive: true });
  mkdirSync(dcim101, { recursive: true });

  writeFileSync(join(bb, "system.log"),
    "12-28 09:00:01 I DUSS7F  : 1,10,real_soc:91,bat_on_charge:0,temperature:260,len:43\n" +
    "12-28 09:00:05 I DUSS7F  : 1,10,real_soc:87,bat_on_charge:1,temperature:275,len:43\n");
  writeFileSync(join(soc, "start"), "1\n");
  writeFileSync(join(soc, "temp0"), "41200\n");
  writeFileSync(join(soc, "temp1"), "44800\n");
  writeFileSync(join(soc, "temp2"), "43000\n");

  // Create 70 clips across 100MEDIA and 101MEDIA; newest clip has quote + payload of 2 MB
  const baseTs = 1_700_000_000;
  for (let i = 0; i < 69; i++) {
    const dir = i < 40 ? dcim100 : dcim101;
    const f = join(dir, `DJI_${String(i).padStart(4, "0")}.MP4`);
    writeFileSync(f, `clip-${i}`);
    utimesSync(f, baseTs + i * 10, baseTs + i * 10);
  }
  const bigClip = join(dcim101, 'DJI_"newest".MP4');
  writeFileSync(bigClip, Buffer.alloc(2 * 1024 * 1024, 0x42));
  utimesSync(bigClip, baseTs + 9999, baseTs + 9999);

  const httpPort = await freePort();
  const udpPort = await freePort();
  const child = spawn(BIN, [], {
    env: {
      ...process.env,
      TG_ROOT: root,
      G3_COMPANION_HTTP_PORT: String(httpPort),
      G3_COMPANION_UDP_PORT: String(udpPort),
    },
    stdio: "ignore",
  });
  procs.push(child);

  // Wait for companion HTTP server to bind
  let infoResp: { status: number; body: Buffer } | null = null;
  for (let i = 0; i < 40; i++) {
    try {
      infoResp = await httpGetRaw(httpPort, "/api/info");
      if (infoResp.status === 200) break;
    } catch { /* starting */ }
    await new Promise((r) => setTimeout(r, 25));
  }
  assert.ok(infoResp && infoResp.status === 200, "companion HTTP ready");
  const info = JSON.parse(infoResp.body.toString("utf8"));
  assert.equal(info.battery, 87);
  assert.equal(info.cpu_c, 43);
  assert.ok(info.sd_total_mb > 0);

  // List clips: must return exactly 64 newest clips, newest first
  const dvrResp = await httpGetRaw(httpPort, "/api/dvr");
  assert.equal(dvrResp.status, 200);
  const dvr = JSON.parse(dvrResp.body.toString("utf8")) as { clips: { id: number; name: string; size: number }[] };
  assert.equal(dvr.clips.length, 64);
  assert.equal(dvr.clips[0].name, 'DJI_"newest".MP4');
  assert.equal(dvr.clips[1].name, "DJI_0068.MP4");
  assert.equal(dvr.clips[63].name, "DJI_0006.MP4");

  // Open a slow paused download on clip 0 and verify /api/info + UDP G3CAST? still respond concurrently!
  const slowSock = net.connect(httpPort, "127.0.0.1", () => {
    slowSock.write("GET /api/dvr/0 HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
  });
  slowSock.pause();
  await new Promise((r) => setTimeout(r, 60));

  const concurrentInfo = await httpGetRaw(httpPort, "/api/info");
  assert.equal(concurrentInfo.status, 200);
  const udpReply = await udpDiscover(udpPort);
  assert.equal(udpReply.trim(), `G3CAST! 4175 ${httpPort} Goggles3`);

  // Resume slow download and verify sanitized Content-Disposition header & exact length
  const dlChunks: Buffer[] = [];
  await new Promise<void>((res, rej) => {
    slowSock.on("data", (c) => dlChunks.push(c));
    slowSock.on("error", rej);
    slowSock.on("end", () => res());
    slowSock.resume();
  });
  const dlAll = Buffer.concat(dlChunks);
  const sep = dlAll.indexOf("\r\n\r\n");
  const dlHdr = dlAll.subarray(0, sep).toString("utf8");
  assert.match(dlHdr, /Content-Disposition: attachment; filename="DJI_newest\.MP4"/);
  assert.equal(dlAll.subarray(sep + 4).length, 2 * 1024 * 1024);

  child.kill("SIGTERM");
});
