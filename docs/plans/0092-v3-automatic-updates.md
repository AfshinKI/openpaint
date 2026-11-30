# Feature: automatic portable updates

Status: implemented; native updater tests passed, release acceptance pending
Feature IDs: F25
Milestone: v3

## User outcome and scope

The maintainer requests automatic updates starting with v3 and explicitly waived
publisher signing for this release. User-owned Linux x86_64 portable installations
and Windows x64 portable/per-user installations download newer stable packages
automatically and activate them on the next launch. No running editor is restarted.
Linux system packages, Flatpak and AppImage retain their existing installation
ownership and manual instructions. Development packages never auto-install.
The separate [macOS whole-bundle backend](0094-macos-automatic-updates.md) implements
the same next-launch promise under platform-specific ownership/lease rules.
Native Windows updater and launcher tests have passed. Package CI and public
upgrade acceptance remain separate; no released Windows update path is claimed.

## Behavior and trust

GitHub's HTTPS release API supplies the exact asset name, byte count and SHA-256
digest. The downloader allows only HTTPS GitHub release hosts, bounded redirects,
bounded streams and timeouts. The digest detects corruption; this is not publisher
signature verification and does not protect against compromise of the GitHub
repository/account. No signing key, signed manifest or signing claim is invented.

The complete package stages in a private directory beside the portable launcher.
Archive traversal, unsafe links, special files and excessive expansion are refused.
An atomic pointer selects the candidate for the next launch; original files remain
available. The launcher retains the previous version and restores it when a new
process exits before the first-window-frame health handshake. No save, discard or
close operation is triggered by downloading or staging an update.

Failed downloads, failed staging and failed startups pause automatic retries for
that version. Updates offers an explicit Retry action; a newer release is eligible
normally. Current and previous versions are retained. Cleanup removes older versions
only when no running process holds their version lease. Retained slots have a 4 GiB
budget, with a maximum 2 GiB expanded candidate and 512 MiB download. Excess usage
refuses staging rather than deleting an in-use runtime.

Windows ZIP paths additionally reject alternate data streams, reserved device
names, trailing dots/spaces, case aliases and every link/reparse point. The root
must be owned by the current Windows user, with no write grants to other ordinary
users. A native launcher holds directory handles and a version lease while the
editor runs, preserves arguments/standard streams, and never terminates an editor
because startup is slow. Windows installer and application mutexes serialize
manual install/uninstall against running instances. Qt/library files are installed
in versioned directories, never overwritten while an editor uses them.

## Acceptance cases

- [ ] Missing/invalid digest, size, platform or release URL refuses download.
- [ ] HTTP, foreign-host redirects, oversized/truncated data and incorrect hashes
  never create an active update.
- [ ] Traversal, symlink escapes, duplicate entries, special files, malformed
  archives, cancellation and disk/write failures preserve the previous pointer.
- [ ] A valid synthetic package activates on the next launch; concurrent staging
  is locked; the old binary remains intact.
- [ ] Launch failure restores the previous selection; a first-frame acknowledgement
  retains the new selection. Existing artwork is never restarted or discarded.
- [ ] Linux package-managed build kinds never enter portable self-update code;
  Windows setup authorizes only its per-user, versioned installation layout.
- [ ] Final packaged installation/lifecycle checks pass before release.
- [ ] Published download verification is recorded after publication. A future
  public v3-to-newer automatic upgrade remains separate follow-up evidence.

## Implementation

Extend UpdateService's existing bounded release checks with streaming download and
worker-side PortableUpdate/WindowsUpdate extraction. Keep package selection/extraction
independently testable. Packaging writes a versioned ownership marker and ships the
stable launcher. Windows uses `root/app/` for its baseline runtime and
`.openpaint-updates/<version>/app/` for staged versions. Linux retains its existing
`usr/bin` layout. Qt Network and libarchive are existing dependencies. The Linux
launcher additionally uses the distribution's `flock` utility for version leases.

## Validation and evidence

On 2026-11-29, isolated Qt 6.12.1 builds on Ubuntu passed 13 PortableUpdatesTest
cases and then 27 WindowsUpdatesTest cases (including setup/cleanup). These cover
asset selection, corruption/size/cancel refusal, archive attacks, activation,
rollback persistence and version-lease cleanup. The Windows ZIP tests exercise
the cross-platform parser/extractor on Linux; native Win32 ACL/locking behavior
still requires the Windows CI lane.

