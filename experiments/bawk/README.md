# BAWK FM · EggyAI listening lab

Experimental, for trusted local test machines only. **MANTRA plays the music. BAWK FM ruins the silence.** The player needs no Python, model, voice, network account or lab process. The optional helper is separately started and has the privileges of your Windows user. It is not inside MANTRA's sandbox or covered by an executable-specific firewall rule on MANTRA.exe. Use an offline test machine with trusted binaries, weights, voices and local storage. Do not select files in network, cloud or shared directories.

## Manual test setup on Windows x64

1. Extract the test player into a new local folder. Install [Python 3.12 x64](https://www.python.org/downloads/windows/) with Tk. From the extracted BAWK folder run the commands below. The first two commands create an isolated environment and install Piper using the Internet. This is a separate manual setup step. There is no model download in the player or lab.
2. Get the CPU Windows x64 archive from [llama.cpp releases](https://github.com/ggml-org/llama.cpp/releases). The reference Linux test used [b13552](https://github.com/ggml-org/llama.cpp/releases/tag/b13552). Extract the whole archive, retaining DLLs. Select **llama-completion.exe** in the lab. Only run a verified build. Other Qwen ChatML GGUFs are experimental.
3. Download [Qwen3.5-2B-Q4_K_M.gguf](https://huggingface.co/unsloth/Qwen3.5-2B-GGUF/blob/f6d5376be1edb4d416d56da11e5397a961aca8ae/Qwen3.5-2B-Q4_K_M.gguf) yourself. Reference SHA-256 is `aaf42c8b7c3cab2bf3d69c355048d4a0ee9973d48f16c731c0520ee914699223`. Check with Get-FileHash. The 1.28 GB file size is not a memory budget.
4. Save both the .onnx and matching .onnx.json from [Danish talesyntese](https://huggingface.co/rhasspy/piper-voices/tree/main/da/da_DK/talesyntese/medium) or [English LJSpeech](https://huggingface.co/rhasspy/piper-voices/tree/main/en/en_US/ljspeech/medium) side by side. Read the voice card before use. Select the .onnx for each presenter/language pair. No voices ship here.

```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\python.exe -m pip install piper-tts==1.9.2
.\.venv\Scripts\python.exe lab.py
```

After setup, double-click **BAWK\Start-BAWK.cmd** in your trusted local extraction. The launcher checks BAWK\.venv first, then the parent .venv. It never uses the global Python installation or installs anything. Keep the environment in place when updating just the helper files. Only launch from a trusted directory.

If you already created .venv one level above BAWK, keep it there. From that parent directory you can also run:

~~~powershell
.\.venv\Scripts\python.exe -I -X utf8 -m piper_tts --version
.\.venv\Scripts\python.exe .\BAWK\lab.py
~~~

For a voice-only check leave Follow off, choose **Tags only**, then **Write → Approve + render → Listen**. If the version command reports a missing module, install the pinned Piper package with that exact .venv interpreter. A successful version check alone does not test the voice. If Write fails in Selected, check the llama-completion build and model separately. Selected requests a single token and accepts only one valid line number after removing terminal formatting. No raw provider errors are shown.

## Listen

- The standalone example uses Paradise Lost / Once Solemn. Start with **Selected** and **Write**. The language model picks a numbered line from the local editable presenters.json. Only a valid number is accepted. **Draft** lets the model try its own quip. **Tags only** skips the LLM. Facts and artist/title are assembled independently. **Review the entire text** before pressing **Approve + render**. Listen uses the default Windows sound output. Start at low volume. No generated draft can speak automatically.
- For real metadata, play a playlist with at least two tracks in WASAPI Shared. Open **Windows → BAWK FM lab** in MANTRA and tick **Follow** in the helper. Only one panel should be open. Up next needs both artist and title tags. No title is guessed from a file name. One-track repeat stays silent. Shared mode is never selected automatically. Do not use the standalone example over Exclusive audio.
- Local FLAC is the default. **Include cached server tags** in the MANTRA panel opts in to Navidrome and Ampache album lists for this window only. The lab sees artist, title, optional album, cue and remaining seconds. The panel never fetches server metadata itself. Use an album opened or drawn by Roulette this session. For an old playlist, open the matching album in MANTRA and pause/resume to retry. Missing or unsupported tags keep the cue blank. Closing the panel clears the opt-in.
- Prepare defaults to manual. Select a count for automatic drafts when new cues arrive, or Random for two to five cues. Pausing and resuming can produce a fresh cue. **Arm for end** schedules one reviewed clip over the last seconds of this song. Seeking past the cue skips it. Polling is approximate, not sample accurate. No ducking or changes to playback data. Skips, stopping, pausing, a changed next track or closing the panel invalidate pending speech on the next poll. Closing the helper cancels its job.
- A clip lives in memory until cancelled or replaced. **Save text** alone writes SQLite history under %LOCALAPPDATA%\MANTRA\BawkLab, keeping up to 25 distinct entries. Delete history.sqlite with the lab closed to forget them. No automatic history, voice upload, RSS, listening log or crash reporting. The completion process reads a temporary local prompt containing the displayed tags. Normal shutdown removes it. A hard crash can leave a temporary file.
- An absent provider leaves the music player alone. Tune threads, context, optional GPU layers (CUDA build required), rate, clip duration and volume. CPU only by default. Per-job time limits are 40 s for text and 30 s for speech. The model process exits immediately after each job. GPU layer count and CPU threads are tuning hints, **not hard GPU, RAM or VRAM caps**. No RTX or simultaneous gaming benchmark yet.

## Design and next gates

1. The native panel reads a single upcoming entry using the active order, generation and neighbour logic. It reads local FLAC tags off the UI thread after local-path and ChickenShield checks. A small version token lets the companion discard stale results. Window text is an untrusted, read-only preview channel, never an identity proof. No child executable is launched by MANTRA. User-selected tools run in the lab only.
2. TextProvider, VoiceProvider and Knowledge are separate. Treat tags and JSON as data. The helper does not expose tools to the model. The checked fact is an explicit example, distinct from fictional presenter lines. Free text requires review. This is not a general-purpose automatic content moderator. Blocked topics, source policies and protected provider isolation are gates before unattended speech.
3. Keep the existing Archive authoritative. Add a read-only verified-facts adapter with provenance later. History schema v1 stores only approved saved text with a unique index and row-ID ordering. Refuse unknown versions. Future migrations should back up and migrate transactionally. Probe [FTS5](https://www.sqlite.org/fts5.html) only when retrieval grows beyond exact keys. Keep station fiction separate from verified sources and retain opt-in history.
4. Evaluate a restricted worker with process-tree and memory ceilings, configurable idle time, private pipes and a bounded speech cache before production. Consider the existing Voice EQ, Soundscapes mixer and explicit endpoint choice only after Shared playback tests. Keep Exclusive and gapless playback untouched. No cloud fallback. Future services require separate user consent, Egg Vault and ChickenShield. No shows, RSS collection or model management in this prototype.

Reviewed [llama.cpp](https://github.com/ggml-org/llama.cpp) (MIT), [Qwen](https://huggingface.co/Qwen/Qwen3.5-2B) and the Unsloth GGUF (Apache 2.0), [Piper](https://github.com/OHF-Voice/piper1-gpl) (GPL-3.0-or-later) and voice cards separately. Dataset labels are not blanket rights to redistribute models. [Windows speech synthesis](https://learn.microsoft.com/en-us/dotnet/api/system.speech.synthesis.speechsynthesizer) is a possible future opt-in alternative with installed voices. [ElevenLabs](https://elevenlabs.io/docs/api-reference/text-to-speech/convert) requires external text transfer and is deferred. No provider or weights redistributed.

Run python test_lab.py for provider-independent checks. The packaged Windows test exercises the live bridge, cancellation and synthetic WAV playback without fetching models.
