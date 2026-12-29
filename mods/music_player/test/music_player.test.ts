// SPDX-License-Identifier: AGPL-3.0-or-later
import { describe, it, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, mkdirSync, writeFileSync, rmSync, utimesSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const MOD_DIR = dirname(__dirname);

let tmp = '';
let bin = '';

function runDriver(args: string[]): string {
  return execFileSync(bin, args, { encoding: 'utf8' }).trim();
}

function ffprobeJson(filePath: string): any {
  const out = execFileSync(
    'ffprobe',
    ['-v', 'error', '-show_format', '-show_streams', '-of', 'json', filePath],
    { encoding: 'utf8' },
  );
  return JSON.parse(out);
}

function ffmpegDecodeCheck(filePath: string): void {
  execFileSync('ffmpeg', ['-v', 'error', '-i', filePath, '-f', 'null', '-'], {
    stdio: 'pipe',
  });
}

describe('music_player host logic, audio decoder & lossless MP4 DVR muxer', () => {
  before(() => {
    tmp = mkdtempSync(join(tmpdir(), 'tg-music-test-'));
    bin = join(tmp, 'driver');
    execFileSync(
      'cc',
      ['-O2', '-Wall', '-Wextra', '-Werror', '-o', bin, join(__dirname, 'driver.c'), '-lm', '-ldl'],
      { stdio: 'inherit' },
    );
  });

  after(() => {
    if (tmp) rmSync(tmp, { recursive: true, force: true });
  });

  it('isolates config path when invoked from another mod (TG_MOD_ID guard)', () => {
    const own = runDriver(['resolve', 'music_player', '/cfg/music_player.conf', '/cfg']);
    assert.equal(own, '/cfg/music_player.conf');

    const inherited = runDriver(['resolve', 'head_gestures', '/cfg/head_gestures.conf', '/cfg']);
    assert.equal(inherited, '/cfg/music_player.conf');

    const unset = runDriver(['resolve', '', '/custom/music.conf', '/cfg']);
    assert.equal(unset, '/custom/music.conf');
  });

  it('saves and reloads all config fields atomically', () => {
    const cfgPath = join(tmp, 'music_player.conf');
    const out = runDriver(['config', cfgPath]);
    assert.equal(
      out,
      'trig=1 out=2 embed=0 dvr=1 btn=1 loop=2 vol=65 toast=0 dir=/mnt/media_rw/sdcard0/FPV_Beats',
    );
  });

  it('scans nested /Music folders, cleans underscores, ignores non-audio, and sorts A-Z', () => {
    const mdir = join(tmp, 'Music');
    const sub = join(mdir, 'FPV_Mix');
    mkdirSync(sub, { recursive: true });
    const dummy = Buffer.alloc(256, 0x41);
    writeFileSync(join(mdir, 'zebra_flight.mp3'), dummy);
    writeFileSync(join(mdir, 'Alpha_Track.M4A'), dummy);
    writeFileSync(join(sub, 'beta_beat.wav'), dummy);
    writeFileSync(join(sub, 'gamma_synth.aac'), dummy);
    writeFileSync(join(mdir, 'readme.txt'), dummy);
    writeFileSync(join(mdir, '.hidden.mp3'), dummy);

    const lines = runDriver(['scan', mdir, mdir]).split('\n');
    assert.equal(lines[0], 'count=4');
    assert.deepEqual(lines.slice(1), [
      'Alpha Track|M4A',
      'beta beat|WAV',
      'gamma synth|AAC',
      'zebra flight|MP3',
    ]);
  });

  it('triggers Quick Music Drawer on Down x2 or Hold >= 500 ms without breaking stock Down x1', () => {
    const out = runDriver(['trigger']);
    assert.equal(out, 'single_short=0 dbl=0,0,1,0,0 hold=0,0,1,0 single_mode=1 off=0');
  });

  it('decodes real 48 kHz WAV and 44.1 kHz MP3 with resampling and seeking', () => {
    const wavPath = join(tmp, 'tone.wav');
    const mp3Path = join(tmp, 'tone.mp3');
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000:duration=2',
      '-ac', '2', wavPath,
    ]);
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'sine=frequency=660:sample_rate=44100:duration=2',
      '-ac', '2', '-b:a', '128k', mp3Path,
    ]);

    const wavOut = runDriver(['decode', wavPath]);
    const wavRms = Number(wavOut.match(/rms=([0-9.]+)/)?.[1] ?? 0);
    assert.ok(wavOut.includes('rate=48000 ch=2'), wavOut);
    assert.ok(wavRms > 1000 && wavRms < 3000, `Expected -18dBFS*0.64 WAV PCM RMS (~1300-1500), got ${wavOut}`);
    assert.ok(wavOut.includes('pos2=1000'), wavOut);

    const mp3Out = runDriver(['decode', mp3Path]);
    const mp3Rms = Number(mp3Out.match(/rms=([0-9.]+)/)?.[1] ?? 0);
    assert.ok(mp3Out.includes('rate=44100 ch=2'), mp3Out);
    assert.ok(mp3Rms > 1000 && mp3Rms < 3000, `Expected -18dBFS*0.64 MP3 PCM RMS (~1300-1500), got ${mp3Out}`);
  });

  it('losslessly muxes M4A (looped), MP3 (offset), and ADTS AAC into H.264/HEVC DVR videos (ffprobe + decode verified)', () => {
    const vidDji = join(tmp, 'DJI_0042.MP4');
    const vidFast = join(tmp, 'DJI_0043_fast.MP4');
    const vidHevc = join(tmp, 'DJI_0044.MOV');
    const m4aShort = join(tmp, 'short_loop.m4a');
    const mp3Track = join(tmp, 'flight_track.mp3');
    const aacTrack = join(tmp, 'adts_track.aac');

    // 1. Simulated DJI O4 H.264 video-only DVR (3.0 s, moov at end)
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'testsrc=duration=3:size=320x180:rate=30',
      '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-an', vidDji,
    ]);
    // 2. Faststart MP4 (moov before mdat)
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-i', vidDji, '-c:v', 'copy', '-movflags', '+faststart', vidFast,
    ]);
    // 3. HEVC .MOV (like O4 4K/1080p HEVC DVR)
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'testsrc=duration=2:size=320x180:rate=30',
      '-c:v', 'libx265', '-tag:v', 'hvc1', '-pix_fmt', 'yuv420p', '-an', vidHevc,
    ]);
    // 4. Short 1.5 s M4A (AAC-LC) to verify seamless looping across 3.0 s video
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000:duration=1.5',
      '-ac', '2', '-c:a', 'aac', '-b:a', '128k', m4aShort,
    ]);
    // 5. 4.0 s MP3 track (to verify mid-song start_offset_ms = 1200)
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'sine=frequency=523:sample_rate=44100:duration=4.0',
      '-ac', '2', '-b:a', '160k', mp3Track,
    ]);
    // 6. Raw ADTS AAC
    execFileSync('ffmpeg', [
      '-y', '-v', 'error', '-f', 'lavfi', '-i', 'sine=frequency=880:sample_rate=44100:duration=2.5',
      '-ac', '2', '-c:a', 'aac', '-f', 'adts', aacTrack,
    ]);

    // Test A: DJI H.264 + looped M4A AAC-LC -> DJI_0042_MUSIC.MP4
    const outA = join(tmp, 'DJI_0042_MUSIC.MP4');
    assert.equal(runDriver(['mux', vidDji, m4aShort, outA, '300']), 'rc=0');
    const pA = ffprobeJson(outA);
    assert.equal(pA.streams.length, 2);
    assert.equal(pA.streams[0].codec_type, 'video');
    assert.equal(pA.streams[0].codec_name, 'h264');
    assert.equal(pA.streams[1].codec_type, 'audio');
    assert.equal(pA.streams[1].codec_name, 'aac');
    assert.ok(Number(pA.streams[1].duration) >= 2.9, `Looped AAC duration too short: ${pA.streams[1].duration}`);
    ffmpegDecodeCheck(outA);

    // Test B: Faststart H.264 + MP3 @ 1200 ms offset (also tests atomic in-place replace!)
    assert.equal(runDriver(['mux', vidFast, mp3Track, vidFast, '1200']), 'rc=0');
    const pB = ffprobeJson(vidFast);
    assert.equal(pB.streams.length, 2);
    assert.equal(pB.streams[0].codec_name, 'h264');
    assert.equal(pB.streams[1].codec_name, 'mp3');
    assert.ok(Number(pB.streams[1].duration) >= 2.9, `MP3 duration too short: ${pB.streams[1].duration}`);
    ffmpegDecodeCheck(vidFast);

    // Test C: HEVC .MOV + raw ADTS .aac
    const outC = join(tmp, 'DJI_0044_MUSIC.MOV');
    assert.equal(runDriver(['mux', vidHevc, aacTrack, outC, '0']), 'rc=0');
    const pC = ffprobeJson(outC);
    assert.equal(pC.streams.length, 2);
    assert.equal(pC.streams[0].codec_name, 'hevc');
    assert.equal(pC.streams[1].codec_name, 'aac');
    ffmpegDecodeCheck(outC);
  });

  it('writes a synced WAV sidecar for .wav sources and finds newest non-_MUSIC DVR in DCIM', () => {
    const wavIn = join(tmp, 'tone.wav');
    const wavOut = join(tmp, 'DJI_0050.WAV');
    assert.equal(runDriver(['wavsync', wavIn, wavOut, '500', '2500']), 'rc=0');
    const pw = ffprobeJson(wavOut);
    assert.equal(pw.streams[0].codec_type, 'audio');
    assert.ok(Math.abs(Number(pw.format.duration) - 2.5) < 0.1, `Expected ~2.5s WAV, got ${pw.format.duration}`);

    const dcim = join(tmp, 'DCIM');
    const sub = join(dcim, 'DJI_001');
    mkdirSync(sub, { recursive: true });
    const oldVid = join(sub, 'DJI_0001.MP4');
    const newVid = join(sub, 'DJI_0002.MP4');
    const musicVid = join(sub, 'DJI_0002_MUSIC.MP4');
    writeFileSync(oldVid, Buffer.alloc(8192));
    writeFileSync(newVid, Buffer.alloc(8192));
    writeFileSync(musicVid, Buffer.alloc(8192));
    const nowS = Math.floor(Date.now() / 1000);
    utimesSync(oldVid, nowS - 100, nowS - 100);
    utimesSync(newVid, nowS - 2, nowS - 2);
    utimesSync(musicVid, nowS, nowS); // newer, but must be ignored because _MUSIC!

    const res = runDriver(['finddvr', dcim, String(nowS - 10)]);
    assert.equal(res, `found=1 path=${newVid}`);
  });
});
