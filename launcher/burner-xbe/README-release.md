# Urban Chaos: Riot Response - Burner Edition 0.5.7

HD HUD is still a work in progress and has known prompt/display issues.
Turn HD UI Off to use the original HUD, which works normally.

## Pc Port
Windows x64 PC port using XboxXBERecomp by TGP482, with native Direct3D12 rendering,
PC controls and menus. Original gameplay is statically recompiled from Xbox code.
XboxXBERecomp: https://github.com/TGP482/XboxXBERecomp

## This Update

Version 0.5.7 updates the launcher and save handling. It keeps the existing
game runtime and HD artwork. Standalone updates check GitHub and GitLab.
For native Linux, choose the **Linux x64 AppImage**. If you played through
Proton, follow [Moving from Proton](README-linux.md#moving-from-proton) to
import your installation. The standalone updater keeps your current platform.

## Included in 0.5.3

Local split-screen co-op now supports two controllers. With one controller,
either player can use it. Open **Co-op** and change **Input device** under
either character. Press **F1** for Player 1 or **F2** for Player 2.

At very low frame rates, the game may miss short trigger taps. Hold the
trigger a little longer if that happens.

## Included in 0.5.2

- Install [custom translations](#custom-game-translations) in their own folders.
  Choose **Manage > Settings > Open Translations Folder**, copy in your pack,
  choose **Rescan**, select the language and press **Play**.
- RecompLauncher users can select a pack in **Options > Language** and restart.
  A Brazilian Portuguese pack appears as **Português (Brasil)** when installed.
  This package does not include a full Portuguese translation.

## Included in 0.5.1

- Startup is faster with HD menus enabled. The game prepares artwork and
  shaders in parallel and avoids building duplicate graphics pipelines.
- The renderer reuses identical shader constants to reduce work on repeated
  draws. Your graphics settings and installed texture packs stay in place.

## Included in 0.5

- **[Roll Call DLC](#roll-call-dlc) is an optional early preview.** Some
  missions are incomplete and bugs remain. Import either prototype from
  your own PS2 disc image in **Manage > DLC / Prototypes**.
- Fixed a loading slowdown that could make missions appear stuck when
  the frame rate was capped.
- Removed the level heading and horizontal menu lines from the six
  emergency briefing videos, including **Emergency: Downtown**.
- **Manage > Settings > Skip intro videos** takes you straight to profile
  selection. Mission videos still play. The setting defaults to Off.

## Included since 0.4.2

- **Graphics > Camera and HUD > Iron sights** is off by default. On supported
  models, the reticle disappears while aiming and returns when you stop.
  Scopes, shotguns, the rocket launcher and dual SMGs keep their original view.
  RecompLauncher also exposes the same setting under Graphics.
- Main menu > Cheats now accepts clicks anywhere on a row. Use Up or Down
  to select a cheat and Enter, Space, Left or Right to toggle it. Cheats
  only affect single-player gameplay. Enabling **All levels and emergencies**
  now unlocks the corresponding missions.
- Local co-op character select now offers 42 choices. Setup builds the extra
  character resources from your own verified game files.
- Character previews share archive data and use less CPU time to draw.
- Small textures share GPU memory to reduce creation stalls during bursts
  such as the Westside Canals opening explosion. Effect quality is unchanged.
- The game prepares common graphics pipelines at startup to reduce stutter
  when entering Westside Canals and during the opening blast. The first
  launch can take a little longer.

## Included since 0.4.1

- Fixes the Steam Deck launcher error caused by linked host paths while keeping
  links inside managed account storage blocked. Actual Deck gameplay remains unverified.

- Select Game > Import Game Folder accepts extracted original Xbox game files.
  Select the folder containing `Default.xbe`. Setup verifies and copies the
  supported disc files; afterward neither the source folder nor ISO is required.
  Existing saves, settings and online accounts remain in place. Modified or
  incomplete game files are rejected without replacing the current installation.

- Generated multiplayer level pictures, online status icons and multiplayer HUD
  artwork are included in the normal Windows and Linux/Proton updates. No separate
  HD pack is needed. The matching runtime also includes the updated menu prompts.
  Your HD HUD and menus setting is preserved; Off continues to use the originals.
  The optional HD game-world texture pack is unchanged.

## Previously Included

- RecompLauncher setup, launch, graphics settings and save-backup paths are now
  included in both packages. Under RecompLauncher, saves/settings live in
  `recompdata/GameData/xbe-runtime`; its updater manages releases. Existing
  standalone installations keep their original paths. No automatic save migration
  is performed between these separate installations.
- First-person body view follows the selected co-op character.
- Graphics > First-person body turns the view on or off for both players.
  It defaults to On, saves your choice, and applies without restarting.
- Objectives can be closed with the same button used to open them.
- Unlimited ammo covers guns and throwables.

The previous entity-capacity and muzzle-flash crash fixes remain included.
Co-op character/action coverage and live Proton gameplay still need testing.

The No HUD scope fix, dead-enemy blood pools with ledge clipping, TV electrocution
audio correction and updated launcher cover remain included. Knocked-out enemies
do not receive blood pools. Missions start normally.
See the release page for the complete change list:
https://gitlab.com/linkssy4/urban-chaos-riot-response-burner-edition/-/releases

Co-op is experimental. Full-campaign progression, all character/action combinations,
helicopter sections and Proton co-op still need gameplay testing. The reported
co-op aiming offset was corrected and confirmed in the user's test.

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

1. Put either or both prototype ISOs in the launcher's `assets` folder.
   They can sit beside your Xbox ISO. Use one .iso per edition with any
   filename. Only the Xbox game participates in automatic setup.
2. With the Xbox game installed and closed, open **Burner Edition Setup**
   and go to **Manage > DLC / Prototypes**. Choose **Install May from assets**
   or **Install October from assets**. Use **Browse** to pick a file elsewhere
   or choose between duplicates. The importer verifies the selected disc.
3. Wait for confirmation. You can import either edition or both, one at a
   time. To stop an import, choose **Cancel** and wait for setup to finish.
4. Choose **Back > Play**, then **Roll Call DLC** on the main menu.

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

The launcher stores maps in the selected installation under
`GameData/xbe-runtime/roll-call/may` or `GameData/xbe-runtime/roll-call/october`,
separate from your saves. Keep the ISOs outside those converted map folders.
The prototype ISOs are only needed for installation or reimport. For Linux, see
[Roll Call DLC in the Proton guide](README-linux.md#roll-call-dlc).

## Updating

**RecompLauncher users** should update from the existing library entry. Play
starts the game directly. The standalone update checker stays off while
RecompLauncher manages the installation.

**Standalone Windows users** can open **Manage → Updates → Check for updates**.
The 0.5.5 launcher checks GitHub and the original 0.5.6 launcher checks GitLab.
Starting with 0.5.7, the launcher checks both hosts. It verifies the file size
and SHA-256 before installing. If both hosts offer the same version with
different checksums, the update stops.

If your old launcher cannot reach its host, download the full Windows ZIP
from the other official release page. Close Setup and the game, back up your
saves, and extract the ZIP into a new folder. In **Burner Edition Setup.exe**,
choose **Manage → Game files → Select game / Repair → Use existing install**.
Select your old package folder or GameData. Keep the old folder until you
have checked your profile and saves.

RecompLauncher-managed installations
use RecompLauncher's updater. The next launch synchronizes the bundled HD artwork
into your selected game installation while keeping saves, settings and add-ons.

## Updating from v0.21

The v0.21 standalone updater cannot accept the new RecompLauncher integration
files. This first upgrade requires a manual download of the current normal package.
Close the game, extract the complete package to a new folder, then open Setup >
SELECT GAME > USE EXISTING INSTALL and select the previous package or its
GameData folder. Saves, settings and add-ons stay in that selected folder.
Keep the old folder available; do not delete it after linking the new launcher.
Keep any ISO used directly in its original location as well.

The same package supports standalone use and RecompLauncher. No separate
RecompLauncher download is needed. Managed installations use RecompLauncher's
own update flow and data folder; they do not automatically adopt standalone saves.

## Install
Linux package users: follow README-linux.md and its recommended Steam setup.
The steps below apply to the Windows package.
1. Extract the entire ZIP to a writable folder (not Program Files or inside ZIP).
2. For automatic first-time setup, put ONE supported Xbox ISO/XISO in assets/
   and open Burner Edition Setup.exe. It verifies the disc and prepares required
   files without copying the complete game. Keep that ISO for play and updates.
   An existing installation takes priority; dropping in an ISO does not replace it.
3. Alternatively, open Setup > SELECT GAME and choose one of these options:
   USE ISO DIRECTLY: select the image and keep it in place for future launches.
   INSTALL FROM ISO: copy and prepare the game locally; play and updates need no
   ISO after success. This also converts an existing direct-ISO installation.
   IMPORT GAME FOLDER: copy verified files from an already extracted Xbox disc.
   USE EXISTING INSTALL: select a previous package or its GameData folder. Files,
   saves and add-ons stay there and are reused without being copied.
4. When ready, choose PLAY. Play Burner Edition.exe starts the same selected
   installation without opening Setup. Both single-player and co-op are included.

Both supported whole-disc ISO and XISO layouts are accepted. With multiple Xbox images
in assets/, use SELECT GAME to choose one. If an ISO used directly moves, select
its new location with USE ISO DIRECTLY. Setup never changes the source image.
Keep the EXEs, tools, runtime, assets and cover.png together. The default local
data folder is GameData; an external installation stays at its selected location.
No original disc payloads, Xbox executable, ISO, videos, saves or diagnostic logs
are included. Original textures, fonts, levels and audio come from your disc.

In Burner Edition Setup, open **Manage > Settings > Skip intro videos**.
In RecompLauncher, use
**Settings > Startup > Skip intro videos**. Both default to **Off**.
On your next launch, the game skips the opening videos and Press Start
and goes straight to profile selection. Mission videos still play.
The standalone launcher remembers your choice in `GameData/.skip-startup`
even if you select another installation. RecompLauncher keeps its own choice.

Close the game before setup or verification. If setup fails, read
the displayed message and last-setup-error.txt beside the launcher when present.
Spanish translation data is included in the main download. The first Play
after import prepares it from your game automatically; no separate Spanish
download is needed.
Only translation data is bundled, not complete translated game archives.
Single-player and Co-op use this same launcher and main menu. No separate co-op
executable or private launch flag is needed. First Play may take longer while
preparing character and animation resources locally from your selected game.
Approved restored HD UI PNGs are bundled in runtime/hd-ui. They replace only
matching original UI textures when HD UI is enabled; other UI art is prepared
locally from your game. Missing or invalid restored images keep the source art.
Keep the entire runtime folder, including hd-ui, with the launcher. The launcher
verifies the bundled files and asks you to re-extract the ZIP if it is damaged.
The bundled shader seed is installed automatically on Play, including when
updating an existing GameData folder. It prepares known shaders before gameplay
and keeps your learned shader cache. It contains no GPU-specific driver cache.
On a different Windows shader compiler, first startup may take longer while
the seed is compiled locally. Previously unseen shaders and other first-use
work can still cause pauses; the seed does not cover every scene in the game.

## Settings And Saves

Controls has separate Guns wheel and Melee / throwables wheel bindings for each
player. Fresh keyboard defaults are Tab for Guns and G for Melee / throwables.
On an existing profile, a missing assignment receives its default only when
that key is unused; saved bindings and explicitly unbound choices are preserved.
Controller wheel bindings start unbound: assign a holdable button in Controls.
Hold the chosen wheel control, point with the mouse or physical right stick,
then release to equip. Return to the centre before release to cancel. Holding
both wheel controls cancels selection until both are released. Empty weapons
remain visible but cannot be selected. Taser and chainsaw use Melee / throwables;
the grenade launcher uses Guns. Each co-op player has an independent wheel.
Single-player wheel blur and 20% simulation last only while a wheel is open;
co-op stays at normal speed. The wheel remains available with No HUD enabled.

Controls has separate Next Firearm and Previous Firearm keyboard/mouse bindings.
Next keeps your existing Firearms assignment. Previous defaults to Wheel Down
unless that input is already assigned in your saved profile; both are editable.
Movement inertia defaults to On for the original movement build-up. Turn it Off
in Controls for immediate directional input at the same speed. Each co-op player
has a separate saved choice; crouch, Walk and physical movement limits still apply.
Character collision with ragdoll bodies is restored. Ragdoll amount controls
body retention independently: Default, More or Forever.
Settings: GameData\xbe-runtime\settings.toml
Saves: GameData\xbe-runtime\hdd
Prepared game assets: GameData\installed\game_files
Shader cache: GameData\xbe-runtime\shader-cache
These paths are relative to the selected installation, which defaults to this
package. If GameData itself was selected, start directly at that folder.
Close the game and choose MANAGE > Updates > CHECK FOR UPDATES in Setup.
If a newer official Windows release is available, confirm its installation.
The launcher downloads and checks it, keeps a rollback copy, closes briefly and
reopens. Press PLAY to refresh the selected installation's managed runtime.
Saves, settings, installed add-ons, your source ISO and installation.json stay
in place. Update checks are manual; being offline does not prevent normal play.
If interrupted, reopen Setup to recover. Keep .launcher-update until recovery
finishes; it contains the rollback copy. Free disk space is needed for staging.
Older launchers need this complete package installed once to gain this feature.

For a manual update, close the game and Setup, then extract the COMPLETE new
package over the old one, replacing package files. Keep GameData, assets,
installation.json if present, and any externally selected installation folder.
Keep the ISO if using it directly. For a separate new package folder, choose
MANAGE > Game files > SELECT GAME / REPAIR > USE EXISTING INSTALL and select the
previous package or GameData. There is no need to copy or duplicate GameData.
Keep a backup of your saves before removing an old installation.
On the first ISO import, matching saves, settings and cache from the older
%LOCALAPPDATA%\UrbanChaosBurnerEdition installation are copied automatically.
The old installation is left untouched. Existing portable saves take priority.
Play uses the selected portable installation, never the older AppData installation.
Saves from the earlier pre-XBE port stay separate and are not migrated.
MANAGE > Game files > SAVES opens the selected installation's save folder.
Choose the original game language in Options > Language, then restart the game.
The supported disc supplies English, French, Italian and German. Spanish is not
present in this disc's text/voice banks, regardless of some ISO filenames.
The bundled community translation adds Spanish game text, PC settings and
control descriptions. Select Spanish in Setup > MANAGE > Settings > Language or in
Options > Language (see below).

## Custom game translations

1. Finish game setup and close the game. In **Manage > Settings**, choose
   **Open Translations Folder**. This opens `GameData/xbe-runtime/translations`
   for the selected installation. In RecompLauncher, use the game's
   `recompdata/GameData/xbe-runtime/translations` directory.
2. Copy the whole language folder from a trusted translator. For example,
   `pt-br/manifest.txt` and its 27 `.ent` files go together. You can also use
   a text-only pack with `pt-br/text.json`. Keep each language in its own
   folder. Leave `es-zarf`, `es-voices` and the release's `runtime/spanish` intact.
3. Choose **Rescan**, select **Português (Brasil)** or the folder name and
   press **Play**. In RecompLauncher, start the game, open **Options > Language**,
   choose the language, apply and restart. Use the same menu to switch back.

Custom packs replace the English game text. Voices stay in English. PC menus
automatically reuse matching translations from `99-01.ent`. The first launch
builds any text-only packs from the installed game.
Updates keep local packs in GameData. Copy them separately when moving computers.
If a pack is missing or damaged, check the message after **Rescan**. You can
move its folder out of `translations` while the game is closed.

### For translators

Use a folder name of 2 to 32 ASCII characters, starting with a letter and
containing only letters, numbers, hyphens or underscores. Use one format per
folder. The launcher reads `manifest.txt` first if both formats are present.

- For a local archive pack, list the same 27 level filenames as in
  `es-zarf/manifest.txt`, once each. Use one line per file with the lowercase
  name, a space and that file's actual size in bytes. Save as plain UTF-8.
- For a shareable text-only pack, use the format-1 structure in
  `runtime/spanish/text.json` as a reference. Keep the original file names,
  order, `source_size` and `source_sha256`. Each entry in `changes` contains
  the original lookup offset and its translated string. Use an empty list
  for unchanged levels. Preserve control codes and use characters supported
  by the game's Latin-1 text bank. Save the JSON as UTF-8. You may omit
  `size` and `sha256` together. The launcher calculates the output hashes
  and stores the result in `.generated`. Edit your own `text.json` to update it.

To add or override PC menu translations in either format, place an optional
UTF-8 `pc.json` beside `manifest.txt` or `text.json`. Map each exact English
label to its translation, for example `{"PROFILE NAME":"NOME DO PERFIL"}`.
Find the English keys in `scripts/spanish_pc.json` in the source repository.

Share only text changes you have permission to distribute. Keep original
and rebuilt game archives local.

## Local Co-Op And Health Packs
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

Select a campaign level. Controller assignments stay fixed during the session.
Reconnect a disconnected controller or return to character select to change layouts.
Opening either pause menu pauses both players. Controls and world/weapon FOV
edits apply to the player who paused; other graphics settings are shared.
Shared objectives appear in both views. Personal combat and interaction prompts
follow their player. Authored in-game cutscenes use one fullscreen view.

Options > Gameplay > Stored health packs enables or disables the system for
single-player and both co-op players. It defaults to On. Capacity follows
mission difficulty: Rookie 3, Veteran 2, Elite/Terror 1. Each fresh level starts
each player with one pack. Off restores direct medic healing, hides the pack
display and disables pack use and partner healing/reviving. With packs Off,
a co-op death ends the mission. Toggling the option never refills spent packs.
Get more from a medic while their original supplies last, including at full
health when your pack inventory has room. Look at the medic within range.
Assign Use health pack in Controls (keyboard default H). Keyboard/mouse also
has a separate Heal Partner control, default U unless that key is already used.
Controller users double-tap D-pad Down to heal themselves, or hold it while
facing a nearby injured/downed partner to heal/revive them. The giver spends
their own pack. Living partners have no healing prompt; downed partners retain
the Revive Partner prompt. These gestures affect only the controller's player.
With packs On, a downed player has ten seconds to be revived; expiry or both
players falling fails the mission.
The downed view pulses red and blurs; shared audio stays clear for the partner.
Stored packs also work in single-player. Existing checkpoints without stored-pack
data restore zero packs; they do not grant another free pack on every reload.

## Movies
Graphics > FMV scaling offers three choices:

- Fill (default) removes verified black borders already in the movie, then fits
  the complete active picture without stretching. Some bars may remain.
- Original aspect ratio keeps the entire encoded frame, including its margins.
- Fill stretch removes verified black borders and stretches the complete active
  picture to the screen without cropping it.

Existing saved choices remain respected. Gameplay blur is a separate Graphics
option: turn it Off and Apply to remove aiming, firing, hit and downed-player
blur. It affects both co-op views immediately; shared audio remains clear.

## Notes
Switch 2 USB support is experimental: the native SDL USB driver and libusb DLL
are included, with Nintendo button prompts. Bluetooth is not implemented.
A data-capable USB cable and a Windows-compatible USB device driver are needed;
this package does not install or replace system drivers. Hardware testing is
still pending. Mouse users get clickable level and rewards browsers.

Requires Windows 10/11 x64 and a Direct3D12-capable GPU. The required Microsoft
Visual C++ runtime DLLs are included beside the game; no system installer runs.
Dynamic scenery lighting, character lighting, effects and retained ragdolls can
affect performance. Graphics > Dynamic lighting controls coverage:

| Preset | Lighting coverage |
| --- | --- |
| Off | World point lights disabled; gun, hands and flashlight remain lit. |
| Low | Reduced character lighting; scenery point lights disabled. |
| Medium | Reduced scenery light range and character lighting; flashlight and effects retained. |
| High | Full scenery and character lighting. |

Existing custom lighting combinations remain intact until a preset is chosen.
MSAA, internal render resolution and ragdoll retention remain separate settings.
Performance varies by scene, hardware and settings; no fixed FPS gain is promised.

## If the game closes unexpectedly

Check `GameData/last-error.txt` in the selected installation. Use **Setup >
Manage > Game Files > Game Folder** to locate it. RecompLauncher normally
uses `recompdata/GameData/last-error.txt`. The launcher can save this report
even with diagnostic logging off. If the launcher also stops, it may have
no chance to write one.

Check the file's modification time against the crash. A successful launch
can leave an older report in place. Include the version, exit code, runtime
hash, mission and relevant error lines. Remove personal paths and account
or network details before sharing.

## Optional Hd Game Textures
Set up your Xbox game first and close the game. In Burner Edition Setup, choose
MANAGE > Add-ons > DOWNLOAD HD TEXTURE PACK to download and install the compatible
pack from the project's official GitLab releases. Windows and Proton use the
same Setup button.
For offline installation, choose INSTALL HD TEXTURE PACK and select a previously
downloaded compatible ZIP (do not extract it).
Then start the game and enable Graphics > HD game textures > Apply.
The option is grayed out when the pack is not installed or is incomplete.
The pack stays in the selected installation's GameData and is separate from HD HUD and menus.
HD textures use more video memory. Original textures remain available with Off.
The separate 0.09 HD pack adds 565 texture mappings, for 1,803 total, on both
platforms. Download or install that pack to receive the new coverage; updating the game does
not automatically replace the optional pack. The older 0.06 pack still works.
The expanded coverage has offline checks but still needs in-game visual testing.
HD game texture artwork: xXthe.RockoXx; converted from the PS2 HD texture pack.

## Optional Spanish Voices
Spanish text and PC-menu translations remain included in the main build.
Set up your Xbox game first and close the game. In Burner Edition Setup choose
MANAGE > Add-ons > IMPORT SPANISH VOICES and select your European multilingual PS2
Urban Chaos ISO (SLES-53991). If it is in a ZIP or RAR, extract the ISO first.
Setup verifies the disc and converts its Spanish dialogue and cutscene audio
locally. Allow at least 8.4 GiB of free space for conversion. This can take a
while; keep Setup open until it finishes. You can cancel
without replacing your previous voice installation. Then choose Spanish and Play.
No PS2 audio files or downloadable voice pack are included. The conversion tools
are bundled; FFmpeg does not need to be installed separately. Original game
files, other languages, saves and settings are kept. Previously installed voices
remain usable. Without imported voices, Spanish text uses English audio.
Windows and Proton use the same import process (see README-linux.md).
The dub is from the European PS2 edition; ZARF's text translation is separate.
Two cutscene voice tracks are slightly accelerated without changing pitch to
fit the Xbox video timing. Clips that cannot be matched safely retain their
original recording. In-game audio and lip synchronization need testing.

## Known Issues
HD HUD still has prompt/display issues; the original HUD remains available.
Co-op is experimental, with incomplete campaign/character/turret gameplay coverage.
The user accepted the separate weapon wheels, ember-arrow pointer and removal
of faint wheel seams on Windows. Canals lighting and rendering-preparation
tests are recorded separately; they do not establish performance in every level.
The Angel Heights officer placement fix was confirmed in a high-FPS Windows rescue test; full-campaign and Proton testing remain separate.
The targeted stone-ledge mapping repair still needs confirmation at the reporter's exact wall.
Spanish text and imported voice synchronization need community review.
A Linux tester confirmed setup and gameplay in the earlier compatibility build;
that does not verify this release's new features or co-op under Proton.

## Credits
XboxXBERecomp runtime: TGP482. Urban Chaos adapters: Burner Edition project.
Additional dependency notices are in licenses/. This is an unofficial fan port.
Original game content belongs to its respective owners and must be supplied
locally by the user.

## Integrated Community Spanish Text
The ZARF beta translation and supplemental translations are included as text
data. On the first Play after import or upgrade, the launcher builds the
translated files locally from your selected game in
GameData/xbe-runtime/translations/es-zarf. English voices are retained unless
Spanish voices have been imported from your European PS2 ISO.
Choose Espanol (ZARF beta) in Options > Language, Apply, then restart. You can
also select Spanish in Burner Edition Setup > MANAGE > Settings > Language before PLAY.
The translation fills remaining English messages and includes Spanish PC menus
and control descriptions. Additional translations still need community review.

## Optional Diagnostic Logging
Open Setup > Manage > Support > Diagnostic Logging before reproducing a problem, then
use Open Logs. Off by default; applies to the next game session. Files stay in
this launcher's GameData/logs even if you selected another installation.
Nothing is uploaded. Logs include setup errors/progress, runtime/system/device
details, settings, existing runtime warnings/reports, FPS samples and exit code.
Online connection attempts also record bounded network counters, DNS results,
NAT registration timeouts and state, direct/relay routing counts, and socket error
codes. These online transport summaries omit account/console identities, addresses, keys,
tickets and packet payloads. They use this same toggle; no separate capture is needed.
Other logs may include local paths, network addresses and device names. Review before sharing.
Turn logging off afterward; it can affect timing. Runtime logs are capped at
64 MiB, setup logs at 8 MiB, with 30 files per category. Old logs are kept after
disabling. A full/read-only disk can prevent recording. No heavy GPU captures,
desktop typing or audio recordings are enabled.

### If the game freezes or keeps loading

Enable Diagnostic Logging before launching. In RecompLauncher, use Startup >
Diagnostic logging and look in `recompdata/GameData/logs`. For the standalone
launcher, use Open Logs under Manage > Support.

If the game stops responding, leave it open for at least 35 seconds. Allow a
little over two minutes if the game never starts drawing frames. The launcher
can write a local `hang-*.log` while the game is still running. It checks for
missing frame samples and a load that never opens the map's entity file,
even if the loading screen keeps animating. A very slow load can also trigger a
report. If progress returns, the report records that too. The monitor never
closes the game or changes its settings.

Keep the report and the `game-*.log` named inside it. Review the files before
sharing. Hang reports are limited to 64 KiB each. If the game exits with an
error, check `GameData/last-error.txt` in the selected installation as well.
