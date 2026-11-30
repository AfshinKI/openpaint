# Feature: macOS automatic updates without interrupting artwork

Status: in progress; native validation pending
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

- [ ] Only exact release assets with bounded size and matching SHA-256 stage.
- [ ] ZIP traversal, external symlinks, duplicate/case aliases, wrong bundle ID,
  architecture/version, invalid signatures, cancellation and unsafe roots fail closed.
- [ ] Staging leaves the installed application intact; next launch atomically
  activates a complete bundle only when no editor holds the runtime lease.
- [ ] Healthy startup keeps the update; early failure restores the complete prior
  bundle, including when activation was interrupted between journal writes.
- [ ] An active editor prevents replacement and cleanup; no process is killed.
- [ ] CLI Unicode arguments and exit status, Finder open events, and health checks
  work with generated native fixtures.
- [ ] Package signature verification and fresh-copy startup pass on native macOS.

## Validation and evidence

Implementation is being developed on Linux. Native macOS compilation, bundle
signature, filesystem exchange and AppKit event results remain unverified until
the macOS CI lane runs. No release or notarization claim follows from source review.

## Progress and handoff

- [x] Define acceptance cases and complete-bundle activation contract.
- [x] Implement backend, native launcher and generated lifecycle fixtures.
- [ ] Integrate packaging and update controls, then run native checks.
- [ ] Record actual evidence and remaining platform limitations.

Local evidence: repository/link/privacy checks, diff whitespace checks and Python
fixture syntax checks passed. Source is formatted with the pinned formatter.
Packaging's 13 Python tests passed separately (nine macOS package cases and four
release cases), including exact marker/plist identity, internal symlink ZIP
entries, executable permissions, and missing/tampered update-asset rejection.
Native lifecycle fixtures cover lease-preserved staging, automatic downgrade
rejection, valid activation, startup failure, interrupted exchange recovery,
partially persisted acknowledgement, CLI arguments and Finder file delivery.
Those native fixtures are implemented but have not run in this Linux environment.

Direct execution from the updater's internal version-slot directories is rejected;
users open the installed application. Finder/Open With requests create a separate
editor window, preserving already open unsaved documents. The initial authority
policy requires both the app and its parent directory to be owned by the user,
without group/world write access or write-granting extended ACLs. Standard shared
`/Applications`, disk images and app-translocated locations remain manual until a
separately reviewed authority model exists. No quarantine attributes are removed.
