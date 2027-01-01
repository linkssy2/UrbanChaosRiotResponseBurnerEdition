# Launcher updates

RecompLauncher manages its own updates. In a standalone Windows installation,
open **Manage → Updates → Check for updates**, review the version and confirm.
The launcher verifies the download, exits for its independent updater and
then reopens. Play updates the selected runtime through the installation worker.

On native Linux, **Check for updates** opens the release page when an update
is available. Replace the AppImage manually and keep the same data folder.
See [updating an older installation](../README.md#updates) and
[moving from Proton](../README.md#native-linux).

The standalone launcher checks GitHub and GitLab for stable releases matching
the project, tag, platform and expected filename. GitHub supplies a release
asset digest. GitLab links use a pinned commit and its Git LFS pointer.
Windows can retry a failed download on the other host when the name, size
and digest agree. Conflicting metadata blocks the update. The optional texture
ZIP has its own pinned digest and length. Offline checks leave Play available.
The Windows updater requires matching bytes, safe archive paths and a complete
manifest. It rejects symlinks, device paths, duplicate or case-colliding paths
and installed user data.

`package-manifest.json` records every shared managed file, including the
launcher and HTTPS-capable embedded Python. Legacy Proton packages include two
wrapper files authenticated by the full archive digest.
`build.ps1` writes it after both launchers compile; the final package audit checks
it against the complete allowlist. Never ship personal data in this manifest.

The fixed `.launcher-update` directory holds a verified inactive tree, independent
helper and backup. Activation verifies all old/new/backup hashes and free space
before writing. Each replacement is atomic; a journal allows interruption
recovery. Windows waits for launcher/worker processes to exit and reacquires the
setup locks. Linux checks running workers/game processes and uses native locks.
Recovery only touches listed managed files. GameData, installation.json, source
ISOs, external installations, settings, saves, caches and optional installed
packs are outside the operation set. Unrecognized destination collisions fail.

Windows entry points recover before invoking the normal embedded interpreter.
