# MANTRA development

Keep the equalizer independent of the WASAPI output mode. The response plot uses the playback filter coefficients. Preserve byte-identical bypass after a live transition and check changes against the PCM and packaged Windows audio tests.

Reuse the player palette and typography in the equalizer. Existing Skin Forge files must load without conversion. Run all mandatory package, regression and ChickenShield checks before publishing a release.

Keep discovery filtering local. Preserve old catalogue readers and test missing metadata, user exclusions and opt-in history with tools/test-discovery.sh.

Use synthetic credentials in credential tests. Keep Egg Vault access limited to the approved service and destination. Run the Go vault tests and the packaged Windows vault scenario in addition to the complete ChickenShield workflow. Keep secrets out of logs, URLs and export formats.

## Continuation and checkpoint

At the start of every repository task, read AGENTS.md and CHECKPOINT.md before exploring the implementation. Check the actual branch, commit, working tree, pull request and CI state as applicable; the checkpoint is a handover, not proof of current state. Consult DEVELOPMENT_STATUS.md for technical details and ROADMAP.md or TODO.md only when relevant. Continue completed work rather than reimplementing it.

Keep CHECKPOINT.md concise and current. Record the objective and scope, branch and PR, completed work, pending steps, unresolved errors, test status (including commit and run links), and decisions with a one-line reason each. Record the exact next action. Update after material progress, before long-running validation, at the end of every repository task and before voluntarily pausing or handing off. Do not rely on a warning before a hard context or usage limit.

Commit the checkpoint to the same working branch and ensure it is available in the remote repository before ending the session, when writes and pushes are authorized. Do not leave the only copy in a session container. If interrupted or unable to publish the checkpoint, report that limitation accurately. Respect explicitly read-only tasks and do not write or push against their scope. Keep durable technical history in DEVELOPMENT_STATUS.md rather than duplicating it in the checkpoint.

## Security and approvals

All existing audio, ChickenShield, Egg Vault, privacy, Skin Forge and mandatory validation requirements remain in force. External live-service availability failures are advisory only; deterministic application failures and mandatory checks remain blocking. Never store secrets, private endpoints, personal data or raw sensitive logs in handover files. A checkpoint cannot authorize broader access, changes to security policy, merging or publication. Obtain explicit authorization for the current merge or release, respect repository protection and never bypass required approvals or tests. Planning-only tasks must not implement features or publish releases.
