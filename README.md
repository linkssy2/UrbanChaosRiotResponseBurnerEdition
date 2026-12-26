# Urban Chaos Riot Response – Burner Edition 0.5.4

[Download 0.5.4](https://github.com/linkssy2/UrbanChaosRiotResponseBurnerEdition/releases/tag/v0.5.4)
and supply your own supported original Xbox copy. Choose the Windows ZIP or
the native Linux AppImage. The Linux-Proton archive keeps existing Proton
installations on their current runtime.

## Native Linux

The x86-64 Linux build uses SDL3 and Vulkan. It runs without Wine or Proton.
Add the AppImage to RecompLauncher and press **Play**, or mark the file
executable and run it directly. For Steam, disable forced Proton compatibility
on the new native shortcut.

**Moving from Proton?** Close the game. In Easy Setup choose **Choose Folder**
and select your existing `GameData` directory. Look beside `burner.sh`, in
`recompdata/GameData`, or at the location you chose during setup. An extracted
install needs no ISO. If you chose **Use ISO directly**, reconnect the image
once for import. Keep the old installation until you've loaded your profile.

See [Linux setup](linux/launcher/README.md) for requirements, migration and
optional add-ons. The 0.5.4 AppImage filename is
`UrbanChaos-BurnerEdition-0.5.4-Linux-x64.AppImage`.

## Local split-screen co-op

Connect one or two controllers and open **Co-op**. Change **Input device**
under either character with the arrows, **F1** for Player 1, **F2** for
Player 2 or **X** on an assigned controller. With one controller, press
**F1** once to give it to Player 1 and the keyboard and mouse to Player 2.
Both players press **A** or **Enter** to ready up. Player 1 presses again
to continue. Changing devices clears both ready selections.

## Updates

In the standalone Windows launcher, choose **Manage → Updates → Check for
updates**. For legacy Proton, use `./burner.sh update`. From 0.3.1 through
0.4.2, install the 0.4.3 compatibility update first and check again. From
0.3, begin with 0.3.1.

RecompLauncher manages its own updates. If it still shows the Windows build
on Proton, use **Manage → Change Build** when native Linux appears. You can
also add the AppImage locally and import the previous folder.

For community translations, see the [translation guide](launcher/burner-xbe/README-release.md#custom-game-translations).
Supply your own language pack.

**Roll Call DLC remains an optional early preview.** The prototypes require
your own PS2 disc images. Some missions, events and effects are incomplete.

[Release notes and checksums](RELEASE_NOTES.md) · [Source build requirements](RELEASE-SOURCE.md)
