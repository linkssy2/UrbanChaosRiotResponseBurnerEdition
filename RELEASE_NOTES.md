# Burner Edition 0.4

- Fixed fresh Xbox Live setup: browser approval provisions the installation, restarts the game and enters Xbox Live automatically. Guide sign-in survives that setup restart.
- Added XB Online sign-up access, achievement progress, linked notification popups and a clearly labeled preview that awards nothing.
- Added local Guide picture presets and custom PNG/JPG/BMP pictures fitted to the circular display.
- Improved mouse controls and prompts for Xbox Live and System Link menus, level selection and game setup, with controller handoff.
- Included generated multiplayer level pictures, HUD icons and prompts in the normal Windows and Proton downloads. All 102 HD UI images follow the HD HUD and menus toggle; Off restores the originals. The separate world-texture pack is unchanged.
- Added network diagnostics to the launcher's opt-in logging setting.
- Fixed launcher version comparison for the 0.4 update.

## Updating through the launcher

**From v0.3:** use **Manage > Check for updates** to install **0.3.1**, reopen the launcher, then check again to install **0.4**. The compatibility update is necessary because the old launcher sorts 0.4 below 0.3. Both steps preserve saves, settings, installed game files and add-ons. Linux standalone users can run `./burner.sh update` for each step, keeping their existing Steam shortcut and Proton prefix.

**New installations:** download the 0.4 Windows or Linux-Proton package directly. No separate multiplayer HD pack is required.

**RecompLauncher:** uses the same platform packages and its own updater/data paths. It does not automatically migrate standalone saves. Live external RecompLauncher UI acceptance remains unverified.

**v0.21 and older standalone installations:** the previously documented one-time manual transition still applies. Extract 0.4 into a new folder and use Setup > SELECT GAME > USE EXISTING INSTALL. Keep the old game-data folder and any directly used ISO available. The older updater cannot accept the newer integration files; automatic upgrades from it are not claimed.

## Verification and known limitations

The unchanged shared game runtime passed a clean Windows installation from the prepared archive: original-disc import, mouse intro skip, fresh profile creation, browser approval, automatic Xbox Live entry and retained Guide session. Package checks and both updater steps passed separately on Windows and native Linux; saves/settings and HD On/Off were preserved in isolated update fixtures.

Linux runs the Windows runtime through Proton, not natively. Live Proton gameplay and encrypted sign-in handoff remain unverified. Peer joining/invites and NAT/relay operation are not yet verified end to end. Newly earned achievement notifications and live popup mouse clicking remain unverified; production-handler tests pass. Co-op and HD HUD remain experimental.

The source ZIP is an inspection/contribution snapshot, not a clean-rebuild-verified distribution. Original game files, account profiles, credentials and test saves are not included. RexLiveless attribution and third-party notices are retained; redistribution permission was confirmed by the project owner.

Use the individual `.sha256` files or `SHA256SUMS-0.4.txt` to verify downloads.
