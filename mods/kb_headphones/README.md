# Bluetooth Headphones

Pairs AirPods and other Bluetooth headphones with the Goggles 3 (01.00.1600): More → tinkerglass → Mods → Bluetooth Headphones.

- **Add**: put them in pairing mode, Scan, choose them.
- **Saved**: connect the ones to use, play a test melody, or forget them. The label tells whether they are connected.
- **Album**: clips recorded with sound (AAC) play with it. Connecting takes a few seconds with the first clip. Slow motion and fast
  forward are silent.
- **Buttons**: play/pause on the headphones plays and pauses the clip. Next and previous do nothing.
- **Beeps**: the goggles' beeps play in the headphones too while they are connected, a moment later than the buzzer.
- **Settings**: Stay connected, Beeps in the headphones, Headphone volume. The goggles' own volume does not change the headphones.
- With Stay connected on, opening the app or the first clip with sound connects them, and they stay connected. When they leave, the
  next clip or opening the app connects them again. Off: Bluetooth turns off 30 seconds after the last sound.
- **For use on the ground.** Bluetooth shares 2.4 GHz with the drone's link, so it turns off when a drone connects.
- DJI's Bluetooth phone link may stop working until the goggles restart.
- It loads DJI's own Bluetooth driver (`sprdbt_tty.ko`, already in the firmware) and starts DJI's `hciattach`; it writes nothing to
  `/system` or `/vendor`. tinkerglass ends the mod's own process when its session stops, and the process turns the radio off. The
  driver and `hciattach` stay loaded, with the radio off, until the goggles restart.

## Status: alpha

A [tinkerglass](https://tinkerglass.org) mod for the DJI Goggles 3 on firmware 01.00.1600. Not made or endorsed by DJI or Apple.

- Tried on one pair of goggles with AirPods Pro: pairing, the test melody, beeps, headphone volume, staying connected and album
  sound (with pause and resume) and the play/pause button work.
- Bluetooth turned off when a drone connected, on the bench. **Not tried in flight: use it on the ground.**
- Not tried yet: sound from another mod and other headphones.
- The Jellyfin mod has its own Bluetooth sound and starts DJI's `bluetoothd`. This mod does not start while that runs: restart the goggles to switch from Jellyfin's Bluetooth to this one. The two have not been tried together.

## Sound from another mod

Your mod does not need Bluetooth code. Add `"requires": { "kb_headphones": "^0.6.0" }` to its `mod.json`, copy
[sound.h](sound.h), and:

1. `sound_connect()` to this mod's run folder. If that fails, start `mods/kb_headphones/bin/headphones connect` (with
   `TG_DATA_DIR` and `TG_RUN_DIR` set to this mod's folders) and try again for a few seconds.
2. `sound_wait()` for a question. It says when the block will be heard, for keeping a picture in step, and which button was pressed.
3. Answer with one `sound_block`: 640 frames of 44.1 kHz stereo, and whether you are playing, paused or stopped.

Up to four programs can be connected (a fifth is disconnected at once); what they play is mixed with the clips and beeps. Buttons go to the one that is playing. The
connection ends when Bluetooth turns off, for example because a drone connected.

For a quick try, `headphones play` with the same two variables plays its stdin (44.1 kHz, stereo, 16-bit little endian) and connects
the headphones first if needed. It ends with the input, and exits with 1 and a sentence on stderr when it cannot play.

## How it works

It pairs through the kernel's Bluetooth management interface and speaks AVDTP itself, because the goggles' BlueZ 5.37 finds
no devices and rejects the AirPods' capabilities. It raises the
headphones' own volume once if that is near zero (AVRCP): AirPods start silent for a new source. SBC comes from DJI's own `libsbc.so`. Pairing keys are in `devices` in the
mod's data folder, readable by root only.

For the album, a preload (`album_sound.c`) notes which clip DJI's player opens, its state and its position. `headphones album`
reads the AAC track from the same file, decodes it with DJI's `libAACdec.so` and keeps in step with the position, ahead of it by the
delay the headphones report (150 ms if they report none). The buttons arrive over AVRCP (`avrcp.c`, from the Jellyfin mod);
the preload then calls the same function of DJI's player as the goggles' own button.
