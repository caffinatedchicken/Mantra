# Phase 0 architecture decision

### Playback processing

The render worker snapshots EQ settings under a short shared lock. The EQ stage owns its filters and limiter per stream and consumes interleaved integer PCM after tuning and before player volume. Settings and audio buffers stay independent of the dialog. Shared rendering tracks endpoint padding and partial decoder blocks. Exclusive uses full event buffers.

Mix Lab reuses the Rabbit Hole catalog, discovery providers and ranking matcher. The reusable FFmpeg argument builder and Windows process runner are in src/forge_format.h and src/forge_encoder.h. A background exporter fetches one original stream at a time and invokes an optional FFmpeg executable. It publishes the new folder only after all files succeed.

Discovery providers share the Rabbit Hole list and edition matching. ListenBrainz resolves names through MusicBrainz, caches artist IDs, and requests similarities or popularity on the existing background workers.

Greatest Hits snapshots the selected artist, queries Last.fm on a worker and checks only albums indexed for that artist. Results hold the original local paths or server references. Metadata matching cannot identify untagged live recordings.

Display labels can omit the final audio extension independently of playback references. Native companion dialogs share the player palette. Lyrics receives appearance updates through its existing WebView message channel. Text preferences belong to the user profile.

The now-playing metadata callback supplies artist changes to the open Rabbit Hole dialog. Native owner-drawn album rows retain full text and edition IDs for selection and keyboard navigation.

Rabbit Hole reuses the local scanner’s FLAC decoder information. Remote quality lookup runs serially on a worker for the currently listed editions, preferring album metadata and reading up to 42 original FLAC header bytes if necessary. Each label describes the first playable track.

Rabbit Hole uses a native modeless window, WinHTTP and XmlLite. A background library scan reuses the Roulette snapshot. Artist matching uses case-insensitive album artist labels and retains edition IDs. Last.fm requests run separately from playback. The API key is stored with Windows Credential Manager.

Playback publishes one atomic connection state from the audio request and cache worker. Catalog, artwork and lyrics requests do not affect these lamps. A successful HTTPS stream response with a WinHTTP server certificate context enables the TLS light. A cache hit or completed fill clears live connection indicators.

Lyrics uses a separate WebView2 controller and the shared embedded-page host. While open it receives playback time and tag changes. It sends artist, title, album and duration to LRCLIB over HTTPS. Stale fetches are aborted and late responses are ignored. Pages use separate profiles.

The menu headings open the existing native submenus. The render thread samples player volume once per WASAPI buffer. Unity gain bypasses scaling. Lower gain scales signed integer samples at the negotiated valid bit depth and preserves container padding.

The player owns one native popup menu invoked from a client-area button. The compact layout derives Signal Path visibility from client height, detached panels and the existing saved preference.

The front panel owns its paint surface. Each animation tick invalidates only the vinyl area. Signal Path visibility is a per-user display preference independent of the playback engine.

Now-playing metadata is read independently of playback by one background worker. Local FLAC Vorbis comments distinguish track artist and album artist. Remote tracks request Subsonic getSong over the existing authenticated HTTPS path. Outdated results are discarded; missing titles fall back to the track caption.

The Audio menu selects enumerated endpoint IDs and keeps the existing per-device conversion policy. Native owner-drawn transport buttons keep text for assistive technology and expose it as hover help.

The front panel is drawn with Win32 GDI. Record motion follows changes in reported playback frame position, with system animation preferences respected. Skin format 2 adds a face identifier and imports format 1 palettes.

The starter arrangement uses the current monitor work area and Win32 outer window sizes. Existing saved layout data has priority. The Windows menu can reapply the starter layout without changing playback.

Skin Roulette applies bounded hues on the UI thread. The color format carries three hue values and a version header. Audio callbacks do no artwork or palette work. Album-color extraction samples one thumbnail on a worker; a newer album or manual skin action invalidates stale results.

