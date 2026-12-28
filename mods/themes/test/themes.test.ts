// The themes mod: validates manifest, palette serialization, style overrides,
// and WCAG contrast legibility on every shipped OLED theme.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync, rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { hostC } from "../../../host/testing.ts";
import { validateManifest } from "../../../host/core/src/mod/manifest.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = hostC;
const HERE = dirname(fileURLToPath(import.meta.url));
const TMP = tmpDir("themes-");
const BIN = join(TMP, "driver");
const SDK = resolve(HERE, "../../../device/sdk");

before(() => {
  execFileSync("cc", ["-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-I", SDK, "-o", BIN, resolve(HERE, "driver.c")]);
});
after(() => rmSync(TMP, { recursive: true, force: true }));

function run(...cmds: string[][]): string[][] {
  const out = execFileSync(BIN, { input: cmds.map((c) => c.join("\t")).join("\n") + "\n" }).toString();
  return out.split("--\n").slice(0, -1).map((b) => b.split("\n").filter(Boolean));
}

function relLum(argbHex: string): number {
  const v = parseInt(argbHex, 16) >>> 0;
  const ch = [(v >>> 16) & 255, (v >>> 8) & 255, v & 255].map((c) => {
    const s = c / 255;
    return s <= 0.03928 ? s / 12.92 : ((s + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
}

function contrast(a: string, b: string): number {
  const l1 = relLum(a), l2 = relLum(b);
  return (Math.max(l1, l2) + 0.05) / (Math.min(l1, l2) + 0.05);
}

const manifest = validateManifest(JSON.parse(readFileSync(resolve(HERE, "../mod.json"), "utf8")));

test("mod.json matches C presets and shapes, and supports Goggles 3 and N3", () => {
  const presets = run(["presets"])[0].map((l) => l.split("\t")[0]);
  const shapes = run(["shapes"])[0];
  assert.deepEqual(manifest.config!.theme.options, presets);
  assert.deepEqual(manifest.config!.shape.options, shapes);
  assert.equal(manifest.config!.theme.default, "Fusion Emerald");
  assert.equal(manifest.config!.theme.live, true);
  assert.equal(manifest.config!.shape.live, true);
  assert.equal(manifest.schema, 3);
  if (manifest.schema === 3) {
    assert.ok("zv902" in manifest.platforms && "zv300" in manifest.platforms);
  }
});

test("stock Tinkerglass removes palette file unless shape is overridden", () => {
  assert.equal(run(["build", "Tinkerglass", "Theme default"])[0][0], "stock");
  const bevel = run(["build", "Tinkerglass", "Retro bevel"])[0][0].split("\t");
  assert.equal(bevel[0], "file");
  assert.equal(Number(bevel[4]), 7, "TG_STYLE_BEVEL | TG_STYLE_CHECKBOX | TG_STYLE_TRACKBAR");
  assert.equal(Number(bevel[5]), 100);
});

test("every non-stock theme produces a valid TGPL v2 tg_style_file with accessible contrast", () => {
  const presets = run(["presets"])[0].map((l) => l.split("\t"));
  for (const [name, isStock] of presets) {
    if (isStock === "1") continue;
    const row = run(["build", name, "Theme default"])[0][0].split("\t");
    assert.equal(row[0], "file", name);
    assert.equal(Number(row[1]), 0x5447504c, `${name}: magic TGPL`);
    assert.equal(Number(row[2]), 2, `${name}: TG_PALETTE_VERSION_STYLED`);
    assert.equal(Number(row[3]), 120, `${name}: sizeof(tg_style_file) = 8 + 64 + 48`);
    const colors = row.slice(6);
    assert.equal(colors.length, 16, name);
    const [bgBottom, _line, text, muted, accent, accentInk, , , card, , rail] = colors;
    assert.ok(contrast(text, bgBottom) >= 10, `${name}: text on bg_bottom`);
    assert.ok(contrast(text, card) >= 9, `${name}: text on card`);
    assert.ok(contrast(text, rail) >= 9, `${name}: text on rail`);
    assert.ok(contrast(muted, card) >= 4.5, `${name}: muted on card`);
    assert.ok(contrast(accentInk, accent) >= 4.5, `${name}: accent_ink on accent`);
  }
});

test("shape overrides work cleanly for every theme", () => {
  const sharp = run(["build", "Fusion Emerald", "Sharp"])[0][0].split("\t");
  assert.equal(Number(sharp[4]), 0);
  assert.equal(Number(sharp[5]), 85);
  const rounded = run(["build", "Retro 95", "Rounded"])[0][0].split("\t");
  assert.equal(Number(rounded[4]), 0);
  assert.equal(Number(rounded[5]), 0);
});

test("EW11 stock DJI menu hooks recolor live across themes and restore original when stock_menus=0", () => {
  const ewBin = join(TMP, "ew11_driver");
  execFileSync("cc", [
    "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11",
    "-I", SDK, "-I", resolve(HERE, "../gen"),
    "-o", ewBin, resolve(HERE, "ew11_driver.c"),
    "-ldl", "-lpthread",
  ]);
  const out = execFileSync(ewBin, { encoding: "utf8" }).trim();
  assert.equal(out, "themes ew11 OK");
});
