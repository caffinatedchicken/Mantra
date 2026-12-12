# Build and verification

### Discovery verification

The mandatory Windows package test uses a loopback TLS fixture on a disposable runner. It checks successful lookup and queue insertion, bounded HTTP 503 retries, a stalled response, UI responsiveness, and retrying the same artist after recovery. The independent live-discovery job reports availability of the external services in its job summary.

### Audio verification

Run `cc tests/equalizer.c -lm -o eq-test && ./eq-test` for DSP checks. Windows CI installs a signed virtual sound device on a disposable runner and exercises the packaged player in both modes. The driver is a test dependency only.

### ChickenShield development checks

The Windows workflow builds the player, extracts the portable candidate and starts the extracted executable. The shield tests use disposable Windows runners with administrator rights. Only the runner installs the signed WireGuard MSI. The player has no WireGuard or driver installation step. Run the socket tests from a Visual Studio developer PowerShell in a disposable Windows environment with Python available. The entry point is `tests/chickenshield/direct.ps1`.

The tests distinguish a denied socket, a timeout and an HTTPS request reaching the test server. A failing ordinary connection alone does not demonstrate a working block.


0.46 builds the export helper from pinned FFmpeg, LAME and zlib source archives with tools/ffmpeg-windows.sh. Install gcc-mingw-w64-x86-64-posix, make and pkg-config on the Ubuntu builder. The Windows export checks run again from the extracted portable ZIP.

0.45 uses the existing Zig toolchain. Album Forge uses FFmpeg for stream-copy tagging and optional encoding. MP3 encoding requires libmp3lame. The Windows export test uses imageio-ffmpeg, Mutagen, OpenSSL and disposable HTTPS fixtures for both server connections. The portable ZIP does not bundle FFmpeg.

0.43 checks the keyless provider and Last.fm selector on a packaged Windows build. The live discovery check needs HTTPS access to MusicBrainz and ListenBrainz.

0.42: compile tests/mix_match.cpp with C++17 and run it. Test the final portable ZIP with the packaged Windows launch workflow.

0.41: run tests/track_caption.c and node tests/lyrics.js. Check native text settings, focus highlights, and live repaint on Windows.

0.40 embeds the source favicons from assets/sources. Their origins and licenses accompany the binary and source. Check the built dialog strings and icon payloads, then test following a player artist change on Windows.

0.39: compile tests/rabbit_quality.cpp with src/roulette.cpp and the dr_flac implementation. Pass a directory containing three separate album folders with 16/44.1, 24/96 and 24/192 FLAC fixtures.

0.38 cross-builds with Zig 0.14.1. Compile and run tests/rabbit_library.cpp and tests/nav_catalog.cpp with C++17. Check live Last.fm lookup, Back and opening local or remote editions on Windows with a valid API key.

0.37 builds with Zig 0.14.1. Compile and run tests/stream_lights.c, tests/compact_display.c and tests/layout.c. Live HTTPS, error and cache indicators need a Windows playback check.

0.36 uses the same Windows x64 build command. On Windows 11 drag the player repeatedly with Signal Path visible and hidden, then open menus at their new position.

0.35 checks: run node tests/lyrics.js for simulated responses and clock changes. The existing WebView2 runtime renders the lyrics page. Verify live HTTPS lookup, scrolling, resizing and the visualizer on Windows.

0.34 checks: compile and run tests/volume.c, tests/seek_paint.c, tests/layout.c and tests/compact_display.c. Run python3 tests/test_pcm.py. Check dragging, keyboard volume, live playback and resizing on Windows.

0.33 checks: compile and run tests/compact_display.c and tests/layout.c. Verify the Menu button, F10 and resize gestures on Windows.

0.32 uses the Windows DWM import library. Run the layout and track caption checks before packaging. Verify animation, borders and the saved Signal Path preference on Windows 11.

