# Burner Edition 0.3

- First-person body view with a Graphics toggle, matching selected co-op characters.
- Corrected first-person body visibility during single-player death.
- Removed the multiplayer spawn burst from the single-player first-person body; co-op keeps its spawn effect.
- Removed the viewing player's first-person ground shadow while retaining the co-op partner's shadow.
- Fixed wall-lighting flicker while climbing ladders; both reported Forshaw ladders verified in Windows.
- Objectives close with the same button used to open them.
- Unlimited ammo for guns and throwables.
- RecompLauncher integration for disc import, launch, graphics settings and save paths.

Previous fixes remain included. Co-op is experimental. Linux uses the shared
Windows runtime through Proton; live Proton gameplay remains unverified.
No original game files are included. Prototype integration remains unavailable.

## Updating from v0.21

The old standalone updater cannot accept the new integration files. Download the
normal v0.3 package for your platform; no separate RecompLauncher archive is
needed. Close the game, extract into a new folder, then use Setup > SELECT GAME >
USE EXISTING INSTALL to select the old package or GameData folder. Keep that old
folder available: your saves, settings and add-ons stay there. Keep any ISO used
directly in place as well. Linux/Proton users should follow the Use Existing
Install command in tools/README-linux.md and retain their existing Steam shortcut
and Proton prefix.

RecompLauncher uses the same platform download with its own managed update and
data paths. It does not automatically migrate standalone saves. RecompLauncher
UI launch remains untested. This release uses a one-time manual transition,
matching Darkwatch's integration; seamless v0.21 standalone updates are not claimed.