Remote MP3 playback uses the vendored dr_mp3 decoder from mackron/dr_libs, Git blob 9cd8fcae6cefe6fed2e59960612d199ed539aa2b (MIT-0 option, license in third_party/dr_mp3.h). Lossy source data stays in the original format in cache. PCM queue, tuning and WASAPI are shared with FLAC. MP3 frame counts are taken from available stream headers; tracks with unknown duration play to EOF without a full-file scan.

The 0.25 Ampache preview uses the Subsonic HTTPS endpoints for album enumeration, track discovery and original stream requests. Ampache and Navidrome keep distinct catalog identifiers, per-source saved logins and recent-source choices. Legacy Navidrome catalog formats remain readable.

## Explicit 192 kHz compatibility mode

The decoder worker streams a single selected track through SpeexDSP quality 10 only after an explicit retry. The producer compensates initial latency and flushes the filter to ceil(input frames / 2). RAM is bounded. Verify the 96 kHz format through the same exclusive endpoint negotiation. Third-party source from xiph/speexdsp commit 1b28a0f61bc31162979e1f26f3981fc3637095c8; BSD notices are included.

27 November 2026 · Proposed · Based on upstream documentation, without a Windows runtime or source-level audit of the exclusive path.

## Phase 1 experiment decision

At Noctis commit `8063d6d6583b9b27dcbb23e94fd61937faac63d0`, src/Noctis/Services/WasapiGainOutput.cs documents S16N as the LibVLC audio callback input and 24/16/float output negotiation. That specific integration cannot preserve the lowest eight source bits of 24-bit PCM. This conclusion is scoped to that inspected code path and revision. Noctis remains a library/UI reference.

The first executable therefore uses dr_flac (dr_libs commit `dfbebc36e7a17a0f9511798c1bd77d96f0e74413`, MIT-0 option) and a small native Win32 view. The decoder returns left-aligned signed integer samples; a bounded endpoint-sized buffer packs them for the selected device. Only the original rate, channel count and equal-or-wider integer containers are tried. The final partial buffer is zero-filled. Album playback snapshots subsequent filenames. The decoder fills each buffer across compatible native FLAC boundaries and the renderer keeps its exclusive session open. The final partial buffer is padded only at the end of a run. A change of source format requires a new session. Driver status is published after successful Start. A physical DAC measurement remains necessary for end-to-end claims.

This prototype uses user-selected album directories and a small current-user registry list. The persistent unified catalog, Qt/Avalonia choice for the production UI, and remaining phases are still open. MANTRA code is GPL-3.0-or-later; third_party/dr_flac.h retains both original license options.

## Foundation comparison

| Candidate | Stack and upstream license | Work MANTRA could reuse | Cost or uncertainty |
|---|---|---|---|
| Strawberry | C++, Qt 6, SQLite, TagLib, GStreamer; GPL v3 | Mature local collection, smart playlists, ReplayGain, scrobbling, Subsonic client and broad codec support | Largest inherited native build surface here. Upstream explicitly describes bit-perfect playback on Linux. A Windows fork still needs an audited output path and its own build pipeline. |
| Noctis | C#, Avalonia, .NET 10; MIT application; Windows package includes libVLC | Local albums, watched folders, Windows exclusive playback candidate, remote clients, smart playlists, edition UI ideas, optional Album Roulette plugin | Closest documented fit. Desktop also contains unrelated server, lyrics and plugin features. Exact decoder, fallback behavior, output telemetry and scanner separability require inspection of a pinned revision. |
| Feishin | TypeScript/Electron desktop with mpv or web playback; GPL v3 | Server browsing, search, queues and differences between Jellyfin and Subsonic-family services | Starting here would add local indexing and a verified Windows audio path alongside a browser-oriented client. Useful interaction reference. |
| Supersonic | Go/Fyne with libmpv; GPL v3 | Compact server client, gapless playback and optional exclusive output | Strong alternative for a server-first product. Local edition identity and strict output diagnostics still need design. |
| projectM | C/C++ library, OpenGL; core LGPL 2.1 | Feed PCM to its analyzer and render MilkDrop presets in a separate window | Renderer only. Test GPU/preset compatibility, frame cost and preset redistribution rights separately. |
| FFmpeg | Native libraries and CLI; generally LGPL 2.1-or-later, with license determined by configuration | Optional import, conversion, probing and later decoder coverage | Does not supply MANTRA's library or its Windows output verification. The exact binary, enabled libraries and build flags matter. |

