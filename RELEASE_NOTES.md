# Urban Chaos Riot Response – Burner Edition 0.5.3

**Choose each player's input device on the co-op character screen.** You can use two controllers or give either player the controller while the other uses the keyboard and mouse. This fixes [issue #45](https://github.com/linkssy2/UrbanChaosRiotResponseBurnerEdition/issues/45) on Windows and Linux through Proton.

## Set up split-screen co-op

1. Connect one or two controllers. Open **Co-op** from the main menu.
2. Change **Input device** beneath each character. Click the device name or arrows, scroll over the row, press **F1** for Player 1 or **F2** for Player 2, or press **X** on an assigned controller to cycle its player's device.
3. Choose a character with the arrow keys, D-pad or left stick. Each player presses **Enter** or **A** to ready up. Player 1 presses **Enter** or **A** again to continue. You can also click **Ready** for each player, then **Continue**.
4. Choose a campaign mission. Player 1 gets the upper view and Player 2 gets the lower view.

**One controller and you want Player 1 to use it?** Press **F1** once. Player 2 takes the keyboard and mouse with your existing keyboard bindings.

With two controllers, the first defaults to Player 1 and the second to Player 2. Selecting a device already in use swaps the players' devices. Changing devices clears both Ready selections. Return to character select to change assignments.

## Known limits

At very low frame rates, the game can miss short trigger taps. Hold the trigger a little longer if this happens. Testing with a pair of physical controllers and on Steam Deck is still pending.

**Roll Call DLC remains an optional early preview.** Some missions, events and effects are incomplete. Neither prototype is required for the main game.

## Updating

- From **0.5.2, 0.5.1, 0.5 or 0.4.3**, choose **Manage > Updates > Check for updates** or run `./burner.sh update` on Linux. RecompLauncher installations use RecompLauncher's updater.
- From **0.3.1 through 0.4.2**, install the 0.4.3 compatibility update first, then reopen the launcher and check again. From 0.3, start with 0.3.1.
- For a new installation, extract the Windows ZIP or Linux/Proton tarball and supply your own supported Xbox game files. The existing optional HD texture pack still works.

## SHA-256 checksums

| Archive | SHA-256 |
|---|---|
| `UrbanChaos-BurnerEdition-0.5.3-Windows-x64.zip` | `e03dbd19fe9769289282a0aa8877762be7db031deeda8a1c7fa14e2514250369` |
| `UrbanChaos-BurnerEdition-0.5.3-Linux-Proton.tar.gz` | `cdb34d1618cd6ed9e6a6376b0b351192dfa67ea00fa50075049ea20cb22db73a` |
