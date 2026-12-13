# Install guide for AI agents

You are an AI agent helping a person install **StopWatch Now Playing** on their **M5Stack StopWatch**
(SKU C152). They probably pasted a one-line prompt and expect you to do everything you can from the computer.
Follow these steps in order. Talk to the person in **their** language, in plain words, one step at a time.

## Rules

- **Stop and ask** at every step marked **[PERSON]**: only they can do it. Say exactly what to do and what they
  should see, then wait for them to confirm.
- **Ask before flashing** anything to the watch.
- **Never ask for, print or save secrets**: Wi-Fi passwords, tokens, or their full Client ID. They type those on
  their phone, not in this chat. Never commit anything to git.
- If something fails, ask what they did and what they saw **before** proposing a fix. Check the
  [troubleshooting table](#troubleshooting) first.
- Don't change the firmware code unless the person asks.

## 1. Check the system and clone

- If you are not already inside the repository, clone it:
  `git clone https://github.com/Dmian0/stopwatch-now-playing` and work from that folder.
- Detect the OS. The commands below are for macOS/Linux; on Windows use the same `arduino-cli` commands in
  PowerShell (the serial port looks like `COM3`).

## 2. Install the toolchain

1. Install `arduino-cli` if missing (macOS: `brew install arduino-cli`; others:
   <https://arduino.github.io/arduino-cli/latest/installation/>).
2. Boards and libraries:

   ```sh
   arduino-cli config init   # ignore "already exists"
   arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
   arduino-cli core update-index
   arduino-cli core install m5stack:esp32
   arduino-cli lib install M5Unified M5GFX ArduinoJson
   ```

   Known good versions: core `m5stack:esp32` 3.3.10, M5Unified 0.3.1, M5GFX 0.3.1, ArduinoJson 7.4.3. If the
   build fails with newer versions, install these exact ones (`core install m5stack:esp32@3.3.10`,
   `lib install M5Unified@0.3.1 ...`).
3. Compile once to check everything (no watch needed):

   ```sh
   arduino-cli compile -b m5stack:esp32:m5stack_stopwatch:DebugLevel=warn --output-dir reloj/build reloj
   ```

## 3. [PERSON] Connect the watch in download mode

Ask them to plug the watch into the computer with a USB-C **data** cable (some cables only charge), then **hold
the power button about 2 seconds until the green LED blinks**. A solid LED means normal power on, not download
mode. Then confirm a port appears (`/dev/cu.usbmodem*` on macOS, `/dev/ttyACM*` on Linux, `COMx` on Windows).

## 4. (Recommended) Back up the factory firmware

Offer it; explain it lets them go back to the original firmware. Use the loop in the README section *Manual
install → step 4* (`--no-stub` is required: with the stub, reading hangs near 0x210000). Save it in
`respaldo_fabrica/` (git-ignored: it contains device data). It takes a few minutes.

## 5. Flash

Ask permission, then:

- macOS/Linux: `herramientas/subir.sh`
- Windows: `arduino-cli upload -b m5stack:esp32:m5stack_stopwatch:DebugLevel=warn -p COMx --input-dir reloj/build reloj`

## 6. [PERSON] Start the watch

After flashing the watch **stays in download mode**: ask them to **click the power button once**. They should see
**"Set up your watch"** with a QR code and a **Try demo** button (an optional tour of every gesture).

## 7. [PERSON] Create their Spotify app

Guide them screen by screen. Each person needs their own app (Spotify Personal tier: up to 5 users, the owner
needs **Premium**).

1. Open <https://developer.spotify.com/dashboard>, log in and accept the terms.
2. **Create app**. Name and description: anything (e.g. `My watch` / `Now playing on my StopWatch`).
3. **Redirect URIs**: add exactly `https://dmian0.github.io/stopwatch-now-playing/callback.html`, tap **Add**,
   then **Save**. If asked which API, choose **Web API**.
4. Open the app and keep the **Client ID** at hand (32 letters and numbers, like
   `a1b2c3d4e5f6a7b8c9d0e1f2a3b4c5d6`). The Client Secret is not used. They paste it on their phone in the next
   step, not here.

Why that GitHub address: Spotify only returns to HTTPS pages after login. That page is the same for everyone; it
runs in their browser and forwards Spotify's answer to the watch on their home network. It stores nothing.

## 8. [PERSON] Set up from the phone

1. Scan the watch's QR with the phone camera. The phone joins the watch's network (`StopWatch-XXXX`) and opens
   the setup page.
2. Choose their Wi-Fi (**2.4 GHz only**; on an iPhone hotspot turn on *Maximize Compatibility*), type the
   password and paste the Client ID.
3. The watch connects and shows a **second QR**. With the phone back on the home Wi-Fi, scan it and tap **Log in
   with Spotify**. The first time, the page reminds them to add the Redirect URI (step 7.3).
4. After accepting in Spotify, phone and watch show **All set!**

## 9. Check that it works

Ask them to play something on Spotify. The watch should show the song and artwork within a few seconds. Then
mention the basics: tap = pause/play, swipe ← → = next/previous, turn from the edge = volume, swipe ↑ ↓ =
views, hold **G1 + G2** 3 s = settings (language, brightness, color...) or change Wi-Fi.

Optional: read the watch's log to diagnose problems with `python3 herramientas/leer_registro.py 300 log.txt`
(it opens the port read-only; never toggle DTR/RTS, that reboots the watch into download mode).

## Troubleshooting

| What they see | What to do |
|---|---|
| No port appears | Data cable? Download mode (blinking LED)? Try another USB port |
| Black screen after flashing | Click the power button once: the auto reset leaves it in download mode |
| Upload fails / port busy | Close anything reading the port (serial monitors, log reader), re-enter download mode |
| Spotify says `INVALID_CLIENT: Invalid redirect URI` | The Redirect URI is missing or mistyped in their app (step 7.3) |
| Watch can't find or join the network | 2.4 GHz only; check the password; they can retry from the phone page |
| Second QR doesn't open | The phone must be on the same Wi-Fi as the watch |
| "Nothing playing" | Start playback in any Spotify app first; the watch controls an active device |
| "Session expired" | Hold G1 + G2 → Set up everything → log in again |
| Sonos speaker | Spotify blocks its API for Sonos; the watch controls it locally. Watch and speaker must share the Wi-Fi |
| Want to go back to factory firmware | `esptool write-flash 0 respaldo_fabrica/factory_16MB.bin` or M5Burner |
