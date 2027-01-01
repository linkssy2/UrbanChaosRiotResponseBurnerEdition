# Urban Chaos Riot Response — Burner Edition 0.5.7

This release updates the Windows and Linux launchers, RecompLauncher integration and save recovery. The game runtime and HD artwork are unchanged.

## Updating an existing installation

Close the game and back up your saves before updating. Keep any disc image you use directly at its current location.

- **RecompLauncher** — Update your existing library entry. Play starts the game directly after preparation. Your game installation, saves and settings stay in the manager’s data folder. The standalone updater stays off in this mode.
- **Standalone Windows** — Open **Manage → Updates → Check for updates**. Version 0.5.5 checks GitHub. The original 0.5.6 checks GitLab. If your old launcher cannot reach its host, download the Windows ZIP from the other release page, extract it into a new folder and use **Use existing install** to select your old installation. Keep the old folder until you have verified your saves.
- **Standalone Linux** — Replace your old AppImage with the Linux x64 AppImage, mark it executable and update any shortcut that points to the old filename. Keep the same data folder, including on microSD. The older AppImages require this manual step. Starting with 0.5.7, **Check for updates** opens the release page for the next AppImage.

## What changed

- Standalone launchers check GitHub and GitLab. Windows can retry an interrupted download from the other host when both publish the same filename, size and SHA-256. It stops on conflicting release information.
- RecompLauncher profiles work across both hosts. The three backup slots cover the game’s E drive, settings and controller configuration. Restored account images and conflicting files are kept outside the synced slot for local recovery.

New installations require your own supported Xbox game files. Roll Call DLC remains an optional early preview. Some missions, effects and events are incomplete.

## SHA-256 checksums

| Download | SHA-256 |
|---|---|
| `UrbanChaos-BurnerEdition-0.5.7-Windows-x64.zip` | `5e8c375e1c6158e2b6c7bb277ccd5db24ec54e3cec37066a96dfba9cffae20d9` |
| `UrbanChaos-BurnerEdition-0.5.7-Linux-x64.AppImage` | `150fe335b5dc3bfd1b4ed4b1c697e9b84b8b30078fd0190aab3ce697294a40e6` |
