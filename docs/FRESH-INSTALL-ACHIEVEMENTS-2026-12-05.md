# Fresh sign-in and Guide achievements candidate — 2026-12-05

Runtime SHA256: `0ffb3297ad735cb3c4ae78248c4343b405f9f9424ff1ae97c019ac54ff719cc8`.
Paired unpublished packages: `build/fresh-install-repair-20261205`.

## Achievements

The Guide reads XB Online's public profile achievement API, displays groups,
locked/unlocked state, descriptions and points, and polls every 30 seconds while
signed in. Initial results establish a baseline. New server-reported unlocks
produce a bounded RexLiveless-style trophy toast. Mouse click, F10, or opening
the Guide during a visible toast leads to its achievements page. The page links
to the player's XB Online profile. This code does not grant achievements or
invent unlock conditions. Upstream drawing attribution remains in
`scripts/rexliveless/README.md`; redistribution terms remain unresolved.

## Fresh install and intro skip

Normal launcher creates an isolated per-install console identity. After device
approval the Guide provisions that identity, stages a validated Xbox account disk,
and requests a bounded launcher restart at the main menu. The launcher checks
ownership, backs up existing managed account state, activates transactionally,
and resumes Xbox Live. Foreign account disks are preserved and rejected.
Create an account opens https://xb.live/xb-online. Short mouse clicks retain an
intro-skip edge while original minimum delays and controller/keyboard guards
remain active. These flows still require live acceptance.

## Verification

Windows C++ build and intro, Guide/auth/achievement, actual menu UI, and account
signature fixtures passed (`build-console-5.log`). Achievement tests cover first
snapshot suppression, polling, duplicate prevention, failed/malformed responses,
sign-out cleanup, actual ImGui toast drawing and click/F10 page opening.
Windows and native Linux Python 3.12 account tests passed all six setup, ownership,
rollback and crash recovery cases. This is not Proton gameplay acceptance.

Both package inventories were audited; all archive members were hash-verified.
The actual published v0.3 Windows and Linux updater replays passed, preserving
player state with HD disabled/enabled and delivering all 102 shared HD PNGs.
See `package-verification.json`, `actual-windows/hd-update-delivery-windows.json`
and `actual-linux/hd-update-delivery-linux.json`. Private game data and account
state are absent from package allowlists.

## Remaining acceptance

Live Windows candidate is `build/fresh-install-repair-20261205/private-fresh-install`.
It copies only local game assets into a private test installation, not profiles.
The desktop automation tool did not enumerate its window despite a responsive
running game process; user was asked to test intro click and device sign-in.
No live account approval, new achievement unlock, or post-restart Guide session
continuity is claimed for this candidate. Live Proton remains unverified because
no usable Proton installation was found. Two-account joining/invites remain
unverified. Nothing is published; release remains on hold.
