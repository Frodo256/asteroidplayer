# Source audit status (2026-12-18)

A full source audit of V1.1.0 found 18 issues. All have been addressed in the current source tree. This file records the fixes and the one remaining platform limitation.

## P0 — Critical

1. **FIXED — Low storage could delete the persisted queue.** `queue.json` now lives at `~/.config/asteroidplayer/queue.json`, outside the audio cache; an existing `~/AudioCache/queue.json` is migrated on startup. `CacheManager::clear()` now removes only cached audio/`.part` files.

2. **FIXED — New tracks could be skipped by the cache download guard.** `CacheManager::updateQueue()` receives the full queue and sets `m_keepIds` before prefetching. `PlayerManager` purges stale audio before rebuilding the visible queue in the add, replace, library and play-next paths.

3. **FIXED — Connection check could falsely report online.** `JellyfinClient::checkConnection()` now performs a real `GET /System/Info/Public` request every time instead of reusing a cached user ID.

4. **FIXED — Invalid QML signal handler.** `main.qml` now handles `onPlaybackStateChanged`, matching the `playing` property's `NOTIFY` signal, so the black burn-in overlay clears correctly on pause.

## P1 — Significant

5. **FIXED — Auth failures emitted the wrong signal.** `ensureUser()` now takes a failure callback and each public method emits its own `browseFetchFailed`/`audioTracksFetchFailed`. The unused `libraryFetched`/`libraryFetchFailed` signals and their `PlayerManager` handler were removed.

6. **FIXED — Shuffle state and queue membership diverged.** Add, replace, remove and play-next now update `m_unshuffledQueue` alongside `m_fullQueue`. Shuffle state and the unshuffled order are persisted in `queue.json`.

7. **FIXED — Library root connection leak on failure.** `openRoot()` no longer uses a `Qt::SingleShotConnection`; root responses are matched by request ID in the permanent `browseFetched` handler.

8. **FIXED — Cache could remain disabled after storage recovered.** `CacheManager::refreshCacheState()` now updates `m_cacheDisabled`, `m_cacheWarning`, `m_cacheLimitBytes` and emits `cacheStateChanged()` from both queue updates and download completion.

9. **FIXED — Going offline could change the current track and lose the restore position.** `PlayerManager` now tracks an authoritative resume track/position separately from the visible index. Going offline no longer overwrites the saved current ID, already-loaded media is not silently switched, and connectivity changes rebuild around the original resume track.

10. **FIXED — Pending-seek retries were shared by three handlers.** A single `QTimer` now owns restore-seek retries and only retries while the media is loaded/buffered and seekable. `positionChanged` only clears a pending seek when it is actually reached.

## P2 — Other

11. **FIXED — Dead random-library path removed.** `JellyfinClient::fetchLibrary()` and the unused `PlayerManager` handler were deleted; no `SortBy=Random` fetch remains.

12. **FIXED — Async responses were not matched to request IDs.** `LibraryBrowser` now tracks root, browse and track-fetch request IDs, ignores mismatches and uses unique IDs for each folder in a multi-folder selection. Direct song selections now keep their artist/album metadata.

13. **FIXED — Stream network errors had no fallback.** `QMediaPlayer::errorOccurred` now retries the current track from the local cache when available, otherwise transitions offline and rebuilds the visible queue around the same track.

14. **FIXED — Unseekable online streams.** `streamUrl()` now requests Jellyfin `static=true` (HTTP range seekable); if the source codec is unsupported, playback falls back to a transcoded MP3 stream and the local cached file once it is ready.

15. **FIXED — Packaging/metadata mismatches.** CPack now depends on `libkeepalive1` (the package that provides `Nemo.KeepAlive` on AsteroidOS), the desktop entry colors match `main.qml`, and the launcher translation dummy name is `Asteroid Player`.

16. **FIXED — Dead Bluetooth resume state removed.** The unused `m_wasPlayingBeforeBtDisconnect` member is gone; Bluetooth disconnect still pauses playback. Platform limitation: `BluetoothStatus.connected` reports any connected Bluetooth device, not specifically an audio sink, so a non-audio Bluetooth connection can keep playback unpaused.

17. **FIXED — Excessive `queue.json` writes.** Queue persistence is coalesced through a one-second `QTimer`; the periodic position save interval was increased to 15 seconds. Forced saves still occur on pause, exit and queue-clearing operations.

18. **FIXED — No validation of persisted queue version/format.** `savePersistedQueue()` writes `version: 1`; `loadPersistedQueue()` rejects unknown explicit versions but accepts legacy versionless V1.1 files and rewrites them on the next save.

19. **FIXED — Cache-ahead stalled on large queues.** The size limit no longer shrinks as the cache grows (cache files are counted as reclaimable space). Downloads now chain through failures instead of stopping, failed tracks are skipped and retried with a cooldown, and the cached-ahead counter counts all cached tracks ahead of the current one. When a current track near the start of a long queue leaves no old tracks to evict, the farthest cached tracks ahead are evicted to keep the window moving.

## Verified correct

- QML control properties used (`Marquee`, `IconButton`, `Label`, `PageHeader`, `Application`, `LayerStack`, `BluetoothStatus`, `KeepAlive`, `DisplayBlanking`, `Dims`, `DeviceSpecs`) are valid for the target platform; no undefined IDs were found.
- The full-screen activity `MouseArea` in `main.qml` does not swallow clicks because it uses `propagateComposedEvents` and rejects press/position events.
- `queue.json` writes use `QSaveFile`, and `purgeStaleFiles()` protects in-flight `.part` downloads when `m_keepIds` is current.
