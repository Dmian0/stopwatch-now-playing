# StopWatch Now Playing

Turn the **M5Stack StopWatch** (ESP32-S3, round touch AMOLED) into a pocket music remote: album art, song,
artist and progress, with touch gestures, an edge volume wheel and the two side buttons. Works with
**Spotify**, and controls **Sonos** speakers directly over your home network. Set it up from your phone, no
computer needed after installing.

<p align="center">
  <img src="docs/img/hero.jpg" width="520" alt="The StopWatch in hand, playing a song on a Sonos speaker">
</p>

<p align="center">
  <img src="docs/img/now_playing.png" width="240" alt="Now playing">
  <img src="docs/img/volume.png" width="240" alt="Volume wheel">
  <img src="docs/img/up_next.png" width="240" alt="Up next">
</p>
<p align="center">
  <img src="docs/img/playlists.png" width="240" alt="My playlists">
  <img src="docs/img/devices.png" width="240" alt="Playing on">
  <img src="docs/img/settings.png" width="240" alt="Settings">
</p>

*Screenshots taken straight from the watch over USB (`herramientas/captura.py`).*

Independent project: not affiliated with or endorsed by Spotify, Sonos or M5Stack.

## 🤖 Install it with your AI agent

Paste this into an AI coding agent that can use your computer (for example Claude Code):

```text
Install StopWatch Now Playing on my M5Stack StopWatch: clone https://github.com/Dmian0/stopwatch-now-playing and follow docs/INSTALL_WITH_AI.md.
```

The agent installs the tools, builds and flashes the firmware, and stops to ask you for the few things only you
can do: create your Spotify app, put the watch in download mode and scan two QR codes. About 20-30 minutes.

## What it does

Four views; swipe ↑ / ↓ to switch (the dots on the left show where you are):

1. **Now playing:** album art, title, artist and time. Progress is a ring around the edge.
2. **Up next:** the next 3 songs; tap one to play it.
3. **My playlists:** recently played, Liked Songs and your playlists, with artwork. Tap to play. Shuffle and
   repeat buttons on top.
4. **Playing on:** your devices (speaker, computer, phone); tap one to move the music there.

| On the screen | Action |
|---|---|
| Turn your finger starting at the edge | Volume (clockwise up), like a Wear OS touch bezel |
| Tap | Pause / play |
| Hold | Like ♥ |
| Swipe ← / → | Next / previous |
| Swipe ↑ / ↓ | Switch view |

| Button | Click | Double click | Hold |
|---|---|---|---|
| **G1** | Pause / play | Like ♥ | Next view |
| **G2** | Next | Previous | Lock / unlock touch |
| **G1 + G2** | | | 3 seconds: setup menu (Settings, change Wi-Fi, set up everything) |

Also: battery level on top, a short vibration for each action, and a **demo with a guided tour** of every
gesture before you connect anything.

**Settings:** dim the screen after 15 s / 30 s / 1 min / 5 min (the first touch only wakes it), brightness,
vibration, accent color (green, blue, red, yellow, purple, orange) and **language (English / Español)**.

### Sonos

Spotify blocks its Web API for Sonos speakers, so the watch talks to them **directly on your network** (UPnP):
play/pause, next/previous and group volume in ~50-100 ms. Tap a Sonos in *Playing on* (or pick a playlist while
a Sonos is selected) to enter **Sonos mode**: the speaker plays with its own Spotify account and the watch reads
song, artwork, queue, shuffle and repeat from the speaker itself. The watch and the speaker must be on the same
Wi-Fi.

## What you need

- An **M5Stack StopWatch** (SKU C152) and a USB-C **data** cable
- A computer for the first install (macOS, Linux or Windows)
- **Spotify Premium** (the API only controls playback with Premium)
- A 2.4 GHz Wi-Fi network (on an iPhone hotspot, turn on *Maximize Compatibility*)

## Manual install

<details>
<summary>Step by step, without an AI agent</summary>

