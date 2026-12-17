# Urban Chaos: Riot Response - Burner Edition 0.4.2

HD HUD is still a work in progress and has known prompt/display issues.
Turn HD UI Off to use the original HUD, which works normally.

## Pc Port
Windows x64 PC port using XboxXBERecomp by TGP482, with native Direct3D12 rendering,
PC controls and menus. Original gameplay is statically recompiled from Xbox code.
XboxXBERecomp: https://github.com/TGP482/XboxXBERecomp

## This Update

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
Manage > DLC / Prototypes remains visible, but import and play are not available.
Prototype integration is paused. No original or prototype game files are included.
See the release page for the complete change list:
https://github.com/linkssy2/UrbanChaosRiotResponseBurnerEdition/releases

Co-op is experimental. Full-campaign progression, all character/action combinations,
helicopter sections and Proton co-op still need gameplay testing. The reported
co-op aiming offset was corrected and confirmed in the user's test.

## Updating

From 0.4 or 0.4.1, update directly to 0.4.2. From 0.3, install the offered
0.3.1 compatibility update first, reopen the launcher and check again.
For a new installation, download the current package directly.

In the standalone launcher, use Manage > Check for updates. On Linux, the native
wrapper also supports `./burner.sh update`. RecompLauncher-managed installations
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

Both supported whole-disc ISO and XISO layouts are accepted. With multiple images
in assets/, use SELECT GAME to choose one. If an ISO used directly moves, select
its new location with USE ISO DIRECTLY. Setup never changes the source image.
Keep the EXEs, tools, runtime, assets and cover.png together. The default local
data folder is GameData; an external installation stays at its selected location.
No original disc payloads, Xbox executable, ISO, videos, saves or diagnostic logs
are included. Original textures, fonts, levels and audio come from your disc.

The ready home screen has matching PLAY and MANAGE buttons. MANAGE is grouped
into Settings, Game files, Add-ons, Updates and Support. Settings contains
Language and SKIP STARTUP. SKIP STARTUP defaults to OFF. Turn it ON to skip intro videos and
Press Start directly to profile selection on the next launch. Mission videos
are unchanged. The choice stays in this launcher's GameData/.skip-startup, even
when another installation is selected; saves and game settings stay untouched.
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

## Local Co-Op And Health Packs
Connect one controller, start normally, then choose Co-op on the main menu.
Player 1 uses keyboard/mouse and the upper view; Player 2 uses the controller and
the lower view. Select a character for each player, mark both Ready, then choose
a campaign level. This is local split-screen, not online multiplayer.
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
Normal gameplay writes no diagnostic logs or captures. A failed run can leave a
bounded last-error.txt beside the imported data to explain the failure.

## Optional Hd Game Textures
Set up your Xbox game first and close the game. In Burner Edition Setup, choose
MANAGE > Add-ons > DOWNLOAD HD TEXTURE PACK to download and install the compatible
pack from the project's official GitHub releases. Windows and Proton use the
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
