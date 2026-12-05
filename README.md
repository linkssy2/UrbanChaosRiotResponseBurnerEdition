# Urban Chaos: Riot Response - Burner Edition 0.3

Windows and experimental Linux/Proton share a statically recompiled Xbox game
runtime built on XboxXBERecomp, with maintained Urban Chaos adapters. Linux runs
the Windows runtime through Proton; it is not native. Single-player and local
split-screen co-op use one launcher and main menu.

This source snapshot contains the active build/setup dependency closure,
regression tests and shared asset recipes. It excludes original disc data,
generated game code, private captures, player state and the retired runtime.
A fresh checkout does not yet reproduce the complete executable. See
[build status](docs/BUILDING.md), [source map](docs/CODE_MAP.md),
[changes](docs/CHANGES-0.3.md) and
[runtime maintenance](docs/XBE-RUNTIME-MAINTENANCE.md).
Dependency identities and backports are recorded in `dependencies.lock.json`.

Version 0.3 adds first-person body view with a persistent Graphics toggle,
matching selected co-op characters. Objectives toggle closed using their opening
button, and unlimited ammo covers guns and throwables. Prior crash fixes remain.
Wall-lighting depth correction now covers both reported Forshaw ladders. The
first-person body stays hidden during single-player death presentation, and its
ground shadow is hidden in its owner's view while remaining visible to a co-op
partner. The user confirmed that flickering stopped at both ladder locations.
The user accepted body rendering in the preceding private Windows candidate.
Final package and live Proton gameplay acceptance remain separate.
Previous fixes and features remain included.

Supply your own supported Xbox disc. Optional Spanish voices are prepared from
your European multilingual PS2 disc. No original game audio is distributed.
The launcher can download and install the pinned official 0.09 HD texture pack
from Manage > Add-ons, or install an existing local ZIP. The pack remains a
separate download and is not included in either game package.
