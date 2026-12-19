# Urban Chaos Riot Response – Burner Edition 0.5.1

This update fixes a loading slowdown, improves shader preparation and includes a missing Windows runtime component. Windows and Linux/Proton share the same game executable. FFmpeg is unchanged.

## Updating

- **From 0.5 or 0.4.3**, choose **Manage > Check for updates**. Linux users can close the game and run `./burner.sh update` from the package folder.
- **From 0.3.1 through 0.4.2**, install the 0.4.3 compatibility update first. Reopen the launcher and check again for 0.5.1. From 0.3, start with 0.3.1.
- Each step downloads a complete package. Your installed game data, settings, saves and add-ons stay in place. RecompLauncher users should use its own updater.

For a new installation, download the Windows ZIP or Linux/Proton tarball below and supply your own supported original Xbox game files. Linux runs the Windows game through Proton.

## Changes

- Fixed a loop that could redraw the loading screen on nearly every archive read, making progress very slow.
- Shader preparation now overlaps image loading. Repeated draws reuse unchanged shader constants and skip duplicate pipeline preparation.
- Included `msvcp140_atomic_wait.dll` alongside the game to prevent a startup failure on systems missing that Microsoft Visual C++ component.
- The game stops before starting the render thread if graphics initialization fails. Proton users get driver guidance when DXGI initialization fails.
- **Diagnostic Logging** now detects suspected freezes during loading or rendering and records recovery. Logging is off by default and reports stay local.

**Roll Call DLC is still an optional early preview.** Some missions, events and effects are incomplete. Neither prototype is required to play the main game.

## Steam Deck and Linux

The reported mid-game freeze remains under investigation. Both packages ran for 30 minutes each in Westside Canals under Proton during development. Those tests used software rendering in WSL. We repeated clean imports and menu launches after adding the missing Microsoft component. Physical Steam Deck behavior remains unverified.

- On Steam Deck, check **Steam > Settings > System > Software Updates** and restart after installing updates. See [Valve's troubleshooting guide](https://help.steampowered.com/en/faqs/view/7DD4-C618-182E-0E49). This release leaves system drivers unchanged.
- On desktop Linux, check your distribution's graphics updates if Proton reports incompatible Vulkan support. If the game's D3D12 adapter line says `llvmpipe`, check that Steam can access your GPU. We observed low frame rates and growing memory use with Mesa 25.2.8 on that software rendering path.
- If the game exits before gameplay, check your audio output. A stalled audio service caused a startup crash during WSL testing.

## Reporting a freeze

Enable **Diagnostic Logging** before launching. After a freeze, leave the game open for at least 35 seconds. If startup never shows a frame, wait just over two minutes. Look in `GameData/logs` for the newest `hang-*.log` and the game log it names. RecompLauncher uses `recompdata/GameData/logs`. Review files before sharing and turn logging off after the test.

## SHA-256 checksums

| Archive | SHA-256 |
|---|---|
| `UrbanChaos-BurnerEdition-0.5.1-Windows-x64.zip` | `77f4fb603ee87edbda2bb915e98eeafb2503fcebde2e99c56c3c5c25df932d91` |
| `UrbanChaos-BurnerEdition-0.5.1-Linux-Proton.tar.gz` | `fd7c8ab31510868f0f5ec115964a4c5d7d0121901c538c5fc19b518c05059d2e` |
