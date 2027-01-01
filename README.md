# Urban Chaos Riot Response – Burner Edition 0.5.7

Download 0.5.7 from [GitHub](https://github.com/linkssy2/UrbanChaosRiotResponseBurnerEdition/releases/tag/v0.5.7) or [GitLab](https://gitlab.com/linkssy4/urban-chaos-riot-response-burner-edition/-/releases/v0.5.7)
and supply your own supported original Xbox copy. Choose the Windows ZIP or
the native Linux AppImage.

## Native Linux

The x86-64 Linux build uses SDL3 and Vulkan.
Add the AppImage to RecompLauncher and press **Play**, or mark the file
executable and run it directly. For Steam, disable forced compatibility
on the new native shortcut.

**Install on a microSD card.** Open the AppImage in Desktop Mode, select
**Choose install folder…**, and choose a folder on your mounted card.
If you already play the standalone build, select **Copy installation to
another folder…** to bring your saves and settings with you. Confirm your
profile loads before removing the original. To use a complete native copy
you have already moved, select **Use an existing installation…**.

For RecompLauncher, use **Settings → Games and folders → Installing →
Ask Where to Install** to choose a library. To move an existing catalog
installation, open **Manage → Files and Saves → Folder → Move**.

**Moving from Proton?** Close the game. In Easy Setup choose **Choose Folder**
and select your existing `GameData` directory. Look beside `burner.sh`, in
`recompdata/GameData`, or at the location you chose during setup. An extracted
install needs no ISO. If you chose **Use ISO directly**, reconnect the image
once for import. Keep the old installation until you've loaded your profile.

See [Linux setup](linux/launcher/README.md) for requirements, migration and
optional add-ons. The 0.5.7 AppImage filename is
`UrbanChaos-BurnerEdition-0.5.7-Linux-x64.AppImage`.

## Local split-screen co-op

Connect one or two controllers and open **Co-op**. Change **Input device**
under either character with the arrows, **F1** for Player 1, **F2** for
Player 2 or **X** on an assigned controller. With one controller, press
**F1** once to give it to Player 1 and the keyboard and mouse to Player 2.
Both players press **A** or **Enter** to ready up. Player 1 presses again
to continue. Changing devices clears both ready selections.

## Updates

Close the game and back up your saves before updating. Keep any disc image you use directly at its current location.

- **RecompLauncher** — Update your existing library entry. Play starts the game directly after preparation. Your game installation, saves and settings stay in the manager’s data folder. The standalone updater stays off in this mode.
- **Standalone Windows** — Open **Manage → Updates → Check for updates**. Version 0.5.5 checks GitHub. The original 0.5.6 checks GitLab. If your old launcher cannot reach its host, download the Windows ZIP from the other release page, extract it into a new folder and use **Use existing install** to select your old installation. Keep the old folder until you have verified your saves.
- **Standalone Linux** — Replace your old AppImage with the Linux x64 AppImage, mark it executable and update any shortcut that points to the old filename. Keep the same data folder, including on microSD. The older AppImages require this manual step. Starting with 0.5.7, **Check for updates** opens the release page for the next AppImage.

For community translations, see the [translation guide](launcher/burner-xbe/README-release.md#custom-game-translations).
Supply your own language pack.

**Roll Call DLC remains an optional early preview.** The prototypes require
your own PS2 disc images. Some missions, events and effects are incomplete.

[Release notes](RELEASE_NOTES.md) · [Source build requirements](RELEASE-SOURCE.md)