0.31 tag check: generate a 96 kHz FLAC tagged ALBUM=Edition B, ALBUMARTIST=Various, ARTIST=Kyuss and TITLE=El Rodeo. Compile tests/album_tags.c and pass the file path, artist and title as arguments. Run tests/output_policy.c and tests/layout.c. The Windows menu interactions, visual arrangement and live HTTPS metadata request need a listening-PC check.

0.30 checks: compile and run tests/track_caption.c, tests/layout.c and tests/saved_tuning.c. On Windows verify icon tooltips, repeat and shuffle indicators, device switching and stored live tuning.

0.29 checks: compile and run tests/skin_format.c, tests/skin_palette.c (link -lm), and tests/layout.c. Check front-panel drawing, scaling, reduced motion and pause/resume on Windows.

0.28: compile and run tests/layout.c to check wide and narrow work areas, negative monitor origins, insufficient space, first launch and saved placements. Native Windows placement still requires manual verification.

0.27 palette test: cc tests/skin_palette.c -lm -o /tmp/mantra-colors && /tmp/mantra-colors. It checks 360 hue values, all eight lock combinations and the generated text-background contrast ratios. Interactive Windows behavior still requires listening-PC testing.

Preview 0.26 adds two generated MP3 cases to python3 tests/test_pcm.py (320 kbps stereo and 128 kbps mono). They exercise the render queue and compare decoded length and samples against FFmpeg. An actual Ampache stream and device output still require a Windows listening test.

0.25 check: compile and run tests/nav_catalog.cpp with C++17 for Ampache round-trip, older Navidrome catalogs and malformed input. tests/nav_stream.cpp takes one FLAC fixture and checks decoded PCM and seeking with a simulated stream. Live Ampache authentication and WASAPI output require a Windows test.

## 0.4 conversion checks

The Windows build compiles the vendored SpeexDSP 1.2.1 standalone float resampler. The PCM test also checks output duration across chunk boundaries, stereo isolation, passband and rejection of a 60 kHz test tone. Windows button and listening tests await hardware.


### Phase 1 preview 0.2

The portable ZIP contains MANTRA.exe, a Danish quick start, license and matching source archive with build scripts. Target: Windows 11 x64. The app uses Windows system libraries, needs no installer, and performs no network operations. The developer build used Zig 0.14.1 (83.2 MB compiler wheel; 337 MB extracted). No compiler is needed on the listening PC.

From the source tree on Linux, run `ZIG=/path/to/zig ./build.sh`. Output: build/MANTRA.exe. The pinned decoder and compiled icon input are vendored. Run `python3 tests/test_pcm.py` with a C compiler and FFmpeg available. The test encodes deterministic signed samples including low-bit changes and extremes, decodes with the production library, then compares every packed sample. It covers mono 16/44.1, stereo 16/48, 24/96 and 24/192, and each supported lossless output width. Windows event timing, tail padding and the final endpoint remain outside that test.

## Estimated disk before installing anything

Planning allowances for a Windows x64 development machine, additional to the OS. These are provisional budgets, not measured installation sizes. Existing tools can reduce the incremental requirement; simultaneous architectures, symbols and retained packages can increase it.

| Activity | Additional free space to budget |
|---|---|
| Phase 0 documents and history | Under 1 MB |
| Small upstream source inspection | 10–200 MB; prefer individual files, then a shallow filtered checkout |
| Noctis/.NET experiment | 2–6 GB including SDK, NuGet packages, native runtime, intermediate output and one publish tree |
| Full Strawberry native stack | 10–30+ GB for compiler/SDK, Qt, GStreamer, dependencies and intermediates; potentially more if rebuilding everything |
| Playback fixtures | Under 20 MB for short generated FLACs, one at a time |
| User runtime | Audio cache at most 512 MB by default; catalog, thumbnails, installed package and user-owned imports accounted separately |

Before a large install, inventory existing tools, record free disk, resolve selected package sizes, and report download, installed and peak workspace estimates. Prefer a disposable Windows builder for the SDK and send only the portable candidate to the listening PC. Use one architecture and release configuration initially. No Docker is needed.

