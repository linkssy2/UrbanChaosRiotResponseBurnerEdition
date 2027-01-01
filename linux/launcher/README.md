# Urban Chaos · Burner Edition · Native Linux

Use an x86-64 Linux desktop with SSE4.1, Python 3.9 or newer,
Vulkan, Cairo, libpng16, zlib, OpenSSL 3, libcurl.so.4 and a C/C++ runtime compatible with
Ubuntu 22.04. Supply your original Xbox disc image or extracted game directory.
Game data and player profiles are never downloaded.

## Check for updates

If you're using a standalone 0.5.5 or 0.5.6 AppImage, download the new
AppImage from the project's release page first. Make it executable and
open it with the same Linux user. Keep your existing installation folder
and any microSD card mounted. Your saves stay in `GameData`.

In Desktop Mode, choose **Check for updates** in the standalone launcher.
It checks GitHub and GitLab for the newest compatible AppImage. If one
service is down, the other still works. Use **Open release page** to
download the indicated file. Check its SHA-256, close the game, make
the new AppImage executable and keep the previous copy until you verify
your saves. Leave `GameData` in place. For a terminal check without starting
the game, use `--check-updates`. RecompLauncher manages its own updates.

## RecompLauncher

Select your original Xbox ISO/XISO or the directory containing `Default.xbe`.
Easy Setup checks the original files, imports a local copy, and builds the
co-op resources and translations. Keep the source connected during setup.
Subsequent launches use the imported copy. When updating an existing extracted
installation, choose **Build Now** if prompted. Keep backups of your saves
before updating.

## Moving to a Steam Deck microSD card

Close the game first. Use a mounted card that supports Linux file permissions
and executable files, such as a Steam Deck formatted ext4 card. Keep a backup
until you load your existing profile.

**Standalone AppImage** — Open the AppImage in Desktop Mode. You don't need
symbolic links or Steam launch options.

* On first setup select **Choose install folder…** and pick a folder on the
  microSD card. Setup creates `GameData` inside it. Then select your disc
  image or extracted files. **Install in the default folder** keeps the
  original location.
* To relocate the game, choose **Copy installation to another folder…**.
  Choose a destination without an existing `GameData`. This copies and verifies
  the entire installation, including your saves, settings, add-ons and private
  account files. Keep both drives connected until the game opens. Check your
  profile before removing the old copy to free space.
* If you've already copied the files, choose **Use an existing installation…**
  and select its `GameData` folder. This also works to switch back.

Setup remembers the selected folder across updates. Launching an installed
game through Steam goes straight to play. Open the AppImage directly in
Desktop Mode to change the folder again. If the card is missing, reconnect
it or choose an existing installation. Keep the AppImage itself on a drive
that allows programs to run.

**Managed by RecompLauncher** — Before installing, go to **Settings → Games
and folders → Installing → Ask Where to Install**. Add a library folder on
the card and choose **Install here**. For an existing catalog game, use
**Manage → Files and Saves → Folder → Move**. This moves the program and
its `recompdata` together. For an untracked local AppImage, set the card
library as default before importing. RecompLauncher may hide Move for
untracked games.

**Earlier standalone builds without the picker** — In Desktop Mode, copy the whole
`~/.local/share/urban-chaos-burner-edition` folder into a directory on the
card, for example `/run/media/deck/CARD/Games`. If you set `XDG_DATA_HOME`,
look there instead of `~/.local/share`. In Steam set this game's Launch Options
to the following, replacing the example directory with the real one.

```sh
XDG_DATA_HOME="/run/media/deck/CARD/Games" %command%
```

The resulting path should be `Games/urban-chaos-burner-edition/GameData`.
Keep the card mounted while playing. This method also works in 0.5.4.

**Folder links in builds with relocation support** — As an alternative,
move the complete data folder to the card and place a symbolic link at its
original location. You can link the standalone `urban-chaos-burner-edition`
folder, the existing `recompdata` folder or the entire `GameData` directory.
The destination must be yours and other users must not have write access.
Keep the contents together. Linking individual game files, save folders or
account files is unsupported. If the card is missing, reconnect it before
launching. To undo the move, close the game, remove only the link and restore
the complete folder in its place.

