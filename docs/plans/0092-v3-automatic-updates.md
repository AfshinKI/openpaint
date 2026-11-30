# Feature: automatic portable updates

Status: in progress
Feature IDs: F25
Milestone: v3

## User outcome and scope

The maintainer requests automatic updates starting with v3 and explicitly waived
publisher signing for this release. A user-owned Linux x86_64 portable installation
downloads a newer stable portable package automatically and activates it on the
next launch. No running editor is restarted. System packages, Flatpak, AppImage
and macOS retain their existing installation ownership and manual instructions.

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
- [ ] Installed-package build kinds never enter portable self-update code.
- [ ] Real public-package upgrade and clean installation are recorded before release.

## Implementation

Extend UpdateService's existing bounded release checks with streaming download and
worker-side PortableUpdate extraction. Keep package selection/extraction independently
testable. The portable packaging recipe writes a versioned ownership marker and
ships the stable launcher. Qt Network and system libarchive are existing dependencies.

## Validation and evidence

Pending implementation tests, packaged lifecycle tests and public upgrade evidence.
Protocol references: [GitHub release assets](https://docs.github.com/en/rest/releases/assets)
and [Qt redirect policy](https://doc.qt.io/qt-6/qnetworkrequest.html).

## Progress and handoff

- [x] Scope, trust limitation and acceptance cases defined before implementation.
- [ ] Downloader, extraction, launcher and UI.
- [ ] Automated adversarial/lifecycle checks.
- [ ] Clean-machine and public-release update checks; no release claim before these pass.
