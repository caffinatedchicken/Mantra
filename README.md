# MANTRA

![MANTRA copper knot and record grooves](assets/mantra-logo.png)

**Modern audio. Psychedelic soul.**

Explore. Discover. Immerse.

A proposed free Windows 11 music player for collectors who keep albums in more than one place. Pick an edition, see what reaches the audio driver, and listen to the whole record. Discovery and MilkDrop-style visuals are optional. Ordinary local listening requires no account.

**Phase 1 · Windows x64 preview 0.6.** Extract the portable ZIP, open MANTRA.exe, select your output device, then choose Open FLAC. For an album, add its track folder and press Play. The player remembers folder paths under the current Windows user. A single file opens independently. Album tracks advance in filename order.

Includes a native desktop UI, a streaming integer FLAC decoder, strict WASAPI Exclusive output and driver-level Signal Path. The Windows binary was cross-built. Decoder and sample packing passed byte comparisons on Linux. Preview 0.1 launched on Windows 11 and opened the DragonFly Black at 24/96, but sounded distorted in the listening test. Preview 0.2 played several Maiden tracks cleanly at 24/96 on that device but rejected a stereo 16/44.1 file. Preview 0.3 negotiated 44.1 → 96 → 44.1 kHz on the DragonFly Black v1.5. Preview 0.4 offers an explicit per-track 96 kHz retry for an unsupported 192 kHz source. Converted playback awaits a Windows listening test. No verified bit-perfect hardware claim. Gapless transitions, animated vinyl and server libraries remain planned.

| Read | Purpose |
|---|---|
| [Architecture](ARCHITECTURE.md) | Foundation comparison, evidence, audio design and licensing |
| [Roadmap](ROADMAP.md) | Feature scope and conditions for completing each phase |
| [Build](BUILD.md) | Disk budget, reproducibility and Windows acceptance procedure |
| [Tasks](TODO.md) | Ordered engineering work and outstanding decisions |
| [Changes](CHANGELOG.md) | Recorded project milestones |

Start with the architecture decision. The first playable milestone should answer one question reliably: what happens when a 24-bit album asks a DAC to play a rate it cannot accept?

Select **Always play 192 kHz at 96 kHz** once for the chosen output device. The setting persists across albums and restarts and applies on the next track start. Checking it after a native-format rejection retries the current track immediately. Other sample rates keep their native playback path.
