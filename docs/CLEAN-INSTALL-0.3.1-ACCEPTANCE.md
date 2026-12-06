# 0.3.1 clean-install acceptance

Windows live acceptance passed on the final packaged runtime
db29ecbae0738e55628ffb4dd90bd27fab6bf597c45af1508675cdfeb947bca9.

The Windows ZIP (SHA-256
ee1026b982f7f49f2c9f5590200de357625420a929082c0f01e8f22b71d183a4)
was extracted into build/clean-install-0.3.1-final-b. Its GameData contained only
empty directories. No existing profile, account disk or console identity was copied.
The packaged importer imported the original local XISO and full verification
passed. The packaged Play Burner Edition.exe launched the game normally.
All 102 installed HD PNGs and the runtime match the package manifests.

Mouse clicks skipped the intro to the title, created the default local Nick Mason
profile and selected Xbox Live. Sign-in and Create an account options were visible.
The user approved the clean installation's device code. The game provisioned and
restarted, passed through local profile selection and reached the native Xbox Live
hub without any click or key to advance selection. The first observation caught
the temporary profile screen; a later observation showed the Xbox Live hub.
Only window activation and read-only screenshots were used during this transition.

After reaching Xbox Live, F10 opened Guide with the approved account still
connected. This establishes combined first approval, provisioning, launcher
restart, automatic native account logon and encrypted Guide session continuity
on the exact final Windows binary, not merely a post-provision restart replay.

Private evidence under build/clean-install-0.3.1-final-b:

- clean-install-import-retry.log and clean-install-verify.log.
- clean-install-evidence.json.
- clean-xbox-live-auto-entry.png and clean-guide-retained.png.

The initial test script incorrectly rejected an empty packaged GameData directory;
the first import invocation omitted the required cancellation path. Both harness
errors were corrected without modifying the runtime/package; failed records remain.

Linux/Proton uses the same runtime and HD assets. Its package checks and native
Linux published-updater offline replay passed separately. This Windows live test
does not establish Proton gameplay or DPAPI compatibility. Peer joining/invites,
newly earned achievement notification and live popup clicking remain unverified.
Redistribution permission was confirmed by the project owner. No publication.
