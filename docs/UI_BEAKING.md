# UI Beaking – listening rooms

**Skin Roulette → UI Beaking** offers four native listening rooms:
Golden Temple (amber and purple), Emerald Grove (forest and jade), Crimson
Crypt (gothic red and silver), and Astral Roost (cosmic blue and violet).
All use the same live controls and metering. Choose **Next skin** or press S
inside the room to cycle through them, even in fullscreen. Changing rooms
does not interrupt playback. The existing menu strip stays
available. Choose **Library** on the artwork or **Skin Roulette → UI Beaking → Classic
library** to switch back without interrupting playback. The last selected
main view and room are remembered locally and restored on restart. The existing library,
floating panels and Skin Roulette palettes remain available; no saved
.mantraskin format or palette is modified.

Each room is a layered listening view:

- The bundled original rooster artwork is a static layer.
- Left and right speaker diaphragms respond independently to bass from the
  existing stereo music visualization feed. Click either speaker to highlight
  that channel; this is a visual focus, not solo, mute or balance. A visual
  soft knee makes bass excursions visible at quieter normal levels, without
  changing the source measurements or playback gain.
- The two analog needles are smoothed **source RMS dBFS**, with separate peak
  indicators. The LEDs brighten with actual peaks at ordinary levels,
  tinting toward red only near full scale; the two glass valves gently glow
  with their respective RMS levels. They are not calibrated analog VU meters. The existing feed is
  pre-EQ and pre-player-volume, so a volume change does not change the source
  reading. No additional DSP is added to the playback path.
- **Album Roulette** opens the existing native discovery dialog. It sits
  in the right-hand margin on ultrawide windows, or the header on narrower
  windows. D is its keyboard shortcut.
- Play/pause, previous/next, clicking the progress bar and the volume knob
  use the existing player controls. Drag the knob vertically or use its wheel.
- Motion off stops all audio-driven animation (including needles, peak
  indicators, valves and waveform); the player's controls remain live. Motion is
  remembered locally. F11 toggles fullscreen of the main window, Esc restores
  windowed mode or returns to the classic library;
  Space plays/pauses, arrows change track/volume, L/R highlight channels,
  and M toggles motion.

The view listens only to the existing music visualizer feed. Audiobook and
Soundscape outputs are not tapped in this milestone. Minimizing, Motion off or leaving
the view stops its visualization subscription; the music player continues as before.
No WebView, external resources, networking, scripting or executable skin
imports are involved. These are bundled rooms sharing a native renderer, not yet
a general layer authoring/export format. The original interface remains
one click away.

## Rendering

The 1280 × 720 logical art and instruments are composed off-screen and
scaled into a bounded client-sized DIB. Only the completed frame is copied
to the screen in a single blit; there is no visible full-window clear before
drawing. Sibling controls are clipped underneath the view. Bass and peak
motion is smoothed and light changes are bounded. Real display comfort still
needs the owner's visual test.

## Asset provenance

The four JPEGs in `assets/` are original AI-generated illustrations made for
MANTRA from the owner's Golden Temple concept, compressed for the bundled
resources. Each room uses its own illustration and instrument palette,
including a glass-valve glow aligned to the artwork. They are not screenshots
of another player or imported third-party artwork. All instruments/controls
are drawn natively at runtime, using the same bounds and sound-reactive
envelopes. The Classic and Skin Forge formats are unchanged.
