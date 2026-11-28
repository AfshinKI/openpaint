# Release: v2.2.0

Status: integrated release candidate; validation in progress
Date: 2026-11-28

## Scope and authorization

The maintainer requested paste-driven canvas expansion, tip-aligned drawing/picker
cursors, dashed outlines, extensionless format-aware saving, fewer routine messages,
shape rotation handles and a release. After focused PRs #85–#91 were prepared, the
maintainer explicitly authorized combining them into one release PR. All required
checks and main-branch protection remain in force. The release also includes the
verified packaging-tool pin repair and Qt 6.12.1 security-maintenance update.
Feature acceptance and local evidence are in plans 0081–0086.

## Acceptance and progress

- [x] Preserve the tested feature implementations and regression coverage.
- [ ] Integrated Qt 6.12.1 Release build, full tests, format/lint and tooling checks.
- [ ] Native X11 interaction and file save/reopen validation with isolated settings.
- [ ] Fresh light/dark 40% glass screenshots and changed shape controls inspected.
- [ ] README, website, metadata and release notes match the candidate.
- [ ] Protected release PR passes Linux/macOS/package/lifecycle CI and merges.
- [ ] Explicit main release workflow publishes the same verified build artifacts.
- [ ] Six public assets, checksums, source identity and deployed website verified.

## Limits

No automatic installer, crash recovery, persistent vector objects, macOS
notarization or Intel Mac package is added. macOS uses hosted native Cocoa tests
and ad-hoc signing; no physical Mac visual certification. Linux validation must
state the actual session/package environment. Existing documents and settings
must remain untouched by isolated capture/test processes.

## Next step

Build the integrated candidate, capture the release UI, and submit for protected
review. Only publish after every required gate succeeds.
