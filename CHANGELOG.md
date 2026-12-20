# Changelog

## 0.58 · Storyteller and Soundscapes

- Listen to local M4B and M4A books with chapter navigation, bookmarks, resume, pitch-preserving speed and Voice EQ.
- Connect Audiobookshelf through ChickenShield and Egg Vault for streaming, verified local copies, listening sessions, bookmark sync and offline progress with conflict resolution.
- Mix local ambience, imported clips, tones, synthetic voices and music with independent EQ and effects. Export the soundscape alone to 24-bit FLAC.

## 0.57 · Living Lyrics, Metadata Forge and ChickenShield Gateway

- Follow timed lyrics or adjust the estimated reading bar for plain text. Choose album or skin colours and background blur.
- Open Artist and Album Information, review folder hints, search metadata manually and keep local text and JPEGs in The Archive. Includes the 0.56 development milestone.
- Route native HTTPS through optional CLUCKIFY Proxy Lock. Protected playback uses native, per-request Lyrics and an offline Psychedelic Mode renderer.

## 0.55 · Egg Vault Session Fix

Unlock once for playback and navigation. The optional fixed timeout defaults to off, including for the old 10-minute default. Other saved intervals remain active. Reveal and Copy still require the master password every time.

## 0.54 · Now Playing Quick Actions

Skin-aware title, artist and album menus with metadata copy, track favourites, library navigation and local Explorer actions.

## 0.53 · Ambient Spectrum

Skin-aware frequency bars behind now-playing text, with four remembered intensity settings and a smooth pause and stop fade.

## 0.52 · Egg Vault

Optional master-password protection for music credentials with Windows DPAPI, authenticated backups, per-account migration, session locking and timed reveal or copy. Last.fm API keys travel in HTTPS request bodies.

## 0.51 · Intelligent Roulette

Ten discovery modes, local listening history, named profiles, metadata filters and the transport-button repaint correction.

## 0.50 · Equalizer refinement

Skin-aware frequency response display, 23 named factory curves, live A/B and portable custom presets.

## 0.49 · Shared output and equalizer

Selectable WASAPI Shared and Exclusive playback, saved endpoint and mode, and a live ten-band equalizer with preamp, presets and stereo peak protection.

## 0.48 · ChickenShield

- Status reports verified live native sockets in green, idle or connecting in yellow, unavailable in red and disabled in grey. The public IP test reports its own connection.

Added adapter-bound DNS for named shares, a protected HTTPS transport for music and discovery, and a startup guard for both embedded web windows.

Added a Status menu, adapter selection by stable Windows identity and an optional public IP diagnostic bound to that adapter. Native HTTPS, DNS and share reads require the selected adapter. A lost adapter interrupts remote access. The packaged player verified local FLAC decoding during the same outage.

With an adapter selected, the player can browse a mapped drive or UNC share and decode FLAC through a signed, adapter-bound SMB connection. It checks the Windows share account and can prompt for a share-specific credential. The packaged decoder was exercised with a separate NAS account across tunnel loss, reconnection and player restart.


## 0.47 · Album Forge destination picker

Browse filesystem folders, right-click to create a subfolder, or use New folder. The export picker handles its own folder menu.

## 0.46 · Bundled FFmpeg

The Windows ZIP includes the standalone encoder used by Album Forge, its build recipe, licenses and corresponding sources.

## 0.45 · Rabbit Hole Mix and portable compilations

Generate a multi-artist mix, save selected tracks as M3U8 or export portable, ordered compilations from the playlist or mix preview. Album Forge supports original audio, MP3 and FLAC, compilation tags, cover art, progress, cancellation and retry.

When ListenBrainz rankings are unavailable, Mix Lab labels its fallback selection of official MusicBrainz singles.


## 0.44 · MusicBrainz availability

Rabbit Hole and Mix Lab retry temporary HTTP 503 and 429 responses up to twice. Long or date-based Retry-After requests end the lookup.

## 0.43 · Discovery sources

ListenBrainz and MusicBrainz are the keyless default. Last.fm remains selectable. The selected provider is remembered and supplies Greatest Hits rankings.

## 0.42 · Greatest Hits

Generate a ranked selection for one library artist from Rabbit Hole. Preview source, edition and available track quality before adding selected tracks to the queue.

## 0.41.1

Fix the startup error reporting a missing GetWindowSubclass entry point. The skin refresh now finds companion dialogs by a window property.

## 0.41 · Titles and appearance

Rabbit Hole shows the album first and reserves room for its quality. Track captions hide the final audio extension. Skin Roulette offers persistent text settings for the player and companion windows.

## 0.40 · Rabbit Hole display

Album rows show source icons, track quality and album title. Selecting a row shows its full source below. Follow player starts enabled and can be turned off to explore independently. Resources use UTF-8 for punctuation.

## 0.39 · Rabbit Hole edition quality

Album rows show the first playable track’s source resolution, or MP3 bitrate when supplied by the server. Artist searches trim surrounding whitespace.

