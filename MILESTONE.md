# Milestone: V1.1.0

**Date:** 2026-12-18  
**Component version:** `VERSION` = `1.1.0`  
**Package:** `asteroidplayer-0.1.0.ipk` (CPack project version remains `0.1.0`; the package filename is intentionally unchanged for deployment compatibility)

## Scope

This milestone closes the library/queue feature set for AsteroidOS on the TicWatch Pro 2020. The queue is now built explicitly from the Jellyfin music library and fully persisted; there is no random library pull on startup.

## Included in V1.1.0

- Jellyfin authentication with `/Users/Me` fallback to `/Users`.
- Library browser rooted at the Jellyfin `Music` collection/folder.
  - Tap a song to select it; tap a folder to open it.
  - Long-press (250 ms) any item to toggle selection.
  - 3-dot menu for the selection: Add to queue, Play next, Replace queue.
  - Selected items are highlighted; menu is full-screen with color-coded actions.
- Persistent queue (`~/.config/asteroidplayer/queue.json`) containing **all** queued tracks, not only cached ones.
  - Offline: uncached tracks are hidden from the visible queue but remain saved.
  - Online: the full queue is restored and shown.
  - Playback position is saved and restored across sessions.
- Queue screen:
  - Shuffle toggle (keeps the current track playing).
  - Long-press (250 ms) multi-select.
  - Full-screen 3-dot menu: Remove from queue (orange), Play next (blue), Close (red).
  - Play next inserts selected tracks directly after the current track without restarting it.
- Hold-to-scrub on previous/next: 250 ms activation, 5x -> 100x ramp over 10 s, single seek on release.
- Cache:
  - Opus 128 kbit/s when supported, MP3 128 kbit/s fallback (watch uses MP3).
  - Maximum 500 MB, or free space minus 100 MB; disabled with warning below 100 MB free.
  - Up to 10 previous tracks retained; as many upcoming tracks as fit are prefetched.
  - Stale cached files are purged when a queue is replaced and again on the next launch.
- Master watch volume control via `com.Meego.MainVolume2` D-Bus.
- Bluetooth routing: play through the connected audio sink, pause on disconnect, internal speaker when no Bluetooth audio is present.
- Display/ OLED handling: `Nemo.KeepAlive` + `DisplayBlanking` while playing, black overlay after 15 s inactivity.
- Larger, padded touch targets on library and queue buttons.

## Post-milestone audit fixes

A full source audit found 18 issues; all are fixed in the current tree. The most important behavior changes are: real network checks for online state, authoritative resume state that survives offline visibility changes, correct cache membership updates for newly added tracks, persisted shuffle order, and MP3 transcoding for online streams. See `KNOWN_ISSUES.md` for the complete list.

## Build / deployment status

- Cross-built with the OE Qt6 SDK and packaged with CPack.
- Latest package pushed to `ceres@192.168.1.233:/home/ceres/asteroidplayer-0.1.0.ipk`.
- Requires root on the watch: `opkg install --force-reinstall /home/ceres/asteroidplayer-0.1.0.ipk`.

## Validation

- App launches on the watch without QML errors (verified by running the built plugin through `invoker`).
- UI layout changes are visually verified on device by the maintainer.
- 10-band EQ is applied with GStreamer `equalizer-10bands` through Qt's custom GStreamer audio output API; verified on device by confirming `libgstequalizer.so` is loaded during playback and position advances.
