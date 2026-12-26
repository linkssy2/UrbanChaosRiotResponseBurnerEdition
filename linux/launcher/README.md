# Urban Chaos · Burner Edition · Native Linux

Use an x86-64 Linux desktop with SSE4.1, Python 3.9 or newer,
Vulkan, Cairo, libpng16, zlib, OpenSSL 3, libcurl.so.4 and a C/C++ runtime compatible with
Ubuntu 22.04. Supply your original Xbox disc image or extracted game directory.
Game data and player profiles are never downloaded.

## RecompLauncher

Select your original Xbox ISO/XISO or the directory containing `Default.xbe`.
Easy Setup checks the original files, imports a local copy, and builds the
co-op resources and translations. Keep the source connected during setup.
Subsequent launches use the imported copy. When updating an existing extracted
installation, choose **Build Now** if prompted. Keep backups of your saves
before updating.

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

On first launch, desktops with KDialog or Zenity offer a file or folder picker.
The game opens after verification. For terminal setup, run these commands from
the directory containing the AppImage.

```sh
chmod +x UrbanChaos-BurnerEdition-Linux-x64.AppImage
./UrbanChaos-BurnerEdition-Linux-x64.AppImage --prepare --game="/path/to/your/disc.iso"
./UrbanChaos-BurnerEdition-Linux-x64.AppImage --play
```

An extracted directory also works with `--game="/path/to/extracted folder"`.
Without FUSE, insert `--appimage-extract-and-run` before the options, or extract
the entire fallback tarball into an empty directory and use `./AppRun` there.
To skip the intro, add `--skip-startup` when playing. Add `--diagnostics` for
bounded local session logs. Logs can contain private paths or account details.
Review them before sharing.

Standalone data lives in `$XDG_DATA_HOME/urban-chaos-burner-edition/GameData`,
normally under `~/.local/share`. RecompLauncher uses its own
`$RECOMPLAUNCHER_DATA/GameData`. Profiles are under `xbe-runtime/hdd`, settings
under `xbe-runtime` and optional logs under `logs`. Preserve the entire GameData
directory across upgrades. Keep `xbe-runtime/online` and `hdd/Partition0.img`
private to this installation. They contain console identity and account data.
