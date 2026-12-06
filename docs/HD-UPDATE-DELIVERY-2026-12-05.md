# HD assets in normal Windows and Proton updates

Prepared and tested local **0.3.1** update candidates from published **v0.3**.
Nothing was published. These are update-delivery candidates, not approval of a
complete release, live Proton gameplay, or multiplayer networking.

## Packages and shared assets

Artifacts and raw evidence: `build/release-0.3.1-hd-update-20261205/`.

| Normal update archive | Bytes | SHA-256 |
| --- | ---: | --- |
| `UrbanChaos-BurnerEdition-0.3.1-Windows-x64.zip` | 288059317 | `2cce22d6fa8ea19f5a1d5c0c12976b974e3fdb67e83e8de9092664e5a125a94b` |
| `UrbanChaos-BurnerEdition-0.3.1-Linux-Proton.tar.gz` | 286919284 | `5661900e69d9667f5a979c22d01d938cb058fc99c82546267a2a20ed5d9597ed` |

Both contain the same 369 shared files, including the Guide24 runtime and all
102 approved HD PNGs. Linux adds only `burner.sh` and its compatible README pointer.
Every archive member was hash-verified. The shared artwork represents 184 original
texture mappings: 27 new PNGs since v0.3, with all 75 earlier PNGs unchanged.
Private references, unselected images, original game files, profiles, credentials,
settings and diagnostic logs are excluded by the package allowlist.

- Runtime SHA-256: `5c2aa594f88f1e847d556a0c32e34063bb47d960a232645e7bfa9d435facfa14`.
- Artwork manifest SHA-256: `8581b555ec834a551b56e913e8921093e97529e0f28a1dcbfc365229d968c199`.
- Maintained-source manifest SHA-256: `405bf2978e2e34e45f55e7bf756b33613c9a176f10b76c79487abe6c2de43767`.
- Package manifest/audits: `package-verification.json` and both `*-asset-audit.json` files.

No new HD pack is needed. Generated map/HUD/online icons travel as
`runtime/hd-ui/*.png`; menu and input prompts also require the matching runtime.
The existing optional 0.09 HD game-world texture pack is unchanged.

## Existing Windows users

The exact published v0.3 updater modules were verified against the published
source archive and exercised with the final candidate ZIP. They selected 0.3.1,
validated its download size/hash and package manifest, prepared/applied the
transaction, replaced all 369 managed files and cleaned up successfully.

Then the updated package's actual `import_game.launch(..., prepare_only=True)`
copied all 102 PNGs and six runtime files into two synthetic existing installations:
one with HD disabled and one enabled. Both settings stayed unchanged. A repeat
preparation rewrote no matching files. Saves/profile, controls, game-file fixtures,
learned shader cache, optional world textures/voices, logs and installation pointers
were preserved. The bundled interpreter's 17 files remained unchanged.

Receipt: `actual-windows/hd-update-delivery-windows.json`.

The actual independent Windows update helper also passed its handoff, restart,
state-preservation and cleanup test with the production game-running guard enabled:
`windows-handoff/unmodified-guard/receipt.json`.
The first attempt correctly refused activation while the user's candidate was
running. Its error and prepared transaction were preserved. Only its identified
test helper was stopped. The user later explicitly authorized closing the game;
PID 20100 exited normally before the unmodified-guard test.

## Existing Linux/Proton users

The same published updater and final TAR.GZ passed on native Linux in RR64Build
(Ubuntu 22.04.5, existing Python 3.12.14). Fixtures were extracted onto native
`/tmp`, not the Windows mount. All 371 files were verified; `burner.sh` kept mode
0755. Both saved HD settings, all artwork/runtime copies, repeated preparation,
protected data and the synthetic Proton prefix passed the same checks.

Receipt: `actual-linux/hd-update-delivery-linux.json`.

The native release-check/download/update and Linux wrapper suites also passed:
70 passed, two Windows-only skips. Wrapper tests use a recording Proton substitute.
See `linux-native/receipt.json` for commands, interpreter and raw log hashes.
Linux runs the Windows game through Proton; no native game port is claimed.

## Maintained changes and repeatability

- Package version, launcher footer, importer identifier and both platform
  instructions now use 0.3.1. The frozen v0.3 launcher orders that version newer;
  a label of 0.4 would incorrectly compare as older under its existing version rule.
- `test_release_update.py` covers new/changed HD assets, disabled HD state,
  optional world textures and interruption recovery on both archive layouts.
- `test_update_handoff.py` isolates only its copied synthetic helper from unrelated
  running games. The production guard is unchanged and was separately retested.
- `scripts/test_xbe_hd_update_delivery.py` replays the actual published updater and
  checks the next-launch artwork copy using the pinned, real PNGs.
- `prepare.py` in the evidence directory constructs fresh paired archives, audits
  the allowlist and shared identity, builds both Windows launcher entry points,
  and runs the focused launcher/setup checks. All 12 steps passed.

Example repeat check (choose a fresh evidence directory):

```powershell
.tools/python/python.exe -B scripts/test_xbe_hd_update_delivery.py --candidate-dir build/release-0.3.1-hd-update-20261205 --evidence-dir build/hd-update-repeat --platform windows
```

The same script runs with native Python 3.12 and `--platform linux` for Linux.
Published baseline metadata and public asset digests were rechecked through the
GitHub API and saved in `public-baseline.json`. Published archives were not changed.

## Scope and release limits

The replay substitutes only release metadata and HTTP transport for the updater;
real version selection, archive hashes, extraction, manifests and file transactions
remain active. Installation-copy tests substitute synthetic disc identities and
skip local co-op/Spanish resource derivation. They never launch the game or use an
account. This verifies delivery through the launcher's code path, not a live GitHub
download or a click-through launcher UI test.

Live Proton gameplay and RecompLauncher client UI remain untested. Managed-launcher
path/worker fixtures passed, and its normal archives include the same assets, but
no live RecompLauncher update is claimed. The documented one-time manual upgrade
for v0.21 standalone users remains; seamless upgrades were tested from v0.3.

Do not publish these candidates without the separate full release workflow and
user authorization. No source release archive was prepared in this delivery test.

