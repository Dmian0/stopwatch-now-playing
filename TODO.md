# To do and ideas

What's missing, with what we already know about each item. When something is done, remove it here and add it
to [CHANGELOG.md](CHANGELOG.md).

## To do

- **GitHub and Claude Code notifications** on the watch (original goal): PRs, issues and Claude Code session
  alerts. Not designed yet: decide what to show and where it comes from (probably through a service).
- **Release v0.1** on GitHub with release notes and a prebuilt firmware, and a **LinkedIn post** pointing to the
  AI install guide (`docs/INSTALL_WITH_AI.md`).

## To investigate

- **Brownout resets** (`E BOD: Brownout detector was triggered`). Happened at 100 % battery and on USB, during
  the demo and while turning the wheel. Cause not confirmed. The `rendimiento:` log line already includes
  voltage and charging state for next time.
- **Wi-Fi disconnects** (reasons 1, 3 and 8 in the log). Almost gone after fixing the HTTP 204 hang; watch if
  they come back and when.

## Known limitations (no fix for now)

- With a Sonos playing via **Spotify Connect**: no playlists, shuffle or repeat from the watch (Spotify blocks
  the device and the speaker ignores the change). Use Sonos mode.
- In **Sonos mode** the Spotify app doesn't see what's playing.
- **iPhone** doesn't accept volume changes through the Spotify API; some Echo devices neither (`supports_volume`).
- Liked Songs isn't a playlist in the API: the last 50 (Spotify) or 30 (Sonos) saved songs are queued.
- Code comments are in Spanish.
