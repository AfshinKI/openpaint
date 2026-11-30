# Feature: OpenPaint v3 editing and delivery

Status: in progress; not released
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
import/PDF export and exact monochrome output; Windows installer and portable ZIP.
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

## Acceptance cases

- [ ] Outline previews match saved line patterns, undo and reopen.
- [ ] Brush controls visibly affect output; gradients clip to selection and cancel cleanly.
- [ ] Blend modes and layer metadata survive undo and ORA save/reopen.
- [ ] Protected layers reject all relevant mutation paths.
- [ ] Grid/navigator alter only viewport; click and keyboard navigation work.
- [ ] Print/preview use an immutable composite and preserve saved state.
- [ ] TIFF/ICO/SVG/PDF and binary monochrome have generated-fixture round trips.
- [ ] Large-document improvements have measured evidence without raising unsafe limits.
- [ ] Background removal is local, cancellable and undoable; limits are disclosed.
- [ ] Automatic-update adversarial/failure tests pass, including unsaved work and rollback.
- [ ] Full build/tests, formatting/lint, packaging and protected CI pass.
- [ ] Release UI captures, website, README, public downloads and upgrade verified.

## Validation and evidence

Linux implementation evidence is recorded below and in the component plans.
Native platform and installed-artifact acceptance remain in progress.
No v3 binaries or website assets have been published.

## Progress and handoff

Branch created from fetched origin/main; draft PR #94 holds the combined work.
Next: finish native packaging/update validation, prepare v3 release captures and
metadata, and submit the completed PR for maintainer review. Public release
claims remain v2.2 until release acceptance is established.

### Maintainer decisions

- Do not merge the PR or publish until the maintainer reviews and explicitly gives
  a green light (2026-11-29).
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
captures and the release acceptance/explicit maintainer approval gates.
