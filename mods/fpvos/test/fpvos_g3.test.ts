// SPDX-License-Identifier: AGPL-3.0-or-later
import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const modDir = dirname(here);
const manifest = JSON.parse(readFileSync(join(modDir, 'mod.json'), 'utf8'));

describe('fpvos (BetaFPV P1) manifest, G3 Fusion presets & CSV RF logger', () => {
  it('keeps schema 3 manifest, zv902 platform, quickbar menu & csv_log config valid', () => {
    assert.equal(manifest.schema, 3);
    assert.equal(manifest.id, 'fpvos');
    assert.equal(manifest.version, '0.1.1');
    assert.equal(manifest.maturity, 'beta');
    assert.deepEqual(manifest.platforms, { zv902: '1.0.1600' });
    assert.ok(manifest.assets.includes('assets/fpvos_ap.bin'));
    assert.ok(manifest.assets.includes('assets/fpvos_l1c_standalone.bin'));
    assert.ok(manifest.assets.includes('assets/fpvos_cp.bin'));
    assert.ok(manifest.build.bins.fpvos_quickbar);
    assert.equal(manifest.menu[4]?.run, 'fpvos_quickbar');
    assert.equal(manifest.menu[4]?.hidden, true);
    assert.equal(manifest.config.csv_log?.default, true);
  });

  it('compiles fpvos_g3_driver.c with -Wall -Wextra -Werror and passes all checks', () => {
    const dir = mkdtempSync(join(tmpdir(), 'tg-fpvos-g3-'));
    try {
      const bin = join(dir, 'driver');
      execFileSync(
        'cc',
        ['-O2', '-Wall', '-Wextra', '-Werror', '-std=gnu11', join(here, 'fpvos_g3_driver.c'), '-o', bin],
        { stdio: 'pipe' },
      );
      const out = execFileSync(bin, [dir], { encoding: 'utf8' }).trim();
      assert.equal(out, 'fpvos g3 driver OK');
    } finally {
      rmSync(dir, { recursive: true, force: true });
    }
  });
});
