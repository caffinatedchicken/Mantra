# UI Beaking – Golden Temple preview

**Skin Roulette → UI Beaking · Golden Temple…** opens an optional, native
music listening window. The existing library and Skin Roulette palettes remain
available; no saved .mantraskin format or palette is modified.

Golden Temple is a layered listening view:

- The bundled original rooster artwork is a static layer.
- Left and right speaker diaphragms respond independently to bass from the
  existing stereo music visualization feed. Click either speaker to highlight
  that channel; this is a visual focus, not solo, mute or balance.
- The two analog needles are smoothed **source RMS dBFS**, with separate peak
  indicators. They are not calibrated analog VU meters. The existing feed is
  pre-EQ and pre-player-volume, so a volume change does not change the source
  reading. No additional DSP is added to the playback path.
- Play/pause, previous/next, clicking the progress bar and the volume knob
  use the existing player controls. Drag the knob vertically or use its wheel.
- Motion on/off disables moving speaker cones and the waveform. Metering
  remains available. F11 toggles fullscreen, Esc restores or closes;
  Space plays/pauses, arrows change track/volume, L/R highlight channels,
  and M toggles motion.

The view listens only to the existing music visualizer feed. Audiobook and
Soundscape outputs are not tapped in this milestone. Minimizing or closing
stops its visualization subscription; the music player continues as before.
No WebView, external resources, networking, scripting or executable skin
imports are involved. It is intentionally a first built-in prototype, not yet
a general layer authoring/export format or replacement of the main interface.

## Asset provenance

`assets/golden-temple.jpg` is an original AI-generated illustration made for
MANTRA from the owner's Golden Temple concept, compressed to JPEG for the
bundled resource. It is not a screenshot of another player or imported
third-party artwork. All instruments/controls are drawn natively at runtime.
