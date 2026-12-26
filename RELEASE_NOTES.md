# Urban Chaos Riot Response — Burner Edition 0.5.4

**Burner Edition now runs natively on x86-64 Linux.** The AppImage uses SDL3
and Vulkan. It runs directly on Linux. Windows keeps the 0.5.3 game
runtime and gets the matching launcher update. Both builds include the same
HD interface artwork, translations and co-op character resources.

## Updating and keeping your saves

Close the game first. Keep a backup of your GameData folder until you have
loaded your profile in the new build.

* **Windows** — In Burner Edition Setup, choose **Manage → Updates → Check for updates**.
  Version 0.5.3 updates in one step. Keep your existing installation folder.
* **RecompLauncher** — Choose the Linux AppImage under **Manage → Change Build**
  when offered. If it isn't listed yet, add the AppImage as a local game.
* **Existing standalone Linux installations** — Download the AppImage and
  import your previous folder. The old launcher cannot switch runtimes automatically.

## Moving to native Linux

1. Add the **Linux-x64.AppImage** to RecompLauncher and press **Play**.
   For standalone use, make the AppImage executable and run it directly.
   In Steam, turn off forced compatibility for the new native shortcut.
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
