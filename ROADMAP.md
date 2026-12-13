# Development roadmap

### 0.49 audio

Shared output and the optional ten-band EQ extend the existing player. Adaptive processing and external control are future work.

### ChickenShield

0.48 includes the Status menu, persistent adapter selection, bound IP diagnostics and Windows policy tests. Packaged Windows tests cover bound SMB and HTTPS, adapter DNS, WebView2 startup restrictions and offline Album Forge conversion. Fixture tests exercise tunnel loss with independent IPv4 and IPv6 routes and the live connection indicator during SMB reads.


0.45 adds related-artist mixes and a first local compilation export. Mix from exploration history and remote export destinations remain planned.

0.43 adds optional discovery providers to Rabbit Hole and Greatest Hits.

0.42 introduces single-artist Greatest Hits. Similar-artist mixes and Album Forge export remain planned.

0.41 extends skin support to companion windows and separates track captions from playback paths.

0.40 refines Rabbit Hole for browsing editions and following playback.

0.39 adds per-edition quality comparison to Rabbit Hole.

0.38 starts Phase 3 with similar-artist lookup, library matches and in-window exploration history. Scrobbling and listening statistics remain planned.

0.37 adds per-stream transport feedback and a shallower listening layout for detached panels.

0.35 introduces optional lyrics lookup in a separate listening window.

0.34 adds a classic in-player menu strip and live volume.

0.33 brings settings into the player and allows a compact listening height.

0.32 focuses on visual stability during playback and optional playback details.

0.31 reorganizes local file opening and output-rate preferences into menus and adds a stacked now-playing display.

0.30 refines the front panel controls and moves device and tuning choices into Audio.

Preview 0.29 ships four variations of a native front panel. The detailed concept artwork and full miniature spectrum display remain future design work.

0.28 adds a first-run three-window arrangement for the existing player panels.

0.27 introduces palette-only skins in the existing desktop layout. Choice of startup and album triggers, locks, cover colors and palette sharing are available for Windows testing. Textures, new control shapes and spinning artwork from the Analog Ritual concept remain planned.

0.26 adds experimental MP3 playback for remote libraries while hi-res FLAC remains the primary listening path. Analog Ritual is a skin concept for the later layout/skins milestone.

### Current listening preview · 0.25

Windows listening feedback confirms 0.24 started a Navidrome track while buffering, reached its end, and transitioned without an audible pause on the reported setup. Fullscreen visualization sizing was also confirmed. Phase 2 now includes an experimental Ampache source. Next milestone: play one original FLAC from Ampache alongside an existing Navidrome catalog and verify the reported resolution. Discovery, DSD qualification and YOINK remain planned.

Phase 0 is complete. Phase 1 is in progress: a cross-built Windows x64 preview is available; real-device qualification is pending. Each phase ends with recorded tests and known limitations before the next phase begins. Effort below is an engineering estimate for one experienced developer, excluding time waiting for hardware or service access.

| Phase | Deliverable | Acceptance evidence | Estimated effort |
|---|---|---|---|
| 0 · Investigation | Compare six projects, recommend a reversible first experiment, document disk budgets and tests | Six project documents and recoverable Git history | Complete |
| 1 · Core | Basic charcoal, copper and cream desktop UI; local album library; FLAC, WASAPI Exclusive, automatic rate selection and Signal Path | Windows 11 playback and failure matrix in BUILD.md; two same-title editions survive rescan | 1–3 days for feasibility, then 2–5 weeks |
| 2 · Remote | Simultaneous local, Navidrome and Ampache albums; original-quality streaming and Audio Roulette; source toggles | Same-title editions on two servers, original stream comparison, seek/cancel/offline recovery, cache pressure and all roulette filters | 3–7 weeks |
| 3 · Discovery | Last.fm scrobbling, biographies, tags, statistics, smart playlists and branching Rabbit Hole | Backtracking preserves both branches; matched artists marked; one eligible play yields one submission across server/client ownership | 2–5 weeks |
| 4 · Immersion | Separate/fullscreen projectM; multi-monitor, favorite/import/random presets, sensitivity, optional 4K and FPS limits; Mantra Mode with large art, resolution and minimal controls | Same rendered audio samples with visualizer off/on; overload, fullscreen and monitor removal tested | 2–5 weeks |
| 5 · YOINK | Supported YouTube search and playback, independently authorized imports, original preservation, FFmpeg MP3 up to 320 kbps, WAV, FLAC and Opus, tags/artwork, optional indexing | Authorized fixture conversions, metadata inspection, cancel/crash cleanup, lossy-source explanation and quota/API failures | 2–5 weeks |
| 6 · Release | Accessibility, performance, security, portable ZIP, installer and public release preparation | Clean Windows 11 install/upgrade/uninstall, reproducible input manifest, license/source bundle, offline local playback, credential/log review | 2–6 weeks plus hardware coverage |

