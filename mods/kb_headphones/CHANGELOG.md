# Changelog

## 0.6.1

From two reviews of the code and a simulator:

- A connected drone now also stops a scan, pairing, forgetting and a connection that is still being made, within a fraction of a second (a scan: 1.3 seconds). Before, Bluetooth could stay on for up to 40 seconds.
- "Drone connected" also holds when the goggles' menu program restarts.
- What DJI's player does is passed on in RAM, no longer through a file on the goggles' storage.
- Clips: no more half a second of silence after a short pause, and the sound is closer to the picture: about 36 ms less delay in the decoder (measured with DJI's own), and a delay that the headphones report late counts at once.
- After a short hang the sound is back in step with the picture at once. Before, it could be up to 0.15 seconds off for half a minute.
- When a drone connected while Bluetooth was turning on, Bluetooth could stay on. It now always ends off (70 tries against a real Linux kernel; before, 5 failed).
- When tinkerglass ends the app, it no longer starts the background process again.
- `sound.h`: connecting never blocks, a fifth program is told at once instead of waiting forever, and one that hangs no longer keeps the headphones' buttons. Mods that copied the file should copy it again.

## 0.6.0

- Other mods can play through the headphones without Bluetooth code of their own: they copy `sound.h`, send sound, and get the delay and the headphones' buttons back. Pairing, volume and turning Bluetooth off for a drone stay in this mod.
- `headphones play` uses the same way, so it also works while the headphones are already connected, and mixes with the beeps.
- The first connection after a restart no longer fails at once with "Bluetooth did not turn on": it tries for up to 10 seconds.
- Tested on the goggles with AirPods Pro: the play/pause button, and Bluetooth turning off when a drone connects (on the bench, not in flight).
- Screenshots on the mod's card.

## 0.5.0

- The play/pause button of the headphones plays and pauses the clip in the album. AirPods also pause it when you take one out, if they do that with your phone.
- Album sound uses the delay the headphones report, so headphones other than AirPods can be in step with the picture too. Without a report it stays as it was.
- The button code comes from the Jellyfin mod by skermiebroTech (same licence).

## 0.4.2

From the findings of the mod review:

- The album's sound program is started from a thread of its own, no longer on the threads of DJI's player and menus.
- Once a drone was seen, Bluetooth stays off until the goggles say that it is gone, also when they stop telling. Turning Bluetooth off when a drone connects is still not tested with a drone.
- Before it signals its background process, the app checks that the process is its own.
- The log in the run folder can no longer grow.
- Built with SDK 1.9.0, which the mod review now uses.
- README: what stays running after the mod is stopped or removed.

## 0.4.1

- Built with SDK 1.6.0, the version the tinkerglass mod review accepts. For that, one call that newer SDKs added is gone: when you leave the app during a scan or while it connects, its window can stay a moment longer.
- The description says that turning Bluetooth off when a drone connects is not tested yet.
- README: using it next to the Jellyfin mod.

## 0.4.0

First public release (alpha).

- Scan for Bluetooth headphones, pair, choose and forget them, and play a test melody.
- Album clips recorded with AAC sound play in the headphones.
- The goggles' beeps play in the headphones while they are connected.
- Settings: Stay connected, Beeps in the headphones, Headphone volume.
- One background process keeps the connection, so opening the app no longer drops it.
- Headphones that start silent for a new source are turned up once.

Not tried yet: headphones other than AirPods Pro, and Bluetooth turning off when a drone connects.
