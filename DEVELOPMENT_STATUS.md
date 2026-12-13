# MANTRA 0.55

Egg Vault keeps the derived key and authenticated ciphertext for the session by default. An optional AutoLock flag inside the encrypted v1 payload distinguishes an explicit 10-minute timer from the old default. Older readers still see a valid Minutes value. Exit, manual lock and Windows lock or disconnect clear the session.

The Go tests advance a simulated clock across playback, source changes, reconnects and idle time. The packaged Windows test plays cached Ampache tracks, closes an unlocked player and checks the next launch, clipboard cleanup and manual locking. These fixtures use synthetic accounts.

# MANTRA 0.54

Published from edb99a9345ce1dd51eee6c8b3d36725f2175734e after all mandatory checks passed. The [release notes and Windows x64 ZIP](https://github.com/caffinatedchicken/Mantra/releases/tag/v0.54) are public.

Now-playing actions share the text painting rectangles and snapshot metadata before opening a native popup. Explorer checks the local path again when invoked.

# MANTRA 0.53

Ambient Spectrum reads a snapshot of the existing stereo feed and runs its analysis on the UI thread. The release workflow checks frequency separation, stereo cancellation resistance, silence and decay alongside the Windows and ChickenShield gates.

## Egg Vault (0.52)

0.51 was published from 7e0563394efa408e00bb2e69156cefd157b00c36. The downloadable Windows ZIP, included source and release notes were verified.

0.52 integrates Egg Vault into the Sources menu, the protected SMB client, Navidrome, Ampache and the opt-in Last.fm provider. Format v1 uses Argon2id (64 MiB, three passes, four lanes), AES-256-GCM with authenticated version and salt, and current-user Windows DPAPI for the local envelope. Local writes use flushed temporary files, replacement and read-back verification. A separate encrypted backup supports recovery. Each service requires a matching account and destination.

The initial 0.52 packaged Windows run validated DPAPI, Windows credential migration, lock notifications, restart, WASAPI and EQ. Argon2id averaged 55 ms per derivation on the Windows runner (three iterations). The final checks also exercise corrupt backup rejection, cache access without passing a password to the player, timed reveal and clipboard ownership.

A subsequent run caught a timing issue in the packaged Roulette dialog. The resource now starts Draw, Discovery and Favourite disabled. Discovery becomes available only after scanning, and the restart test asserts readiness. Thirty additional native tests, the PCM suite, lyrics checks, Go race tests and go vet passed locally.

Run Go tests in src/sharesmb with go test -mod=mod ./egg. CI additionally runs Windows DPAPI and packaged native-dialog tests with synthetic credentials. Verify the release job before relying on the download link. Live personal accounts, physical hardware and desktop clipboard managers require separate user testing.