## Reproducible Windows experiment (planned)

Record upstream commit, dependency lockfiles, .NET SDK, Windows SDK, Windows version, endpoint ID, driver, configuration and input fixture hashes. Restore with locked dependencies, build from a clean checkout and record artifact hashes and native binary licenses. Repeat independently and explain any hash differences before calling builds reproducible. No release command is specified until the real project and pins exist.

| Test | Required outcome and evidence |
|---|---|
| One short stereo 24/96 FLAC | Compare decoded valid PCM sample values and order with a known reference through the final submitted buffer, accounting for integer packing. Log endpoint, initialization result, exclusive mode and actual submitted format. |
| 44.1 → 96 → 44.1 kHz | On a supporting device, see each successful rate transition and corroborate by device indication if available. Retain a per-track trace. |
| 192 kHz on a 96 kHz-limited endpoint | Exact request fails visibly before playback. Shared/converted retry requires an explicit choice and a new Signal Path. Repeat 192 kHz success separately on capable hardware. |
| Busy endpoint, hot unplug, default endpoint change | Show the cause, invalidate previous output readings and avoid automatic shared-mode fallback. |
| Same-format adjacent tracks | Compare concatenated reference samples with submitted buffers including the boundary; check for dropped, repeated or inserted silent frames. |
| DSP / visualizer | EQ, ReplayGain or pitch changes clear strict status; bypass restores it only after fresh evidence. Later compare samples with projectM enabled and under load. |
| Two editions and a rescan | Same artist/title with differing mastering or folder remains separate. Scans are idempotent and disabling a source retains its history. |

The submitted buffer proves what MANTRA supplied to Windows. An independent digital capture or supported hardware bit test is needed to establish end-to-end sample integrity. Record unsupported and untested combinations explicitly.

## Independent slskd / Windows lock qualification (planned)

Use an existing user-authorized daemon or the standalone Windows release; Docker is optional. Record release, API contract and key role. Start with a mock API and one small self-created FLAC. Obtain the disk estimate before installing any daemon. Run these tests separately from playback.

| Scenario | Pass condition |
|---|---|
| Local and remote API | Probe capabilities on each; distinguish unauthorized key, invalid TLS, unavailable API, disconnected daemon, successful login and one confirmed fixture transfer. Verify the configured Soulseek endpoint on the daemon. |
| Search and import | Artist, album and track queries; missing quality fields, sorting, probable match and exact duplicate; no queue before approval and no catalog entry before approved import. |
| Remote handoff | Remote completion alone leaves library untouched; validate mapped root or verified retrieval, byte hash, cancellation and safe retry. Preserve files on the remote daemon. |
| Transfer safety | Reject malicious names, links, non-audio and oversized metadata; verify crash cleanup, no overwrites, aggregate temporary use ≤512 MB, no scripts executed and no secrets in logs. |
| Interface lock | On Windows test Ethernet, Wi-Fi and actual WireGuard/OpenVPN virtual adapters with IPv4 and IPv6. While another interface stays online, remove the locked VPN during DNS, search and transfer API calls. Observe traffic on both interfaces including DNS; zero service egress on fallback interfaces. Exercise redirects, proxies, reconnect and adapter identity changes. |
| External peer routing | Inspect daemon host independently during the same test. A pre-existing daemon transfer may continue after API loss. UI keeps route unverified unless independently evidenced; no VPN-only enqueue on unverified routes. |
| Recovery and isolation | Reconnect only on the selected interface; reconcile outstanding IDs before retrying. Local FLAC playback stays uninterrupted. No enabled sharing, share edits or bulk scans as a side effect of connecting. |

Record environment and evidence before marking any row supported. This feasibility milestone includes no authenticated daemon, public-network transfer or live Windows VPN test.

Run the localhost Windows 11 case first. During a controlled authorized transfer, disconnect the selected VPN with Wi-Fi still online. Confirm the loopback API remains reachable while external slskd traffic, including the existing transfer, cannot escape through Wi-Fi or Ethernet. Check both address families and name resolution. Reconnect and verify recovery on the selected VPN. Record this separately from MANTRA's own interface-lock tests.

