# Release: v2.2.0

Status: published; public assets and website verified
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
- [x] Protected release PR passes Linux/macOS/package/lifecycle CI and merges.
- [x] Explicit main release workflow publishes the same verified build artifacts.
- [x] Six public assets, checksums, source identity and deployed website verified.

## Limits

No automatic installer, crash recovery, persistent vector objects, macOS
notarization or Intel Mac package is added. macOS uses hosted native Cocoa tests
and ad-hoc signing; no physical Mac visual certification. Linux validation must
state the actual session/package environment. Existing documents and settings
must remain untouched by isolated capture/test processes.

## Next step

Release work is complete. Collect manual installed-package/portal acceptance and
physical Mac visual checks when those environments are available. Preserve the
immutable v2.2.0 assets; report new regressions as scoped follow-up work.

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

## Protected integration and deployment

[PR #92](https://github.com/AfshinKI/openpaint/pull/92) merged through protection
after [CI run 46200585901](https://github.com/AfshinKI/openpaint/actions/runs/46200585901)
passed every validation job. Source: `cf6a1e36743b9becfac501d185c7e7b221c98cf0`.
PRs #85–#91 were closed as superseded; their branches are retained. No check
or review requirement was bypassed.

The complete native X11/OpenGL shell suite also passed locally at 125% scale:
77 cases, zero failures/skips, 159.265 seconds. CI passed GCC, Clang Release and
ASan, X11 at 100/125/150/200%, macOS Cocoa, all packages and Ubuntu package
install/replace/remove checks. Local native display access required execution
outside the filesystem sandbox; the first sandboxed attempt could not connect
to X11 and did not execute tests.

[Pages deployment](https://github.com/AfshinKI/openpaint/actions/runs/46201543016)
succeeded. The public page was visually inspected at desktop and 390 × 844;
all displayed assets loaded and there was no horizontal overflow. Eleven fresh
release captures are staged; eight distinct screenshots are displayed on the page.

[Stable workflow](https://github.com/AfshinKI/openpaint/actions/runs/46201580741)
was explicitly dispatched on main with version 2.2.0. The redundant post-merge
validation run 46201542990 was cancelled so the stable run could proceed.

## Publication

[v2.2.0](https://github.com/AfshinKI/openpaint/releases/tag/v2.2.0) became the
latest stable release on 2026-11-28 at 23:41:00 UTC. Stable workflow 46201580741
passed every job, including publication. Its source commit is the protected
merge recorded above. The public portable and extracted DEB executables report
`OpenPaint 2.2.0`; both passed isolated five-second offscreen/software startup
checks. This did not install or upgrade the user's application, modify user
settings, or establish a manual installed-package drawing/portal workflow.

All six public assets were independently downloaded and matched GitHub's SHA-256
digests. All five payloads matched the published `SHA256SUMS`. The latest-release
endpoint resolves to v2.2.0, its tag resolves to the merged source, and all four
package source inventories identify version 2.2.0 and that same commit.

### Public asset digests

| Asset | SHA-256 |
| --- | --- |
| OpenPaint-2.2.0-linux-x86_64.tar.gz | `17db4ce1a98314d3c6da50461209c6182c68ac32e35f90006a5e21232edd0bd1` |
| OpenPaint-2.2.0-macos-arm64.dmg | `097b6b57e5e934527d3e3d6799b6baffb3c42e09f3e753d562a7ac38d977d89c` |
| OpenPaint-2.2.0-sources-and-notices.tar | `a650e81f00b71ac33d48baf9fd12306ef0981ccb229afeaa0b231e92910578a7` |
| OpenPaint-2.2.0-ubuntu24.04-amd64.deb | `67a782f4d89a585df362c82d61678c38edcccd2dc9ce89f49bb63d0e3246eca7` |
| OpenPaint-2.2.0-x86_64.flatpak | `6e1f022dcdc8413c853b28c62f23348794d29bc9d308077d442ba0177f6e0289` |
| SHA256SUMS | `cab6d3c724195ac954411f72718b9961c32adfd6fe811e64e061d8a2bbc527ef` |
