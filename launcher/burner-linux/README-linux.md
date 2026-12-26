# Urban Chaos: Riot Response - Burner Edition 0.5.5

## Moving from Proton

For native Linux, choose the **Linux x64 AppImage**. Your existing standalone
Proton updater stays on Proton. To move your game and profile to native Linux,
close the game and keep the old installation until you verify your profile.

1. Add the AppImage to RecompLauncher and press **Play**.
2. In Easy Setup, use **Choose Folder** and select your old `GameData`.
   For standalone Proton look beside `burner.sh` or in the installation you
   chose. For RecompLauncher look in `recompdata/GameData`.
3. Choose **Use This Folder → Next**, select any add-ons, then **Set Up → Play**.
   Check your local profile before removing the old installation.

Extracted installations need no disc image. If you selected **Use ISO directly**,
reconnect the original ISO for import. Allow space for another copy and sign
in separately for online play.

## Legacy Proton package

RecompLauncher can run the bundled Windows setup/play entry point through its
selected Proton. The packaged `recomplauncher.json` describes the ISO input,
graphics settings and saves. Data is kept in `recompdata/GameData` under that
installation, separate from standalone launcher data. This integration has
automated checks; live RecompLauncher/Proton gameplay remains unverified.

The rest of this guide covers the Windows x64 game running through Proton.
For 0.5.5, use the native Linux AppImage. The instructions below apply to earlier releases.

## Included in 0.5.3

Local split-screen co-op now supports two controllers. With one controller,
either player can use it. Open **Co-op** and change **Input device** under
either character. Press **F1** for Player 1 or **F2** for Player 2.

In a Proton test under WSL with software rendering, very low frame rates
caused some short trigger taps to go unregistered. Hold the trigger a little
longer if that happens. Physical Steam Deck testing is still pending.

## Included in 0.5.2

