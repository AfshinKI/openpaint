# ADR 0011: v3 editor extensions and automatic update staging

Status: accepted for implementation; release validation pending
Date: 2026-11-29

## Context

The maintainer requested expanded editing/formats and automatic installation in
one reviewed v3 PR. No signing key is configured. They explicitly waived signing
and requested lightweight background removal and no merge before approval.

## Decision

Keep the C++ raster command model. Add existing Qt composition modes and
pass-through layer group metadata; preserve properties in OpenRaster. Extend
Qt codecs with bounded TIFF/ICO and restricted SVG raster import. Use Qt
PrintSupport/Widgets for native print dialogs and preview; PDF is an export copy.
True monochrome output uses explicit thresholding and one-bit encoding.

Use local perimeter-color flood removal, not an AI dependency. Keep current
raster limits until tiled storage is designed and measured. Optimize shared
history accounting without falsely increasing supported image dimensions.

Portable update installation uses bounded HTTPS metadata and SHA-256/size checks,
separate staged version directories, next-launch activation and rollback. This
explicitly supersedes mandatory-signing requirements for this scoped v3 work;
unsigned metadata cannot establish publisher authenticity. Package-managed files
remain exclusively owned by their package managers. No silent restart is allowed.

Linux portable and Windows user installations use immutable runtime slots and
leases that prevent cleanup while any editor is using them. Windows ships both
a per-user installer and portable ZIP, sharing the same native launcher/runtime
layout. The installer coordinates with editor/maintenance mutexes and never
overwrites a running runtime.

macOS exchanges complete bundles on the same volume under an exclusive
installation lease. Its bootstrapper uses a durable activation journal and
first-frame health acknowledgement; the updater never modifies signed bundle
contents in place. Ad-hoc codesign validation checks bundle integrity without
claiming publisher identity. Unsafe/shared/translocated installations retain
manual guidance. The design and native evidence are tracked in
[plan 0094](../plans/0094-macos-automatic-updates.md).

## Alternatives

AI segmentation adds model download/runtime and memory costs contrary to the
requested lightweight scope. Replacing live binaries risks running sessions;
staging versions leaves artwork and running code untouched. Custom print UI would
unnecessarily duplicate native printer support. Raising raster bounds without
tiling would multiply worker/history memory requirements.

## Consequences

New Qt runtime modules/plugins must be packaged and tested. Flatpak printer access
needs a scoped CUPS socket. OpenRaster extension metadata needs round-trip tests.
Update installation must reject malformed archives, wrong platforms, corrupt
artifacts and unsafe destinations. Signed publisher authentication is deferred;
it must never be implied by a checksum. The v3 release remains gated on explicit
maintainer review, CI, packaging and documented platform limitations.