## 0.38 · Rabbit Hole

Windows → Rabbit Hole starts with the displayed artist, or accepts a typed name. Follow a Last.fm recommendation, go Back, or select a library edition and choose Open album. The first direct Last.fm lookup needs a user-supplied API key.

## 0.37 · Stream lights and compact listening

Two labeled lights beside the title reflect the audio request and its TLS status. Cached tracks have neutral lights. With both panels detached, drag the player below 270 client pixels tall for a single-line track display.

## 0.36 · Menu movement

The player repaints the menu strip after a move or resize, including during a drag with Signal Path visible. Each menu heading restores its drawing context after painting.

## 0.35 · Lyrics

Windows → Lyrics looks up the playing track on LRCLIB. Synchronized lines follow playback and seeking. Plain lyrics scroll manually. Menu headings blend into the front panel and the player refreshes its controls after resizing.

## 0.34 · Player controls

The player has direct menu headings above its display, including Help → About MANTRA. Artist, album and title stay centered across the player width. The seek rail paints from a back buffer with three quarter marks. Player volume is saved on close. At 100% the volume stage bypasses PCM processing.

## 0.33 · In-player menu

Menu beside the transport controls opens all player commands. F10 opens it from the player. About MANTRA shows the build. With both library and playlist detached, reducing the player height folds away Signal Path. Increasing the height restores it when enabled.

## 0.32 · Listening display

Audio → Show Signal Path enables the detailed readout and remembers the choice. Playback errors remain visible. The record animation repaints its own area in a single buffered update. The player requests a borderless outline on Windows 11.

## 0.31 · Now playing

The main display shows track artist, album and title, followed by the live Signal Path. Local FLAC tags and server song metadata load on a background thread. Files → Open FLAC opens a file. Audio now contains the saved per-device 192 to 96 kHz option.

## 0.30 · Transport controls

Seven centered symbol buttons include Album Roulette. Hover for the current action. Choose tuning and output device in the Audio menu. Remote track numbers display with a two-digit minimum, including older playlist entries.

## 0.29 · Built-in front panels

Analog Ritual, Phosphor, Obsidian and Silver Disc share a centered nameplate, inset track display and grooved record. Transport controls are centered with raised edges. Skin files can include the selected face and palette.

## 0.28 · Three-window startup

With no saved layout, arrange the albums and playlist beside the player on wide monitors or below it when space allows. Windows → Arrange player, albums and playlist applies this arrangement on demand.

## 0.27 · Skin Roulette

Roll coordinated colors, lock the background, display or transport buttons, and optionally reroll at startup or when playback changes albums. Use album cover colors samples artwork in the background. One saved favorite can be recalled locally; export additional palettes as .mantraskin files and import them on another PC. Includes an Analog Ritual color preset.

## 0.26 · MP3 for server albums

Remote MP3 tracks appear alongside FLAC tracks. The player requests the original stream, buffers eligible files and decodes MP3 to 16-bit PCM for the exclusive output engine. Signal Path labels the lossy source. Local browsing remains FLAC-focused.

## 0.25 · Ampache listening preview

Adds a separate Ampache HTTPS source using the existing Subsonic FLAC reader. Server selection and catalog labels survive restart. Existing Navidrome catalogs retain their identities.

## 0.24 · Progressive Navidrome playback

On a cache miss, eligible original FLAC tracks can start playing while one HTTPS transfer fills the selected disk or RAM cache. Only complete downloads enter the reusable cache.

## 0.23 · Windows preview

Adds configurable Navidrome audio caching and adjusts visualizer sizing. Windows playback through the end of streamed tracks and visualizer window coverage still need hardware testing.

## 0.22 · Unified Roulette and Psychedelic Mode

Draw local and remote albums together, fetch server covers and play or queue remote FLAC. Added an independent WebGL visualization window with four bundled Geiss presets.

## 0.21 · Flat Navidrome catalog and search

Browse all albums directly under the server and filter by artist or album in the docked or floating library.

## 0.20 · Remote file quality and saved connection settings

Show FLAC resolution for Navidrome selections and playlist entries. Reopen connection settings with the saved URL and user, and reuse the matching Windows credential.

The A4 tuning selector saves its value on change and restores it at launch.

## 0.19 · Navidrome albums and FLAC playback

Resolve tracks on selection, queue albums and stream original FLAC over authenticated HTTPS. Refresh an existing source once to register credentials.

## 0.18 · Library catalog and visible selections

Red album selection, resolution-based playlist icons, and persistent Navidrome catalog import and refresh.

## 0.17 · Multi-album drag and named playlists

Ctrl-select album folders, export and append UTF-8 playlists and preview recent albums from a Navidrome HTTPS server.

## 0.16 · Playlist labels and remembered layout

Show compact source hints and FLAC resolution. Remove a single playlist occurrence with Delete and restore the panel layout on launch. Editing an active queue may briefly reopen the audio output. Windows verification pending.

