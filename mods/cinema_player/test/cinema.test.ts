// Host tests for Cinema Player (microSD): MP4/MOV H.264/HEVC Annex-B demuxing,
// IDR keyframe seeking, microSD library scanning, and native tg_ui browser launch.
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { test } = linuxC;
const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const MOD = resolve(DIR, "..");
const REPO = resolve(MOD, "../..");
const BIN = tmpDir("tg-cinema-");

test("mp4_demux & cinema_scan parse H.264 MP4 Annex-B NALs, seek to IDR keyframes, and index microSD movies", () => {
  const bin = join(BIN, "cinema_test");
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-Wno-format-truncation", "-std=gnu11", "-o", bin, join(DIR, "cinema_test.c")], { stdio: "inherit" });

  // Also test with a real ffmpeg-encoded H.264 1920x1080 MP4 when ffmpeg is present
  const args: string[] = [];
  const hasFfmpeg = spawnSync("sh", ["-c", "command -v ffmpeg"]).status === 0;
  if (hasFfmpeg) {
    const realMp4 = join(BIN, "real_ffmpeg_1080p.mp4");
    execFileSync("ffmpeg", [
      "-nostdin", "-y", "-v", "error",
      "-f", "lavfi", "-i", "testsrc2=size=1920x1080:rate=30:duration=2",
      "-c:v", "libx264", "-g", "30", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
      realMp4,
    ], { stdio: "inherit" });
    args.push(realMp4);
  }

  const r = spawnSync(bin, args, { encoding: "utf8", timeout: 30000 });
  assert.equal(r.status, 0, `${r.stdout}\n${r.stderr}`);
  assert.match(r.stdout, /cinema_player: ok/);
});

test("cinema_player native tg_ui browser builds & renders cleanly on host (-DTG_HOST)", () => {
  const bin = join(BIN, "cinema_host");
  execFileSync("cc", [
    "-DTG_HOST", "-O2", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-format-truncation", "-std=gnu11",
    "-I", join(REPO, "device/sdk"),
    "-I", join(REPO, "device/runtime/common"),
    "-I", join(REPO, "device/lib/ui"),
    "-o", bin,
    join(MOD, "cinema_app.c"),
    join(REPO, "device/lib/ui/ui.c"),
    join(REPO, "device/lib/ui/draw.c"),
    join(REPO, "device/runtime/common/tgc.c"),
    "-lm", "-lpthread",
  ], { stdio: "inherit" });

  const root = join(BIN, "tgroot");
  mkdirSync(join(root, "data/tinkerglass/config"), { recursive: true });
  mkdirSync(join(root, "data/tinkerglass/run/ui"), { recursive: true });
  mkdirSync(join(root, "data/tinkerglass/run/display"), { recursive: true });
  mkdirSync(join(root, "mnt/media_rw/sdcard0/Movies"), { recursive: true });

  const r = spawnSync(bin, [], {
    encoding: "utf8",
    timeout: 15000,
    env: {
      ...process.env,
      TG_ROOT: root,
      TG_UI_FONTS: join(REPO, "device/lib/ui/font"),
      TG_UI_KEYS: "DOWN,BACK,DOWN,OK,RIGHT,EXIT",
    },
  });
  assert.equal(r.status, 0, `${r.stdout}\n${r.stderr}`);

  const mod = JSON.parse(readFileSync(join(MOD, "mod.json"), "utf8"));
  assert.equal(mod.id, "cinema_player");
  assert.equal(mod.platforms.zv902, "1.0.1600");
});
