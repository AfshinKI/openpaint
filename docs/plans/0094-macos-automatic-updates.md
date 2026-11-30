# Feature: macOS automatic updates without interrupting artwork

Status: implemented; native lifecycle and package CI passed
Feature IDs: F25
Milestone: v3 requested scope

## User outcome and scope

An eligible user-owned macOS application downloads and stages a newer stable
release and activates it on a later launch after every editor has closed. The
editor never terminates a process to install an update. Shared installations,
read-only disk images, translocated applications and unsafe permissions retain
manual installation. Publisher signing is waived for this release; downloaded
SHA-256 and the existing ad-hoc bundle signature provide integrity checks, not
publisher identity or notarization.

## Behavior

The existing update controls manage network requests, cancellation and retries.
Staging does not modify the running application or artwork. A native bootstrapper
holds a runtime lease and starts the editor. Whole application replacement uses a
same-volume atomic exchange only after acquiring an exclusive lease. A durable
journal and first-frame acknowledgement preserve a previous complete application
for rollback after startup failure. Finder file opening and command-line arguments
must reach the editor without restarting an existing document.

## Implementation

The package contains `Contents/MacOS/OpenPaint` (native bootstrapper) and
`OpenPaintEditor` (Qt editor). The updater consumes a release ZIP containing the
complete `OpenPaint.app`, preserving only internal relative framework symlinks.
The marker `Contents/Resources/openpaint-update.json` is included before signing.
Update state lives in a private sibling directory, never inside signed Contents.
Backend work uses the existing worker/download infrastructure. Native activation
and launching use system APIs and do not require Qt to load successfully.

Apple references: [updating Mac software](https://developer.apple.com/documentation/security/updating-mac-software),
[bundle integrity](https://developer.apple.com/library/archive/technotes/tn2206/),
[application launch configuration](https://developer.apple.com/documentation/appkit/nsworkspace/openconfiguration).

## Acceptance cases

- [x] Only exact release assets with bounded size and matching SHA-256 stage.
- [x] ZIP traversal, invalid signatures, cancellation, downgrades and damaged
  pending applications fail closed in generated native fixtures.
- [ ] Run the added native hostile-input fixtures for external symlinks, case
  aliases, wrong bundle ID/architecture/version, and writable app/parent roots.
  Every rejection must preserve installed bytes and an existing pending selection.
- [x] Staging leaves the installed application intact; next launch atomically
  activates a complete bundle only when no editor holds the runtime lease.
- [x] Healthy startup keeps the update; early failure restores the complete prior
  bundle, including when activation was interrupted between journal writes.
- [x] An active editor can stage an update and share its lease with concurrent CLI
  launches without replacement or process termination.
- [ ] Run the added concurrent-GUI fixture proving activation and stale-slot
  cleanup wait for the other editor's lease, then clean an obsolete slot after exit.
- [x] CLI Unicode arguments and exit status, Finder open events, and health checks
  work with generated native fixtures.
- [x] Package signature verification and fresh-copy startup pass on native macOS.

## Validation and evidence

Commit `7c3250659412f2a13184f09430bcb4c2642d308a` passed the
[native macOS job in run 46336478844](https://github.com/AfshinKI/openpaint/actions/runs/46336478844/job/141577942471):
95/95 CTest cases passed in 304.43 seconds, including `macos-update-lifecycle`
in 3.56 seconds. Native compilation, format/QML checks, both fresh-copy Cocoa
startup smokes, strict bundle signature verification, update-ZIP extraction and
inventory auditing, and DMG construction passed. The generated release candidate
was retained as workflow artifact `15341126247`; it was not published as a release.

The lifecycle fixture verified checksum/cancellation rejection, staging while an
editor remained open, shared CLI leases, direct-stage launch rejection, exact
Unicode/quoted/empty arguments, healthy whole-bundle activation, early-editor
failure rollback, interrupted activation recovery, partial acknowledgement
recovery, downgrade/traversal/signature rejection, damaged-pending fallback,
replacement-bootstrapper failure rollback, and a Finder file-opening event.
This hosted evidence does not establish notarization or physical-desktop visual
review. Remaining focused hostile-input/lease fixtures are listed above.

The remaining fixtures are now implemented in `tests/macos/test_updates.py` and
await the next native run. They re-sign generated wrong-identity/architecture
bundles so failures test metadata checks with valid signature integrity. They also
retain a valid pending version across every rejected archive/permission case,
compare all installed file/link bytes, and exercise a second GUI launcher while a
probe editor is active. These additional cases have passed local Python syntax
and repository checks; they are not included in the 95/95 result above.

## Progress and handoff

- [x] Define acceptance cases and complete-bundle activation contract.
- [x] Implement backend, native launcher and generated lifecycle fixtures.
- [x] Integrate packaging and update controls, then run native checks.
- [x] Record actual evidence and remaining platform limitations.

Local evidence: repository/link/privacy checks, diff whitespace checks and Python
fixture syntax checks passed. Source is formatted with the pinned formatter.
Packaging's 13 Python tests passed separately (nine macOS package cases and four
release cases), including exact marker/plist identity, internal symlink ZIP
entries, executable permissions, and missing/tampered update-asset rejection.
Native lifecycle fixtures cover lease-preserved staging, automatic downgrade
rejection, valid activation, startup failure, interrupted exchange recovery,
partially persisted acknowledgement, CLI arguments and Finder file delivery.
The native fixtures ran on the Apple Silicon CI host; this local workspace is Linux.

PR #94 commit `c5fb1fc36b51b971d4a2fc44a118510c55ab627f`,
[run 46333231944, macOS job](https://github.com/AfshinKI/openpaint/actions/runs/46333231944/job/141567692838)
recorded 94/95 passing tests and successful package audits. The remaining
`macos-update-lifecycle` fixture timed out waiting for the launcher to exit after
its generated editor child closed. AppKit's documented `stop:` behavior requires
an actual event after a timer callback. The launcher now posts a final application
event in both shutdown paths, and fixture cleanup uses a bounded process-group
termination while preserving an earlier assertion. The later successful run above
verified the fix and completed the activation, rollback and Finder cases.

The next [native run 46335046174](https://github.com/AfshinKI/openpaint/actions/runs/46335046174/job/141573400057)
again passed 94/95 tests and the complete package audits. The launcher exit timeout
was resolved; the lifecycle fixture then exposed a CLI-output mismatch. Explicit
argument launches now use the native spawn/wait path, preserving exact argv while
retaining activation and rollback. Finder launches retain their AppKit event
handling. Assertions now include actual stdout, stderr and generated probe output
so any remaining mismatch is directly diagnosable. The subsequent successful run
verified exact argument forwarding and the complete native lifecycle fixture.

Direct execution from the updater's internal version-slot directories is rejected;
users open the installed application. Finder/Open With requests create a separate
editor window, preserving already open unsaved documents. The initial authority
policy requires both the app and its parent directory to be owned by the user,
without group/world write access or write-granting extended ACLs. Standard shared
`/Applications`, disk images and app-translocated locations remain manual until a
separately reviewed authority model exists. No quarantine attributes are removed.
