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
- [x] Integrated Qt 6.12.1 Release build, full tests, format/lint and tooling checks.
- [x] Native X11 interaction and file save/reopen validation with isolated settings.
- [x] Fresh light/dark 40% glass screenshots and changed shape controls inspected.
- [x] README, website, metadata and release notes match the candidate.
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

Submit the consolidated candidate for protected review. Publish only after every
required gate succeeds, then verify release assets and the deployed page.

## Local evidence

Qt 6.12.1 Release: all 20 CTest entries passed (80.68 seconds), all 77
unsharded offscreen shell cases passed, and format/QML lint passed. All 44 Python
tooling tests passed. Native X11/OpenGL targeted capture, cursor, rotation and
exact-path Save As tests passed (7 cases). The final line-center correction
passed the editor regression suite, including all 20 shapes rotated back to zero.
Fresh final captures passed and were visually inspected. Native portal dialog
automation was not run locally; granted-path behavior was tested through the
controller and QML. Hosted package/platform validation remains pending.

The staged website passed desktop and 390 × 844 responsive visual review, with
no horizontal overflow or broken images. FAQ expansion works with Enter.
`tools/build_site.py`, repository checks and `git diff --check` passed.
