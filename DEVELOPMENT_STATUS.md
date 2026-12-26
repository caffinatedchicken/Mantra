# MANTRA 0.59 preview · Worlds Beyond

See [Story Engine](STORY_ENGINE.md) for the optional local soundtrack library, timed mixes and first listening test.

The Windows test archive retains the 0.58 build number. Open **Windows → Soundscapes → World Forge**. On a fresh start the first world or layer fades out the default ocean, noise and tones. Changing only Master still counts as a fresh start. Explicitly selecting At Anchor, loading a preset or editing a layer keeps that base mix. **New blank mix** clears unsaved controls for an isolated listen and leaves saved presets alone. Select **Supermarket**, choose **Apply world**, then **Start** in Soundscapes. Try a second refrigerator panned to the other side. The PA sound is a two-note chime. There is no recorded dialogue. All 43 new sounds are procedural sketches. Use the existing **Import clip…** control for one real local recording.

After the initial choice, **Apply world** replaces the World Forge layers only. Each world has its own layer balance. Short cues wait for most of the fade-in. The renderer filters the noise bands separately and varies each background independently. Saved slider positions stay intact, though the new timbres and levels also apply to existing Forge layers. Add, duplicate and remove up to 12 layers. Volume, activity, intensity, distance, pan, variation, room send and fades belong to each instance. Continuous gestures repeat in a train, intermittent sounds leave longer gaps. Fades range from 0 to 15 seconds plus a short smoothing ramp. Select Atmosphere only, Subtle, Balanced or Cinematic in the lower left. Adjusting a group level makes it Custom. The Atmosphere and Events controls trim the two groups of new sounds. Music bed trims the Music & EQ generators. Ducking lowers live Soundscapes during audible narration, independent of the book’s volume control. Start with low levels. Narration uses its own Voice EQ and playback volume.

**Save mix** stores the visible layers and their settings with the usual preset. **Export FLAC…** uses the same renderer and snapshots the current world, without narration, ducking or future chapter changes. Automation modes are opt-in per session. Older presets open without World Forge layers. Use a new preset name for compatibility with 0.58.

- **Manual** lets you design a world. Editing an individual automated layer makes the current world manual. Switching back via the mode selector restores your previous manual layers.
- **Genre preset** holds your chosen world at a quieter level across chapters. This is a manual choice. No genre lookup runs.
- **Smart Chapter** reads only the current and earlier chapter headings in Storyteller, including streamed headings. Try **Edit rules…**. Enter one phrase per line such as `forest=Forest,90` and `haunted=Horror,62`. One match must score at least 70. Conflicting locations, too many matches and generic headings retain the last clear world. Seeking backward reconstructs the earlier scene. No upcoming titles are scanned.
- **Custom Timeline** requires an open book. Choose **Edit rules…** and enter up to 128 cues in ascending source time, e.g. `00:00:00=Supermarket,75`, `00:03:18=Silence` and `00:03:40=Horror,65` on separate lines. Silence fades the Forge layers. Other Soundscapes controls remain independent. Time follows the actual book position including seeks and speed changes. Closing the Forge panel leaves automation running. Closing Soundscapes stops it.

Keywords and optional timelines are local plain text under HKCU\Software\MANTRA\Soundscapes\Storyscapes. Timelines are keyed by Storyteller identity. No text, audio or credentials are sent to a model. See the [research notes and standalone local experiment](experiments/storyscapes/README.md) for the licensing review, test evidence and limits. Narrative analysis and adaptive music are outside this player build. Keep the 0.58 safety and upgrade notes below.

# MANTRA 0.58 · Storyteller and Soundscapes

[Release notes and upgrade guidance](releases/0.58.md)

### Soundscapes

Open **Windows → Soundscapes** and press **Start**. At Anchor mixes a changing stereo sea, pink noise and 200/206 Hz tones. Use stereo headphones for binaural tones. The left channel plays the base frequency and the right plays the base plus the difference. Select Stone Hall for a warm hum and echoing drops. Type a new mix name in the preset field and select **Save mix** to store the settings locally. Opening the window always starts silent.

