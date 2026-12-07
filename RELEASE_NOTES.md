# Burner Edition 0.4.1

- Fixes the launcher's `Online setup cannot use linked paths` failure when a
  host Steam library or Proton drive path uses links. Account storage inside
  the managed runtime still rejects links and junctions.
- Adds **Select Game > Import Game Folder** for already-extracted original Xbox
  files. Setup verifies and copies the supported game files; no ISO is needed.
- Clarifies the two ISO choices: **Use ISO Directly** saves disk space and keeps
  the ISO required; **Install from ISO** copies the game once and removes the ISO
  dependency for play and updates. An ISO placed in `assets` still uses direct
  mode. Installing from ISO can convert a direct installation while retaining
  saves, settings, online profiles and optional add-ons.

- Mouse skipping now requires holding the left button for 0.65 seconds during
  startup intros and supported mission FMVs, matching the keyboard hold and
  showing the same progress bar. Short clicks and early release do not skip;
  focus loss cancels the hold. A held button cannot skip the following movie.
  Controller skip behavior and the optional Skip Startup setting are unchanged.

The runtime includes the mouse hold correction. All 102 HD UI images are unchanged
from 0.4. No separate HD pack is needed. Windows and Proton packages use the same
runtime and shared files.

## Updating

From **0.4**, use **Manage > Check for updates**. Linux standalone users can use
`./burner.sh update` while keeping their existing Steam shortcut and Proton prefix.
Updates preserve the selected installation mode; a direct-ISO install still needs
its ISO unless you explicitly choose Install from ISO.

From **0.3**, install the existing **0.3.1** compatibility update first, then reopen
the launcher and check again. Version 0.21 and older standalone launchers still
need the documented manual transition: extract into a new folder and choose
**Use Existing Install**. RecompLauncher manages its own updates and data paths.

## Limits

Linux runs the Windows runtime through Proton. Launcher and update fixture tests
are separate from live Steam Deck/Proton gameplay, which remains unverified.
Online peer joining, invites and NAT/relay operation remain unverified end to end.
Co-op and HD HUD remain experimental. This release does not change those systems.

Original game files, account credentials, player profiles and test saves are not
included. Verify downloads using `SHA256SUMS-0.4.1.txt` or the individual checksum
files.
