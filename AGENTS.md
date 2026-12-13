# MANTRA development

Keep the equalizer independent of the WASAPI output mode. The response plot uses the playback filter coefficients. Preserve byte-identical bypass after a live transition and check changes against the PCM and packaged Windows audio tests.

Reuse the player palette and typography in the equalizer. Existing Skin Forge files must load without conversion. Run all mandatory package, regression and ChickenShield checks before publishing a release.

Keep discovery filtering local. Preserve old catalogue readers and test missing metadata, user exclusions and opt-in history with tools/test-discovery.sh.
