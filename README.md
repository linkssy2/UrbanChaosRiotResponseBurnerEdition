# Urban Chaos Riot Response – Burner Edition 0.5.5

[Download 0.5.5](https://github.com/linkssy2/UrbanChaosRiotResponseBurnerEdition/releases/tag/v0.5.5)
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
optional add-ons. The 0.5.5 AppImage filename is
`UrbanChaos-BurnerEdition-0.5.5-Linux-x64.AppImage`.

## Local split-screen co-op

Connect one or two controllers and open **Co-op**. Change **Input device**
under either character with the arrows, **F1** for Player 1, **F2** for
Player 2 or **X** on an assigned controller. With one controller, press
**F1** once to give it to Player 1 and the keyboard and mouse to Player 2.
Both players press **A** or **Enter** to ready up. Player 1 presses again
to continue. Changing devices clears both ready selections.

## Updates

In the standalone Windows launcher, choose **Manage → Updates → Check for
updates**. From 0.3.1 through
0.4.2, install the 0.4.3 compatibility update first and check again. From
0.3, begin with 0.3.1.

For an existing standalone Linux installation, replace the AppImage and keep
your data folder. RecompLauncher manages its own updates. Use **Manage → Change Build** to
select the Linux AppImage when offered. You can also add the AppImage
locally and import the previous folder. The old standalone Linux updater
cannot switch to native Linux automatically.

For community translations, see the [translation guide](launcher/burner-xbe/README-release.md#custom-game-translations).
Supply your own language pack.

**Roll Call DLC remains an optional early preview.** The prototypes require
your own PS2 disc images. Some missions, events and effects are incomplete.

[Release notes and checksums](RELEASE_NOTES.md) · [Source build requirements](RELEASE-SOURCE.md)
