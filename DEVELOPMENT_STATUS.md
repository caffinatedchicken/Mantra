# MANTRA 0.56 · Metadata Forge Foundation (stage 1)

Baseline is [0.55](https://github.com/caffinatedchicken/Mantra/releases/tag/v0.55), commit `25da73a`. Stage 1 adds two local information windows. No version bump or release. Stages 2 and 3 remain proposals.

`src/metadata_info.inc` reads a completed Rabbit Hole index or builds a private, cancellable local index with the loaded catalogues. Album details use matching FLAC tags in the selected folder or existing server metadata and completed track lists. No cover or quality request is issued. Missing data remains unknown. Close and reopen Artist Information to refresh a private index after changing library roots.

### Folder hints

Album Information reads the immediate album folder, for example `Artist - Album (1973) [Japan First Press] [Vinyl 24-96]`. Recognized annotations appear separately from tags and measured track audio. Conflicting hints for the same field are dropped. For local files with no album tag, right-click the track title. Missing album and artist names inferred from the folder are marked `(folder)`.

For Navidrome or Ampache, use only a path already included in a song or album response. Retain only standardized hints in the in-memory track cache. Never forward folder-derived data to lyrics, discovery or providers, or change the files. See `src/folder_hints.h`, `tests/folder_hints.cpp` and `tests/egg_windows.py`.

**Next session** — Review the manual Archive workflow. Resolve identity matching in stage 2 before building background downloads. Keep provider access off by default.

## Local data and windows

- In `src/now_actions.h`, append **Artist Information** to the artist menu and **Album Information** to the album menu. Preserve existing actions, IDs and layout. Before the popup, copy the displayed fields and source reference together. Keep the chosen subject pinned across track changes.
- Use two independent native modeless windows, one per type. Follow the Rabbit Hole dialog and keyboard routing in `rabbit.inc` and `main.c`. Apply `app_theme.h` colours and typography on open and skin changes, including custom Skin Forge skins. No new skin fields. Keep work off the playback thread.
- Show the artist credit and matching albums in the library. Show album artist, year, genre, tracks, edition quality and artwork where available. Reuse `track_display.h`, `album_tags.h`, `cover.cpp` and loaded Navidrome/Ampache catalogue and track data. Distinguish track artist from album artist. Prefer embedded and folder art. Missing data stays unknown.
- Share the read-only Roulette snapshot and artist index used by `rabbit_library()` and `index_library()` when available. Build lazily on a worker from captured roots and catalogues. Preserve existing share exclusions, older catalogue readers and library navigation. Opening a window must never start discovery, fetch remote tracks or prompt for credentials.

## Optional enrichment

Each adapter takes a minimal public query or confirmed ID and returns candidates, sourced fields and a status. Keep source IDs and local references internal. Never overwrite tags. Prefer confirmed IDs, then artist, title, year and edition evidence. The existing `brainz.inc` name cache can suggest a candidate. Require selection for ambiguous names or editions.

| Adapter | Proposed role and reuse |
| --- | --- |
| MusicBrainz | Resolve artists, release groups and individual releases separately. Reuse the shared request gate, bounded JSON parser and 429/503 retry handling. |
| Discogs | Supplement a selected edition with credits, label, catalogue number, country and format. Keep master and release IDs distinct. |
| Fanart.tv | Offer optional artist and album artwork for a confirmed compatible ID. Never silently enable another provider to obtain an ID. |

Keep providers individually off by default. In stage 2 only an explicit lookup may send allowlisted public fields. No paths, server URLs, library dumps, history, telemetry, cookies, scripts or WebView. Route every API and image request through `https_request.h` and ChickenShield. Reject unapproved hosts and redirects. A failed VPN binding must never fall back to direct access.

Before enabling each adapter, verify current authentication, limits, attribution and cache rights. Egg Vault needs distinct Use Only service and destination bindings for new secrets. Require safe header support on both HTTPS paths. Keep the adapter unavailable if this cannot be met. Never put secrets in URLs, logs, caches or exports. Preserve 0.55 lock and reauthentication rules.

Reuse the session cache pattern from Rabbit Hole. Coalesce identical requests by provider, entity type and ID or normalized query. Bound entries and expiry per provider. Keep artwork separate from the audio cache. Keep provider responses in memory only in the foundation. The Archive stores explicitly imported material independently. Discard late results after close or subject change. Keep local content visible on failure.

## The Archive · offline artist and album material

**Available on this branch** — In either information window, import a local UTF-8 TXT (up to 256 KiB) and JPG/JPEG (up to 16 MiB) or clear the saved copies for that subject. No new network calls. See `src/metadata_archive.inc` and `tests/egg_windows.py`. Artist copies use exact credit per server or local collection, so namesakes within a source may share them. Albums use the local folder and title, or server and album ID with a per-track fallback. These are provisional keys, not provider matches. The Archive stores ordinary local files, never secrets. Automatic retrieval and the modes below are planned.

Keep the entire music collection read-only, including writable drives, seedbox folders and linked files. Never rename, move, retag or write sidecars. Keep offline material separate from the audio cache under `%LOCALAPPDATA%\MANTRA\MetadataForge`. Use opaque keys, local paths only and bounded, validated UTF-8 text and JPEG files. A bad download or failed refresh must leave the last good copy intact.

Show biographies and artist portraits in Artist Information, and album notes and missing covers in Album Information. Prefer existing embedded and folder artwork. Treat the artist, release group and specific edition separately. A title alone cannot identify an edition. With sparse tags, ask for a match or keep the material local to that source. Only confirmed identities can link Navidrome and Ampache. Never silently replace user material.

| Mode | Planned behavior |
| --- | --- |
| Manual (default) | Read saved material offline. Only fetch on explicit request with the relevant provider enabled. |
| On Playback (opt-in) | Queue missing items for the playing subject. Coalesce repeats, yield to streaming and never prompt for credentials. |
| Library Enrichment (separate opt-in) | Preview the selected scope and data shared. Process incrementally with pause, resume, cancellation, provider limits and a storage budget. Never upload a catalogue. |

**Provider work after matching** — Verify offline storage rights for each field and image. Record source, attribution, retrieval time and any expiry. Skip items without permission. Keep the provider session cache transient. Add a way to inspect storage, refresh individual items and remove archived copies. Disable automatic modes by default and cancel pending network work on opt-out, vault lock or policy changes. Reuse ChickenShield and Egg Vault as above. No automatic fallback to a different provider.

**Acceptance** — Test sparse tags, same-name artists, conflicting editions, cached reads after an offline restart, invalid or oversized files, redirected paths, interrupted refresh and cancellation. Verify unchanged music files and directory contents, no archive traffic by default, uninterrupted playback under load, and no credential prompts on background jobs.

## Implementation order and acceptance

1. **Stage 1** — Wire both menu actions to local-only windows. Extend `tests/audio_modes.py` menu checks and test simultaneous windows, track changes during selection, missing tags, custom skins, uninterrupted playback and zero additional requests with a locked vault.
2. Add the common result model, session cache and optional MusicBrainz adapter. Test ambiguous matches, cancellation, stale results, 429/503, timeouts and offline recovery with fixtures.
3. Add Discogs and then Fanart.tv independently after the security and terms review. Test wrong destinations, locked credentials, VPN loss and malformed or oversized responses using synthetic data.

Before any future release, run all mandatory Windows, ChickenShield, Egg Vault, discovery and audio checks per `AGENTS.md`. Live availability remains advisory.

# MANTRA 0.55

Egg Vault keeps the derived key and authenticated ciphertext for the session by default. An optional AutoLock flag inside the encrypted v1 payload distinguishes an explicit 10-minute timer from the old default. Older readers still see a valid Minutes value. Exit, manual lock and Windows lock or disconnect clear the session.

The Go tests advance a simulated clock across playback, source changes, reconnects and idle time. The packaged Windows test plays cached Ampache tracks, closes an unlocked player and checks the next launch, clipboard cleanup and manual locking. These fixtures use synthetic accounts.

# MANTRA 0.54

Published from edb99a9345ce1dd51eee6c8b3d36725f2175734e after all mandatory checks passed. The [release notes and Windows x64 ZIP](https://github.com/caffinatedchicken/Mantra/releases/tag/v0.54) are public.

Now-playing actions share the text painting rectangles and snapshot metadata before opening a native popup. Explorer checks the local path again when invoked.

# MANTRA 0.53

Ambient Spectrum reads a snapshot of the existing stereo feed and runs its analysis on the UI thread. The release workflow checks frequency separation, stereo cancellation resistance, silence and decay alongside the Windows and ChickenShield gates.

## Egg Vault (0.52)

0.51 was published from 7e0563394efa408e00bb2e69156cefd157b00c36. The downloadable Windows ZIP, included source and release notes were verified.

0.52 integrates Egg Vault into the Sources menu, the protected SMB client, Navidrome, Ampache and the opt-in Last.fm provider. Format v1 uses Argon2id (64 MiB, three passes, four lanes), AES-256-GCM with authenticated version and salt, and current-user Windows DPAPI for the local envelope. Local writes use flushed temporary files, replacement and read-back verification. A separate encrypted backup supports recovery. Each service requires a matching account and destination.

The initial 0.52 packaged Windows run validated DPAPI, Windows credential migration, lock notifications, restart, WASAPI and EQ. Argon2id averaged 55 ms per derivation on the Windows runner (three iterations). The final checks also exercise corrupt backup rejection, cache access without passing a password to the player, timed reveal and clipboard ownership.

A subsequent run caught a timing issue in the packaged Roulette dialog. The resource now starts Draw, Discovery and Favourite disabled. Discovery becomes available only after scanning, and the restart test asserts readiness. Thirty additional native tests, the PCM suite, lyrics checks, Go race tests and go vet passed locally.

Run Go tests in src/sharesmb with go test -mod=mod ./egg. CI additionally runs Windows DPAPI and packaged native-dialog tests with synthetic credentials. Verify the release job before relying on the download link. Live personal accounts, physical hardware and desktop clipboard managers require separate user testing.
