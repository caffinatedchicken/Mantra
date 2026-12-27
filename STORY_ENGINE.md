# Story Engine listening preview

This preview extends Worlds Beyond. It keeps the portable player's 0.58 version label and adds **Story Engine…** under **Windows → Audiobooks**. No release, new runtime, account, model, music service, automatic analysis or generation. Test with material you can use locally.

## First listening pass

To try the river on its own, enable the soundtrack, set Start to 00:00:00 and World to River, leave Music and Ambience empty and click **Save scene at time**. Look for River in the timeline and **Ready** above it. **Match music** only searches the local music library. An extra clip plays on top of the selected world, so remove any previously imported water clip from this scene when comparing. The River preset generates two independent streams, panned left and right, without birds or leaves. Previously saved World Forge mixes keep their own layer lists.

1. Open a local M4B, press Play, pause and open Story Engine. Keep standalone Soundscapes stopped to hear just this mix.
2. Check **Enable soundtrack**. Enter **0** for Start, choose Forest and save. Enter **15** and choose Tavern, then save again. Enter **30**, click **Clear layers** and save. The last scene should show Silence.
3. Select the first row and use **Go to**, resume and listen. Try both directions at 1× and 1.5×. The forest should start fading into the tavern at book second 15. After book second 30, allow the last sound and reverb to decay. Pause should stop the layers with the book. Check that the quietest words remain clear.
4. Choose the first row again. Set mood, style and energy, then use Music → **Import…**. Select a local instrumental file and a valid interval inside it. Give the clip a unique name. Import stores its tags immediately. **Save scene at time** associates the selected clip with this scene. The Ambience import works independently. A later scene with the same clip continues its playback.
5. Close and reopen the book. Try a second book with similar tags. **Match music** proposes a track above the minimum score. Confirm by saving, choose manually or leave the scene silent. Check the original book again. Its cues must be unchanged. The number beside each asset counts saved scene references across books.
6. Try an Audiobookshelf seek or resume. Only playback progress and existing shelf features sync. Scene data and music remain on this PC. Use the same source and edition for retesting. Streams need their normal connection. Offline playback needs a local copy.

## Architecture and data boundaries

- `story.h` and `story_store.h` implement a source-time cue list and a shared local catalogue. SQLite uses Windows' system DLL via the adapter shared with listening history. Independent database at `%LOCALAPPDATA%\\MANTRA\\soundtracks.sqlite3`. Cue keys use Storyteller identity plus duration. File changes and switching between local and streamed identities can produce distinct timelines. No automatic edition merge.
- The editor uses whole seconds. A cue lasts to the next start or the book's end. Saving at the same second replaces the cue. A different time inserts a cue. Silence with both clip slots empty deliberately returns to narration. The mixer enable switch, active levels and one reusable custom profile are local user settings. Dark adjusts levels only.
- Matching weights are mood 33, energy proximity 22, world 20 (14 for a related world), style 15 and duration coverage 10. The preceding track loses 12 points. All matching is offline. No suitability or licence inference.
- The existing offline FFmpeg AppContainer stages an interval of 1–600 seconds and saves stereo 48 kHz FLAC in `%LOCALAPPDATA%\\MANTRA\\Soundscapes\\Soundtracks`. Each track stores duration, a SHA-256 digest of decoded PCM, local provider and unverified rights. The ASMR library retains its two-minute cap. The app does not alter source files.
- `story_plan.h` prepares distinct referenced clips in a background worker. Missing, changed or over-budget assets are skipped. The preview has 128 cues per book, 256 catalogue entries and a 256 MiB decoded PCM budget per plan. Long books with many assets need a rolling cache. Editing rebuilds the plan and can briefly leave narration alone. Stop releases the buffers.
- `story_mix.h` runs after Voice EQ on real Storyteller frames, with no disk or network access on the audio thread. Music plays at normal pitch. Seeks reconstruct the clip position at the selected speed. Procedural World Forge layers restart on seek. Changes between imported clips crossfade for two seconds. Loops overlap by up to one second. A level gate ducks the added mix and a linked headroom limit protects the narrator. This is not a speech classifier. Independent WASAPI music and Soundscapes remain outside this mix.

## Scene suggestions (M1 classifier, not yet in the editor)

The pure, local `story_suggest.h` classifier accepts time-stamped UTF-8 transcript segments. It does not import, generate, store, or send transcripts. It proposes a place only when two consecutive windows agree, with at least three distinct concepts, including two independent anchors, and at least 120 seconds between scene starts by default. Weak words (e.g. English “current”, “crowd”, “square”, “spell”) add one point only to a supported place, and cannot establish the anchor time span. A clear English or Danish window uses that language's terms; uncertain/mixed windows use safe forms from both and exclude cross-language false friends. Two independently supported competing places require a twofold score advantage. Confidence is a heuristic, not a probability.

LitRPG vocabulary covers dungeons, labyrinths, caves/caverns, boss rooms/chambers (Crypt), guild halls (Tavern), starting towns/villages and town squares (Village). Safe zones and graveyards alone are not reliable locations. Floor numbers alone are not evidence; “floor N of the dungeon” contributes the dungeon concept. In fantasy context (two independent Magic anchors such as mana and runes), “spell” regains full anchor weight; “spell out” is not evidence. Recognizable numeric/spoken stat lists (compact label/value reads or lists dominated by matched stat/value tokens) and short notification-only lines such as “Level Up!” are excluded before language and place scoring. On a longer unbracketed narrative line, only the recognized leading notification words are skipped; a recognized bracketed notification payload is skipped through its closing bracket, retaining any following prose. A leading stat-only sentence ending at a clear sentence boundary is trimmed rather than dropping the following prose. Thus “Level three of the dungeon…” and “Level up, he thought…” can provide scene evidence. This is a conservative keyword heuristic, not a comprehensive stat-block or narrative parser; long unstructured notification payloads may still yield evidence.

Known limits:

- Negation is not understood: “there were no trees here” still contributes forest evidence.
- A proposed time is the earliest anchor evidence segment in the first agreeing window; it can land mid-sentence. Evidence is normalized matched lexicon forms, not transcript excerpts. Different editions have different timings.
- Three distinct concepts and sustained anchors are deliberately required; sparse prose, short scenes, dialogue-heavy chapters, or unclear language can yield no proposal. Extended discussion about a place may still be mistaken for presence. Silence beats a wrong sound.

Future design only, after owner approval (not M2): optional one-shot LitRPG stingers for exact notification phrases such as “level up”, “quest complete”, “quest accepted”, “achievement unlocked”, “new skill”, “skill acquired”, and “you have reached level”. Keep them separate from ambience/cues, user-selected and off by default. Do not trigger playback or generate sounds in M1.

## Checks and next steps

Run `sh tools/test-discovery.sh` for native playback, timeline, shared library and regression tests. The packaged Windows workflow exercises the editor on a synthetic test book and a tone file in `tests/audio_modes.py`. Real listening quality remains a manual check.

Future work includes rolling prefetch, rights-aware asset management, editor review of M1 scene suggestions and optional local transcription, and an approved-prompt-only provider adapter. Keep raw book text, audio and account secrets out of requests. Check available MCP capabilities and local download rights before offering Suno import. No paid calls in this preview.
