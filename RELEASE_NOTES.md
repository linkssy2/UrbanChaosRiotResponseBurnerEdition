# Urban Chaos Riot Response — Burner Edition 0.5.4

**Burner Edition now runs natively on x86-64 Linux.** The AppImage uses SDL3
and Vulkan. It runs without Wine or Proton. Windows keeps the 0.5.3 game
runtime and gets the matching launcher update. Both builds include the same
HD interface artwork, translations and co-op character resources.

## Updating and keeping your saves

Close the game first. Keep a backup of your GameData folder until you have
loaded your profile in the new build.

* **Windows** — In Burner Edition Setup, choose **Manage → Updates → Check for updates**.
  Version 0.5.3 updates in one step. Keep your existing installation folder.
* **RecompLauncher** — Use its own updater. If your entry uses the Windows
  build through Proton, select **Manage → Change Build** and choose the Linux
  AppImage when offered. If it isn't listed yet, add the AppImage as a local
  game and follow the import steps below.
* **Standalone Proton** — To stay on Proton, use `./burner.sh update` or the
  existing setup launcher. The Linux-Proton archive is for this legacy path.
  To switch to native Linux, use the AppImage and import your existing folder.

## Moving to native Linux

1. Add the **Linux-x64.AppImage** to RecompLauncher and press **Play**.
   For standalone use, make the AppImage executable and run it directly.
   In Steam, disable forced Proton compatibility for the new native shortcut.
2. In setup, select your old **GameData** folder. Look beside `burner.sh`,
   under `recompdata/GameData`, or at the install location you chose.
3. Finish setup and load your profile. A separate install copies local saves,
   supported settings and controls. Allow space for a second copy of the
   game. Sign in again for online play and reselect any optional add-ons.

An extracted installation needs **no ISO**. If you chose **Use ISO directly**,
keep that image connected for the first import. The native installer creates a
complete local extraction. New players must supply their own supported Xbox copy.

**Roll Call DLC remains an optional early preview.** Some events, missions and
effects are incomplete. Steam Deck hardware and live online play on native
Linux still need verification.

## SHA-256 checksums

| Download | SHA-256 |
|---|---|
| `UrbanChaos-BurnerEdition-0.5.4-Windows-x64.zip` | `7c637b93bbd09f6e996107953d9ec5d4ae14a2a970a9c18a1ffe0417ef6d6cc3` |
| `UrbanChaos-BurnerEdition-0.5.4-Linux-x64.AppImage` | `2006295b9b0271e9a6d48b8c90e73c6a761df0623d9df7b985e3e189d9b3b4c2` |
| `UrbanChaos-BurnerEdition-0.5.4-Linux-Proton.tar.gz` | `7c6d850c073a1b47793057c7de22b315dc79e4d14b28cdcfdf17c51ffc5d0bad` |