### Storyteller · Local audiobooks and Voice EQ

Choose **Windows → Audiobooks…**, browse for a local, unprotected M4B or M4A and press **Play**. Book progress includes chapter ticks, elapsed and total source time, percentage and listening time left. The second slider zooms in on the selected chapter. Choose a chapter from the list or use Previous and Next. With no markers, use the book slider and personal bookmarks. Skip by 10, 15, 30 or 60 seconds. Speed ranges from 0.75× to 2× and both remaining times follow it. The bundled Signalsmith engine preserves pitch and bypasses processing at 1×. Changing speed re-buffers at the current position.

The offline AppContainer runs the existing FFmpeg MOV demuxer with FFmetadata output to read QuickTime and Nero chapters. The reader limits metadata to 1 MiB and 1,024 entries. Missing titles use chapter numbers. The previous Nero v1 reader remains a fallback. Local AAC in MP4 is the test target, up to 16 GB and seven days. Allow disk space and startup time for a temporary copy. Decoding still prefetches 30-second source blocks. Files are read only.

Name a bookmark and click **Add bookmark** or leave the name blank. Select it and press **Go to**. Up to 128 per book are stored locally under HKCU\Software\MANTRA\Audiobooks\Bookmarks. Names are plain text. The local adapter uses the existing file identity, size and modification time. Opening Storyteller restores the last successfully played local book and shows the resume time. Press **Play** to continue. Only the last selection is kept in a Windows DPAPI-protected LastBook value under HKCU\Software\MANTRA\Audiobooks. Missing, replaced, offline or disallowed files leave the field empty. On the first run after upgrading, choose your previous book once to associate its path with existing progress. Position is saved in whole seconds under Resume about every five seconds, on pause, seek and stop. Finishing clears progress but keeps bookmarks. Rewind on resume defaults to Off. Speed, skip and rewind are local preferences. Unlinked books stay local and require no account.

Voice EQ and volume apply only to narration. Original bypasses EQ. Use WASAPI Shared for music on the same endpoint. Soundscapes remains independent and its exports contain no book audio. Changing endpoints or closing the window stops narration. Skin Forge files remain compatible.

Regression checks in tests/book.cpp and tests/audio_modes.py cover pitch, chapter boundaries, titled QuickTime-only M4B, unmarked M4A, bookmarks, main-window exit during playback, automatic selection across restarts, replacement detection, Voice EQ and simultaneous streams. Manually check long books across block boundaries, USB audio and skin contrast.

### Storyteller · Optional Audiobookshelf sync preview

Back up Egg Vault before adding the first Audiobookshelf entry. Older builds may reject a vault containing the new service type. In **Windows → Audiobooks…**, select your existing book with **Browse**, then open **Audiobookshelf…**. Unlock or create Egg Vault. Enter your HTTPS server URL (a simple base path is supported) and normal Audiobookshelf username and password. **Save login and connect** stores one account in Egg Vault. Use the same user on the phone. No API key, SSO or HTTP fallback. ChickenShield controls each request, including CLUCKIFY Proxy Lock.

Select a book in **Continue Listening** or enter its library item ID. Choose **Stream and play** for online listening without a local file or download permission. The selected server book takes precedence over any unrelated file in the local field. Streamed books use the server's chapters, position, bookmarks and session. Their local sync journal is separate from the last local file. Use Continue Listening again after restarting MANTRA.

Streaming requires Audiobookshelf server transcoding and its six-second MPEG-TS HLS playlist. One or multiple source tracks are supported. ChickenShield fetches bounded segments from the same HTTPS server, including any base path. MANTRA never passes a playlist, URL or credential to FFmpeg. The offline AppContainer decodes a temporary pair of segments for the existing Voice EQ, speed and shared playback pipeline. A synced position can precede playable audio. On repeated segment 404s Storyteller shows the waiting segment, checks the playlist and can reopen a missing or stalled stream once, fetching both segments again at the same offset. Retries have a 45-second budget per pair plus in-flight request time. Stop, pause or seek interrupts the wait. If streaming stops, check the connection, Egg Vault and server transcoder and press Play. For offline listening, link or download a local copy.

