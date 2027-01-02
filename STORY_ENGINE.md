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
- The editor accepts seconds or HH:MM:SS with optional millisecond precision. A cue lasts to the next start or the book's end. Manual saving at the exact same time replaces the cue; the sensor never replaces an existing cue. A different time inserts a cue. Silence with both clip slots empty deliberately returns to narration. The mixer enable switch, active levels and one reusable custom profile are local user settings. Dark adjusts levels only.
- Matching weights are mood 33, energy proximity 22, world 20 (14 for a related world), style 15 and duration coverage 10. The preceding track loses 12 points. All matching is offline. No suitability or licence inference.
- The existing offline FFmpeg AppContainer stages an interval of 1–600 seconds and saves stereo 48 kHz FLAC in `%LOCALAPPDATA%\\MANTRA\\Soundscapes\\Soundtracks`. Each track stores duration, a SHA-256 digest of decoded PCM, local provider and unverified rights. The ASMR library retains its two-minute cap. The app does not alter source files.
- `story_plan.h` prepares distinct referenced clips in a background worker. Missing, changed or over-budget assets are skipped. The preview has 128 cues per book, 256 catalogue entries and a 256 MiB decoded PCM budget per plan. Long books with many assets need a rolling cache. Editing rebuilds the plan and can briefly leave narration alone. Stop releases the buffers.
- `story_mix.h` runs after Voice EQ on real Storyteller frames, with no disk or network access on the audio thread. Music plays at normal pitch. Seeks reconstruct the clip position at the selected speed. Procedural World Forge layers restart on seek. Changes between imported clips crossfade for two seconds. Loops overlap by up to one second. A level gate ducks the added mix and a linked headroom limit protects the narrator. This is not a speech classifier. Independent WASAPI music and Soundscapes remain outside this mix.

**The narration reveals. The soundtrack supports. Never the other way round.**

## Local CPU transcription (M3)

Open a book and its Story Engine, then choose **Transcribe locally…**. Select a compatible local Whisper GGML speech model and a compatible learned VAD model. No model is downloaded or bundled. Both are loaded for validation inside the offline AppContainer; **Model identity** displays their byte sizes and SHA-256 fingerprints after copying/hashing. Chosen model paths are remembered locally using Windows DPAPI. Choose Auto, English or Danish; English-only models work with Auto or English. Prefer explicitly choosing the book’s language: with Auto, multilingual models can guess incorrectly on a window containing unusual names or fantasy vocabulary. Choose **Background (6 threads)** to keep CPU capacity free, **Overnight (logical processors minus one)**, or **Custom** (1–128 threads). Overnight remains the initial thread profile; switching threads does not invalidate saved chunks.

The local book is used directly from its matching file identity. For a streamed Audiobookshelf edition, select your own local unprotected M4B/M4A files **in book order**; MANTRA does not fetch audio for transcription. The sum of the movie-clock durations must exactly match the open edition. This protects the whole-book time base but may refuse a server edition with rounded durations. No time shifting or scaling. Up to 64 files and 16 GB of source audio per job.

The background worker stages local files in a fresh zero-network-capability AppContainer. FFmpeg decodes 16 kHz mono PCM WAV chunks of ten minutes with a three-second overlap; the CPU Whisper worker only sees staged filenames. Timing is in whole-book milliseconds, including the offset of every source file. Learned VAD and a conservative stationary-audio gate reject likely non-speech. Nearby speech regions are grouped in original-audio windows of at most 28 seconds, retaining short gaps (up to one second) and original sample offsets; longer gaps are skipped. The VAD minimum silence is 500 ms. Whisper's default confidence/fallback guards, dominant repetition loops (not ordinary emphatic dialogue), sound tags, punctuation, implausible speech density and isolated known filler are filtered. Overlap ownership uses the midpoint of the shared region, preferring the chunk farther from the edge. Speech detection and filtering are imperfect, especially music containing voices, and can discard genuine sparse speech. No promise of perfect silence/music rejection.

**Pause** interrupts the active child; **Resume** restarts that unfinished chunk. **Cancel** retains committed chunks. The job continues even if the editor or book closes, until MANTRA exits. Reopening the same edition restores its saved prefix and proposals, even before the whole book is finished; another book never receives them. Start/resume with the same model/VAD hashes, language and source identities reuses completed chunks (including a completed book). Changing these or the transcription/filter version invalidates old chunks. Progress has the chunk number and measured ETA for the selected episode after a completed new chunk. Speed depends upon model, CPU, audiobook and VAD; no performance promise. Worker priority is below normal, with a 4 GiB per-process memory cap; real playback responsiveness still needs the owner's test.

Local filtered transcript chunks and configuration fingerprints are in `%LOCALAPPDATA%\MANTRA\soundtracks.sqlite3`, keyed by edition identity plus duration. Temporary audio/model copies are removed with the job's sandbox; an abnormal system shutdown may leave temporary profile data until Windows cleanup. **Delete transcript** removes the edition's stored chunks and fingerprint, not accepted cues or remembered discards. SQLite secure deletion is enabled, not a guarantee of erasure from filesystem backups. No transcript path or raw text is sent or deliberately logged. M2 file import still does not persist its transcript. Model files remain where the user placed them.

