# MANTRA checkpoint

Updated: 2026-12-14. Read AGENTS.md first. Verify live Git and CI state before acting.

## Objective

MANTRA 0.56: Metadata Forge Foundation. The proposal is complete; implementation is not started. The next development task, when requested, is stage 1 only: separate local-only Artist Information and Album Information windows via the existing Now Playing Quick Actions.

## Branch and PR

- Development baseline: `main`, planning commit `ac9551c384d52455b1eddabb525a564ff0d16169`.
- Latest public release: [0.55](https://github.com/caffinatedchicken/Mantra/releases/tag/v0.55), release commit `25da73a6611b1fdd7446cc9e73f825b0400fb362`.
- 0.56 implementation branch and PR: not created at this checkpoint. No open development PR was found. The checkpoint setup is on `docs/checkpoint-continuation`; its documentation PR is separate from 0.56 implementation.
- Before implementation, fetch the current main and inspect any existing work; create or resume the appropriate working branch only when authorized.

## Done

- 0.54 Now Playing Quick Actions and 0.55 Egg Vault Session Fix released.
- 0.56 planning recorded in [DEVELOPMENT_STATUS.md](DEVELOPMENT_STATUS.md): local data, native windows, optional enrichment architecture and staged acceptance tests.
- No 0.56 source changes or new dependencies introduced by this checkpoint.

## Pending / next action

- When implementation is requested, read the 0.56 plan, inspect `src/now_actions.h`, `rabbit.inc`, `main.c`, `app_theme.h` and existing library/metadata helpers.
- Implement stage 1 only: snapshot selected subject, open independent native modeless local-only windows, reuse library metadata and active skin, leave playback uninterrupted.
- Add menu, simultaneous-window, track-change, missing-tag, custom-skin, playback and zero-network-request regression coverage.
- Later stages: common result model/session cache and opt-in MusicBrainz; then Discogs and Fanart.tv independently after security and terms review. Do not start these as part of stage 1.
- Update the checkpoint and technical documentation as work progresses.

## Unresolved errors / limitations

- No known blocking error for released 0.55 in the recorded CI run.
- 0.56 tests are not run because implementation has not started.
- Real personal server accounts, physical DAC and desktop clipboard managers are not covered by the synthetic Windows tests.
- Embedded MilkDrop/WebView isolation under ChickenShield VPN Lock remains a separate deferred task.

## Test status

- [0.55 release workflow 49180317328](https://github.com/caffinatedchicken/Mantra/actions/runs/49180317328): completed successfully on release commit `25da73a6611b1fdd7446cc9e73f825b0400fb362`; all nine jobs succeeded, including the advisory live-service check and release.
- This is historical evidence for 0.55, not validation of future 0.56 code.
- Checkpoint setup is documentation-only; no new application tests run.

## Decisions and reasons

- Stage 1 is local-only: delivers useful information without API dependencies, credentials or network requests.
- Separate modeless artist and album windows: keep playback and the existing interface independent.
- Snapshot the selected artist/album and source: track changes must not change the subject of an open window.
- Reuse existing metadata, library snapshots, artwork and theme helpers: avoid parallel indexes, duplicated work and incompatible skins.
- Preserve missing values as unknown: avoid invented facts or incorrect edition matches.
- External enrichment is optional, provider-specific and off by default: preserve privacy and offline use; see AGENTS.md and the 0.56 plan.
- Confirm ambiguous entity/edition matches and retain separate IDs: avoid merging unrelated artists or releases.
- Session-only bounded enrichment cache initially: avoid unnecessary persistent data and simplify provider compliance.
- Do not reopen settled decisions unless evidence, a new requirement or a security issue warrants it; record the reason.

## Resume

Select the actual working branch in Codex and say: `Continue from CHECKPOINT.md.` If the objective is still planning-only, do not implement until the user requests it.
