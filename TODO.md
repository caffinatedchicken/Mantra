# Engineering queue

### ChickenShield release blockers

The packaged web-policy test passed both graceful and forced termination. After a forced exit with an outstanding web runtime, enabling ChickenShield remains blocked until Windows restarts. The packaged test observed an independent working IPv6 route while the selected tunnel was offline. The peer observed both controls and zero player connection attempts. The alternate IPv4 capture passed and the isolated encoder was denied on both address families. Remaining work includes validating application-wide coverage on the running player.

- Packaged SMB browse and decode have passed with a separate NAS credential over WireGuard for UNC and mapped paths, including refusal without a saved credential, tunnel interruption, reconnection and fresh player processes. Windows CI also verified interactive credential cancellation and a saved credential in a fresh player process.
- Constrain DNS and certificate-related network activity delegated to Windows services.
- Apply policy before a network-capable helper starts, including WebView2 and an external encoder. Scope rules to MANTRA so other applications sharing a runtime can continue normally.
- Reconcile persisted policy after adapter or executable identity changes and during a transfer. Verify automatic recovery through a functioning tunnel, IPv4 and IPv6 packet captures on the alternate interface, and local playback during a VPN outage.
- Derive the protection light from verified coverage for all paths.


Verify a portable mix on real Navidrome and Ampache servers with mixed bit depths and lossy sources.

Verify discovery coverage for lesser-known artists and handling of artists sharing the same name.

0.42 listening-PC check: generate Top 10 with Last.fm and both servers, deselect one song, then verify the appended queue and sources.

0.41 Windows check: switch skins with Rabbit Hole and Lyrics open, change font and text color, restart and restore defaults. Play and drag local and server tracks with dots in their filenames.

0.40 listening-PC check: switch artists during playback with Rabbit Hole open, disable Follow player and verify branch navigation and server icons.

0.39 Windows check: compare editions from Navidrome and Ampache in Rabbit Hole, including an MP3 album.

0.38 Windows check: save a Last.fm API key, explore two branches, go Back, and open a local and a remote album from Rabbit Hole.

0.37 Windows check: compare a new server download, a cached replay and a local track. Shrink the player with both panels detached and verify that title, lamps, seek and volume stay readable.

0.36 visual check pending on Windows 11: move the window while Signal Path is visible and verify menu tracking during the drag.

0.35 Windows check: open Lyrics during playback, seek backwards and switch tracks. Check the visualizer alongside it and resize the main window repeatedly.

0.34 Windows listening check: adjust the player volume, check Signal Path and restore 100%. Drag the seek bar and resize the window while watching the centered title.

0.33 listening-PC check: open Menu by mouse and F10, check About MANTRA, and drag the lower edge up and down with both panels detached and Signal Path enabled.

0.32 listening-PC check: watch the title through playback, pause and a track change. Toggle Audio → Show Signal Path, restart, and check the outline on the main and detached windows.

0.31 Windows check: open a local file through Files, play remote FLAC and MP3, check artist/album/title during track changes, and verify per-device conversion settings after restart.

0.30 listening-PC check: choose the DragonFly and live tuning through Audio, hover transport icons and roll a server album from the front panel.

0.29 Windows check: change skins while listening, pause and resume, load an older palette, redock windows, and inspect transport spacing when the manual 96 kHz retry is shown.

0.28 Windows check: use the Arrange command, drag a panel, close normally, and check the next launch at your display scale.

0.27 Windows checks: manual reroll and locks during playback, relaunch with startup randomization, two songs on one album then a different album, missing and remote artwork, float/redock and export/import.

0.26 live check: open one existing Ampache MP3 album, start a track, inspect Signal Path and listen through the transition. Check a second play from cache. Test a track without duration metadata separately.

**Current hardware check (0.25)** · Keep Navidrome connected, add Ampache, play one known FLAC, compare Signal Path with the file, then restart and confirm that both sources reopen. Confirm server-specific behavior before marking Ampache playback or Roulette qualified. Earlier preview entries below are historical test notes.

1. Launch the portable preview on Windows 11. Test selecting the DragonFly, quiet start, pause/resume, natural track end, device refresh, busy device and removal.
2. Compare 44.1 → 96 → 44.1 and rejection of an unsupported 192 kHz track. Record source, driver format, exact errors and DAC indications.
3. Verify same-title folders remain distinct after restart. The minimal catalog currently indexes only files directly in explicitly added album folders; add tag-based browsing and indexing after the output test.
4. Close the gapless and callback timing tests before graduating Phase 1 or claiming verified bit-perfect output.
5. After Phase 1 passes, connect two servers using small test collections. Confirm an original stream by content, measure temporary disk use under concurrent reads, and benchmark indexed browsing using 300,000 synthetic track rows. Record machine, cold/warm timings and peak memory.
6. Defer optional modules, public packaging and external service credentials until their roadmap phase. Record a separate license and provenance decision for each shipped dependency.

Verify preview 0.7 on the DragonFly with the supplied two-track fixture and a continuous album side. Measure transitions that reopen the device separately.

Verify mouse and keyboard seeking on Windows with DragonFly, including paused and 192-to-96 playback.

Verify converted splices on the DragonFly with Gapless-192 and a vinyl rip.

Verify tree expansion and persistence on Windows. Global metadata search remains planned.

Verify native Windows drag/drop and splitter interactions on the desktop.

Verify 0.12 transport and mode changes on Windows and DragonFly, including seek/pause, mixed rates and duplicate playlist entries.

Listen for tuning-switch artifacts, startup latency and underruns on DragonFly. Verify a paused change, seeking and a full 192 kHz album converted to 96 kHz.

Qualify the local Album Roulette dialog and album actions on Windows. Server sources, favorites and more filters remain planned.

Verify Roulette close/reopen and main-window exit during a slow scan on Windows. The reported intermittent freeze has not been reproduced on the original PC.

Verify 0.15 dock/float, separate minimize, drag/drop between windows, and embedded/sidecar thumbnails on Windows.

Verify 0.15.1 timeline redraw, magnetic drag, monitor transitions and Alt+Tab grouping in Windows 11.

Verify 0.16 playlist symbols and Delete while playing, and close/reopen with magnetically attached panels on Windows.

Verify 0.17 Ctrl-selection and M3U8 save/load on Windows. Test successful and failed HTTPS login on Navidrome including servers mounted under a path. Original FLAC streaming and integration into the main library remain planned.

0.18 Windows check: check red markings after focus changes, add a multi-page catalog, restart, refresh, then remove the source. Verify playback in a future streaming milestone.

Verify 0.19 on a real Windows Navidrome connection: refresh once, expand a range and choose an album, play and seek, drag several albums to the playlist, restart and reopen a saved M3U8. Remote gapless transitions and server metadata badges remain future work.

Check 0.20 remote resolution labels with tagged and untagged files and check blank-password reconnect on Windows.

Verify scrolling and fast query edits in 0.21 with a large real server catalog, plus drag-to-queue from filtered results in the detached library.

Verify 0.22 on Windows with a real Navidrome-only library: cover, play, queue, genre refresh. Check WebView2 startup, preset rotation, monitor/fullscreen controls and uninterrupted DragonFly playback.