### Preview 0.3 checks
Run cc tests/formats.c -o /tmp/mantra-layouts and then /tmp/mantra-layouts on Linux to check the probe candidates. Run python3 tests/test_pcm.py for integer precision and queue checks. Use Rate-test on the actual output device to check all three tracks advance and the driver follows their rates.

For preview 0.7 run python3 tests/test_pcm.py to compare decoded album PCM byte for byte. On Windows add the bundled Gapless-test folder, play track 01 and listen through track 02 for one steady six-second tone. Record any click or silence.

Preview 0.8: run python3 tests/test_pcm.py for native seek/album byte comparisons and converted remaining-duration checks. On Windows click near the end, drag backward, pause, seek and resume. Repeat after an automatic album transition.

The PCM harness compares a split 192 kHz album against a single conversion, including seeks and odd track lengths. On Windows play the bundled Gapless-192 folder with the persistent conversion option enabled.

For 0.10 test the folder tree on Windows with two artist folders containing identically named albums. Expand both, check their tracks, remove one added root, restart, and verify the files are still on disk. The metadata regression reads a 96 kHz FLAC tagged with album Edition B, artist Guest and albumartist Various using tests/album_tags.c.

0.11: compile tests/playlist.c with a C compiler and run it to exercise ordered path storage, duplicate entries, clearing and reload with a simulated registry. On Windows test track/album drops, Explorer FLAC drops, cross-album playback, relaunch, maximize and both splitters.

Preview 0.12: compile and run tests/play_order.c to check shuffle permutations, first/last navigation, repeat-all wrapping and manual skips during repeat-one. On Windows verify the five timeline marks, click/drag, previous and next while browsing another album, and each repeat mode.

Preview 0.13 uses the existing Zig toolchain with libc++. The Linux PCM tests require a C++17 compiler. Test live tuning with the bundled 12-second 440 Hz FLAC. Switch between all presets during playback and observe Signal Path. The automated test measures frequencies, checks output length and compares 440 Hz bypass PCM byte for byte at 44.1/96 kHz and during 192 to 96 conversion.

Preview 0.14: tests/roulette.cpp exercises the scanner with a fixture root containing Vinyl and CD subfolders (identically tagged Same Album, genre Metal;Rock) and a third untagged FLAC subfolder. Compile it with src/roulette.cpp and the dr_flac implementation. Test empty results, cancellation, overlapping roots, filtered draws and distinct editions. On Windows check the dialog during playback and listen after Play now.

Preview 0.14.1: compile tests/roulette_close.cpp with src/roulette.cpp, the dr_flac implementation and pthread on Linux. The regression holds an old scan at a gate, releases the UI reference, and opens and finishes a fresh scan before allowing the old worker to exit. On Windows test Esc, Close, the title-bar X and exiting the player during a slow scan.

For 0.15 compile tests/cover_source.cpp with src/roulette.cpp and the decoder as in the other Roulette tests. Supply a fixture album folder with an embedded front cover, then the matching original image path. On Windows test header dragging, independent minimize/restore, cross-window drops, redocking during playback, cover display on repeated draws and closing during image loading.

0.15.1: compile and run tests/seek_paint.c and tests/magnets.c with a C compiler. On Windows check repeated progress updates and backward seeks at different window sizes. Snap both panels, move the main frame, pull one away, and Alt+Tab through other apps.

For 0.16 compile and run tests/source_hint.c, tests/playlist.c and tests/layout.c as separate C programs. They check medium classification, deleting one duplicate, registry persistence and docked window geometry with simulated Windows handles. Verify actual row painting and multi-monitor geometry on Windows.