## Moving from Proton

An **extracted** Proton installation needs no ISO. Close the game first and
keep your Proton installation until you have loaded your profile in Linux.

1. Add the native AppImage to RecompLauncher and press **Play**.
2. In Easy Setup choose **Choose Folder** and select the old `GameData`
   directory. RecompLauncher usually stores it in `recompdata/GameData`.
   For the standalone Proton package, look beside `burner.sh` or in the
   installation directory you chose. You can also select the old package
   folder or its `GameData/installed/game_files` folder.
3. Select **Use This Folder → Next**, choose any optional add-ons, then
   **Set Up → Play**. Check the profile name before removing any backups.

A separate installation needs space for a second copy. Setup verifies and
copies the game, local profiles, input bindings and supported graphics options.
It leaves the old installation intact and refuses to merge conflicting saves.
Sign in separately for online play. For a standalone import you can also run
`./AppRun --prepare --game="/path/to/old GameData"`.

For a **Use ISO directly** installation, reconnect the original image. Setup
can read a stored Linux path or a Proton Z: path. If you moved the image,
provide it explicitly with `--prepare --migrate-from "/path/to/old GameData"
--game "/path/to/disc.iso"`. Those installations contain only a subset of
the disc, so they still need the image for this one import.

If RecompLauncher already manages an extracted installation in the same data
directory, setup revalidates the installed files in place. It preserves existing
profiles and controls without reading an unavailable original ISO.

## Optional Roll Call DLC

Both 2004 builds are early previews. In Easy Setup, choose the corresponding
May or October prototype ISO, or select a compatible converted edition directory
containing its own `manifest.json`. Leave both blank for the base game.
An existing converted installation in `xbe-runtime/roll-call` stays in place.
For standalone setup add `--roll-call-may="/path/to/may"` or
`--roll-call-october="/path/to/october.iso"` to `--prepare`. Conversion from
an ISO requires Python 3.10 or newer. Neither prototype is bundled.

## Optional HD game textures

Select an existing Burner Edition HD game texture ZIP in Easy Setup, or supply
`--world-textures="/path/to/textures.zip"` with `--prepare`. Setup verifies the
local pack and installs it in `GameData/xbe-runtime/world-textures`. Enable
**HD game textures** in Graphics. The separate HD HUD setting uses the bundled
menu artwork and needs no extra files.

## Standalone

On first launch, desktops with KDialog or Zenity offer an install location
and source picker. The game opens after verification. For terminal setup, run these commands from
the directory containing the AppImage.

```sh
chmod +x UrbanChaos-BurnerEdition-Linux-x64.AppImage
./UrbanChaos-BurnerEdition-Linux-x64.AppImage --prepare --game="/path/to/your/disc.iso"
./UrbanChaos-BurnerEdition-Linux-x64.AppImage --play
```

An extracted directory also works with `--game="/path/to/extracted folder"`.
To install elsewhere, add `--install-dir="/path/to/empty folder"` to
`--prepare`. Choose a folder that already exists. After setup, `--play`
uses the saved location without a menu.
Without FUSE, insert `--appimage-extract-and-run` before the options, or extract
the entire fallback tarball into an empty directory and use `./AppRun` there.
To skip the intro, add `--skip-startup` when playing. Add `--diagnostics` for
bounded local session logs. Logs can contain private paths or account details.
Review them before sharing.

The default standalone location is `$XDG_DATA_HOME/urban-chaos-burner-edition/GameData`,
normally under `~/.local/share`. A custom location is remembered in
`$XDG_CONFIG_HOME/urban-chaos-burner-edition/installation.json`, normally
under `~/.config`. RecompLauncher uses its own
`$RECOMPLAUNCHER_DATA/GameData`. Profiles are under `xbe-runtime/hdd`, settings
under `xbe-runtime` and optional logs under `logs`. Preserve the entire GameData
directory across upgrades. Keep `xbe-runtime/online` and `hdd/Partition0.img`
private to this installation. They contain console identity and account data.
