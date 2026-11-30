# Feature: v3 image interchange and printing

Status: in progress
Feature IDs: F15, F27
Milestone: v3 requested scope / M4

## User outcome and scope

Import bounded TIFF and ICO images and a safe static SVG subset rasterized locally.
Export TIFF, ICO, PDF and true 1-bit PNG alongside the existing 1-bit BMP.
Print or preview the visible composite using the system printing workflow.
These formats export copies; PNG/OpenRaster retain document-save responsibility.

## Behavior

- TIFF is single-image interchange; multi-page documents are rejected explicitly.
- ICO import selects the largest bounded icon; ICO export requires dimensions at
  most 256 pixels per side and never silently rescales pixel art.
- SVG import is static rasterization, not vector editing. External resources,
  scripts, embedded images, stylesheets, animation, entities and DTDs are rejected.
- Monochrome PNG/BMP use a fixed 128 luminance threshold after flattening to the
  chosen background. Exactly black/white, one bit per pixel, no dithering or
  resampling. The working document is unchanged.
- PDF is one page containing the visible raster at its pixel dimensions / 96 dpi,
  without resampling. Transparent pixels print/export over white paper.
- Print and print preview freeze the visible image at invocation, fit it to one
  printable page preserving aspect ratio, and never alter pixels or saved state.
  Print dialogs are application-modal; cancellation does not submit a job.
- All imports/exports remain local. The user's explicitly selected printer may
  be a network printer managed by the operating system.

## Implementation

Reuse bounded image workers and atomic QSaveFile exports. Add Qt Svg for restricted
SVG rendering and Qt PrintSupport/Widgets for native printer dialogs and preview.
The application uses QApplication, while the editor remains Qt Quick. PrintService
owns the frozen snapshot and printer for the lifetime of a modal dialog.

## Acceptance cases

- [x] TIFF and ICO round-trip generated pixels/alpha with no source metadata.
- [x] SVG paths render; external references, DTDs, animation and excessive size fail.
- [x] TIFF multi-page and oversized ICO inputs fail without changing the document.
- [x] Mono PNG and BMP headers prove one-bit encoding and threshold pixels are exact.
- [x] PDF header/page dimensions match a generated image.
- [x] Cancel/short write/failed replacement retain original destination for new formats.
- [x] Print fitting preserves aspect ratio and snapshot output; canceling print and
      preview dialogs preserves pixels, dirty state and backing URL in Qt offscreen tests.
- [x] Native macOS print/preview dialog cancellation and PDF snapshot checks.
- [x] Windows print/preview dialog cancellation and PDF snapshot checks.
- [ ] Physical printer and installed-package print validation.

## Validation and evidence

The Debug `image-io` and `printing` CTest suites passed on the local Qt 6.12.1
offscreen/software build (first integrated run, reported by the coordinating agent).
Coverage includes TIFF/ICO alpha round-trip, largest ICO frame selection, cyclic TIFF
directory rejection, SVG external-resource rejection, one-bit PNG header and threshold
pixels, PDF page geometry, all new formats preserving originals on cancellation/short
write/commit failure, print fit, print-to-PDF, and modal-dialog cancellation.
Qt documentation consulted: QSvgRenderer,
QtSvg::Options, QPrintPreviewDialog and QPrinter at doc.qt.io. Native printer
availability and physical print output are not implied by offscreen tests.

PR #94 run [46331132902](https://github.com/AfshinKI/openpaint/actions/runs/46331132902),
commit `3087fbde29fcdcd46252a9706bfa3fbe1693ef03`, passed all 93 macOS arm64
CTest tests (323.52 seconds), including `printing` (0.60 seconds) and `image-io`
(1.62 seconds). The same job passed DMG packaging, runtime/privacy audits,
strict ad-hoc signature verification and fresh-copy Cocoa startup. This records
native Mac dialog cancellation and codec behavior, not a physical print job.
Later macOS updater/bootstrapper packaging evidence is tracked in the
[macOS automatic-update plan](0094-macos-automatic-updates.md).

Windows x64 run [46339328192](https://github.com/AfshinKI/openpaint/actions/runs/46339328192),
commit `3b32b252ed1b45925527472a47d41d79eed26aeb`, passed `printing` (1.03 seconds)
and `image-io` (1.51 seconds). CTest's first Windows QtTest run did not retain
individual assertion or skip output; explicit file logs are being added before
claiming detailed native-dialog coverage. Six other tests and package
validation still failed. This is not installed-package or physical-printer evidence.

Windows x64 run [46341987577](https://github.com/AfshinKI/openpaint/actions/runs/46341987577),
commit `c369689698f96e2b4ab8c46e0e9ad2405e37b5c7`, retained detailed logs:
`printing` passed 6 cases, `image-io` passed 20, and `png-io` passed 26, all with
zero failures or skips. Evidence includes native print cancellation, preview
cancellation, aspect-ratio fitting, PDF snapshot/failure behavior, TIFF/ICO imports,
SVG rejection cases, true one-bit PNG/BMP output, failed-export preservation and
PNG replacement-denial preservation. The staged Windows runtime passed dependency
and privacy audits and native startup. Installer compilation still failed before
installed-package testing, and no physical print job was performed.

## Progress and handoff

- [x] Codec and export UI implementation.
- [x] Native printing service and application integration.
- [x] Automated behavioral tests.
- [ ] Native platform and installed-package print evidence.

Packaging: Linux staging must include CUPS print support and TIFF/ICO plugins;
macOS audits now require the new frameworks/codecs. Flatpak adds the documented
CUPS socket only ([Flatpak permissions](https://docs.flatpak.org/en/latest/sandbox-permissions.html));
its audit still rejects general network, home and host-bus access. Packaging unit
checks passed: seven macOS cases and three Flatpak cases. This does not establish
installed-artifact printing or physical printer output.