For 0.17 run c++ -std=c++17 tests/m3u.cpp -o /tmp/test-m3u and /tmp/test-m3u. Build using the existing Zig toolchain. Windows smoke tests include Ctrl-dragging three albums across detached panels, saving and re-adding an M3U8, and logging in to a Navidrome HTTPS server with a trusted certificate.

0.18: compile and run tests/nav_catalog.cpp with a C++17 compiler. Covers snapshot round-trip with Unicode, quotes, identical titles with distinct IDs, empty catalogs and incomplete input. Real Windows catalog sync needs server validation.

For 0.19 run c++ -std=c++17 tests/nav_stream.cpp -o /tmp/nav-stream and /tmp/nav-stream path/to/24bit.flac. The test decodes a short-read transport and the file independently, comparing PCM including after a backward seek. Test authenticated playback, album selection, mixed playlists and credential persistence on Windows.

0.20: compile tests/nav_quality.cpp with a C++17 compiler. Pass Rate-test/01-44k.flac and Rate-test/02-96k.flac. Verify the restored source fields, empty password reuse and row painting on Windows.

Compile and run tests/saved_tuning.c for simulated registry restart and default-value checks.

0.21: compile and run tests/nav_search.cpp with a C++17 compiler for whitespace, multiple terms, empty queries and matches across the former group boundaries. Verify the native tree in docked and floating layouts on Windows.

0.22 builds from the vendored Butterchurn assets and SDK header using Python 3 and the existing Zig toolchain. Distribute build/WebView2Loader.dll beside MANTRA.exe. Test tests/visual_feed.c and tests/roulette_remote.cpp (link roulette.cpp and the dr_flac object; pass the three-folder album fixture). Run tests/visual_smoke.py with Playwright, Pillow and CHROMIUM pointing to a WebGL-capable Chromium. On Windows check the optional WebView2 window, fullscreen, monitors and audio continuity.

### 0.24 progressive cache check

Generate a local fixture and run the decoder with the first 128 KiB available and the remainder withheld. The test must decode audio before releasing the remainder, then match every PCM frame of the complete file.

```sh
ffmpeg -v error -y -f lavfi -i anoisesrc=d=5:r=96000:seed=9 -c:a flac /tmp/mantra-progress.flac
c++ -std=c++17 -pthread -O2 tests/cache_progress.cpp -o /tmp/mantra-progress-test
/tmp/mantra-progress-test /tmp/mantra-progress.flac
```

Windows verification remains open for both disk and RAM caches on a throttled Navidrome connection.

### ChickenShield Windows release checks

The Windows cross-build also uses Go 1.23.0 or later and the x86-64 MinGW GCC compiler for the in-process SMB module. Keep MantraShare.dll beside MANTRA.exe. The portable package includes the module dependencies and their license files in share-source.zip.

The share-player CI job uses a disposable Windows runner. It extracts the portable package, maps a drive under a second account, and exercises the packaged player's directory reader and FLAC decoder. The test pauses an open decoder, stops WireGuard while another adapter remains up, then reopens both path forms after reconnection. It does not require an audio endpoint. Run Windows acceptance fixtures only on a disposable machine because they create a drive mapping and a test tunnel. The runner also starts a loopback-only SMBLibrary server with its own disposable NAS account. This test dependency is excluded from the player binaries.

The packaged Windows checks exercise named SMB reads and trusted and rejected HTTPS connections through a disposable WireGuard peer. The desktop test tries both web menu entries and checks the loaded modules in the player process. The release job publishes the same ZIP exercised by the launch job after the complete workflow passes on main.

The share-player job also records short packet headers on the adapter carrying the runner's default IPv4 route. Three unique UDP markers sent to the runner's gateway check the observation before tunnel loss, while disconnected and after reconnect. The test rejects packets for the fixture's IPv4 and IPv6 destinations or its DNS name on that adapter. It deletes the capture after inspection. This test exercises SMB, DNS and HTTPS in this network topology. Separate checks exercise encoder isolation, web runtime shutdown and a working secondary IPv6 route. The packaged SMB test checks that verified status requires a live connection and clears after the final socket closes.