Install [custom translations](#custom-game-translations) in their own folders.
Select a pack in Setup or **Options > Language**. You can also use the Linux
wrapper, for example `./burner.sh language pt-br` after installing a Brazilian
Portuguese pack. Supply your own community pack.

## Included in 0.5.1

Both builds prepare HD menus and shaders in parallel, avoid duplicate
graphics pipelines and reuse identical shader constants. The Proton
package uses the same game executable as Windows.

**[Roll Call DLC](#roll-call-dlc) is an optional early preview.** Some
missions are incomplete and bugs remain. The loading fix and **Manage > Settings >
Skip intro videos** from 0.5 are included.
See the [shared release guide](README.md#this-update) for details.

## Updating

From 0.4.3 through 0.5.3, check for available Proton updates. From 0.3.1 through 0.4.2,
install the **0.4.3 launcher compatibility update** first, then reopen
the launcher and check again. From 0.3, start with 0.3.1.
For a new installation, download the current package directly.

Use the standalone launcher's update action or `./burner.sh update`.
RecompLauncher-managed installations use RecompLauncher's updater.
Generated multiplayer level pictures, online icons and HUD artwork are bundled
with the matching runtime in this normal update. Your HD HUD and menus setting
and optional HD game-world texture pack are preserved. No new HD pack is needed.

## Updating from v0.21

The v0.21 standalone updater cannot accept the new integration files. Download
and extract the complete current Linux/Proton archive into a new folder. Configure
the existing Steam shortcut for that folder using the instructions below, then
use the Use Existing Install command to select the previous package or GameData.
Restore the normal launch command afterward. Keep the old data folder and any
ISO used directly; saves, settings and add-ons remain there. Keep the existing
Steam shortcut/Proton prefix. No separate RecompLauncher archive is required.

QUICK START THROUGH STEAM (RECOMMENDED)
You need Linux x86-64, Steam, an installed Proton version, working Vulkan drivers
and a supported original Xbox disc image or extracted game folder. On Steam
Deck, use Desktop Mode.

1. Extract the complete Linux package into a writable folder. Keep tools,
   runtime, assets and licenses together. Do not run from inside the archive.
2. For direct ISO mode, put ONE supported Xbox ISO/XISO in assets/ and keep
   it there for play. For an extracted game folder, leave assets/ empty.
3. Add tools/python/python.exe as a Non-Steam Game. Show all files if necessary.
   Name the shortcut Urban Chaos - Burner Edition. Set its Start In field to
   the extracted package folder, enclosed in double quotes.
4. In Properties > Compatibility, enable the compatibility-tool override and
   choose your installed Proton version. Experimental is optional, not required.
5. If you have an extracted game folder, run **Import an extracted game folder**
   under **Select Game** below once. The import finishes and exits. Then, for
   both installation types, set the normal Launch Options to:

   -B "tools/import_game.py" launch --interactive

6. Press Play. A first-time preparation message appears; acknowledge it and
   leave Steam running. The game starts after successful preparation. Errors
   are shown in a dialog and saved when possible. Keep the same shortcut and
   Launch Options for later sessions.

An existing installation takes priority over assets/. Dropping in an ISO does
not replace it. If there is more than one Xbox image in assets/, choose explicitly
using the commands below. Both supported whole-disc and XISO layouts work;
renaming an unsupported image does not make it compatible.

## Select Game: Four Setup Choices
Temporarily replace Launch Options with ONE command below, press Play and wait
for completion. Restore the normal launch command from step 5 and press Play again.
Paths are relative to the package folder unless an absolute path is supplied.
Always put paths containing spaces in double quotes.

Use ISO directly:
  -B "tools/import_game.py" use-iso --iso "assets/game.iso" --cancel ".cancel-use-iso" --interactive

The ISO stays required for play and future preparation. If it moves, repeat this
command with its new location. Your source ISO is never modified.

Import once:
  -B "tools/import_game.py" import --iso "assets/game.iso" --cancel ".cancel-import" --interactive

Copies the original game files into the installation. You may remove the ISO
after successful setup. Existing saves, settings and compatible add-ons remain.

Import an extracted game folder:
  -B "tools/import_game.py" import-folder --folder "path/to/extracted game" --cancel ".cancel-import-folder" --interactive

Replace the example path with the folder containing Default.xbe. You can
play and update without the source folder or ISO after a successful import.

Use Existing Install:
  -B "tools/import_game.py" use-installation --installation "../Previous Burner Edition" --interactive

Select the old package folder or its GameData folder. Its files, saves and
add-ons stay there and are reused without copying. Keep that folder available.
The selected installation is shared by subsequent play, language, texture and
voice operations. Do not manually add --data unless intentionally overriding
that selection for one command.

## Skip intro videos

This option defaults to **Off**. Turn it **On** to skip the opening videos
and Press Start on the next launch. You go straight to profile selection.
Mission videos still play.

- In RecompLauncher, use **Settings > Startup > Skip intro videos**.
- In Burner Edition Setup through Proton, use **Manage > Settings > Skip intro videos**.
- In a terminal, run `./burner.sh startup on` or `./burner.sh startup off`.
  Run `./burner.sh startup` to see the saved choice.

For the standalone Steam shortcut, temporarily set Launch Options to

    -B "tools/import_game.py" startup --skip-startup on --interactive

Press Play, acknowledge the message, then restore the normal launch command.
Use `off` instead of `on` to restore the original startup. The standalone
launcher stores this choice in `GameData/.skip-startup` even if you select
another installation. RecompLauncher keeps its own choice.

## Optional Diagnostic Logging
Logging is off by default. Before reproducing a problem, temporarily set the
same Steam shortcut's Launch Options to:
  -B "tools/import_game.py" diagnostics --logging on --interactive

Press Play and acknowledge the message, then restore the normal launch command.
Use off instead of on to disable it. Files stay in this launcher's GameData/logs,
including when another installation is selected. Share relevant logs manually;
nothing is uploaded. They may include local paths, device names and settings.
Online connection attempts include bounded DNS, NAT registration/timeout,
direct/relay routing and socket-error diagnostics in the same game log. Network
summaries omit identities, addresses, keys, tickets and packet payloads. Other runtime
warnings may contain network addresses.
The terminal alternative is ./burner.sh diagnostics on (or off).
Game logs are capped at 64 MiB; setup/terminal Proton logs at 8 MiB each, retaining
30 files per category. Turn logging off afterward; logging can affect timing.
It does not enable heavy GPU captures, input/audio recordings or memory dumps.

### Steam Deck freezes and loading screens

Turn on diagnostic logging before launching, using the steps above. In
RecompLauncher, use Startup > Diagnostic logging. If the game freezes, wait at
least 35 seconds before pressing Stop in Steam. If startup never reaches the
first frame sample, wait a little over two minutes. Stopping the entire
shortcut also stops the launcher that writes the report.

Check `GameData/logs` beside `burner.sh` or `recompdata/GameData/logs` for
RecompLauncher. Save the newest `hang-*.log` and the `game-*.log` named in it.
The report can appear while the game is still open. It records missing frame
samples or a loading screen that keeps animating without opening the map's
entity file. A slow load can trigger a report too. If progress returns, the
launcher records recovery. It never terminates the game. Each hang report is
limited to 64 KiB. Review files before sharing them.
Steam/Proton failures before the Python worker starts cannot be logged by it.
The advanced wrapper additionally records output from its Proton worker launch.
A read-only/full disk can prevent logging. Existing logs remain after disabling.

## Verify Or Repair
To verify the selected installation without starting the game:
  -B "tools/import_game.py" verify --interactive

For a missing or moved direct-mode ISO, choose its new location with use-iso.
For a damaged extracted installation, repeat import with the supported ISO.
A broken installation is not silently replaced by a different image in assets/.

## Roll Call DLC

**Early preview.** Some mission events and objectives are incomplete.
You may encounter progression, visual or audio bugs. Checkpoints last only
until you leave the map. Your campaign saves are separate. To report a bug,
include the prototype date, map number and what happened.

Import the May 19 or October 14, 2004 Roll Call prototypes from your own
PS2 images. This preview includes first-person combat, rescues, firefighting
crews, scripted objectives, mission audio and five October intros. Each
edition uses its own HUD artwork, held weapons and death animations.
Firearms use the original shooting and reload animations. Characters react
to hits and wall impacts depend on the material. Keep aiming at timed
switches until the progress bar fills.

Press **G** or controller **Back** to toggle thermal vision. The firefighter
unlocks it in May and the medic unlocks it in October 2-01. October 0-99,
3-01 and 4-01 have it from the start. May ends with a camera and music cue.
Hold the left mouse button or press Enter or A to skip an October intro.
October 2-01 stays playable after the fourth truck wave. The original
mission has no victory screen. Use the pause menu to return to the title.

Enemies can drop weapons when defeated. Unlit bottles break without
starting a fire. A single pistol disappears, while an Avenger drops
both guns. Dropped weapons are scenery and cannot be picked up.
The PC port simulates falling bodies using the imported skeletons. Some
behaviours, effects and sound cues are approximate or missing. Arena maps
are offline only.

**Reimport May to fix the door light and scorch marks near the fires.**
If you imported October before the hit detection and visor update (layout
14), reimport it too.
No original game content is included.

Put either or both PS2 prototype ISOs in `assets/`, one .iso per edition
with any filename. They can sit beside the Xbox disc. Only the Xbox game
participates in automatic setup. After Xbox setup, close the game. Open
**Manage > DLC / Prototypes** in **Burner Edition Setup** through Proton.
Choose **Install May from assets** or **Install October from assets**.
**Browse** lets you choose an ISO elsewhere or pick between duplicates.

For the standalone Steam shortcut, temporarily use one of these Launch
Options to install your chosen edition from `assets/`.

    -B "tools/import_game.py" roll-call --edition may --interactive
    -B "tools/import_game.py" roll-call --edition october --interactive

To select a file explicitly, use the corresponding command with its path.

    -B "tools/import_game.py" roll-call --edition may --iso "Z:/path/to/Roll Call May.iso" --interactive
    -B "tools/import_game.py" roll-call --edition october --iso "Z:/path/to/Roll Call October.iso" --interactive

Press Play and wait for confirmation. To install both editions, run each
import separately. Restore the normal play command, launch the game and
choose **Roll Call DLC** on the main menu. Converted maps stay in the
selected installation under `GameData/xbe-runtime/roll-call`, separate
from saves. Keep source images outside that converted map folder.
You only need the prototype ISOs for installation or reimport.

Choose a build, click **Start**, then click a level. Right-click or press
Esc to go back one screen. October's arrows filter the list. Its original
title music pauses when a map opens. May has no music in its menu bank.

Open **Options** on either title screen with the mouse, O or controller X.
You can also open **Options** while paused. **Graphics** shares the main
game's display, frame rate, lighting, fog, camera and reticle settings.
**Audio**, **Controls**, **Gameplay** and **Keyboard bindings** apply to
both prototypes. Choose **Save and Back** to keep changes or **Cancel**
to undo them. **Defaults** resets just the open page. In May, the opening
radio and siren share the Speech slider.

By default, move with WASD and look with the mouse or arrow keys. Left-click
to fire, hold right-click to aim and hold Shift to block. C or Ctrl toggles
crouch. R reloads, E interacts, Tab swaps weapons and Space turns around.
Use the wheel to try the available equipment. October's 0-99 has weapon
racks. F restarts the checkpoint and N cycles starts. Press Esc to pause
even during an intro. Click **Return to Game** or press Esc again to resume.
**Exit to Main Menu** ends this run and opens the current prototype's title
screen. Select Start there to choose another map.
In October, hold the left mouse button or RT to prime a timed grenade.
Release to throw. Holding for 2.5 seconds leaves half a second on the fuse.

During an October intro, hold the left mouse button or press Enter or A
to skip. Aim at someone in reach and use E or A when Carry or Escort
appears. Press the same button to set someone down. You may need to
defeat a hostage taker or clear debris first. A rescue alone does not end
a mission. In May, shoot the debris blocking the stairs and use the shutter
switch before entering the forecourt. Stay clear of flames while firefighters
work. In October 2-01, bring both smoke-room civilians to the same landing,
then descend the back stairs to the truck ambush. After four waves, pause
and choose **Exit to Main Menu**. This map has no mission-complete command.

On a controller, use the sticks to move and look. Click the left stick to
crouch, hold the right stick to aim, RT to fire and LT to block. X reloads,
Y swaps weapons and A interacts or restarts after death. Start or B pauses.
Use the D-pad and A to select a pause action, or press B to resume.
May's opening script takes several seconds to release movement. Checkpoints
last only for the current map session.

## Optional Hd Game Textures
Set up your Xbox game first and close the game. Running Burner Edition Setup
through Proton offers the same MANAGE > Add-ons > DOWNLOAD HD TEXTURE PACK button
as Windows. It downloads and installs the compatible pack from the project's
official GitHub releases. Then enable Graphics > HD game textures > Apply.

For offline installation, use INSTALL HD TEXTURE PACK in Setup and select a
previously downloaded compatible ZIP without extracting it. The existing Steam
command also accepts a local ZIP; temporarily use, for example:
  -B "tools/import_game.py" textures --pack "HD-Game-Textures.zip" --cancel ".cancel-textures" --interactive

Restore the normal launch command after success, then enable Graphics > HD game
textures > Apply. The separate 0.09 HD pack adds 565 mappings, for 1,803 total.
Download or install the pack to receive those additions; updating the game alone keeps
your existing pack. The 0.06 pack remains compatible. HD HUD artwork stays in
the main package. Expanded texture coverage still needs in-game visual testing.

## Custom game translations

Close the game. In **Manage > Settings**, choose **Open Translations Folder**
or open `GameData/xbe-runtime/translations` in your selected installation.
RecompLauncher keeps this under the game's `recompdata` directory.
Copy a trusted language folder such as `pt-br` there. It can contain
`manifest.txt` with all 27 matching `.ent` files, or a text-only `text.json`.
Keep `es-zarf` and `es-voices` intact.

Choose **Rescan**, select **Português (Brasil)** and press **Play**. You can
also run `./burner.sh language pt-br` or select the pack in **Options > Language**,
apply and restart. Use the exact filename case. Voices stay in English.
PC menus automatically reuse matching translations from `99-01.ent`.

To add or override PC menu translations, place an optional UTF-8 `pc.json`
beside `manifest.txt` or `text.json`. Map each exact English label to its
translation, for example `{"PROFILE NAME":"NOME DO PERFIL"}`. Find the
English keys in `scripts/spanish_pc.json` in the source repository.

Updates preserve packs on this machine. See the
[translation format and installation instructions](README.md#custom-game-translations).

## Language And Optional Spanish Voices
Bundled Spanish text is included; no translation download is needed. Set language
in the game and restart, or temporarily run this command before playing:
  -B "tools/import_game.py" language --language 4 --interactive

Language values: 0 English, 1 French, 2 Italian, 3 German, 4 Spanish. Changing
language preserves other settings. Restore the normal launch command afterward.

Optional Spanish voices come from YOUR European multilingual PS2 ISO,
SLES-53991 (En/Fr/De/Es/It). Set up the Xbox game first. Extract the PS2 ISO from
its ZIP if necessary, then temporarily use:
  -B "tools/import_game.py" voices --iso "ps2-europe.iso" --cancel ".cancel-voices" --interactive

The bundled converters prepare dialogue and matched movie audio locally. Wait
for completion, select Spanish and restore the normal launch command. You may
remove the PS2 ISO after successful voice import. Original Xbox files, other
languages and saves stay intact. No original recordings are included here.

## Single-Player And Co-Op
Connect one or two controllers and choose **Co-op** on the main menu.
Player 1 uses the upper view and Player 2 uses the lower view.

1. Check **Input device** under each character. With one controller, Player 1
   starts on keyboard and mouse and Player 2 on Controller 1. With two controllers,
   each player starts on the matching controller.
2. Click the device name or arrows, or scroll over the row. **F1** changes Player 1's
   device and **F2** changes Player 2's. Press **X** on an assigned controller
   to change its player's device. Choosing the other player's device swaps
   assignments. Any change clears both Ready selections.
3. Choose a character with the arrow keys, D-pad or left stick. Each player
   presses **Enter** or **A** to ready up. Player 1 presses **Enter** or **A**
   again to continue. You can also click **Ready** for each player, then **Continue**.

To give Player 1 the only controller, press **F1** once. Player 2 takes
the keyboard and mouse, using the same keyboard bindings.

Controller assignments stay fixed until you return to character select.
Both players pause together and edit their own Controls and FOV.
Controller users double-tap D-pad Down to heal themselves, or hold it while
facing a nearby injured/downed partner to heal or revive them. Keyboard/mouse
uses Use health pack for self-healing and the separate Heal Partner binding
(default U unless already assigned). Treatment spends the giver's pack.
Options > Gameplay > Stored health packs applies to both players and single-player.
On is the default: capacity is Rookie 3, Veteran 2, Elite/Terror 1, with one pack
per player at a fresh mission start. Off restores direct medic healing and
disables stored packs, partner healing and reviving. Co-op death ends the
mission with packs Off; On keeps the ten-second revival window.
FMV Fill defaults to proportional fitting with verified source margins removed;
true 4:3 footage retains side bars. Fill stretch removes verified black borders
and stretches the complete picture to the screen without cropping. See README.md
for all movie settings.
Live Proton co-op acceptance for this build remains pending.

## Updates And Saves
From 0.09 onward, close the game and stop the Steam setup/play shortcut. Open
a terminal IN the extracted package folder, then run:
  ./burner.sh check-updates
  ./burner.sh update

Updates require native Python 3.10 or newer (separate from bundled Windows
Python). No Proton environment or new Steam shortcut is needed for these two
commands. The updater downloads the official Linux package, verifies it, keeps
a rollback copy and replaces only managed package files, preserving executable
permissions. When it prints success, press Play using your SAME Steam shortcut.
Play refreshes the selected installation's managed runtime and bundled content.
Saves, settings, installed add-ons, ISO, installation.json and prefixes stay put.

If interrupted, run ./burner.sh recover-update before playing again. Keep the
.launcher-update folder until recovery finishes. Do not update while the game
or Steam setup worker is open. Linux updates that change the bundled Windows
Python require a manual complete-package update, to keep Steam recovery safe.
Older launchers need this complete package installed once to gain the updater.

For an in-place update, close the game and extract the COMPLETE new package
over the existing package, replacing package files. Keep GameData/, assets/,
installation.json if present, and any externally selected installation folder.
Do not delete an ISO used directly. Keep the same Steam shortcut.

If using a new package folder instead, choose Use Existing Install and point to
the old folder. There is no need to duplicate its GameData. Play refreshes the
managed runtime and bundled content without replacing saves or settings.

Default locations (inside the selected installation):
  Saves: GameData/xbe-runtime/hdd
  Settings: GameData/xbe-runtime/settings.toml
  Prepared/original content: GameData/installed/game_files
If GameData itself was selected, these paths start directly at that folder.

Never delete GameData to troubleshoot Proton. Steam manages the prefix for its
shortcut. The optional terminal wrapper uses a separate .proton folder. Keep
managed files/folders as real files rather than symlinks; ordinary host path
mapping used by Proton is supported.
Keep the same Steam shortcut when updating; if the package moves, edit its Target
and Start In together. Recreating the shortcut can select a different prefix.
The terminal wrapper resolves a symlink to burner.sh back to its real package.
Do not replace package files while its embedded Python or the game is running.

## If Setup Or Play Fails
Steam/Flatpak must have access to the package, the selected installation and any
ISO used directly. Our package does not install Proton, Wine or graphics drivers.
The recommended route uses the bundled worker; the Windows .NET Setup window is
not needed under Proton.

Setup errors appear in a dialog and, when writable, `last-setup-error.txt`
beside tools and runtime. For a game crash, check `GameData/last-error.txt`
in the selected installation, normally inside the extracted package.
RecompLauncher normally uses `recompdata/GameData/last-error.txt`.
This report can appear even with logging off. If the launcher also stops,
it may have no chance to write one. Check the modification time, since a
successful launch can leave an older report in place.

### Graphics initialization failed

If the exit code is `0x55434701` and the report says `DXGI factory failed`,
Proton could not start the graphics backend. Update SteamOS on Steam Deck or
your GPU's Vulkan driver on desktop Linux. Restart and try the same shortcut.
Keep your existing saves and installation.

If the problem continues, enable the Proton log described below. Look for
`Found device`, `Skipping:` and `No adapters found`. For example, a driver
may advertise Vulkan 1.3 yet lack `VK_KHR_maintenance5`, which some DXVK
builds require. If only `llvmpipe` appears, Proton is seeing a software
renderer. Check that your GPU and its Vulkan driver are available to Steam.
The launcher preserves your Proton graphics settings and supplies no drivers.

Include the exit code, runtime hash, version, Linux distribution, GPU/driver,
Proton version and failing step. Remove personal paths and account or
network details before sharing error lines.

If no dialog appears, or video is black while audio/FPS remain, enable a Proton
log temporarily:
  PROTON_LOG=1 %command% -B "tools/import_game.py" launch --interactive

Close the game after reproducing the issue and look for the newest steam-*.log
in your home folder, or PROTON_LOG_DIR if you set one. For setup errors, put
PROTON_LOG=1 %command% before that setup command's -B arguments instead.
Restore the normal command afterward. Logging is optional troubleshooting,
not a required setting or rendering fix. Explicit environment options are kept.

## Optional Advanced Terminal Wrapper
The wrapper invokes Proton directly; it does not configure the Steam Linux
Runtime container. Prefer the Steam route above if host libraries cause errors.
From the extracted package folder:

  bash burner.sh play
  bash burner.sh use-iso "/path/to/game.iso"
  bash burner.sh import "/path/to/game.iso"
  bash burner.sh use-installation "/path/to/previous package or GameData"
  bash burner.sh verify
  bash burner.sh auto-setup
  bash burner.sh textures "/path/to/HD-Game-Textures.zip"
  bash burner.sh voices "/path/to/European PS2.iso"
  bash burner.sh roll-call may
  bash burner.sh roll-call october
  bash burner.sh roll-call may "/path/to/Roll Call May.iso"
  bash burner.sh roll-call october "/path/to/Roll Call October.iso"
  bash burner.sh language spanish
  bash burner.sh startup on
  bash burner.sh status
  bash burner.sh --help

Play has the same first-run assets/ discovery as Steam. Status does not start
the game: exit 0 means ready, 2 means not ready. Language names are english,
french, italian, german and spanish. With no language argument it shows the
current selection.

Choose a Proton version explicitly if needed:
  BURNER_PROTON="/path/to/Chosen Proton/proton" bash burner.sh play
For a nonstandard Steam folder, also set BURNER_STEAM="/path/to/Steam".
The wrapper uses Experimental if installed; otherwise it accepts a sole Proton
in the main Steam library. With several choices, set BURNER_PROTON explicitly.
Explicit Proton and driver environment options are preserved.

## Verification Limits
Automated tests cover command routing, file/path quoting, installed-Proton
selection, preserved environment/state and failure handling. They do not prove
Linux video, audio, frame pacing, FMVs, controllers or Steam Deck compatibility.
Earlier user feedback confirmed a working Linux setup/gameplay session; it does
not replace testing this build. The shader seed is portable shader data, not a
Linux GPU driver cache.

Release details and credits: README.md and licenses/
Proton: https://github.com/ValveSoftware/Proton#runtime-config-options
Steam Linux Runtime: https://github.com/ValveSoftware/steam-runtime
Direct3D 12 translation: https://github.com/HansKristian-Work/vkd3d-proton
# Import extracted Xbox game files

In the setup launcher, choose **Select Game > Import Game Folder**, then select
the original extracted folder containing `Default.xbe`. Setup verifies and copies
the files. After successful import, the ISO and source folder are no longer needed.
Existing saves, settings and online profiles are preserved.

For the direct Proton wrapper, use:

```sh
./burner.sh import-folder "/path/to/extracted Xbox game"
```

