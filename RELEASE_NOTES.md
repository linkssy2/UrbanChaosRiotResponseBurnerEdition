# Urban Chaos Riot Response – Burner Edition 0.5.2

You can now install community translations in separate folders, switch languages in the game and keep your packs through launcher updates. Windows and Linux/Proton share the same game executable.

## Install a translation

1. Finish game setup and close the game. Choose **Manage > Settings > Open Translations Folder**.
2. Copy the entire language folder into that directory. For Brazilian Portuguese, use a `pt-br` folder containing either `manifest.txt` with all 27 matching `.ent` files or a supported `text.json` pack.
3. Choose **Rescan**, select **Português (Brasil)** and press **Play**. Linux users can also run `./burner.sh language pt-br` from the package folder.

With RecompLauncher, put the folder under `recompdata/GameData/xbe-runtime/translations`. Start the game, choose **Options > Language**, apply the change and restart.

Supply your own translation pack. The full Brazilian Portuguese translation is not bundled. Custom packs keep English voices. PC menus reuse matching translated labels from `99-01.ent` and accept additional labels in `pc.json`. See **Custom game translations** in `tools/README.md` for the file formats. The included Spanish text and optional Spanish voice setup remain available.

## Updating

- From **0.5.1, 0.5 or 0.4.3**, choose **Manage > Updates > Check for updates** or run `./burner.sh update` on Linux. RecompLauncher installations use RecompLauncher's updater.
- From **0.3.1 through 0.4.2**, install the 0.4.3 compatibility update first, then reopen the launcher and check again. From 0.3, start with 0.3.1.
- For a new installation, extract the Windows ZIP or Linux/Proton tarball and supply your supported Xbox game files. Linux runs the Windows game through Proton.

**Roll Call DLC remains an optional early preview.** Some missions, events and effects are incomplete. Neither prototype is required for the main game.

## SHA-256 checksums

| Archive | SHA-256 |
|---|---|
| `UrbanChaos-BurnerEdition-0.5.2-Windows-x64.zip` | `49ffa033d4551398806de12820c0e4301d011c20ec8443936930d0a46352128a` |
| `UrbanChaos-BurnerEdition-0.5.2-Linux-Proton.tar.gz` | `14a6ae7f816dc5283429072c0787388c099cb274c9c4439402afc70093e1945f` |
