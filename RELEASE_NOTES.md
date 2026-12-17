# Burner Edition 0.4.2

Windows and Linux/Proton share the same game runtime, settings and bundled
assets. Linux runs the Windows x64 game through Proton.

## What's changed

- Westside Canals prepares common graphics pipelines ahead of time. The game
  also reuses memory for small textures and reduces work during loading fades,
  shadow rendering and the opening explosion. Graphics quality settings stay
  intact. The first launch can take longer while the game prepares pipelines.
- Direct ISO mode caches small reads. Co-op character previews reuse archive
  data and take less CPU time to draw.
- Local co-op now offers 42 character choices. Setup builds the 37 additional
  choices from your verified game files. The extra characters now use the
  original two-hand animation attachments. Some characters share an appearance.
- **Graphics > Camera and HUD > Iron sights** is optional and defaults to Off.
  On supported models the reticle disappears during aiming and returns when
  you stop. Scopes, shotguns, the rocket launcher and dual SMGs keep their
  original view. RecompLauncher has the same option under Graphics.
- In **Main menu > Cheats**, click anywhere on a row or use the arrow keys
  and Enter. The level and emergency unlocks now take effect in single player.
- Fixed a crash path during mission loading reported after earning 204 medals
  (#40). Rendering now keeps incomplete command data across reads, addressing
  a possible cause of visual corruption (#39).

## Installing and updating

From **0.4.1** or **0.4**, use **Manage > Check for updates** in the standalone
launcher. Linux users can also run `./burner.sh update`. Keep the existing
Steam shortcut and Proton prefix. RecompLauncher manages its own updates.

From **0.3**, install the 0.3.1 compatibility update first, reopen the launcher
and check again. From **0.21**, extract the current package into a new folder
and choose **Use Existing Install**.

You can install from an ISO, import an extracted Xbox game folder or keep
using an ISO directly. Only direct mode requires the ISO to stay available.
The update includes all 102 HD HUD and menu images. The optional HD world
texture pack is unchanged. No additional HD download is required.

## Verification and limits

All 42 characters were checked in short, automated Windows split-screen runs
in Westside Canals. Full campaign and two-person testing remain open.

The published 0.4.1 updater was tested locally with both packages. Linux
launcher tests ran under WSL. Live Steam Deck and Proton gameplay still need
testing. Performance varies by system. The original visual glitch in #39 and
the reporter's 204-medal save in #40 still need in-game confirmation.
Co-op and HD HUD remain experimental. Online joining, invites and NAT/relay
operation still need a full two-player test.

These packages exclude original game files, player profiles, credentials and
test saves. Verify the downloads with `SHA256SUMS-0.4.2.txt` or the individual
checksum files.
