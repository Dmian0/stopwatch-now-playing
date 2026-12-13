# StopWatch Now Playing — guide for agents

Firmware (Arduino, C++) for the **M5Stack StopWatch** (ESP32-S3, round touch AMOLED) that turns it into a music
remote: Spotify through its Web API and Sonos speakers over the local network. Setup from the phone.

Also read: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) (how it's built), [TODO.md](TODO.md) (what's missing)
and [CHANGELOG.md](CHANGELOG.md) (what was done). The [README](README.md) is for users. If you are installing the
project for someone, follow [docs/INSTALL_WITH_AI.md](docs/INSTALL_WITH_AI.md).

## How we work on this project

- **Language:** talk to the person in their language. Docs, commit messages and UI text in English (the UI
  also has Spanish, via `TX("español", "English")` in `textos.h`). Code identifiers and comments are in Spanish.
- **The owner doesn't write code.** The agent programs; ask the owner only about features, design and product
  decisions. Make technical decisions yourself and explain them in plain words.
- **Before building anything visual**, show an **HTML preview** (a claude.ai artifact/canvas) and wait for
  approval. **Measure watch texts with the real fonts** before flashing (see below), in both languages.
- **Never flash the watch without an explicit OK.** Ask the person to put it in download mode and say what to test.
- **One commit + push per change tested on the watch** and confirmed by the owner. Untested changes stay in
  local commits. Commits **without** `Co-Authored-By` or any attribution to Claude. The repo uses the GitHub
  `noreply` email (set in the local `git config`; don't change it).
- **Never personal data in the repo** (it's public): no Client ID, Wi-Fi names, home IPs or names. Check before
  each commit, e.g. `git ls-files | xargs grep -lE "<client id>|<wifi name>|<home ip>|<name>"` (with the real
  values, without writing them to files). Screenshots for docs: use the demo for playlists and devices.
- **Sub-agents:** ask first which model to use (Haiku for mechanical work, Sonnet when judgment is needed).
  Give them the **symptom and the data**, never your conclusion.
- **Diagnosis:** don't propose fixes without proving the cause. Ask what the person was doing, test their hint
  first, reproduce their real case, change one thing at a time, and treat the data point that contradicts your
  hypothesis as the main clue. Real example: the watch "froze" and the Wi-Fi was blamed because of a timing
  pattern; the person said it happened when switching speakers, and the cause was the 204 response (see traps).

## Build, flash and read the log

- Tools: `arduino-cli`, core `m5stack:esp32` 3.3.10, M5Unified 0.3.1, M5GFX 0.3.1, ArduinoJson 7.4.3.
  Board (FQBN): `m5stack:esp32:m5stack_stopwatch`.
- **Build and flash:** `herramientas/subir.sh` (builds `reloj/` with `DebugLevel=warn` and uploads).
  Build only: `arduino-cli compile -b m5stack:esp32:m5stack_stopwatch:DebugLevel=warn --output-dir reloj/build reloj`.
- **Download mode (the person does it):** on USB, hold the power button ~2 s until the green LED **blinks**
  (solid LED = normal power on). **After flashing, one click on the power button** to start: the auto reset
  leaves the watch in download mode.
- **Log:** `python3 herramientas/leer_registro.py 600 registro.txt` (in the background) and check it with
  `grep`. The firmware prints gesture events, commands with HTTP code and milliseconds, Spotify errors with
  their body, `rendimiento:` every 2 s (frame time, battery), device changes, Sonos, album-art timings.
  **Don't** open the port toggling DTR/RTS: it reboots the chip into download mode.
- **Screenshot:** `python3 herramientas/captura.py name.png --circulo` (needs Pillow; run without `-I`).
  Stop the log reader first: only one program can use the port.
- Factory firmware backup: `respaldo_fabrica/` (git-ignored). Read flash with `esptool --no-stub` (with the
  stub it hangs near 0x210000).

## Known traps (each one cost hours)

| Symptom | Cause and rule |
|---|---|
| Black screen at boot, touch and buttons work | Wait ~1.5 s before `M5.begin()` (the power chip hadn't powered the display: M5GFX logs `power_on stopped`) |
| Black screen although it draws | The display is buffered: call `M5.Display.display()` after `pushSprite` |
| Watch freezes when on USB with nobody reading | `Serial.setTxTimeoutMs(0)`; otherwise each message waits up to ~2 s |
| Commands stuck for minutes, then Wi-Fi drops and old commands fire | **Never read the body of 204 responses** (`HTTPClient::getString()` waits until the connection closes; Spotify answers 204 to transfer and volume) |
| Secure connection takes minutes | By default the TLS handshake waits 120 s and each read 30 s: use `setHandshakeTimeout(6)` and `setTimeout(6000)` |
| Sonos: 403 "Restricted device" | Spotify doesn't accept commands for Sonos nor lists it in `/me/player/devices`: the watch controls it over UPnP (port 1400) through the group **coordinator** |
| Sonos ignores shuffle/repeat (answers 200) | With Spotify Connect (source `x-sonos-vli`) Spotify handles them. They only work in **Sonos mode** (own queue, `x-rincon-queue`) |
| Sonos artwork doesn't show | It arrives `chunked`, without length: read with `HTTPClient::writeToStream` |
| Shuffle "toggles on and off" | The command must carry the value chosen on tap; don't read it when executing (a poll overwrites it) |
| Taps on the lower part don't register | They land 25-40 px below what's drawn: `corregirY()` in `entrada.cpp` (21 % of the distance to the center) |
| Swipes register as taps | Slow frames = touch read too rarely. Measure with `rendimiento:`; don't dim the screen pixel by pixel every frame |
| Cut text or blank characters | Measure width with the VLW fonts (see below); characters outside `CHARSET` in `herramientas/hacer_fuentes.py` don't exist |
| Dark text shows navy blue | `setTextColor(0x111111)` with an `int` is read as RGB565: use a `uint32_t` constant (`TINTA`) |
| 403 "Insufficient client scope" | A permission is missing in `ALCANCES` (`configuracion.cpp` and `herramientas/configurar.py`); log in again |
| "Brownout detector was triggered" resets | No confirmed cause (happened at 100 % battery and on USB). Watch `rendimiento:` (voltage) |

## Spotify and Sonos: the essentials

- Each user uses **their own Spotify app** (Personal tier: max 5 users, owner with Premium). PKCE login without
  Client Secret. Redirect URI: `https://dmian0.github.io/stopwatch-now-playing/callback.html` (bridge page in
  `docs/`, GitHub Pages) and `http://127.0.0.1:8888/callback` for the USB script.
- 2026 API changes verified in the [February guide](https://developer.spotify.com/documentation/web-api/tutorials/february-2026-migration-guide)
  and the [December changelog](https://developer.spotify.com/documentation/web-api/references/changes/december-2026):
  Like is `PUT/DELETE /me/library?uris=`; in playlists `tracks` became `items`. Check the documentation before
  using a new endpoint.
- Sonos: SSDP discovery, topology with `GetZoneGroupState`, commands and group volume to the coordinator,
  `Previous` with error 701 → restart the song. Sonos mode = ShareLink (like SoCo).

## Measuring texts before flashing

Fonts are VLW generated with `herramientas/hacer_fuentes.py` (Inter and Space Grotesk). To measure a text, read
the advance widths from the matching `.h` in `reloj/src/fuentes/` and add them up (VLW format: 24-byte header
and 28 bytes per glyph, big-endian; the 4th integer is the advance). The screen is round: less fits near the
top and bottom edges. Check English and Spanish.