**Decision.** Start Phase 1 with a time-boxed Noctis experiment. Inspect its Windows playback service, library scanner and packaging project at a recorded commit. Reuse the smallest independently testable parts under their licenses. Start with the upstream build as a behavioral baseline. Retain a narrow fork only if the audio path passes the tests in BUILD.md and the library can index two distinct editions without dragging the server or optional plugins into the core. A new player written entirely from scratch has the highest implementation burden for gapless queues, scanning and device recovery.

**Fallback.** Keep Avalonia and a single SQLite catalog. If Noctis cannot expose or control the negotiated output reliably, test a small dedicated Windows path using the reference libFLAC decoder and WASAPI. Preserve integer samples through the render buffer; separate transport from decoding so more codecs can follow. If the scanner is tightly coupled, retain its design as a reference and implement a minimal folder index. Revisit Strawberry if native GStreamer becomes preferable for broader codecs. GStreamer's wasapi2sink exposes an exclusive option since 1.28; pin and test the actual plugin and negotiated caps. No option alone establishes sample integrity.

## What Signal Path may say

| Stage | Evidence to display |
|---|---|
| Original | Container, codec, channels, source bit depth and sample rate from headers. For compressed streams distinguish server catalog claims from observed stream headers. Show unknown where precision is undefined. |
| Decoder | Actual sample type, valid bits, container width, channel layout and rate at decoder output. 24 valid bits can travel losslessly in a 32-bit container. |
| Processing | Active ReplayGain, EQ, 432 Hz adjustment, volume, mixing, channel conversion, dither and resampling, including input/output rates. |
| Windows output | Selected endpoint ID/name, successful stream initialization, exclusive/shared mode, rate and valid/container bits. In shared mode label the mix format separately. Mark requested, driver-accepted, and externally measured evidence distinctly. |
| DAC | Internal processing beyond the driver remains unknown unless independently measured. A DAC sample-rate light corroborates rate only. |

Strict PCM playback requires an unchanged sample sequence and rate. Probe the selected driver for each candidate format with IsFormatSupported in exclusive mode, then initialize that exact stream. A successful probe alone is insufficient. Reopen on rate change. On rejection, busy endpoint or unplug, stop and show the reason; offer an explicit shared/converted retry. Clear stale observations on every new stream. Exact zero-padding into a wider container can qualify after sample comparison. DSP controls must leave strict mode explicitly; do not claim bit-perfect status while active.

Predecode the next track into bounded RAM. For compatible formats keep one output stream across the boundary. For different rates report device reopening and measure interruption. Treat DSD native, DoP and PCM conversion as distinct paths. Capability is specific to endpoint, driver, channel count, rate and packing; track DSD64/128/256/512 separately. Defer ASIO selection and SDK licensing until hardware is available. For DSD visuals use a separately derived analysis copy only when feasible.

## Catalog, network and optional modules

Use SQLite with source, source-local track ID, edition, disc, track order and listening events. Prefer an explicit release/edition identifier; otherwise group conservatively within a source using album artist, folder/disc structure and edition tags. Never coalesce editions by title. Link equivalents manually. Store source IDs separately from mutable URLs. Disabling a source hides its albums and excludes them from roulette while retaining history.

