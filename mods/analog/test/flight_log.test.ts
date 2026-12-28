// SD card CSV flight logger (view/flight_log.h): mount detection, periodic rows, events, and clock-rollback-safe DVR pairing.
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { test } = linuxC;
const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = tmpDir("tg-flog-");

test("flight_log: SD CSV writer logs telemetry, events, thermal temp, and clock-rollback-safe DVR pairing", () => {
  const bin = join(BIN, "flight_log_test");
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-o", bin, join(DIR, "flight_log_test.c")], { stdio: "inherit" });
  const r = spawnSync(bin, [], { encoding: "utf8", timeout: 30000 });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.match(r.stdout, /flight_log: ok/);
});
