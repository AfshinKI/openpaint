# Feature: OpenPaint v3 editing and delivery

[OpenPaint 3.0.0](https://github.com/AfshinKI/openpaint/releases/tag/v3.0.0) was published on 2026-11-30 UTC. The [stable workflow](https://github.com/AfshinKI/openpaint/actions/runs/46358055747) built and tested the released packages at `7682f82647`. The checkpoints below record work leading up to publication.
Feature IDs: F03, F06, F11, F12, F15, F18, F25, F27
Milestone: scoped M3–M6 work

## User outcome and scope

The maintainer explicitly requested one v3 PR on 2026-11-29, overriding the
usual one-feature-per-PR sequence for this named release. Work remains separated
into reviewable implementation areas on `feat/version-3`; protected-main checks
and reviews still apply. No release is claimed until all gates pass.

Requested: icon previews for solid/dash/dot/dash-dot/dash-dot-dot outlines;
better brushes; linear/radial gradients; layer blend modes, organization and
protection; native printing; measured large-document improvements; grid and
navigator; automatic updates; background removal; TIFF/ICO/SVG raster
import/PDF export and exact monochrome output; Windows installer and portable ZIP;
round/square erasers with accurate pointer outlines and centered slider previews.
The later maintainer decision below waives publisher signing for this release.

## Behavior

Pixel edits remain local C++ undoable commands. New image formats are bounded,
metadata-sanitized imports or atomic export copies. True monochrome export uses
one-bit samples and thresholding without dithering or antialiased gray pixels.
Printing and viewport controls do not dirty the document. Offline editing stays
available. Automatic updates validate HTTPS metadata and artifact integrity,
respect package ownership, and activate on a later launch without closing artwork.
No independent publisher-authentication claim is made.

## Implementation

- Drawing engine and controls: [0091](0091-v3-drawing-tools.md).
- Layer model, controls and persistence: [0089](0089-v3-layers.md).
- Formats and printing: [0090](0090-v3-formats-print.md).
- Canvas navigation, shared-raster history accounting and background removal.
- Automatic installation: [0092](0092-v3-automatic-updates.md).
- Windows installer, portable ZIP and native launcher: [0093](0093-windows-packages.md).
- macOS whole-bundle activation and native launcher: [0094](0094-macos-automatic-updates.md).

## Acceptance cases

Checked editing cases refer to the recorded Linux and Mac development evidence
below; final native delivery and publication gates remain separate.

- [x] Outline previews match saved line patterns, undo and reopen.
- [x] Round/square eraser footprints match size and zoom, show a centered slider
  preview, and preserve selection, protection, undo and redo behavior.
- [x] Brush controls visibly affect output; gradients clip to selection and cancel cleanly.
- [x] Blend modes and layer metadata survive undo and ORA save/reopen.
- [x] Protected layers reject all relevant mutation paths.
- [x] Grid/navigator alter only viewport; click and keyboard navigation work.
- [x] Print/preview use an immutable composite and preserve saved state.
- [x] TIFF/ICO/SVG/PDF and binary monochrome have generated-fixture round trips.
- [x] Large-document improvements have measured evidence without raising unsafe limits.
- [x] Background removal is local, cancellable and undoable; limits are disclosed.
- [x] Automatic-update adversarial/failure tests pass, including unsaved work and rollback.
- [ ] Full build/tests, formatting/lint, packaging and protected CI pass.
- [ ] Release UI captures, website, README, public downloads and upgrade verified.

## Validation and evidence

Linux implementation evidence is recorded below and in the component plans.
Native platform and installed-artifact acceptance remain in progress.
No v3 binaries or website assets have been published.

## Progress and handoff

Branch created from fetched origin/main; draft PR #94 holds the combined work.
Next: finish native packaging/update and eraser validation, refresh release captures,
and complete protected CI. The maintainer has authorized merge and publication
after checks pass. Public release claims remain v2.2 until publication succeeds.

### Maintainer decisions

- The initial request held the PR for review. The later instruction, "make release
  after checks passed successfully" (2026-11-29 local time), authorizes protected
  merge and v3 publication after successful checks, superseding that hold.
  The same instruction adds round/square erasers and centered size previews.
- Signing is explicitly waived for this release. Automatic portable installation
  uses HTTPS release metadata, byte-count and SHA-256 validation; this is integrity
  checking, not publisher authentication. No signing claim is made.
- Background removal must stay lightweight: dominant perimeter-color detection
  and border-connected removal, with tolerance, cancellation and one undo command.
  It is not semantic person/object segmentation and does not download models.
- Portable installation stages a separate version and activates on next launch;
  it never forces a restart while artwork is open. System packages/Flatpak remain
  package-manager owned; unsupported installations retain manual guidance.

### Linux development validation checkpoint

On 2026-11-29, the Qt 6.12.1 GCC Debug build completed. `format-check` and
`qml-lint` passed, and `ctest --preset dev --output-on-failure` passed all 23
registered suites (82.59 seconds), including drawing tools, printing, portable
updates, layers, editor lifecycle and all shell shards. Tooling unittest discovery
passed 49 tests. `tools/check_repo.py` and `git diff --check` passed.

This checkpoint precedes the Windows automatic-update backend. It is not native
Windows/macOS/printer certification or a public upgrade test. Local libarchive
headers used the existing unpacked development package and installed runtime;
CUPS development headers were unavailable, while print/PDF/cancel tests passed
against Qt's packaged PrintSupport module. Optional Vulkan headers were unavailable.

Draft PR #94 is open. The initial Windows CI run failed during Visual Studio
shell setup, before compilation; the setup script was corrected. The next
unfinished steps are Windows build/launcher/update validation, full CI, review
captures and release acceptance.

### Integrated v3 candidate checkpoint

On 2026-11-30 UTC, source `3280a9b5dc34f7a1b1986f721d9ac6724c524fa1` built
in Qt 6.12.1 Release configuration and passed all 26 Linux CTest suites in
82.89 seconds. Formatting passed for 130 C++/QML files and QML lint passed.
The five updater suites passed, including the full synthetic download-to-staging
success path and adversarial failure cases. Native Windows ACL/locking and macOS
bundle activation still require their platform jobs; Linux skips those cases.
Tooling discovery passed 51 tests after the website manifest was updated.

Twenty fresh v3 UI captures, including light/dark glass at 40% surface opacity,
were generated and inspected. Source, capture method and image hygiene are in
[asset provenance](../assets/README.md). The local website passed desktop/mobile
visual and overflow/image/anchor checks. Candidate captions explicitly avoid
claiming v3 is published. The public page/downloads have not been changed.

Earlier CI run 46331132902 at `3087fbde29fcdcd46252a9706bfa3fbe1693ef03`
passed GCC development/input-scaling, Clang Release, Linux package/inventory,
Ubuntu install/remove, Flatpak and macOS 93-test/DMG gates. It found a Windows
header macro collision and a sanitizer-visible QApplication mismatch in the shell
harness; both are fixed for the next run. The Mac updater was added after that
checkpoint and still needs native lifecycle acceptance.

CI run 46336478844 at `7c3250659412f2a13184f09430bcb4c2642d308a` passed
GCC development and X11 scaling, Clang Release and address-sanitizer tests,
AppImage/DEB inventories, Ubuntu package lifecycle and Flatpak gates. macOS
passed all 95 tests in 304.43
seconds, including the 3.56-second generated updater lifecycle test, plus the
DMG/update-ZIP inventory, signature and fresh-copy Cocoa startup audits. The
Mac review artifact is retained in that run. This validates native activation,
rollback, leases and argument/Finder delivery with generated fixtures; physical
desktop acceptance and a future public updater round trip remain separate.

Windows subsequently compiled all 372 application/test targets and passed QML
lint in run 46338010513 at `81e6b46e20ebf8c5aa637452cc1066d634d92fd7`.
The next blocker was Windows stdout newline conversion in qmlformat. The check
now formats an isolated temporary copy with explicit Unix line endings and still
compares exact bytes. The formatter/tooling suite passes 56 tests locally.

Run 46339328192 at `3b32b252ed1b45925527472a47d41d79eed26aeb` passed all
95 macOS suites in 390.39 seconds, including the expanded 5.12-second updater
fixture covering hostile archives, unsafe permissions and concurrent GUI leases.
DMG/update-ZIP audits and both fresh-copy startup checks passed. Windows passed
format/lint and 20 of 26 native suites, including image interchange and printing;
updater, text, PNG and launcher failures remain under diagnosis. Its QtTest GUI
executables did not emit assertion details, so console/file logs are now retained.
The package inventory expected the wrong zlib DLL name; it now requires the
actually deployed `libz.dll`.

After the test-registration/logging changes, the local Linux Release build again
passed all 26 suites (82.42 seconds). The PNG permission fixture now protects the
existing file on Windows, where the read-only directory attribute is ignored;
the separate Linux PNG rerun passed. Native results for these fixes remain pending.

Run 46341987577 at `c369689698f96e2b4ab8c46e0e9ad2405e37b5c7` passed
all Linux/macOS gates and 24 of 26 Windows CTests. Native text, PNG persistence,
printing and launcher lifecycle now pass with detailed assertion logs. Windows
runtime/import/privacy audits, native staged startup and ZIP creation also passed.
The remaining updater failures came from keeping the validated package marker
open during directory promotion; the handle is now closed before renaming. Both
local updater suites passed after that change (26.43 seconds). Installer compilation
exposed an unsupported Pascal type; it now uses Inno Setup's `DWORD_PTR`. New
root/ancestor-junction fixtures cover installer path guards. Native validation of
these corrections remains pending. Local formatting/QML lint, 56 tooling tests,
repository checks and diff hygiene passed.

Run 46344265741 at `8a22a913fe1dbaef3874fd96e8bc55fe1367eff7` passed
all Linux gates and 95 macOS suites (293.93 seconds), including the 3.96-second
updater lifecycle, followed by complete Mac package audits. Windows passed 25 of
26 suites: positive staging and all 29 integrated update cases now pass. The
remaining backslash-path fixture was normalized by libarchive's Windows ZIP
writer before extraction, so the fixture is being corrected to preserve its
intended raw pathname. Inno Setup compiled the installer successfully; the first
installation returned an error requiring setup logs before lifecycle acceptance.
A separate completion-state correction keeps the updater busy until its queued
worker result is published, preventing intervening checks or Skip actions. Its
deterministic Linux updater regression passed (25.85 seconds). Windows packaged
notices now use short filenames with an original-path/hash index, avoiding a
264-character installed notice path; setup/uninstall logs are retained for native
confirmation. Formatting/QML lint, 58 tooling tests and repository checks passed.

Run 46346212749 at `48bd76b678553f7ea10a10e8b4fde7d74469d4a2` passed
all 26 Windows CTests (125.83 seconds), including all updater/ownership fixtures
and the queued-completion regression. The shortened notices allowed fresh install
and reinstall to complete. Active-editor/maintenance protections, root/ancestor/
update-folder junction rejection, uninstall and extracted portable startup all
passed their assertions. The package job failed afterward while deleting a
inaccessible DLL in the generated portable test directory. Teardown
must wait for child-process completion and bounded filesystem cleanup before the
candidate artifact can be retained. Linux and macOS jobs passed.

Next unfinished step: finish Windows package teardown and eraser validation,
refresh the release captures, and pass protected CI on the final PR head. Then
merge PR #94, dispatch the stable 3.0.0 workflow and verify published downloads
and the deployed website, as authorized by the latest maintainer instruction.

### Eraser and final local release checkpoint

The new round/square eraser, zoom-scaled pointer outline and centered slider
preview passed the Qt 6.12.1 Linux Release build and all 26 CTest suites
(85.99 seconds). Fractional centering, maximum-size visibility, selection,
protection, cancellation and undo/redo have targeted coverage. Formatting/QML
lint, 70 tooling tests and repository checks passed. Release notes, build
examples and publication instructions now describe the v3 packages and limits.
Final native CI and refreshed captures remain the next checks before the
authorized protected merge and stable workflow.

Final UI capture source is `6d1b1954449d1c466402df570d692ba999b55f5d`: all 23 images were visually
reviewed, including eraser choices/previews and corrected dark dropdown arrows.
The capture harness passed in 8.947 seconds. After the full 26-suite run, focused
brush/layer/eraser UI checks passed (4.626 seconds), with formatting/QML lint and
73 tooling tests passing. Windows run 46354011187 again passed all 26 application
suites (115.93 seconds); precise process diagnostics identified a console-subsystem
editor and its legitimate conhost child. The current source sets the GUI subsystem
and audits both package entrypoints. Final native package checks must now confirm
CLI output and the complete installer/portable lifecycle before protected merge.
