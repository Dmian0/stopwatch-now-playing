# Changelog

Newest first. Each entry is a change tested on the watch (see the commits for details).

## 2026-12-13 · v0.1 released

- [v0.1](https://github.com/Dmian0/stopwatch-now-playing/releases/tag/v0.1) with prebuilt firmware (tested as a fresh install).

## 2026-12-13 · English, Settings and faster artwork

- **English by default**, with **Language (English / Español)** in Settings: watch screens, notices, demo tour
  and phone setup pages. Texts measured with the real fonts. (`468d4a8`)
- **USB screenshots:** `CFG CAPTURA` + `herramientas/captura.py` save exactly what the screen shows. (`468d4a8`)
- Dark text on colored buttons showed navy blue (an `int` color was read as RGB565). (`e10db68`)
- **Settings** (G1 + G2 → Settings): dim the screen after 15 s / 30 s / 1 min / 5 min (lowers brightness, the
  first touch only wakes it), brightness, vibration and accent color. (`03c1e08`)
- **Faster album art:** reuse the downloaded image for the other size and never request it twice; the big
  cover went from ~0.9 s to ~0.4-0.7 s in Sonos mode. (`4063455`)
- Docs translated to English; the AI install is now a one-line prompt.

## 2026-12-12 · Sonos mode and fine tuning

- **Sonos mode:** the Sonos plays with its own Spotify account and the watch reads everything from the speaker
  (song, art, queue, volume, shuffle, repeat). Enter from *Playing on* or *My playlists*; picking another device
  moves the music back to Spotify. "SONOS" badge. (`037f9ae`)
- Sonos artwork (arrived without a length) and lower-screen touch correction. (`7e82081`)
- Shuffle without false toggles (the command carries the chosen value), *Up next* refreshes after shuffle, new
  view order: song, up next, my playlists, playing on. (`e0738ab`, `7baee4d`)

## 2026-12-12 · Playlists, demo, battery and color

- **My playlists:** recent, Liked Songs and your playlists, with shuffle and repeat; new Spotify scopes to read
  them. (`d5d7d79`, `32bad98`)
- **Battery** on screen and in the log. (`9e35fdf`)
- **Demo with a 7-step tour** (faster: its own screen), G1/G2 marks on the edge and a "You're done!" screen.
  (`9f6f051`, `32bad98`)
- **Setup options:** change Wi-Fi only, set up everything or go back. (`1c7e0d1`)
- **Spotify green** as accent color; shuffle/repeat dimmed with Sonos via Connect. (`d9eee6f`)

## 2026-12-12 · Phone setup

- The watch creates its own Wi-Fi, shows a QR and a portal to pick the network and Client ID; Spotify login
  (PKCE) goes through the GitHub Pages bridge page. G1+G2 to reconfigure. (`6fcddbd`, `3eb3bae`)
- Guide to install with an AI agent. (`aaeefa9`)

## 2026-12-12 · Sonos and stability

- Direct Sonos control over the local network (Spotify blocks it in its API); Sonos in *Playing on*. (`0dedc49`, `1688cf9`)
- **Fix for the "frozen" watch:** never read the body of Spotify's 204 responses. (`0dedc49`)
- Image cache, edge volume wheel, TLS timeouts. (`0dedc49`)
- Documented experiment: a Sonos can play with its own account, but Spotify doesn't see it. (`e99e961`)

## 2026-12-12 · First versions

- Spotify connection: state, art, queue, like, controls and devices; USB setup. (`1af8f16`)
- Full UI with demo data: views, gestures, buttons, vibration, fonts with accents. (`96fa47a`)
