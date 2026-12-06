# Fresh sign-in restart verification — 2026-12-06

Runtime SHA256: `b3271a0273b5b1dac34dbbd00fcf6b5b3fb5609cefe43116b5d0f7872c37ed7a`.

The preceding live build provisioned the approved fresh identity and restarted,
but stopped at local profile selection and lost the Guide session. Selecting the
sole local profile reached original Xbox Live account selection. This established
provisioning/account-disk activation, not complete automatic entry or achievements.

This candidate carries the session through the setup restart in a one-use,
OS-user-bound DPAPI blob expiring after five minutes. The file is consumed before
restoring, and authenticated service reads validate it before showing signed in.
No session key enters the UI snapshot or logs. No persistent Guide login was added.
On a fresh install the sole existing local profile resumes through its original
callback. Multiple profiles still require a choice; empty slots are never created.

The retail account menu's function 27CE40 is hash-qualified. At its original
Select query (27D062), a one-time restart guard accepts only the displayed account
matching the provisioned gamertag, with unchanged widget/network/index identities,
New Account unselected and no pending transition. It sets only the Select result;
the original account logon/state machine still runs and can report service errors.
The helper expires after five minutes. Normal launches are not auto-selected.

Guide Achievements has a labeled Preview notification action. It awards nothing
and sends no achievement write. It uses the same queue/drawing/input link as new
server unlocks so the live popup can be checked without manipulating achievements.

## Evidence

`build/fresh-install-repair-20261205/build-console-7.log`: production build and all
four C++ suites passed, including encrypted handoff/failed auth/corrupt blob,
no duplicate provisioning, original-account identity/one-use guards, single local
profile auto-entry and multiple/empty-profile rejection. Pinned preparer idempotence
passed. Native Linux account-resume guard fixture also passed; DPAPI and gameplay
under actual Proton remain unverified.

`build/release-0.3.1-restart-20261206b/package-verification.json`: both package
inventories/archives and launcher/setup checks passed with identical shared payload.
Published v0.3 update replays passed on Windows and native Linux in actual-windows
and actual-linux. An earlier package attempt timed out because the live candidate
was open during direct-launcher checking; retained under the directory without b.
The rerun with the game closed passed. No game assets or profiles are packaged.

## Live results and active-list correction

Device approval L55C-8XTF established the encrypted Guide session handoff and
automatic sole local-profile selection live on Windows. Guide retained linkssy2,
and Achievements displayed 2/30 unlocked and 10 G (First Steps, xb.live Tourist).
The labeled preview capsule rendered; F10 reopened Achievements. Mouse attempts
were inconclusive because the short-lived popup expired during tool round trips.
No real achievement was awarded or represented as tested.

The account picker still stopped. Read-only local symbol inspection proved the
27CE40 hook had never initialized. Its active parent vtable 48A54C dispatches to
27D2F0, whose account-list Select query is 27D8F6 (return 27D8FB). The old inactive
hook was removed. The new helper validates parent/network vtables, state 1,
bounded string-vector shape, selected existing-account index, and exact approved
name before supplying one Select result. New Account is excluded. Committed-page
validation supports the runtime's high mappings. The 0x700 original bytes at
27D2F0 are pinned to 5de1066b4bba31a235226aa6267c00c73e5da3070a6d51d864cd8912b48330e6.

Retail also changed only Partition0 sector 8. Zeroing that sector in a private
read-only hash calculation exactly recovered the install hash; account sectors
9..12 and all other bytes were unchanged. Launcher ownership now accepts this
specific settings-sector change without rewriting the disk, and continues to
reject altered account/other sectors. Seven setup/rollback tests passed on Windows
and Linux Python 3.12 (/root/rr64-importer-1.4.0/python/bin/python3.12 in RR64Build).
The distro default Python is too old and failed on pathlib.is_junction; that is
retained as an interpreter mismatch, not a passing Linux run.

Current runtime: db29ecbae0738e55628ffb4dd90bd27fab6bf597c45af1508675cdfeb947bca9.
Production and all four C++ suites passed in build-console-9.log. Preparer
idempotence passed. Replaying the launcher's post-provision restart with the
existing private test account reached the signed-in Xbox Live hub without ANY UI
input; screenshot: build/fresh-install-repair-20261205/restart-repair/active-list-result.png.
This is live automatic-entry acceptance, separate from a newly approved full
provisioning run on this exact final binary. The retained Guide handoff was proven
on the preceding binary; popup mouse acceptance and final combined run remain open.

Repeat-launch follow-up: successful logon also refreshes account records, beyond
sector 8. Read-only prepare now accepts checksum-valid sectors whose stored machine
name matches this installation's serial and user name matches its recorded gamertag.
The game still performs account authentication. This does NOT establish ownership
for replacement: activate retains the stricter hash check and refuses to overwrite
refreshed records. No hashes were rewritten and no account bytes were changed by
the repair. Eight regression tests pass on Windows and native Linux Python 3.12.
The final launcher replay reached Xbox Live again without input after this change.

Superseded pair build/release-0.3.1-account-list-20261206 passed package/update
checks but lacks the read-only refreshed-record fix. Final pair is under
build/release-0.3.1-account-list-20261206b; intended output is
releases/0.3.1-account-list-final2-prepared. Package checks, Windows/native-Linux
published-launcher update replays and archive freeze completed successfully.
The first freeze collided with premature creation of its output directory;
finalize-console.log preserves that failure, finalize-console-2.log the success.
Old archives remain held. No publication; actual Proton runtime remains unverified.

## Earlier pending test (superseded)

Private candidate: build/fresh-install-repair-20261205/private-restart-test.
The user was asked for a fresh device approval after replacing the build. The
previous session cannot be recovered from the terminated process. Confirm automatic
profile/account selection, real logon, retained Guide account, achievement page and
preview click/F10. Do not claim a real server-earned popup from a preview test.
No release publication. RexLiveless redistribution terms remain unresolved.

## Final candidate Guide acceptance

Approval B2HX-WLB7 completed on runtime db29ecbae0738e55628ffb4dd90bd27fab6bf597c45af1508675cdfeb947bca9.
Guide displayed the connected account and Achievements showed 2/30 unlocked,
10 G, First Steps and xb.live Tourist. Evidence screenshot:
build/fresh-install-repair-20261205/restart-repair/final-achievements.png.
Mouse activation of Preview notification closed Guide and rendered the trophy
capsule. The subsequent automated popup click arrived after expiration and is
inconclusive. F10 reopened Achievements afterward, but this is not proof of an
active-popup click. User has been asked to check the short-lived mouse link;
candidate remains open on Preview notification. No real new unlock was tested.

User is away and asked for agent verification. A faster live attempt also exceeded
the popup lifetime. Existing production-handler fixture AchievementPopups was
rerun successfully: rendered bounds, WM_LBUTTONDOWN/UP consumption, Guide open,
Achievements routing and F10 pass. This is offline semantic evidence, not a live
mouse success. No duration or runtime behavior was changed for automation.