For **local playback**, check **Local file** and use **Browse…** right in this dialog to change it. Selecting a server title does not select a local file. **Link file and play** reads the complete server copy once for byte comparison and checks duration within 1.5 seconds. This uses download bandwidth and requires download permission. No local audio is uploaded. **Download and play** instead saves a new file to a location you choose. Local linking and full downloads support single-file M4B/M4A books. It plays from disk after verification. **Open linked** reuses that copy. Check local disk space, including temporary decoding space. **Unlink selected file** discards pending sync changes after confirmation and preserves local audio, progress and bookmarks.

Play and Resume check the latest position before narration starts. During playback the worker checkpoints locally every five seconds, checks the server about every 15 seconds and also syncs on pause, seek, bookmark changes, stop and normal exit. Offline progress is queued per linked file in a DPAPI-protected registry value. Retry while the book is open or reopen it after reconnecting. Unlock Egg Vault and press **Sync** after a lock or credential error. Offline listening time is credited to the reconnecting session. Only rendered narration contributes to the listening delta. An ambiguous network failure may undercount listening time because an unacknowledged delta is never added twice.

A server revision change concurrent with local listening pauses playback for **Resolve…**. Choose the PC or server explicitly, even when the newer position is earlier. Bookmarks merge at whole-second precision, with conflicting edits requiring a choice. Synchronization checks progress again before writing and reads back the result. The [session API](https://api.audiobookshelf.org/) provides no documented atomic revision check. Pause one device before switching to avoid a simultaneous write. A changed server edition blocks sync.

Regression coverage includes tests/shelf.cpp and the packaged Windows tests/shelf_windows.py scenario with synthetic HTTPS, login expiry, CLUCKIFY, multi-file streaming and seeking with a different local file selected, a mismatched edition, offline replay, two-device conflicts, intentional rewind, bookmarks, completion and session accounting. In a manual handoff, the web client showed MANTRA’s saved position. After further listening on the phone, MANTRA resumed at the new position. Intentional mobile rewind is covered by the synthetic tests.

### Chakra Meditation and individual mantras

Select **Windows → Soundscapes → Chakra Meditation → Start** for a round with a low synthesized voice, quiet ambient music and reverb. **Mantras…** opens the live controls. You can also add this layer to any other mix. Earlier presets load with the layer off.

Choose a single syllable or **Seven chakras**. The round proceeds through LAM, VAM, RAM, YAM, HAM and OM. The crown can repeat OM, sing AH or pause the mantra layer. Set 1, 3, 9, 27, 54 or 108 repetitions per stage. A chant lasts 3–14 seconds plus two seconds of space for breathing. The default round lasts 56 seconds and repeats. Clear **Loop the round** to finish the vocal layer while leaving other sounds playing. A finite environment timeline can still end the whole mix.

Use **Deep**, **High** (one octave up) or **Choir** (three staggered voices). Adjust level, base pitch, resonance and the proportion of each chant spent on the closing M. AH has no M. The optional bowl marks the start of each audible stage. Changing voice, sequence, repetition count, timing, crown or loop restarts just the chant. **Save mix** includes these settings. Live FLAC export continues at the current syllable, while stopped export begins a fresh round. File length and fades remain independent of the mantra timer. All voices, breaths and bowls are synthesized locally.

### The Sunken Abbey and Music & EQ

Choose **The Sunken Abbey** from **Mix** and press **Start**. Open **Music & EQ…** to adjust Monk hum, Choir, Deep bass and Ambient separately, or add them to any other soundscape. The local synthesizer creates staggered vowel sounds, slowly overlapping chords, bass swells and occasional chimes. Each playback varies. These are synthesized voices with no lyrics or recorded samples.

**Reverb** and **Echo** add space to the environmental, vocal, pad and clip layers. The binaural tones and deep bass stay dry. The six Soundscapes EQ bands range from −12 to +12 dB. **Bass boost** sets Sub bass to +4 dB and Bass to +6 dB. **Flat EQ** resets all six gains without changing the mix or the music player's EQ. The new panel follows the active mix and can stay open during playback.

**Save mix** stores these settings. Older presets open with all new layers and effects off and the EQ flat. Both playback and FLAC export use the same generator, effects, dedicated EQ and final peak control. Live snapshots retain the current chord, synth phases and effect tails.

### Soundscapes FLAC export

Choose **Export FLAC…** while playing to capture the current mix from that point forward. The levels of automated layers stay at their current balance while waves, weather, tones and the selected local clip keep moving. To export a whole timeline instead, stop Soundscapes first. The timeline then fits the requested length without changing the pitch. There is no recording history.

Choose 1–180 whole minutes, fade in and fade out in whole seconds (zero disables each), a name and a local folder. Both fades fit inside the duration and replace the normal start and end fades. The export uses the Soundscapes master level. Music playback, system audio and the microphone are outside this renderer. **Save mix** still saves a preset.

The private renderer writes 48 kHz stereo PCM for the bundled offline encoder. Allow about 2.1 GB of temporary space per hour plus room for the 24-bit FLAC. The destination must be local and new. Cancel discards the in-progress export. The file contains the mixed sound, with no source paths or clip tags.

### Living Environments preview

Choose **The Sacred Grove** in **Mix**. **Forest to rain** runs for 45 minutes. Choose **90 s preview** for the same transitions with natural-speed sound events. In **Steady**, all layers play continuously at the selected levels. Use this mode to audition individual sounds or layer forest ambience under music indefinitely.

| Time | Change |
| --- | --- |
| 0 min | Forest wind and scattered birdsong |
| Around 10 min | Birds recede as the rain comes in |
| Around 20 min | Distant thunder and synthetic hair scratching enter |
| Around 30 min | Window taps and brown noise come forward |
| 40–45 min | All Soundscapes layers fade to silence and the independent output stops |

Layer sliders set maximum levels during automation. Activity changes the spacing of bird phrases, window taps and scratches. Change a slider without restarting. Choosing a mix or a different timeline starts the sequence from the beginning. Save mix stores the timeline and controls, never the playback position. Older MixesV1 presets open in Steady with the new sounds muted. The timeline is fixed in this preview. Hair scratch uses filtered noise and small random bursts, with no microphone or recordings.

### ASMR Forge preview

Under **Windows → Soundscapes → Import clip**, choose a local file up to 2 GB. Select a 1–120 second interval in whole seconds, MM:SS or HH:MM:SS. Preview plays the first audio stream once on the selected shared output. Enter a unique name and import to keep the clip. Sources include MP4/M4A with AAC, WebM/MKV with Opus or Vorbis, PCM WAV, MP3 and FLAC. Codec support varies. Network paths and URLs are excluded.

When a ChickenShield adapter or CLUCKIFY Proxy Lock is selected, **Browse** in ASMR Forge opens a native local file list. Double-click folders and files, use Back and Up, or paste a full local path. Desktop, Downloads and Music use local Windows locations only. The picker skips network drives and reparse points, filters by supported extension and checks the chosen path again. The standard Windows dialog remains available in ordinary mode.

The bundled file-only FFmpeg runs inside a temporary AppContainer without network capabilities. Staging needs local space for a copy of the input. MANTRA leaves the original alone and writes a stereo 48 kHz, 16-bit FLAC under `%LOCALAPPDATA%\MANTRA\Soundscapes\Clips`. Importing compressed audio preserves the source's quality limits. No original path is saved in the mix. A preview is held in memory until a different selection is prepared or the import dialog closes.

Choose one clip per mix. Clip level and Loop fade control the loop independently. Overlap is limited to half the clip duration. Use **No clip** to disconnect it. **Save mix** stores the local name and controls. Earlier presets load without a clip. The layer follows master level and the timeline fade. Stop, close or change the output to end playback. Direct video URLs and multi-clip arrangements remain outside this preview.

Soundscapes has its own WASAPI Shared worker. It can start with no track loaded, including when the idle music preference is Exclusive. For simultaneous music select **Audio → Output mode → WASAPI Shared**. Starting either source while the other needs the same endpoint exclusively shows a message and leaves the existing stream alone. Stopping music leaves the soundscape running. Stop, close, output changes and shutdown release the soundscape device. No web runtime, files, service login or network requests are required by the generator.

The DSP runs at 48 kHz stereo. The independent implementation uses the At Anchor listening demo as a reference and adapts ideas from [CluckingSleep 0.2.0](https://github.com/caffinatedchicken/CluckingSleep/tree/474cc00ef620aaf3e786b763f8554e0e353bf60e) for the hum, falling drops, rain and rolling thunder. Filter coefficients are built in. There are no recording loops or runtime downloads. Presets contain validated controls and an optional local clip name. Music EQ, pitch and the spectrum feed remain independent.

**Checks** — Run the native synthesis tests via tools/test-discovery.sh and the packaged Windows audio tests. Listen on the selected DAC with a game, check long-term level balance and try switching between presets. Audiobookshelf sync belongs to Storyteller. Soundscapes runs independently.

# MANTRA 0.57 · Living Lyrics, Metadata Forge and ChickenShield Gateway

The [0.57 release notes](releases/0.57.md) cover the changes since [0.55](https://github.com/caffinatedchicken/Mantra/releases/tag/v0.55). The 0.56 milestone is included here. Manual metadata lookup and local imports are available. Background enrichment remains off.

## Metadata Forge

`src/metadata_info.inc` reads a completed Rabbit Hole index or builds a private, cancellable local index with the loaded catalogues. Album details use matching FLAC tags in the selected folder or existing server metadata and completed track lists. No cover or quality request is issued. Missing data remains unknown. Close and reopen Artist Information to refresh a private index after changing library roots.

### Living Lyrics

The existing Lyrics window displays a sharp cover, track title and artist/album above the lyrics. Album and Skin change only this window. Blur controls the backdrop independently, with zero hiding it. Both choices last until the window closes. A missing cover uses the current skin. Both lyric views centre a horizontal reading bar using playback time. LRCLIB timestamps take priority. For plain text with at least two nonempty lines and known duration, Estimated spaces those lines evenly. Click the line being sung to align it with playback and recalculate the surrounding intervals. Protected Lyrics also supports the wheel and arrow keys. This approximation cannot detect solos or changes in vocal pace. Corrections last for this lookup only. Without a usable duration, plain lyrics remain scrollable.

One background worker reads embedded FLAC or folder artwork on local disks, then the matching saved album JPG in The Archive. For Navidrome or Ampache, try The Archive first and then the existing authenticated cover request to that library. No automatic external artwork lookup. The WebView receives only decoded 256 × 256 pixels for the current selection. The existing LRCLIB lookup and ChickenShield web restrictions remain in place.

Run `node tests/lyrics.js` and, with Google Chrome installed, `node tests/lyrics_layout.js`. Check rapid track changes, backward seeks and skin changes during playback on Windows, including an archived album and a track without art.

### Folder hints

Album Information reads the immediate album folder, for example `Artist - Album (1973) [Japan First Press] [Vinyl 24-96]`. Recognized annotations appear separately from tags and measured track audio. Conflicting hints for the same field are dropped. For local files with no album tag, right-click the track title. Missing album and artist names inferred from the folder are marked `(folder)`.

For Navidrome or Ampache, use only a path already included in a song or album response. Retain only standardized hints in the in-memory track cache. Never forward folder-derived data to lyrics, discovery or providers, or change the files. See `src/folder_hints.h`, `tests/folder_hints.cpp` and `tests/egg_windows.py`.

## Manual Fetch Metadata

From either information window, choose **Fetch Metadata**. Review or edit the tag-derived public names, then explicitly search one service. Local folder hints never populate the search box. Choose a result to preview it. **Save text** writes the displayed material and its source into The Archive. Existing copies require replacement confirmation. The original music and tags stay untouched.

- MusicBrainz returns up to 25 candidates. Select a specific release by credit, date, format, country and catalogue number. Keep artist, release group and release IDs distinct. The saved source link records the selected ID. Never reuse the first match as proof of identity.
- English Wikipedia search is independent. Preview introductions in plain text and retain attribution, revision link and CC BY-SA 4.0 notice with the excerpt.
- **Fetch front cover** uses the selected MusicBrainz release. Request the 500 px front thumbnail via Cover Art Archive. The HTTP clients never automatically follow redirects. Validate each HTTPS handoff against the exact release and file, from CAA to archive.org and optionally a numbered US or Canadian storage host. Check the original ChickenShield mode at each step. Fail closed on any other route. Only save JPEGs on explicit confirmation of permission. Prefer the original embedded or folder artwork.
- **Fetch artist photo** uses the selected artist's MusicBrainz ID, its Wikidata relation and P18 image, or the selected English Wikipedia page's free lead image. Check the preview. A page may show a different subject. Request only matching JPEG thumbnails on `thumb.wikimedia.org` or the legacy `upload.wikimedia.org` host. Match the complete HTTPS origin and the selected filename, with no redirects. Strip the known Commons imageinfo UTM suffix before validation and reject other queries. The Windows fixture verifies that both the manual MusicBrainz → Wikidata path and Wikipedia preview request the bare thumbnail path. Require a supported license and credit. Keep attribution with the offline JPEG in a UTF-8 comment, independent of the biography.
- **Preview art on selection** starts unchecked each time Fetch Metadata opens. Enabling it requests the selected image and later selections in that dialog only. Never fetch images on playback, opening the dialog or receiving a list. Display progress and errors in the image area, distinguish a missing edition cover from service errors, and leave all saving to the user. Both paths use the same network policy, 2 MiB download bound and JPEG validation.

Search results are held in memory for up to ten minutes, with a 24-query limit per provider and expiry on next use. The provider workers use the shared MusicBrainz request gate and bounded JSON reader. Closing a lookup discards late results. No account or vault unlock required. See `src/metadata_lookup.inc`, `src/metadata_fetch.inc`, `tests/metadata_results.cpp`, `tests/metadata_fetch.cpp` and `tests/egg_windows.py`.

**MusicBrainz HTTP 502 and 503** — Metadata Forge and Rabbit Hole share the same bounded retry policy. After HTTP 429, 502 or 503, allow at most two retries with 2 s and 4 s backoff. Honor longer numeric Retry-After delays up to 10 s. Stop on larger or unrecognized values. Never switch providers or network modes to recover a manual search. Failed searches do not populate the session cache. The image panel displays the search error so a service outage is distinguishable from a successful empty search.

**Next session** — Verify real-world match quality and cover routes before building background downloads. Add confirmed identity bindings separate from free text before using saved matches automatically. Keep providers and background work opt-in. Discogs and Fanart.tv remain proposals.

## Local data and windows

- In `src/now_actions.h`, append **Artist Information** to the artist menu and **Album Information** to the album menu. Preserve existing actions, IDs and layout. Before the popup, copy the displayed fields and source reference together. Keep the chosen subject pinned across track changes.
- Use two independent native modeless windows, one per type. Follow the Rabbit Hole dialog and keyboard routing in `rabbit.inc` and `main.c`. Apply `app_theme.h` colours and typography on open and skin changes, including custom Skin Forge skins. No new skin fields. Keep work off the playback thread.
- Show the artist credit and matching albums in the library. Show album artist, year, genre, tracks, edition quality and artwork where available. Reuse `track_display.h`, `album_tags.h`, `cover.cpp` and loaded Navidrome/Ampache catalogue and track data. Distinguish track artist from album artist. Prefer embedded and folder art. Missing data stays unknown.
- Share the read-only Roulette snapshot and artist index used by `rabbit_library()` and `index_library()` when available. Build lazily on a worker from captured roots and catalogues. Preserve existing share exclusions, older catalogue readers and library navigation. Opening a window must never start discovery, fetch remote tracks or prompt for credentials.

## Optional enrichment

Each adapter takes a minimal public query or confirmed ID and returns candidates, sourced fields and a status. Keep source IDs and local references internal. Never overwrite tags. Prefer confirmed IDs, then artist, title, year and edition evidence. The existing `brainz.inc` name cache can suggest a candidate. Require selection for ambiguous names or editions.

| Adapter | Proposed role and reuse |
| --- | --- |
| MusicBrainz | Resolve artists, release groups and individual releases separately. Reuse the shared request gate, bounded JSON parser and 429/502/503 retry handling. |
| Discogs | Supplement a selected edition with credits, label, catalogue number, country and format. Keep master and release IDs distinct. |
| Fanart.tv | Offer optional artist and album artwork for a confirmed compatible ID. Never silently enable another provider to obtain an ID. |

Keep providers individually off by default. In stage 2 only an explicit lookup may send allowlisted public fields. No paths, server URLs, library dumps, history, telemetry, cookies, scripts or WebView. Route every API and image request through `https_request.h` and ChickenShield. Reject unapproved hosts and redirects. A failed VPN binding must never fall back to direct access.

Before enabling each adapter, verify current authentication, limits, attribution and cache rights. Egg Vault needs distinct Use Only service and destination bindings for new secrets. Require safe header support on both HTTPS paths. Keep the adapter unavailable if this cannot be met. Never put secrets in URLs, logs, caches or exports. Preserve 0.55 lock and reauthentication rules.

Reuse the session cache pattern from Rabbit Hole. Coalesce identical requests by provider, entity type and ID or normalized query. Bound entries and expiry per provider. Keep artwork separate from the audio cache. Keep provider responses in memory only in the foundation. The Archive stores only explicitly imported or saved material independently. Discard late results after close or subject change. Keep local content visible on failure.

## The Archive · offline artist and album material

**Local import** — In either information window, import a local UTF-8 TXT (up to 256 KiB) and JPG/JPEG (up to 16 MiB) or clear the saved copies for that subject. No new network calls. See `src/metadata_archive.inc` and `tests/egg_windows.py`. Artist copies use exact credit per server or local collection, so namesakes within a source may share them. Albums use the local folder and title, or server and album ID with a per-track fallback. These are provisional keys, not provider matches. The Archive stores ordinary local files, never secrets. Automatic retrieval and the modes below are planned.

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
2. Manual lookup adds the common result model, session cache and optional MusicBrainz adapter. Test ambiguous matches, cancellation, stale results, 429/502/503, timeouts and offline recovery with fixtures.
3. Add Discogs and then Fanart.tv independently after the security and terms review. Test wrong destinations, locked credentials, VPN loss and malformed or oversized responses using synthetic data.

Before any future release, run all mandatory Windows, ChickenShield, Egg Vault, discovery and audio checks per `AGENTS.md`. Live availability remains advisory.

## ChickenShield Gateway

Use **Status → ChickenShield / Network → Enable CLUCKIFY Proxy Lock** after setting up the local listener and app rules in CLUCKIFY. This opt-in choice replaces the adapter preference for this Windows user. It never edits the system proxy. Disabling it explicitly selects Windows networking. Choose the VPN adapter again if needed. Avoid running older builds alongside the preview.

Native HTTPS uses a fixed proxy at `127.0.0.1:3687` with hostname CONNECT. Only adapter mode may enter ChickenShield’s own DNS, SMB or OpenDNS test. The proxy setting is a distinct registry value type so older players reject it as an invalid GUID. Stop active transfers before switching. After using SMB, the adapter test or a WebView, close all players and reopen before enabling Proxy Lock. WebView2 stays blocked under either protection mode. Psychedelic Mode uses a separate offline renderer. Local files and authorised cached tracks remain available. No change to Egg Vault, remote files or external service opt-ins.

**Protected Lyrics** — Both protected modes open a native window with local or archived cover art. Each LRCLIB request requires confirmation of the displayed tags and duration. No filename fallback, folder hints, automatic network lookup, web runtime or persistent lyrics cache. The request uses the shared HTTPS transport pinned to the original route and adapter. Close and reopen Lyrics to change routes. A track change invalidates pending consent, discards late results and clears the displayed lyrics. Ordinary mode retains the existing WebView. Tests cover bounded LRC parsing, plain text, blocked web startup and synthetic LRCLIB traffic through a local CONNECT proxy.

**Test scope** — The packaged Windows fixture exercises the menu, restart, blocked WebView entry points, TLS GET and POST through a local CONNECT listener and a direct-connection trap after proxy loss. CLUCKIFY must enforce app identity and VPN requirements separately. MANTRA cannot verify the listener’s identity or its upstream route. A configured proxy never earns a green VPN indicator.

**Manual check** — With the new executable approved in CLUCKIFY, stream an uncached track without relying on the Windows proxy. Check the observed destination and check for blocked adapter DNS attempts. Stop the listener with the app lock still enforced. A different uncached track should fail while local and cached playback continue. Restore the listener and retry.

### Offline Psychedelic Mode

The player embeds a native renderer and starts it in a fresh AppContainer using the same isolation checks as Album Forge. Before resume, verify the expected AppContainer SID, zero capabilities and membership in a kill-on-close job. Child creation is restricted. Pass only an unnamed shared frame and a wake event to the worker. Limit its environment to Windows application data and system folder locations. The player supplies 24 smoothed bands, the scene index and aspect ratio. It draws a fixed-size BGRX image and owns all window controls. No script, external preset, vault API, library path or remote resource is required. Failure must never start WebView2.

The Windows UI tests require the first rendered frame in both protected modes, scene switching, closed web entry points and ordinary-mode WebView lifecycle checks. A separate disposable probe must see denied IPv4 and IPv6 connections under the same worker policy while the unsandboxed control can connect. Check the real display and audio continuity during fullscreen playback on the listening PC.

### Planned next · The Bawk Collective

### Permission changes on update

1. Embed a versioned network manifest in `MANTRA.exe` as a Windows resource. Declare each feature's destinations or server types, protocols, ports, DNS needs and helper processes. For a user-configured library, declare “a Navidrome server you choose”. Keep actual private addresses, paths, credentials and tokens out of the manifest.
2. CLUCKIFY should read the resource without running the program. Compare the whole executable's SHA-256 with the locally approved fingerprint. A change requires review. The initial fingerprint alone cannot establish publisher identity. Add publisher verification with signed releases later.
3. Show changes against the last locally approved permissions. Keep new or expanded access disabled until the user approves it. For example, declining Discogs must leave approved music playback working. A signature never grants permissions. Honour prior denials and retire removed permissions.
4. Compare observed destinations with the approved profile. Distinguish blocked attempts, successful connections and gaps in observation. A quiet cache hit proves nothing about routing. Check WebView2 processes separately. Keep the ordinary WebView distinct from protected native LRCLIB requests when describing coverage.

**Acceptance checks** — Exercise a changed binary with identical permissions, a new optional destination, a rejected request, a modified manifest, loss of the proxy and uncached playback. Verify that no personal server details enter the distributed resource.

**Offline Easter egg** — Seven clicks on the chicken in About reveal “THE BAWK COLLECTIVE” on a dark background. Use bundled resources only. No network request, telemetry or vault access.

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