Additional hardening rejects archive-provided `.use.lock`/`.openpaint-updates`
state and Windows console aliases, superscript COM/LPT device names and existing
file aliases. The integrated success case
`UpdatesTest::automaticDownloadStagesForNextLaunch` exercises metadata, an allowed
HTTPS redirect, streaming, verification/staging and duplicate-download prevention;
it and the reserved-state regressions passed in the integrated Linux updater
suites. The [integrated v3 checkpoint](0088-version-3.md#integrated-v3-candidate-checkpoint)
records the source revision and full test result. This does not establish native
Windows ACL/locking or macOS activation acceptance.

The seven `UpdatesTest::portableDownloadFailures` cases passed in the integrated
Linux build, covering truncated/oversized downloads, checksum mismatch, foreign
and insecure redirects, TLS failure, cancellation and suppressed repeated retries.
Those fixtures also target the Windows backend in Windows builds.

Two generated shell fixtures exercised the packaged Linux launcher: a healthy
candidate retained the current pointer, and an early failing candidate restored
the previous selection and launched the baseline. Both preserved the original
executable and cleaned the transient health file. These fixtures do not replace
real installed-artifact, public-package, low-disk and native-platform upgrade tests.
Protocol references: [GitHub release assets](https://docs.github.com/en/rest/releases/assets)
and [Qt redirect policy](https://doc.qt.io/qt-6/qnetworkrequest.html).

### Native Windows checkpoint

Run [46341987577](https://github.com/AfshinKI/openpaint/actions/runs/46341987577),
commit `c369689698f96e2b4ab8c46e0e9ad2405e37b5c7`, passed 24 of 26 Windows
CTest suites. `windows-launcher-lifecycle` passed in 0.71 seconds, including
generated-child argument forwarding, healthy startup, rollback, version leases,
DOS path aliases, junction rejection and the installer maintenance guard.

The two failing suites were `windows-updates` and `updates`. Positive staging
reached the final directory promotion and failed with “The update destination is
already present or unavailable”; the network-to-staging success case consequently
did not become ready. Root/ACL rejection and other negative cases passed. The
candidate metadata QFile remained open while its containing directory was renamed,
which conflicts with Windows file sharing. The follow-up closes that handle after
identity validation and before promotion, without changing ownership or ACL policy.
Tests also assert the promoted marker and absence of residual staging directories,
and report the service's actual failure message instead of waiting for readiness.

The rebuilt Linux-host `windows-updates` and `updates` suites passed in 26.43
seconds after this fix. Native run
[46344265741](https://github.com/AfshinKI/openpaint/actions/runs/46344265741), commit
`8a22a913fe1dbaef3874fd96e8bc55fe1367eff7`, then passed 25 of 26 Windows suites,
including all 29 `UpdatesTest` cases and the positive Windows staging cases.
The remaining failure was `unsafeZipPaths(app/back\\slash)`: the
[pinned libarchive 3.8.9 ZIP writer](https://github.com/libarchive/libarchive/blob/v3.8.9/libarchive/archive_write_set_format_zip.c#L883-L891)
replaces backslashes with forward slashes on Windows, so the fixture contained a
permitted pathname. The test now writes a safe same-length placeholder and replaces
both local-header and central-directory pathname bytes after ZIP generation.
It verifies the header signatures, pathname lengths and exact hostile bytes before
recomputing the asset digest, then requires the unsafe-path rejection specifically.
Production path validation is unchanged; no case is skipped. The rebuilt
Linux-host `windows-updates` suite passed in 0.05 seconds. The corrected fixture
still requires the next native Windows run. These results do not establish
installed-package or public-release upgrade acceptance.

A completion-race follow-up keeps the service busy while its temporary download
owns the operation, including after the worker finishes but before the queued
completion callback publishes success or failure. The generated network success
fixture deterministically withholds queued GUI events after staging, finishes the
worker, and verifies manual/automatic checks and Skip cannot start another operation.
It then delivers completion and verifies readiness and idle state. The rebuilt
Linux-host `updates` suite passed in 25.85 seconds; this follow-up still needs the
next native CI run.

Run [46346212749](https://github.com/AfshinKI/openpaint/actions/runs/46346212749)
at `48bd76b678553f7ea10a10e8b4fde7d74469d4a2` passed all 26 Windows CTests
(125.83 seconds), including `windows-updates` (31 QtTest cases, 1.21 seconds),
`updates` (29 cases, 28.37 seconds) and the native launcher lifecycle (0.70 seconds).
The updater suites reported no skipped cases. This confirms the raw backslash
fixture, positive staging, permission checks and completion-state regression on
Windows. Installer lifecycle assertions also completed, but the packaging job
failed while removing a generated portable directory after startup; that harness
cleanup failure and the still-pending final job are recorded in plan 0093.

## Progress and handoff

- [x] Scope, trust limitation and acceptance cases defined before implementation.
- [x] Downloader, extraction, launcher and UI implementation.
- [x] Linux-host automated adversarial/download/staging checks and synthetic Linux launcher lifecycle.
- [x] Native macOS activation/rollback and whole-bundle package checks; [recorded evidence](0094-macos-automatic-updates.md).
- [x] Additional macOS hostile-archive, unsafe-permission and concurrent-GUI lease fixtures; run 46339328192 at `3b32b252ed1b45925527472a47d41d79eed26aeb`.
- [x] Native Windows launcher lifecycle, including aliases, rollback and version leases.
- [x] Complete native Windows updater suite, including raw archive-path and completion-race checks; run 46346212749 at `48bd76b678553f7ea10a10e8b4fde7d74469d4a2`.
- [ ] Final packaged installation/lifecycle checks and post-publication download verification.
- [ ] Independent clean-machine desktop acceptance and a future public v3-to-newer
  automatic upgrade remain unverified; synthetic lifecycle tests do not establish them.
