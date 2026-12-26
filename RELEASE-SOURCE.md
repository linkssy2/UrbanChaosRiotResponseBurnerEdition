# Burner Edition 0.5.4 source snapshot

This tag includes the maintained Windows launcher, legacy Proton wrapper
and native Linux host, packaging tools and tests. The Windows and legacy
Proton builds use the same Windows game executable as 0.5.3. The Linux
AppImage uses the x86-64 ELF runtime. Both hosts use the same title
translation, disc manifest, HD interface art, Spanish translations and
co-op resource recipes.

| Runtime | SHA-256 |
| --- | --- |
| Windows and legacy Proton | `ebcf8502e18910d4bf9c405f090c8feee1143befcfad2fae35ed9c1506734e97` |
| Native Linux | `6eef68583a6df407ec9c981462be29ad2b7dca0bed501e36b71ac1ebafa965e1` |

See [Windows build requirements](docs/BUILDING.md) and [Linux dependencies
and build commands](linux/README.md). A developer build needs the prepared
title translation. Original game data, generated title units, prototype
images, private translation packs, saves and account files are excluded.
A clean rebuild from the public snapshot alone remains unverified.

The Windows updater was tested with an isolated installation. Linux testing
used WSL2, software Vulkan and the RecompLauncher desktop client. Those
results do not establish performance on Steam Deck hardware.