**1. Install `arduino-cli`** (macOS: `brew install arduino-cli`; others:
[official guide](https://arduino.github.io/arduino-cli/latest/installation/)).

**2. Add the M5Stack boards and the libraries:**

```sh
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
arduino-cli core update-index
arduino-cli core install m5stack:esp32
arduino-cli lib install M5Unified M5GFX ArduinoJson
```

Tested with core `m5stack:esp32` 3.3.10, M5Unified 0.3.1, M5GFX 0.3.1, ArduinoJson 7.4.3.

**3. Download mode:** plug in the watch and hold the power button ~2 s until the green LED **blinks** (solid
LED = normal power on).

**4. (Recommended) Back up the factory firmware:**

```sh
ESPTOOL=~/Library/Arduino15/packages/m5stack/tools/esptool_py/*/esptool
mkdir -p respaldo_fabrica
for i in $(seq 0 15); do
  $ESPTOOL --port /dev/cu.usbmodem* --no-stub --after no-reset \
    read-flash $((i*1048576)) 1048576 respaldo_fabrica/parte$i.bin
done
cat respaldo_fabrica/parte*.bin > respaldo_fabrica/factory_16MB.bin
```

Restore with `$ESPTOOL --port /dev/cu.usbmodem* write-flash 0 respaldo_fabrica/factory_16MB.bin` or with
[M5Burner](https://docs.m5stack.com/en/guide/restore_factory/stopwatch). The folder is git-ignored: the backup
contains data from your device.

**5. Build and flash:** `herramientas/subir.sh`. Then **click the power button once** to start (after flashing
the watch stays in download mode).

**6. Create your Spotify app** in the [Developer Dashboard](https://developer.spotify.com/dashboard): *Create
app*, any name and description, and under **Redirect URIs** add
`https://dmian0.github.io/stopwatch-now-playing/callback.html`. Copy the **Client ID** (the Client Secret is not
used).

**7. Set up from your phone:**
1. Scan the watch's QR code: your phone joins the watch's own network (`StopWatch-XXXX`) and opens its page.
2. Pick your Wi-Fi, type the password and paste your Client ID.
3. The watch connects and shows a second QR. With your phone back on your home Wi-Fi, scan it and tap **Log in
   with Spotify**.
4. Accept in Spotify: phone and watch show **All set!**

To change Wi-Fi or account later: hold **G1 + G2** for 3 seconds.

**USB alternative:** `python3 herramientas/configurar.py` asks for the networks, opens the browser to log in and
saves everything on the watch. It also needs `http://127.0.0.1:8888/callback` as a Redirect URI. Options:
`--solo-wifi`, `--solo-spotify`.

</details>

## How it works

- The watch talks to the Spotify Web API over Wi-Fi on its own, validating certificates with a root CA bundle.
- Login is Authorization Code with **PKCE** (no Client Secret). The refresh token stays in the watch's memory.
  The GitHub Pages [bridge page](docs/callback.html) only forwards Spotify's answer to your watch on your local
  network; it stores nothing.
- Everyone uses **their own Spotify app** (Personal tier: up to 5 users, the owner needs Premium).
- Network calls run on a separate core: actions show instantly on screen and are sent in the background.
- Details in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Hardware notes (learned the hard way)

Useful if you write your own firmware for the StopWatch:

- **Wait ~1.5 s before `M5.begin()`**, or the power chip doesn't finish powering the display (black screen while
  touch and buttons work; M5GFX logs `power_on stopped`).
- The display is buffered: call `M5.Display.display()` after `pushSprite`.
- 468×468 px (center 234), round visible area. Touches in the lower half land 25-40 px low.
- After flashing, **click the power button**: the auto reset leaves the chip in download mode.
- Buttons in M5Unified: `BtnA` = GPIO2 = **G2**, `BtnB` = GPIO1 = **G1**. Vibration: `M5.Power.setVibration()`.
- `Serial.setTxTimeoutMs(0)`, or every log line can block up to ~2 s when USB is connected and nobody reads it.
- Never read the body of an HTTP **204** with `HTTPClient::getString()`: it waits until the server closes the
  connection (minutes). Spotify answers 204 to transfer and volume.
- The back `BAT` pin was mislabeled on v1.0 (it is actually a 5 V input).
- `esptool` with stub hangs reading flash near 0x210000; use `--no-stub`.

## Similar projects

Other takes on Spotify for the StopWatch and similar devices, worth a look:

- [pulsedial](https://github.com/aigamoid/pulsedial): Spotify remote for the StopWatch (ESP-IDF), album art,
  volume and like, QR setup from the phone.
- [m5stack-stopwatch-spotify-app](https://github.com/garaemon/m5stack-stopwatch-spotify-app): full-screen album
  art player for the StopWatch.
- [skfallin/StopWatch](https://github.com/skfallin/StopWatch): full custom StopWatch firmware with Home
  Assistant, an iOS companion and optional Spotify control.
- [knobby](https://github.com/quadule/knobby): Spotify remote with a physical knob for LilyGO boards.

What this one adds: local Sonos control (including playing playlists on the Sonos), your playlists, the queue,
switching devices, the edge volume wheel and a one-line install for AI agents.

## Contributing

- [CLAUDE.md](CLAUDE.md): how to work on the project (for people and AI agents): workflow, rules, known traps.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [TODO.md](TODO.md) · [CHANGELOG.md](CHANGELOG.md)

Code comments are in Spanish (the project started that way); docs are in English.

## License

[MIT](LICENSE). Inter and Space Grotesk fonts under the SIL Open Font License 1.1.