Within Phase 1 follow-on audio work, maintain a per-format matrix for WAV, ALAC, MP3, AAC, Vorbis, Opus and WavPack, gapless, ReplayGain, parametric EQ and optional 432 Hz pitch. Cover 24/96, 24/192 and higher only on supporting endpoints. Track ASIO and each DSD rate as hardware-dependent experiments until independently validated.

Extend Phase 2 with Jellyfin, SFTP, WebDAV and network folders. Include recently added/played, most played, random albums, forgotten favorites, artists, genres, years, art and filters by source, format, bit depth and sample rate. Use synthetic metadata for large catalog tests. Refine customizable layouts, the optional light theme, keyboard navigation and accessible sizing incrementally. Optional modules and external accounts remain opt-in.

### Community skins and random selection · planned for Phase 4

Import local skin packs that customize colors, artwork frames, typography and panel layout. Offer a preview, favorite skins and one-click restoration of the default layout. A “Random skin” action draws from favorites, or all installed skins when there are no favorites. Avoid immediate repeats when there is more than one choice. Keep it independent of Audio Roulette, which already randomizes music in Phase 2.

Acceptance: switch skins during a 24/96 track without restarting playback or changing output settings. Verify keyboard access to playback and Signal Path, random selection with zero, one and multiple custom skins, and recovery from an invalid skin pack.

### Optional Rabbit Hole source and per-service VPN lock

Feasibility documented; implementation deferred until core audio and unified-library acceptance tests pass and Rabbit Hole exists. First validate one independent slskd connector and the Windows interface lock. Then add authorized search, quality filters, duplicate preview and confirmed transfers/import. Ship only supported local/remote combinations with the limitations visible. Local listening remains available with the connector disabled.

First target: MANTRA and slskd on the same Windows 11 PC, communicating over localhost. Qualify this setup first; remote slskd support follows separately.

### Audio Roulette to YOINK

Start with All genres or pick a genre. Draw one album edition from active local, Ampache and Navidrome libraries. Play it, queue it or roll again. From the result, carry the artist/album into Rabbit Hole and optionally search YouTube or the configured slskd service. Show supported YouTube playback; offer import when an authorized downloadable source exists. For authorized Soulseek files preview quality, check for duplicates and confirm the selection before transfer/import. Rolling the dice never triggers a transfer. These actions become available as their respective modules pass validation.

### Playback indicator in the MANTRA emblem
Use the selected copper-knot logo. In the player, keep the knot and lettering stationary and place a miniature vinyl record at the center. Give its label a small off-center highlight so rotation is visible. Drive the animation from actual playback state: rotate while playing, freeze on pause or buffering, and rest on stop. Respect reduced-motion settings. Verify state transitions without touching the audio path.

Preview 0.7 implements continuous native FLAC album playback for matching source formats. Windows listening verification and converted-track transitions remain open.

Phase 1 preview 0.8 adds a track timeline for navigating an album and checking transitions.

Preview 0.9 extends continuous album playback to persistent 192 to 96 kHz conversion. Hardware listening verification is pending.

Preview 0.10 adds lazy local folder navigation and persistent add/remove controls. A searchable album index remains planned.

Phase 1 preview 0.11 includes an editable listening queue, saved across sessions, and adjustable library panes.

Preview 0.12 adds timeline quarter marks, previous/next controls and album/playlist shuffle and repeat.

Phase 1 optional DSP now includes experimental live A4 tuning presets. Windows listening qualification is pending.

0.14 brings forward local Album Roulette with all-genres and genre-tag draws. Unified remote draws still belong to Phase 2.

0.14.1 addresses closing Roulette during the local catalog scan.

Preview 0.15 introduces independently movable player panels and artwork for local Roulette draws.

0.15.1 refines the Winamp-style panel interaction and seek display.

Preview 0.16 adds remembered panel layouts, single-entry removal and local FLAC resolution/source indicators.

0.17 adds local multi-album queueing and named playlists. The first Phase 2 experiment is an HTTPS album listing. Next steps include verifying the endpoint on Windows, stable source IDs, original-format streaming and unified indexing.

0.18 adds persistent Navidrome album catalogs to Music folders. Remote tracks, queue integration and streaming remain planned.

0.19 experimental Navidrome original FLAC playback, per-album browsing and queue integration. Hardware and live server validation are pending.

0.20 adds remote track resolution before playback and restores Navidrome settings for configured sources.

0.21 adds continuous Navidrome album browsing and artist/album search across mounted catalogs.

0.22 ships the first Psychedelic Mode with four converted MilkDrop presets, and local plus Navidrome Album Roulette. Custom preset import, favorites and configurable 4K output remain planned.

MANTRA-specific isolation of the embedded browser is deferred beyond 0.48. For this release the embedded web windows are unavailable when an adapter is selected.

Intelligent Roulette supplies an optional local playback-history foundation. Listening Chronicle and EggyAI remain future work.

Egg Vault v1 is scoped to MANTRA music services. Future adapters need an explicit service identity, purpose and destination binding before accessing credentials.