Page database results and bulk-upsert metadata incrementally off the UI thread. Virtualize album covers and search results. Use one adapter per protocol family. Navidrome and Ampache's Subsonic interface are the first candidates; negotiate versions and test each separately. Use a native Ampache adapter if compatibility fails. Later add Jellyfin, WebDAV and SFTP; UNC/network folders use the folder scanner. Fetch audio only on play. Record server-selected formats as unknown until corroborated. Preserve TLS validation and SFTP host-key checking. Put secrets in Windows Credential Manager, with references only in SQLite; redact URLs and headers from logs.

Prefer bounded RAM. For temporary audio on disk enforce one aggregate 512 MB ceiling, including in-progress files. Reserve bytes before writes, evict least-recently-used inactive chunks, reclaim abandoned partials on startup and stream in RAM or pause when everything is pinned. Use separately bounded artwork thumbnails. Roll back incomplete scans without treating an unavailable server as a deleted collection.

Roulette samples eligible *edition IDs*, so long albums get no extra weight. Filters cover genre, artist, year, quality, source, unplayed and last play; support play, queue and favorite. Rabbit Hole records branches and backtracking, marks local matches and uses artist similarity or tags when album similarity is unavailable. Keep a single scrobble owner per source, with a persistent play event ID and explicit server/client ownership when detection is ambiguous.

projectM receives a best-effort copy of decoded PCM through a bounded queue. Drop visualization frames on overload. The renderer never blocks the output callback. YOINK is a separate optional process: supported YouTube search and official player for discovery; import only from an authorized downloadable source or local file. Preserve originals by default, stage conversions atomically and clean up after cancel/crash. Lossy-to-FLAC and higher-bitrate MP3 conversions cannot recover discarded audio.

## Distribution decision

Propose GPL-3.0-or-later for original MANTRA code, subject to checking the exact versions and compatible license options of all incorporated code. No third-party player code ships in this milestone. Preserve MIT notices for copied Noctis parts. For releases inventory every native DLL, preset, font and installer component; retain copyright notices, license texts, patches, build recipes and matching corresponding source as required. Keep LGPL libraries replaceable and meet the applicable relinking/source requirements. Exclude non-redistributable FFmpeg configurations. A separate executable still carries distribution obligations. Select projectM presets individually with permission to redistribute. Release portable ZIP and installer from the same pinned Windows build.

## Primary references reviewed

