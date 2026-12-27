// Loopback TCP authenticated streams for SELinux-enforcing platforms (N3, Issue #336).
// Run: pnpm test (or tsx --test device/sdk/test/stream_tcp.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";

const { after, before, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const SDK = resolve(DIR, "..");
const BIN = mkdtempSync(join(tmpdir(), "tg-stream-tcp-"));

before(() => {
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-pthread",
    "-I", SDK, "-o", join(BIN, "stream_tcp_driver"), join(DIR, "stream_tcp_driver.c")], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("tg_stream_listen_tcp: rejects bad token and relays authenticated loopback client", () => {
  const runRoot = join(BIN, "run");
  mkdirSync(join(runRoot, "demo"), { recursive: true });
  const r = spawnSync(join(BIN, "stream_tcp_driver"), {
    encoding: "utf8",
    env: { ...process.env, TG_RUN_ROOT: runRoot },
  });
  assert.equal(r.status, 0, `stream_tcp_driver failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