## 0.15.1 · Magnetic panels and timeline redraw

Attach or release the playlist and library by dragging. Group the floating windows with MANTRA in the Windows task switcher. Fully repaint the timeline when its thumb moves. Geometry and raster tests passed. Windows desktop verification pending.

## 0.15 · Floating panels and Roulette covers

Drag a panel heading or choose a Windows menu command to detach the album browser or playlist. The main transport stays available. Roulette loads local artwork asynchronously. Windows UI verification pending.

## 0.14.1 · Roulette close during scanning

Closing Roulette now releases the window immediately, including when a filesystem call has yet to return. Reopening starts an independent scan. Tested worker ownership under delayed cancellation. Windows UI verification pending.

## 0.14 · Local Album Roulette

Draw a local album by genre, play its tracks in album order or append them to the playlist. Removed the 528 Hz preset. Windows interaction testing is pending.

## 0.13 · Live tuning

Select 440 Hz bypass or transpose to A4=432 or 528 Hz without reopening playback. Automated tests cover pitch, output duration and integer bypass. Hardware listening is pending.

## 0.12 · Playback controls

New copper timeline with quarter marks, Previous, Play/Pause, Stop, Next, Shuffle and Repeat off/all/one. Listening order is independent of the saved playlist. Windows interaction and hardware listening tests are pending.

## 0.11 · Playlist and adjustable library panes

Drag FLAC tracks or the direct tracks of an album folder into one persistent playlist. Double-click to play. Resize or maximize the window and drag the vertical splitters. Native Windows interaction testing is pending.

## 0.10 · Music folders

Add and remove library roots, expand artist and album folders, and see FLAC tracks and first-track metadata. Prior saved albums appear as roots. Windows interaction testing is pending.

## 0.9 · Continuous converted album playback

Adjacent matching 192 kHz FLAC tracks now share one 96 kHz conversion session when the saved preference is enabled. Split and unsplit input produced identical output in automated tests.

## 0.8 · Seek within FLAC tracks

Click or drag the timeline to seek, including during pause or 192-to-96 playback. The listener confirmed the 0.7 gapless fixture on DragonFly. Windows seek interaction awaits a listening test.

## 0.7 · Continuous album playback

Consecutive native FLAC tracks with the same sample rate, bit depth and channel count share an exclusive stream. Recorded silence is preserved. Hardware listening test pending.

## Phase 1 preview 0.6

- Added a persistent per-output-device checkbox for all 192 kHz tracks, including after restart. Other rates keep native playback.

## Phase 1 preview 0.5

- Ignore track-list focus notifications when handling selection. Clicking the 96 kHz retry button after selecting a track previously could hide the button before the click completed. Show conversion startup status and offer retry after a failed converted start. Windows click-through test pending.

## Phase 1 preview 0.4

Add a per-track 192 → 96 kHz retry after the exact-rate probe fails. Ordinary Play keeps the original rate. Signal Path identifies the conversion.


## Phase 1 preview 0.3

- Try native wider integer layouts (including packed 24-bit and 24-in-32) for 16-bit input. Keep rate, channel count and sample values. Display negotiated precision separately from source depth.
- Added a short automatic three-track rate-switch fixture and stereo 16/44.1 packing regression. Windows listening test pending.

## Phase 1 preview 0.2

- The first listening test reported rough, distorted sound despite a successful 24/96 exclusive open. Cause unconfirmed.
- Decode ahead into eight reusable PCM buffers. Request at least 40 ms per exclusive render period. Keep file I/O, FLAC decoding and sample packing off the render thread.
- Include a five-second quiet 24/96 stereo reference tone. Compare the new producer's output with original samples at ten format/container combinations, including wraparound and the final partial block. Host tests do not exercise Windows scheduling.

## 2026-11-27 · Phase 1 preview 0.1

- Added the Windows x64 player, original-rate WASAPI Exclusive session, FLAC integer decoder, driver-level Signal Path and folder-based album selection.
- Added sample comparison tests and a pinned compiler build recipe. Physical DAC validation remains pending.

## 2026-11-27 · Phase 0

- Compared six upstream projects and selected Noctis for a bounded Windows feasibility test.
- Defined how to distinguish source quality, application output, driver acceptance and hardware verification.
- Recorded the source-aware catalog design, storage budgets, license checks and phase acceptance tests.
- No playback engine, installer, hardware qualification or benchmark is included.
- Added community skin packs and a favorite-aware random skin action to the Phase 4 plan.
- Investigated optional slskd discovery and added Windows VPN interface lock semantics, independent daemon routing, and import qualification to the roadmap.
- Prioritized a same-PC Windows 11 localhost deployment and its VPN-loss test.
- Added the supplied MANTRA emblem and connected the planned genre-based Audio Roulette to optional YOINK discovery.
- Selected the copper-knot logo and planned a playback-driven vinyl animation at its center.