- [Strawberry features and requirements](https://github.com/strawberrymusicplayer/strawberry) and [Windows build pipeline](https://github.com/strawberrymusicplayer/strawberry-msvc-build-tools)
- [Noctis features, plugins, runtime and MIT license](https://github.com/heartached/Noctis)
- [Feishin](https://github.com/jeffvli/feishin) and [Supersonic](https://github.com/supersonic-app/supersonic)
- [projectM core and license](https://github.com/projectM-visualizer/projectm)
- [FFmpeg](https://github.com/FFmpeg/FFmpeg) and [build-specific licensing](https://ffmpeg.org/legal.html)
- [Microsoft WASAPI device formats](https://learn.microsoft.com/en-us/windows/win32/coreaudio/device-formats), [GStreamer Windows sink](https://gstreamer.freedesktop.org/documentation/wasapi2/wasapi2sink.html) and [Xiph FLAC licensing](https://xiph.org/flac/license.html)

## Skin packs · proposed

Use versioned, declarative local packs of style values, images and panel positions. MANTRA owns control behavior, audio settings and the truth of Signal Path labels. Preview a validated pack before applying it and keep a built-in default. Choosing a random skin updates presentation only.

## Optional Soulseek discovery and network management · feasibility

**Recommendation.** Connect an independent, user-configured slskd daemon through its authenticated REST API. Support both an explicitly selected loopback instance and a remote HTTPS URL with normal certificate validation. Keep the adapter disabled until configured. Core playback, library browsing and Rabbit Hole history work offline when the module is absent. No bundled daemon, Docker, Soulseek credentials in MANTRA, or protocol reimplementation is required.

| Upstream | Evaluated role | Decision |
|---|---|---|
| slskd (AGPL-3.0) | Standalone daemon handles login, peers, queues and downloads; web API accepts X-API-Key | Integrate at the HTTP boundary; test a pinned release and API permissions before enabling write actions |
| Nicotine+ (Python/GTK, GPL-3.0) | Desktop search, quality metadata and transfer UI reference | Study interaction patterns; no embedded client or copied code |
| Soulseek.NET (C#, GPL-3.0) | Protocol-level alternative | Direct use would move sessions, reconnects, sharing and transfer maintenance into MANTRA; avoid for this design |

**Server configuration.** Upstream slskd's example lists vps.slsknet.org:2271. server.slsknet.org:2242 also appears in upstream issue reports. These are Soulseek endpoints for the daemon; MANTRA accepts a slskd web API URL. Preserve the daemon operator's configuration. An HTTP success shows only API reachability. Verify API version, permissions, daemon login and an authorized transfer separately. Release 0.26.2 was identified as a candidate baseline; live compatibility remains unverified.

**Search to import.** From any Rabbit Hole artist, album or track, send a user-initiated search and keep its ID with that exploration branch. Show peer-reported filename, size, format, rate and precision where available. Sort and filter by advertised properties, keep unknown values explicit, and distinguish advertised lossless from locally inspected headers. Show probable catalog matches before transfer. Confirm the selected legally shareable file, size and destination before queueing; present transfer ID, progress, queue, cancellation and failure states. On completion preview inspected tags and ask for explicit import approval. Check content hash for exact duplicates; offer edition-aware matches separately.

**Remote handoff.** Completed bytes reside on the daemon host. A transfer-complete event alone cannot create a local track. Use an explicitly configured read-only completed-folder mapping or an authenticated byte retrieval method verified against the installed API. If neither is available show “Complete on server — local import unavailable.” Never translate a remote path directly into a local write. Read only completed regular audio files beneath the mapped root. Generate staging names, reject absolute or traversing names, reparse points, alternate streams and reserved Windows names; constrain text/art sizes, validate container headers and never execute content. Commit imports atomically without overwriting an existing edition. Account temporary bytes against the aggregate 512 MB cap; refuse an import that cannot fit, or use a validated streaming path into the confirmed final destination. Document daemon-side disk use separately.

**VPN interface lock.** Each supported MANTRA service may use Windows defaults or lock to one specific adapter. Enumerate Ethernet, Wi-Fi and available virtual adapters; identify the selected interface by stable OS identity, refresh its indices/addresses after network changes, and require re-selection if identity changes. Display actual adapter names (including those used by Proton VPN, Eddie or Mullvad). Bind MANTRA-owned IPv4 and IPv6 sockets to the selected interface and verify the route. Enforce the same policy for resolution, redirects, retries and pooled connections. If DNS, proxies or a transport cannot honor the policy, block that service in locked mode. On interface loss, cancel in-flight connections and pause. Recover only on the same verified interface, without replaying ambiguous transfer submissions. Local loopback is separately labeled. This feature is an application lock, not a machine-wide kill switch.

MANTRA → slskd and slskd → Soulseek/peers are independent connections. The second originates on the daemon host, even for local slskd. A daemon listener address, an active VPN adapter, or successful API connection does not establish its outbound route. Display “External peer route: unverified” unless independently verified on that host. A transfer already queued on slskd can continue when MANTRA disconnects. If the user requires verified VPN-only peer transfers, block enqueue while that assurance is unavailable. Do not change external routes or shares implicitly.

| Settings section | User-facing controls |
|---|---|
| Network Interfaces | Automatic or lock to adapter per supported service; show missing/unavailable state |
| Music Sources | Enable discovery; no library sharing by default |
| Remote Servers | Local/remote slskd URL, Windows Credential Manager key reference, test connection |
| Connection Status | Adapter, MANTRA API reachability, daemon login and external-route verification separately |
| Audio Quality Preferences | Format, lossless, bit depth, rate and treatment of unknown metadata |
| Transfer Management | Confirmation, progress, queue, cancel, completed-folder mapping and import |

Use a least-privilege API key stored in Windows Credential Manager. Redact headers, secrets and credential-bearing URLs. Never forward authentication to a redirected origin. Connecting must leave existing daemon share settings untouched; explain that external shares remain independently managed. Any future sharing feature requires separate affirmative permission for named folders.

Sources: [slskd](https://github.com/slskd/slskd), [configuration](https://github.com/slskd/slskd/blob/master/docs/config.md), [server example](https://github.com/slskd/slskd/blob/master/config/slskd.example.yml), [alternate endpoint report](https://github.com/slskd/slskd/issues/1040), [0.26.2](https://github.com/slskd/slskd/releases/tag/0.26.2), [Nicotine+](https://github.com/nicotine-plus/nicotine-plus), [Soulseek.NET](https://github.com/jpdillingham/Soulseek.NET), [Windows adapter enumeration](https://learn.microsoft.com/en-us/windows/win32/api/iphlpapi/nf-iphlpapi-getadaptersaddresses).

For the initial Windows 11 setup, connect to the local daemon over authenticated loopback. Bind the daemon API to loopback only for this profile. Keep loopback available when the VPN drops. VPN-only operation applies to slskd's internet connections, including server login, peer traffic and active transfers. Identify and validate a supported daemon-side or Windows enforcement mechanism before offering that guarantee.

Seeking starts a fresh playback worker at a source PCM frame and discards queued audio. The worker retains the album snapshot, output policy and pause state. Progress follows submitted endpoint buffers.

Preview 0.9 streams matching 192 kHz tracks through one resampler when the device preference authorizes album conversion. A single-track retry ends at the track boundary. The filter drains only at the end of the compatible run.

The native tree reads direct subfolders on expansion, skipping reparse points. A selected folder lists its direct FLACs and reads metadata from the first track. Existing registered folder paths become roots. Removal deletes only the registry value.

A native list box stores playlist paths in insertion order. The playlist persists as a per-user registry string list. Playback snapshots the remaining entries, then uses the existing album engine. Appended entries are picked up when the snapshot finishes.

Playback snapshots full paths and source row indices in playback order. Manual skips and mixed-format reopen use this snapshot. Enabling shuffle or changing single-track repeat during playback can reopen the stream at its reported position. Single-track repetition and repeat-all wrapping reopen the stream at their loop boundary.

Live tuning uses Signalsmith Stretch (88061fd4eda56a2353c5d65c74aa3f4ccf76f9da) and Linear (7bb1c8f36794d6980080ce817c91f8da8fe56a66), both under MIT. The producer holds a bounded lookahead in output-rate integer PCM, with track positions retained per block. At 440 Hz samples bypass floating-point processing. Shifted blocks compensate for filter latency and retain the original frame count, including the final partial block. Signal Path reports the setting on the submitted buffer. Pitch assumes a 440 Hz A4 source reference and does not detect original tuning.

Each Roulette dialog takes a snapshot of local roots and scans directories on a cancellable worker. It skips directory links, deduplicates normalized paths, and stores one candidate per folder containing FLACs. The first filename supplies album, artist and genre tags. Reservoir sampling selects among matching editions and excludes the previous choice when there is an alternative. The catalog is discarded on close.

The modeless Roulette window owns a reference to its catalog. Each active worker has its own reference and cancellation flag on the same catalog. Closing destroys the window and releases the UI reference immediately. A delayed filesystem call can finish on the worker, which then releases the old catalog. Reopening creates an independent scan.

Floating panels reparent existing browser and playlist controls into separate native windows, forwarding selection and drag messages to the player. Both panels dock by default. Roulette records embedded artwork offsets while scanning. A background task loads the selected image or a named local sidecar and scales a thumbnail via Windows GDI+. New draws supersede older results, and close releases the UI reference immediately.

Owned floating tool windows share the main task-switcher entry. A 12-pixel edge tolerance attaches a panel during a manual move. Parent-relative offsets propagate moves along acyclic panel links. Timeline position updates invalidate the whole control and WM_PAINT draws the current frame.

Visible playlist rows are inspected one at a time on a worker. Results are matched to an entry ID to tolerate edits during inspection. Source hints use media tags and then folder names. Resolution comes from the FLAC stream. Window placements, splitter values and panel links are saved together in the per-user registry before teardown.

0.17 adds a native UTF-8 M3U8 reader/writer and tree selection in click order. The Navidrome preview requests getAlbumList2 (newest, up to 50) through WinHTTP on a worker thread. Authentication uses a fresh Subsonic salt and token in a POST body. Normal Windows certificate validation applies. Redirects are disabled. Credentials stay in memory until the dialog closes or request finishes. No audio files are fetched.

0.18 pages through getAlbumList2, identifies editions by server album ID, and saves complete catalogs under LocalAppData/MANTRA/Navidrome per base URL and username. Snapshots use temporary files and atomic replacement. Tree branches materialize in groups of 250. Credentials and audio are excluded from snapshots.

0.19 resolves Navidrome album IDs with getAlbum and requests original FLAC using stream with format=raw. References contain a local source GUID, encoded track ID and display title. WinHTTP uses the trusted source URL and login in Windows Credential Manager, independent of the playlist. The decoder reads a 64 KiB sliding window and can restart a request to seek backwards. Remote tracks use individual playback sessions.

0.20 uses server song attributes and bounded original FLAC metadata reads for remote quality display. The worker reads up to 256 KiB per probe and caches successful header results per source and song for the session. Saved credentials can be reused only for the stored URL and username. Only the last source identifier is recorded as a preference.

0.21 materializes album rows directly under their source in bounded UI batches. Search matches every word against cached artist/album labels using Windows case-insensitive substring matching. No server request is made to find matching albums.

0.22 snapshots remote source/album identities into the same reservoir sampler as local editions, before the background scan starts. Catalog format 2 adds a genre field and keeps a reader for format 1. Remote album actions resolve asynchronously. The optional WebView2 window embeds Butterchurn and presets locally. A nonblocking read-only PCM tap feeds a short ring; the UI sends copies to WebGL at about 30 Hz. The browser opens no audio endpoint.

### ChickenShield development branch

The Status menu obtains adapter identities from the Windows IP Helper table. The user preference is a GUID, so an adapter rename or a change to its transient index does not select a different interface. The user-triggered public IP diagnostic resolves that GUID, selects its source address and sets the unicast interface on each diagnostic socket. It asks OpenDNS via UDP and displays the reported address for each family independently. The reply is unauthenticated. This result cannot verify application-wide protection.

The Windows integration fixture installs transactional WFP rules on a disposable executable for control measurements. The player enforces adapter selection on its own sockets. It reads back the unicast interface before allowing a connection. While Status is open it also checks the interface on every live native TCP socket. An unchecked connection in progress, an outstanding web runtime, an ordinary-network lease or an empty socket set prevents green. A failed socket readback closes that connection.

The staged SMB reader resolves the mapped drive with WNetGetConnectionW and checks the account with WNetGetUserW. It looks up readable credentials scoped to the share. When Windows has only an opaque logon credential, the interactive reader asks for the share login using CredUI. It writes the optional saved entry after successful SMB authentication and tree connection. The player supplies the FLAC decoder with callbacks on the already-bound SMB connection. Protected reads use an adapter GUID and its live interface index. A new open obtains a fresh connection after reconnection. The protected resolver queries the selected adapter’s configured DNS servers over bound TCP connections. Status shows grey with no adapter, red when the adapter is unavailable, yellow while idle or verifying, and green for verified active native connections.

Protected HTTPS and SMB use the selected interface for TCP, including queries to its DNS servers. The HTTPS client uses local Windows trust checks. A per-user lock coordinates adapter selection with ordinary HTTP requests and WebView2 startup. A MANTRA process that has started a web window keeps its marker until it exits.