The same M2 list is used for Accept/Discard; existing cues are protected, and no scenes are applied automatically. Mention versus presence, negation, sparse prose, narrator/model accuracy and edition mismatches remain limits. Whole-book overnight analysis remains available. Rolling analysis and spoiler-safe automatic playback are not M3.

### Listen in episodes (M3.1)
Choose **Analyse next: 30 min / 1 hour / Rest of book** before starting or continuing (30 minutes by default). The short choices process up to three or six new chunks; overlap and short individual audio files can make the actual length slightly different. Each completed chunk regenerates the proposal list on the background worker, and the saved prefix can be reviewed after restarting MANTRA without reading the audio again. **Continue…** starts the next episode. The status shows analysed time, confirmed proposal coverage, saved chunk count, and any tentative proposals waiting for more audio.

The final three minutes of a partial transcript are withheld: the classifier needs two agreeing windows and enough future evidence (60-second window plus 120-second minimum scene). The extra margin also covers the bounded speech segment and overlap filtering. Only stable proposals before or at the safe edge can be accepted or discarded; at the actual book end there is no edge. No scene is applied automatically. Manual/accepted cues and discards are respected in the editor even while subsequent chunks finish. Changing thread profile or episode size preserves cached chunks; changing the model, VAD, language or source edition does not.

Playback remains unchanged: narration never waits for the sensor, and the last accepted scene continues until the next cue. Whether future Blind Adventure playback should fade to silence past analysed coverage is an M4 decision, not part of this milestone.

## Scene suggestions (M2, import a transcript)

Open the Story Engine for a book and choose **Suggest scenes…**. Select a local transcript in SubRip (.srt), WebVTT (.vtt), or tab-separated (.tsv/.txt) format. TSV has one cue per line: start milliseconds, end milliseconds, text, separated by tabs (no header required). UTF-8 with or without BOM and UTF-16 LE/BE with BOM are supported; otherwise save as UTF-8. Captions are joined with spaces, supported formatting is removed, overlapping cues are preserved, and duplicates are removed. A background worker parses and classifies; **Cancel analysis**, closing the dialog or changing books cancels it. It reports read/skipped/shortened cue counts. Files over 32 MiB or 200,000 cues are refused; cue text is limited to 4 KiB on a UTF-8 boundary.

Use whole-book source times, including for multi-file books. Times must match this edition, not playback speed or an individual chapter. Out-of-range starts are omitted; more than 5% past the end or an end over two minutes beyond the book refuses the import. This cannot detect every mismatch (e.g. a short per-file transcript that fits inside a long book); check the times yourself. No timing is shifted or scaled.

The list shows start, place, heuristic confidence, up to three lexicon evidence words and the mood/energy/style that would be saved. **Accept** saves the selected proposal as an ordinary cue with empty clip slots. **Accept all ≥** uses 85% by default and fills available cue slots chronologically (128 maximum); nearby existing cues are never overwritten. Mood, energy and style inherit the preceding cue or default to Peaceful / 50% / Ambient. Choose accepted cues to use **Match music** normally. **Discard** remembers a proposal's time/place for this edition, including that place within ±30 seconds on later imports. **Show discarded again** clears this edition's discards; re-import if needed. No cue is saved without an explicit Accept action.

For **imported** transcripts, only accepted cues and discard time/place pairs are stored in the existing local SQLite database. No transcript, path, evidence words or audio are persisted or logged by the sensor. Re-import to analyse again. Nothing is sent to a service; no model, account, cloud or automatic analysis. Network paths and links are blocked by the local file picker.

### Classifier (M1)


The pure, local `story_suggest.h` classifier accepts time-stamped UTF-8 transcript segments. The classifier itself does not import, generate, store, or send transcripts. It proposes a place only when two consecutive windows agree, with at least three distinct concepts, including two independent anchors, and at least 120 seconds between scene starts by default. Weak words (e.g. English “current”, “crowd”, “square”, “spell”) add one point only to a supported place, and cannot establish the anchor time span. A clear English or Danish window uses that language's terms; uncertain/mixed windows use safe forms from both and exclude cross-language false friends. Two independently supported competing places require a twofold score advantage. Confidence is a heuristic, not a probability.

LitRPG vocabulary covers dungeons, labyrinths, caves/caverns, boss rooms/chambers (Crypt), guild halls (Tavern), starting towns/villages and town squares (Village). Safe zones and graveyards alone are not reliable locations. Floor numbers alone are not evidence; “floor N of the dungeon” contributes the dungeon concept. In fantasy context (two independent Magic anchors such as mana and runes), “spell” regains full anchor weight; “spell out” is not evidence. Recognizable numeric/spoken stat lists (compact label/value reads or lists dominated by matched stat/value tokens) and short notification-only lines such as “Level Up!” are excluded before language and place scoring. On a longer unbracketed narrative line, only the recognized leading notification words are skipped; a recognized bracketed notification payload is skipped through its closing bracket, retaining any following prose. A leading stat-only sentence ending at a clear sentence boundary is trimmed rather than dropping the following prose. Thus “Level three of the dungeon…” and “Level up, he thought…” can provide scene evidence. This is a conservative keyword heuristic, not a comprehensive stat-block or narrative parser; long unstructured notification payloads may still yield evidence.

