# URBAN CHAOS: RIOT RESPONSE - YOUR XBOX DISC IMAGE

Place ONE supported original Xbox ISO or XISO in this assets folder, then open
Burner Edition Setup.exe or Play Burner Edition.exe. For the legacy Proton
package, use the Steam launch command in [the Proton guide](README-linux.md).
For native Linux, open the Linux x64 AppImage and choose your game in Easy Setup.

With no installation selected, setup verifies the image and prepares the files
the port needs. Original game files are read from the ISO during play. Keep the
ISO here for future launches and updates; the source image is never modified.

Existing installations take priority. Dropping in an ISO will not replace one.
If more than one Xbox image is here, choose it explicitly with SELECT GAME > USE ISO
DIRECTLY. To copy the game once and remove the ISO afterward, choose INSTALL FROM ISO.
USE EXISTING INSTALL reuses an older package or GameData without duplicating it.
If an ISO used directly moves, select its new location with USE ISO DIRECTLY.

## Optional Roll Call prototypes

**Roll Call DLC is an early preview.** Some missions are incomplete and
you may encounter bugs. You can play the main game without installing it.

You can also put your May 19 and October 14, 2004 PS2 prototype ISOs in
this folder, one file per edition. Keep the .iso extension. The filenames
can be anything. Setup skips verified prototypes when choosing the Xbox disc.

Open **Manage > DLC / Prototypes** and choose **Install May from assets**
or **Install October from assets**. Each is optional. On Linux you can also
use `bash burner.sh roll-call may` or `bash burner.sh roll-call october`.
After conversion you can move the prototype ISOs. Keep any Xbox disc
you selected for direct play in place.

Extract ISO/XISO files from ZIP/RAR archives before selecting them. Renaming a
different game or unsupported revision does not make it compatible. No game
disc image or other original game payload is included with this package.

See [Windows setup](README.md) or [Moving from Proton](README-linux.md#moving-from-proton).
