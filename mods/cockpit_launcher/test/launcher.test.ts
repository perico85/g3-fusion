// Host unit tests for mods/cockpit_launcher (option catalog sync + C logic driver).
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const modDir = join(here, "..");
const modsRoot = join(modDir, "..");

const readJson = (p: string) => JSON.parse(readFileSync(p, "utf8"));
const manifest = readJson(join(modDir, "mod.json"));
const logicHeader = readFileSync(join(modDir, "launcher_logic.h"), "utf8");

test("cockpit_launcher manifest is valid schema 3 beta for zv902", () => {
  assert.equal(manifest.schema, 3);
  assert.equal(manifest.id, "cockpit_launcher");
  assert.equal(manifest.version, "0.1.5");
  assert.equal(manifest.maturity, "beta");
  assert.equal(manifest.default, false);
  assert.deepEqual(manifest.platforms, { zv902: "1.0.1600" });
  assert.ok(manifest.requires?.["core.display"]);
  assert.ok(manifest.requires?.["core.menu"]);
  assert.deepEqual(manifest.config.launch_style.options, ["Fullscreen", "Overlay card"]);
  assert.deepEqual(manifest.config.default_tab.options, [
    "Launch", "Personalize", "Lap Timer", "Checklist", "5.8G Spectrum", "Media", "System",
  ]);
});

test("launcher_logic.h option catalogs stay in sync with themes, background, sounds, osd_fonts & head_gestures manifests", () => {
  const checks: [string, string, string[]][] = [
    ["themes", "theme", readJson(join(modsRoot, "themes/mod.json")).config.theme.options],
    ["themes", "shape", readJson(join(modsRoot, "themes/mod.json")).config.shape.options],
    ["background", "picture", readJson(join(modsRoot, "background/mod.json")).config.picture.options],
    ["sounds", "sound", readJson(join(modsRoot, "sounds/mod.json")).config.sound.options],
    ["sounds", "boot_sound", readJson(join(modsRoot, "sounds/mod.json")).config.boot_sound.options],
    ["osd_fonts", "font", readJson(join(modsRoot, "osd_fonts/mod.json")).config.font.options],
    ["osd_fonts", "icons", readJson(join(modsRoot, "osd_fonts/mod.json")).config.icons.options],
    ["osd_fonts", "goggles_font", readJson(join(modsRoot, "osd_fonts/mod.json")).config.goggles_font.options],
    ["head_gestures", "trigger_mode", readJson(join(modsRoot, "head_gestures/mod.json")).config.trigger_mode.options],
    ["head_gestures", "left_action", readJson(join(modsRoot, "head_gestures/mod.json")).config.left_action.options],
  ];
  for (const [mod, key, opts] of checks) {
    for (const opt of opts) {
      assert.ok(
        logicHeader.includes(`"${opt}"`),
        `launcher_logic.h missing option "${opt}" from ${mod}.${key}`,
      );
    }
  }
});

test("cockpit_launcher C logic compiles with -Wall -Wextra -Werror and passes all unit tests", () => {
  const dir = mkdtempSync(join(tmpdir(), "tg-cl-test-"));
  try {
    const bin = join(dir, "driver");
    execFileSync("cc", [
      "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11",
      join(here, "driver.c"),
      "-o", bin,
    ], { stdio: "pipe" });
    const out = execFileSync(bin, { encoding: "utf8" }).trim();
    assert.equal(out, "cockpit_launcher driver OK");
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
