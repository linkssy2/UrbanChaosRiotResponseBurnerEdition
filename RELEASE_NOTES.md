# Urban Chaos: Riot Response – Burner Edition 0.5

**Roll Call DLC is an optional early preview.** Some mission events and
objectives are incomplete. You may encounter progression bugs, visual glitches
or missing audio. You can play the main game without installing either
prototype.

## Main game

- Removed the level heading and horizontal menu lines that covered parts
  of the six emergency briefing videos, including **Emergency: Downtown**.
- Fixed a loading slowdown that could make missions appear stuck with a
  frame rate cap. The fix applies to the shared loading code. Windows checks
  reached gameplay in Hope Street, Westside Canals and Emergency Angel Heights.
- **Skip intro videos** takes you straight to profile selection. Enable it
  in **Manage > Settings** or in RecompLauncher under **Settings > Startup**.
  It defaults to Off. Mission videos still play.

## Try the Roll Call prototypes

The May 19, 2004 demo includes one mission. The October 14, 2004 build
includes ten maps, including the weapons range and four offline arenas.
Both run inside the PC port. Checkpoints last only for the current map
session. Your main campaign saves stay separate.

1. Set up the Xbox game and close it. Place either or both of your own
   PS2 prototype ISOs in the launcher's `assets` folder.
2. Open **Burner Edition Setup > Manage > DLC / Prototypes**. Install May,
   October or both. You can also browse for an ISO elsewhere. On Linux,
   use `./burner.sh roll-call may` or `./burner.sh roll-call october`.
3. Start the game and choose **Roll Call DLC**. Press Esc or controller
   Start to pause. Find controls under **Options > Controls** and
   **Options > Keyboard bindings**.

October 2-01 stays playable after the fourth truck wave. Choose **Exit to
Main Menu** from Pause to return to the prototype title screen. If you
tested an earlier preview, reimport your ISOs for the latest map fixes.

When reporting a problem, please include the prototype date, map number,
platform and what you did just before it happened.

## Install or update

Choose the Windows x64 ZIP or the Linux / Proton tarball. Linux runs the
Windows game through Proton. Live Proton and Steam Deck gameplay still
need testing.

**New installs** can download 0.5 directly.

**Existing standalone installs** on 0.4 through 0.4.2 need two checks.
Open **Manage > Check for updates**, install the **0.4.3 launcher compatibility
update**, then reopen the launcher and check again for **0.5**. Linux users
can run `./burner.sh update` for each step. From 0.3, take 0.3.1 first.
Both steps download full packages. Your game files, saves and settings stay in place.

RecompLauncher manages its own updates. The normal update includes the
HD HUD and menu artwork. The optional HD world texture pack is unchanged.

No original game or prototype disc files are included.

## SHA-256 checksums

**UrbanChaos-BurnerEdition-0.5-Windows-x64.zip**

`34ed2c5189b8692c883a3d64bd49bb7fdd8c39bade10e5d0dd5ffb321ba5825c`

**UrbanChaos-BurnerEdition-0.5-Linux-Proton.tar.gz**

`767d52111fd7643b6e6779684f9c32d0c74bae11fe9311ed2bbbeb9b4b933879`