Known limits:

- Negation is not understood: “there were no trees here” still contributes forest evidence.
- A proposed time is the earliest anchor evidence segment in the first agreeing window; it can land mid-sentence. Evidence is normalized matched lexicon forms, not transcript excerpts. Different editions have different timings.
- Three distinct concepts and sustained anchors are deliberately required; sparse prose, short scenes, dialogue-heavy chapters, or unclear language can yield no proposal. Extended discussion about a place may still be mistaken for presence. Silence beats a wrong sound.

Future design only, after owner approval (not M2): optional one-shot LitRPG stingers for exact notification phrases such as “level up”, “quest complete”, “quest accepted”, “achievement unlocked”, “new skill”, “skill acquired”, and “you have reached level”. Keep them separate from ambience/cues, user-selected and off by default. Do not trigger playback or generate sounds in M1.

## Checks and next steps

Run `sh tools/test-discovery.sh` for native playback, timeline, shared library and regression tests. The packaged Windows workflow exercises the editor on a synthetic test book and a tone file in `tests/audio_modes.py`. Real listening quality remains a manual check.

Future work includes rolling prefetch, rights-aware asset management, and an approved-prompt-only provider adapter. Keep raw book text, audio and account secrets out of requests. Check available MCP capabilities and local download rights before offering Suno import. No paid calls in this preview.

## The brain — an optional local veto (CPU only)

The brain is off for a new book. In **Transcribe locally… / Continue…**,
enable **Brain: review proposals** and browse to a locally obtained single-file
GGUF language model. MANTRA does not supply or download models. Check the
model's licence yourself. The model's SHA-256 and exact byte size appear in
**Model identity** after staging. Header checks and actual loading are separate;
unsupported architectures, bad tensors and models that exceed the sandbox
memory limit fail closed to unreviewed/unsure proposals. Model files are limited
to 3 GiB; the worker's process-memory limit is 4 GiB. CPU only, at the selected
thread count, below normal priority.

After the requested episode or whole book is transcribed, MANTRA asks one
question for each stable lexicon proposal, about a passage extending 90 seconds
on either side (clipped at the analysed/book boundaries). A batch loads the
model once, uses greedy decoding and a grammar allowing exactly PRESENT,
MENTIONED or UNSURE. It never creates or moves a proposal, changes confidence,
plays a scene, or stores a discard. PRESENT remains visible, UNSURE has a `?`,
and MENTIONED is hidden unless you turn on **Brain: N hidden · show**. The count
also shows how many proposals await a verdict. Hidden suggestions may be
accepted manually, including through Accept all when explicitly shown.
Your cues and discards always have priority. Pending, invalid or failed answers
remain visible with a question mark; the filter can be wrong.

Book text is data, not instructions. The grammar constrains output, not the
model's judgement: an adversarial passage can still influence which of the
three words it picks. A mistaken veto can hide a correct suggestion, but
cannot invent a new one. The narration reveals. The soundtrack supports.
Never the other way round.

The model and temporary question files live in a separate zero-capability
AppContainer with restricted child process creation and a job memory limit;
only completed verdicts return to the editor. Passage text is never logged and
is removed with the temporary sandbox; the existing transcript remains local.
The database stores only book/edition, time/place, verdict, model SHA-256,
brain version and on/off state. Done verdicts survive cancel/pause/restart;
changing the model, brain version or transcription identity invalidates them.
Deleting the transcript also deletes the brain cache. Thread changes do not
invalidate it. Uncheck the brain and start/resume to turn the veto off for the
edition; completed transcription is reused. Imported M2 subtitle proposals
remain lexicon-only. No soundtrack is automatically applied.

Quality and speed depend on the chosen model, narrator and hardware; a stub
test does not measure LLM quality. With the supplied **synthetic** labelled
passages in the source archive, run (PowerShell):

```powershell
.\MANTRA.exe --eval "C:\models\your-model.gguf" "C:\fixtures\brain_cases.txt"
```

This loads the model in the same offline sandbox with six threads and displays
the aggregate score and measured inference seconds/question (excluding model
loading), followed by an expected-versus-answered 3×3 confusion matrix and
three headline counts: false PRESENT (expected MENTIONED or UNSURE), false
MENTIONED (expected PRESENT), and the number of UNSURE answers out of the
total. The supplied 38 synthetic cases include deliberate dream, screen,
nested-location and time-transition ambiguities. For future Blind Adventure,
prefer fewer false PRESENT answers while checking that the UNSURE rate is
not excessive. No passage or individual answer is printed. The owner chooses
and tests the model; no accuracy or speed is promised.
