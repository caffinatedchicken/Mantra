# MANTRA

![MANTRA copper knot and record grooves](assets/mantra-logo.png)

**Windows 11 x64 portable preview** · [Download MANTRA 0.58](https://github.com/caffinatedchicken/Mantra/releases/download/v0.58/MANTRA-0.58-Windows-x64.zip) · [Release notes](https://github.com/caffinatedchicken/Mantra/releases/tag/v0.58)

Under **Audio → Output mode**, choose **WASAPI Shared** to listen alongside other apps. Exclusive is the default. Changing modes stops playback and keeps your selected device. Shared uses the Windows mixer format shown in Signal Path. **Audio → Equalizer** provides ten bands, preamp, linked peak protection and named presets. Use A/B to hear the untreated signal, or double-click a slider to centre it. The response graph includes preamp gain. Imported Skin Forge colours and typography apply to the EQ without a skin format change.

### Storyteller and Soundscapes

Open **Windows → Audiobooks…** for chapter navigation, personal bookmarks, Voice EQ and playback speed. **Browse…** opens a local, unprotected M4B or M4A without signing in. Press **Play** to resume the last local book.

**Back up Egg Vault before saving your first Audiobookshelf login.** Older versions may reject a vault containing this account type. To continue from your phone, open **Audiobookshelf…**, connect to the same account over HTTPS and choose **Stream and play**. Streaming requires server transcoding. For offline listening, link a matching single-file edition or download a copy. Both operations read the entire server file. Pause before switching devices. [See the sync and conflict guide](DEVELOPMENT_STATUS.md#storyteller--optional-audiobookshelf-sync-preview).

Open **Windows → Soundscapes** and press **Start** to try At Anchor. Mix weather, birds, noise, tones, chants and a local clip. **Save mix** stores your settings. **Export FLAC…** renders only the soundscape, including the selected clip. To play music, narration and ambience together on the same device, select **WASAPI Shared** first. Each has independent volume and EQ.

### Now Playing Quick Actions

Right-click a now-playing title to copy its title or formatted track information, toggle a track favourite, or select a local file in Explorer. Right-click the artist to copy the name or browse matching albums in your library. Right-click the album to copy its name, open its library entry, or open its local folder.

Compact mode offers the title menu. Available actions depend on the displayed metadata and source. Copy uses display labels and omits address-like fields. Track favourites are saved on this PC independently of Album Roulette favourites. The menus use the active skin and keep playback running.

### Metadata Forge and The Archive

Right-click the playing artist or album and choose **Artist Information** or **Album Information**. Each window keeps its selection when playback moves on. Folder hints appear separately from tags and measured audio quality. Use **Fetch Metadata** to review public names, search MusicBrainz or English Wikipedia and select a match. Artist photos use Wikimedia Commons and sometimes Wikidata. Front covers use Cover Art Archive. Image preview on selection starts off.

Import or explicitly save text and JPEGs for offline use in The Archive. Check attribution and image permissions before saving. Existing copies require replacement confirmation. The original music files and folders stay untouched.

### Living Lyrics

Open **Windows → Lyrics** while a track plays. Use album colours or the current skin and adjust background blur. The reading bar follows timestamps when available. **Estimated** uses the track length instead. Click the line being sung to correct its timing.

In ordinary mode the WebView looks up lyrics automatically while open, sending the artist, title, album and duration when available to LRCLIB. With ChickenShield protection enabled, the native window asks before each lookup.

### Ambient Spectrum

Ambient Spectrum draws a live, softly fading frequency display behind the now-playing information. Open **Skin Roulette → Ambient Spectrum** to choose Off, Subtle, Normal or Vivid. Subtle is the default, with a maximum opacity of 20%. The player remembers your choice independently of the skin.

The bars follow the display hue from built-in and Skin Forge palettes. They fade out on pause and stop. Analysis reads the existing stereo preview locally in WASAPI Shared and Exclusive, including when ChickenShield is active. The native display requires no browser, network access or additional components.

### Egg Vault

Choose **Sources → Egg Vault → Create**. Enter a unique master password twice in MANTRA. Keep it safe. A forgotten password can make the data unrecoverable. Windows DPAPI protects the local file under your Windows account. The separate master password unlocks its AES-256-GCM contents. Egg Vault never saves the master password. By default, one unlock covers playback, idle time, reconnects and source changes until MANTRA exits, you select **Lock**, or Windows locks or disconnects your session.

Under **Sources → Egg Vault**, set **Lock (min, 0 = off)** to 1–1440 and select **Apply timers** for an optional fixed timeout. The timer starts on unlock or a timer change. Set it to 0 for the full session. The separate 3–120 second hide and clipboard timer always applies. Older vaults and backups used 10 minutes as the default. MANTRA treats that value as off on upgrade. Reapply 10 if you prefer it. Other intervals carry over.

After locking, current streams may finish using an established connection. New authenticated connections, reconnects and new reads of managed secrets require an unlocked vault.

Select a saved server, a MANTRA network share or the Last.fm discovery key. **Migrate** checks the account and destination, saves a Use Only copy and verifies the encrypted file. The original Windows Credential Manager entry remains for recovery. Retrying migration with the same secret is safe. Older MANTRA installations may still use the original. Remove an obsolete Windows copy only after checking the new login. New server connections are configured in Sources. A remembered share login is added after successful authentication. Last.fm use requires explicitly selecting the provider.

**Use Only** limits the secret to service authentication. **Revealable** requires a new secret and master-password verification. Each Reveal or Copy action requires reauthentication. The clipboard can be read by other software. MANTRA attempts to clear its own copy after the chosen timeout. These policies reduce accidental disclosure. A compromised process or operating system may access secrets in use.

**Backup** writes a portable authenticated .eggbak file protected by the master password at backup time. **Restore** needs that password, plus the current one when replacing an open vault. Unlock the existing vault or reset it first. Reset permanently deletes the local vault. Windows copies, older backups and server configuration are separate. A password change applies to the current file. Backups keep their original password and policies. Only one MANTRA instance can hold an unlocked vault per file.

### Intelligent Roulette

Open Album Roulette for a random preview, a reroll, immediate playback or queuing. Discovery opens modes, combinable filters and named local profiles. The filter count and selected mode appear below the result. Unavailable metadata excludes an album whenever a filter needs it. Older remote catalogues gain artist and year metadata after the next user-requested refresh.

Listening history is off by default. Enable it under Discovery to use play-count filters, favourites and recent-selection exclusions. Inspect, disable or clear it in the same window. History stays in the Windows user's local MANTRA folder. Counts represent qualifying track plays within each edition. Rarely Played means at most two plays. Forgotten Favourites uses a 90-day cutoff. High Resolution requires more than 16 bits and more than 48 kHz on the sampled FLAC. Complete Albums verifies track numbers against the tagged total for a single-disc local edition.

### ChickenShield

**Optional CLUCKIFY integration** — Status → ChickenShield / Network → Enable CLUCKIFY Proxy Lock routes native HTTPS through `127.0.0.1:3687`. Set up the listener, app lock and VPN policy in CLUCKIFY first. The setting replaces the selected adapter and is shared across MANTRA installs for this Windows account. SMB and the adapter test are disabled under Proxy Lock. Psychedelic Mode uses the offline renderer. If the proxy stops, local files and authorised cache hits still work. Disabling Proxy Lock returns to Windows networking.

With a selected adapter or Proxy Lock, ChickenShield blocks WebView2. Lyrics opens a native window using local or archived artwork. Choose **Fetch LRCLIB…** and review the tags before sending them through the selected route. Consent covers one lookup. Lyrics stay in memory until the track changes or the window closes. Restart MANTRA before enabling protection if you previously opened a WebView2 window. If MANTRA was forcibly closed while a web window was running, Windows may need a restart before MANTRA can confirm the previous session ended. The Last.fm account link opens your external browser after confirmation.

The **Status** menu lists network adapters, music servers, metadata and audio output. The public IP test contacts OpenDNS only when you invoke it and reports each address family separately. Selecting an adapter saves your preference. Green means that Windows confirmed the selected interface on every active MANTRA native network socket at the last status check. Yellow means idle, connecting, or waiting for verification. Red indicates a failed check or an unavailable adapter. A cached track or local file can play with no network socket. ChickenShield covers MANTRA’s native streaming, metadata, DNS and share reads. The export encoder runs offline. External browsers and other applications have their own network settings.


Extract the ZIP, run MANTRA.exe and select a FLAC file. Each release includes the corresponding source and license. These are unsigned development previews.

For Ampache, choose **Sources → Ampache (HTTPS)**. Enter the server base URL (including its installation subfolder), username and user API key or supported dedicated Subsonic password. Choose **Add / refresh library**. The server must expose its Subsonic backend. Live Ampache playback is pending verification.

| Version | Change |
|---|---|
| [0.48](https://github.com/caffinatedchicken/Mantra/releases/download/v0.48/MANTRA-0.48-Windows-x64.zip) | ChickenShield adapter binding and verified connection status |
| [0.47](https://github.com/caffinatedchicken/Mantra/releases/download/v0.47/MANTRA-0.47-Windows-x64.zip) | Create destination folders inside Album Forge |
| [0.46](https://github.com/caffinatedchicken/Mantra/releases/download/v0.46/MANTRA-0.46-Windows-x64.zip) | Portable Album Forge with FFmpeg included |
| [0.45](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.45-Windows-x64.zip) | Rabbit Hole Mix, M3U8 and Album Forge compilation export |
| [0.44](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.44-Windows-x64.zip) | Automatic retry for busy MusicBrainz lookups |
| [0.43](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.43-Windows-x64.zip) | Keyless ListenBrainz discovery and selectable Last.fm |
| [0.42](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.42-Windows-x64.zip) | Mix Lab · Artist Greatest Hits |
| [0.41.1](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.41.1-Windows-x64.zip) | Windows startup fix for the themed dialogs |
| [0.41](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.41-Windows-x64.zip) | Album titles first, cleaner track names and shared window appearance |
| [0.40](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.40-Windows-x64.zip) | Server icons, follow-player discovery and corrected dialog text |
| [0.39](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.39-Windows-x64.zip) | Compare source quality for each edition in Rabbit Hole |
| [0.38](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.38-Windows-x64.zip) | Rabbit Hole artist discovery and library matches |
| [0.37](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.37-Windows-x64.zip) | Server stream and TLS lights, compact listening display |
| [0.36](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.36-Windows-x64.zip) | Refresh menu headings during window moves |
| [0.35](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.35-Windows-x64.zip) | Optional Lyrics window with synchronized LRCLIB lyrics |
| [0.34](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.34-Windows-x64.zip) | Integrated menu strip, centered title and live player volume |
| [0.33](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.33-Windows-x64.zip) | In-player menu, build information and compact listening height |
| [0.32](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.32-Windows-x64.zip) | Optional Signal Path and a smaller repaint area for the spinning record |
| [0.31](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.31-Windows-x64.zip) | Artist, album, title and Signal Path; File and Audio menu cleanup |
| [0.30](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.30-Windows-x64.zip) | Symbol transport buttons, Audio menu and compact server track numbers |
| [0.29](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.29-Windows-x64.zip) | Four native player front panels with a playback-driven vinyl indicator |
| [0.28](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.28-Windows-x64.zip) | Ready-arranged player, library and playlist windows |
| [0.27](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.27-Windows-x64.zip) | Skin Roulette with color locks, optional album artwork colors and shareable palettes |
| [0.26](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.26-Windows-x64.zip) | Original MP3 streams from Ampache and Navidrome |
| [0.25](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.25-Windows-x64.zip) | Experimental Ampache source alongside Navidrome |
| [0.24](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.24-Windows-x64.zip) | Start Navidrome playback while the cache fills |
| [0.23](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.23-Windows-x64.zip) | Experimental Navidrome audio cache and visualizer sizing changes |
| [0.22](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.22-Windows-x64.zip) | Unified Album Roulette and audio-reactive MilkDrop presets |
| [0.21](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.21-Windows-x64.zip) | Flat Navidrome album lists and artist/album search |
| [0.20](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.20-Windows-x64.zip) | Navidrome quality labels and remembered connection settings |
| [0.19](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.19-Windows-x64.zip) | Browse, queue and play original Navidrome FLACs |
| [0.18](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.18-Windows-x64.zip) | Red album selection, resolution icons, saved Navidrome catalog |
| [0.17](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.17-Windows-x64.zip) | Ctrl-select albums, named playlists, experimental HTTPS Navidrome album listing |
| [0.16](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.16-Windows-x64.zip) | Remember panel layout, remove individual entries and show playlist source icons |
| [0.15.1](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.15.1-Windows-x64.zip) | Magnetic library and playlist windows, grouped Alt+Tab and clean timeline redraw |
| [0.15](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.15-Windows-x64.zip) | Detachable playlist and album browser, local covers in Roulette |
| [0.14.1](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.14.1-Windows-x64.zip) | Close Album Roulette while the scanner is waiting on a folder |
| [0.14](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.14-Windows-x64.zip) | Local Album Roulette with genre filters, album playback and queueing |
| [0.13](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.13-Windows-x64.zip) | Live A4 tuning at 440, 432 or 528 Hz |
| [0.12](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.12-Windows-x64.zip) | Quarter-marked timeline, transport, shuffle and repeat modes |
| [0.11](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.11-Windows-x64.zip) | Drag tracks and album folders into a saved playlist and resize the panes |
| [0.10](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.10-Windows-x64.zip) | Browse music folders in a tree and add or remove library roots |
| [0.9](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.9-Windows-x64.zip) | Continuous 192 to 96 kHz album conversion |
| [0.8](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.8-Windows-x64.zip) | Seek within a playing or paused FLAC |
| [0.7](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.7-Windows-x64.zip) | Continuous native FLAC album playback |
| [0.6](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.6-Windows-x64.zip) | Remember conversion choice per output device |
| [0.5](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.5-Windows-x64.zip) | Conversion button focus fix |
| [0.4](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.4-Windows-x64.zip) | Optional 192 to 96 kHz conversion |
| [0.3](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.3-Windows-x64.zip) | Lossless 16-bit playback in wider PCM containers |
| [0.2](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.2-Windows-x64.zip) | Buffered playback |
| [0.1](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-0.1-Windows-x64.zip) | First local FLAC player with exclusive output |

[Gapless listening fixture](https://github.com/caffinatedchicken/Mantra/raw/refs/heads/main/downloads/MANTRA-Gapless-test.zip) · Two consecutive 24/96 FLAC tracks for testing transitions.

**Modern audio. Psychedelic soul.**

Explore. Discover. Immerse.

A proposed free Windows 11 music player for collectors who keep albums in more than one place. Pick an edition, see what reaches the audio driver, and listen to the whole record. Discovery and MilkDrop-style visuals are optional. Ordinary local listening requires no account.

**Phase 1 · Windows x64 preview 0.22.** Extract the portable ZIP, open MANTRA.exe, select your output device, then choose Open FLAC. Use Add folder to register a music directory. Expand folders in the left tree, select an album, then press Play. Remove forgets a selected top-level entry. The player remembers folder paths under the current Windows user. A single file opens independently. Album tracks advance in filename order.

Includes a native desktop UI, a streaming integer FLAC decoder, strict WASAPI Exclusive output and driver-level Signal Path. The Windows binary was cross-built. Decoder and sample packing passed byte comparisons on Linux. Preview 0.1 launched on Windows 11 and opened the DragonFly Black at 24/96, but sounded distorted in the listening test. Preview 0.2 played several Maiden tracks cleanly at 24/96 on that device but rejected a stereo 16/44.1 file. Preview 0.3 negotiated 44.1 → 96 → 44.1 kHz on the DragonFly Black v1.5. Preview 0.4 offers an explicit per-track 96 kHz retry for an unsupported 192 kHz source. The listener subsequently confirmed 192 to 96 kHz playback on the DragonFly. No verified bit-perfect hardware claim. Preview 0.7 joins adjacent native FLAC tracks with matching rate, depth and channels in one exclusive session. PCM continuity passed a byte comparison. The listener confirmed a seamless 24/96 transition on a DragonFly Black. Click or drag the playback timeline to seek within the current track.

| Read | Purpose |
|---|---|
| [Architecture](ARCHITECTURE.md) | Foundation comparison, evidence, audio design and licensing |
| [Roadmap](ROADMAP.md) | Feature scope and conditions for completing each phase |
| [Build](BUILD.md) | Disk budget, reproducibility and Windows acceptance procedure |
| [Tasks](TODO.md) | Ordered engineering work and outstanding decisions |
| [Changes](CHANGELOG.md) | Recorded project milestones |

Start with the architecture decision. The first playable milestone should answer one question reliably: what happens when a 24-bit album asks a DAC to play a rate it cannot accept?

Select **Always play 192 kHz at 96 kHz** once for the chosen output device. The setting persists across albums and restarts and applies on the next track start. Checking it after a native-format rejection retries the current track immediately. Other sample rates keep their native playback path.

With the per-device 96 kHz preference enabled, matching 192 kHz album tracks share a converter and an exclusive stream. Use the Gapless-192 folder to check the transition on your device.

Drag a track or an album folder onto Playlist. Double-click a playlist entry to play from there. Drag the vertical dividers to change pane widths or maximize the window for more rows.

Use Previous, Play/Pause, Stop and Next below the timeline. Shuffle builds a temporary order beginning with the current track. Repeat cycles through off, all and one. A new pass through a shuffled list repeats that order.

Tuning (A4) remembers the last choice across launches and defaults to 440 Hz (original) on first use. Assuming an A4=440 master, select 432 Hz to transpose during playback at the original tempo. The selection applies to following tracks. Output sample rate remains controlled by the device policy.

Open Album Roulette to draw from registered music folders. Each folder containing FLAC files counts as one edition. The first FLAC supplies display tags and genres. Use All genres to include untagged albums. Play now starts in filename order and switches off shuffle and single-track repeat. Add to playlist appends the album.

Drag a panel heading or use Windows → Float playlist / Float albums / artists. Move, resize or minimize the floating windows independently. Close a floating panel to dock it again. The browser uses your artist/album folder hierarchy. Roulette displays embedded artwork from the representative FLAC or cover/folder/front JPG or PNG files in its album folder.

Drag a floating panel close to a player or panel edge to attach it. Move its title bar away from the edge to release it. The main window owns both floating panels for Alt+Tab.

Playlist rows show the FLAC resolution. Silver discs indicate up to 16 bits, dark records indicate higher bit depth and a note means unknown resolution. A separate CD or Vinyl label shows source hints. Explicit media tags take priority over folder hints. CD quality describes 16-bit/44.1 kHz regardless of origin. Delete removes the selected entry. Closing the main window saves the current panel layout.

Ctrl-click album names to select several, then drag one selected name to Playlist. Playlist → Save playlist as writes an ordered UTF-8 M3U8 file. Add saved playlist appends its entries. Sources → Navidrome (HTTPS) lists up to 50 recent albums. Enter credentials on your PC for each new dialog. For playback choose Add / refresh library to save the source login.

Select Sources → Navidrome → Add / refresh library to fetch the full album catalog. Expand the Navidrome entry in Music folders after closing the dialog. Remove on that entry forgets the local catalog. Albums persist after restart. Click an album name under the server to load its FLAC tracks. Double-click a track to play or drag tracks and albums into Playlist. Remote playback is experimental.

Navidrome settings reopen on the selected source or most recently saved source. Leave the password blank to reuse its Windows credential. Tracks can display server-supplied resolution. The selected remote track and visible playlist entries can also inspect the original FLAC header. CD and Vinyl source labels use tags or folder hints.

Expand a Navidrome source for a continuous list of albums. Type artist or album words in the search field above Music folders. Clear it to show the complete catalog again.

Album Roulette now draws from every mounted Navidrome catalog and local folder, independently of the browser search. Existing catalogs work immediately with All genres. Refresh the server once to index its genre tags. Artwork and original FLAC track actions use the existing HTTPS connection.

Open **Windows → Psychedelic Mode** during playback. In ordinary mode, Butterchurn renders four Geiss MilkDrop presets using WebView2 and WebGL 2. With a selected adapter or CLUCKIFY Proxy Lock, MANTRA automatically opens **Offline** with three built-in scenes. Use the arrow keys to switch between Silk Orbit, Prism Bloom and Deep Current. Press R to rotate every 30 seconds. F11 or a double-click toggles fullscreen.

ChickenShield starts the offline renderer in a separate Windows AppContainer without network capabilities. The renderer receives frequency levels and display settings and returns pixels. If startup or verification fails, the visualizer stays closed. Leave the lock enabled.

When ListenBrainz rankings are unavailable, Mix Lab labels its fallback selection of official MusicBrainz singles.

In Rabbit Hole, open **Mix Lab**, select **Rabbit Hole Mix**, then choose seed tracks, related artists and tracks per artist. Generate a preview and Ctrl-click tracks to deselect them. **Save playlist** writes a small M3U8 referencing the tracks in your MANTRA libraries.

### Album Forge

Choose **Playlist → Export Playlist** to export the current queue, or **Export mix** to export a Mix Lab selection. Choose the destination parent folder (Desktop or a USB drive, for example), enter a new compilation name, optionally select JPEG or PNG cover art, and click Export. The new folder contains numbered tracks and a relative M3U8, so it can move as a unit.

Original quality copies the source audio packets and rewrites compilation tags. MP3 options are 320, 192 and 128 kbps. FLAC 16-bit / 44.1 kHz and custom MP3 or FLAC settings are also available. Converting MP3 to FLAC or increasing its rate cannot restore lost detail. FFmpeg handles metadata, artwork and conversion. Extract the entire portable ZIP. It includes a dedicated ffmpeg.exe with FLAC, MP3 and JPEG/PNG cover support. The ffmpeg-source folder contains the corresponding sources, build recipe and licenses.

The estimated audio size excludes artwork and uses an approximate compression ratio for FLAC. Unknown track sizes are marked. The background window shows each track’s status. Retry failed tracks to keep completed tracks in the job, or cancel to discard the staged folder. Each remote input is fetched individually through its saved HTTPS connection. Temporary downloads observe the configured per-track cache size limit.

---

**WE ARE THE BAWK.** 🐔

*Resistance is fowl-tile.*
