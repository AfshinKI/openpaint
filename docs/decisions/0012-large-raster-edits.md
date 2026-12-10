# ADR 0012 — Large raster edits and bounded undo

Status: implemented for the 3.1 candidate

Date: 2026-12-10

## Context

A 6000 × 4000 picture uses 96 MB at four bytes per pixel. The 128 MiB
layer limit from [ADR 0008](0008-bounded-layer-projects.md) prevented adding
a transparent layer to that picture. Global Replace reserved an integer queue
and a visited byte for each canvas pixel. Two distant matching pixels could
also require a rectangular undo command covering nearly the entire canvas.

## Decision

Support up to 100,000,000 pixels, 32,767 pixels on either axis, 32 layers
and 800 MiB of logical layer rasters. The stack check includes the cost of
all layers if filled, including shared buffers and empty transparent layers.
The side limit stays within Qt's raster painting coordinate range. Imported
rasters remain full-resolution premultiplied sRGB.

Keep the existing Qt painting interface. New transparent layers use zeroed,
page-backed memory. When starting an edit on a sparse layer, copy its known
occupied rectangle into a fresh transparent raster. Each layer caches a
conservative rectangle with the pixel storage's Qt cache key. Any change to
the raster that invalidates that key falls back to full bounds. Structural
commands reference unchanged pixels by stable layer ID and store metadata.
Redo can reconstruct an added transparent layer from dimensions and the
committed patch.

Global Replace visits scanlines once and retains three rows of match flags
for edge treatment. Connected fill and gradients discover four-connected
horizontal spans with a visited bit per pixel. Their immutable source, seed
and selection all come from the start of the operation. A gradient's
original drag direction or radius determines its colors inside the region.

Large fills prepare exact reversible pixel differences on a worker. Each
changed 128 × 128 tile stores a uniform XOR value or compressed differences.
Identical tiles cost no pixel history. The GUI checks the source revision and
layer before installing the result as one command. The history allowance stays
at 256 MiB. An edit that exceeds its allowance reports an error and preserves
the editable drawing.

PNG and other single-image codecs accept up to 448 MiB of encoded data.
Validated pixels retain the separate dimension and area limits. The Qt image
reader's allocation budget allows 448 MiB unless the administrator supplies
a Qt override. The PNG validator checks CRCs in 64 KiB chunks and streams
large sanitized inputs through a private temporary file. It bounds encoded
ICC and EXIF fields at 5 and 16 MiB respectively and the expanded ICC profile
at 4 MiB. OpenRaster uses standard PNG layers and x/y offsets for sparse
rectangles. An empty layer uses a single transparent pixel. Encoded project
data is bounded at 1,248 MiB. Large archives use a private temporary spool
during validation. Existing entry count, expansion-ratio, XML, traversal,
and link checks remain in place. Final saves still use atomic replacement.

## Alternatives

Increasing the old constants alone would retain giant fill queues, duplicate
transparent buffers and consume the undo allowance on unchanged pixels.
Fully tiled backing for every raster would support larger dense stacks but
requires migrating the drawing tools, transforms, renderer and codecs.
The scoped approach supports sparse overlays and changed-tile history while
retaining the Qt image interfaces and compatibility with existing projects.

## Consequences and validation

The generated workflow writes and opens a full-resolution PNG, replaces
matching pixels at opposite corners, performs a dense replacement through the asynchronous editor Fill action, undoes
and redoes pixel edits, paints on a transparent layer, changes visibility
and reopens the saved two-layer OpenRaster project. The tests compare pixel
color and alpha after reopen.

| Generated fixture | End-to-end elapsed | Peak process RSS |
| --- | --- | --- |
| 6000 × 4000 | 1.97 s | 226,692 KiB |
| 10,000 × 10,000 | 8.13 s | 820,952 KiB |
| 24,000 × 4,000 | 7.81 s | 790,052 KiB |

These are single offscreen runs of the optimized Linux test build with Qt
6.12.1 on Ubuntu 24.04, Intel Core i9-12900KS, 64 GB installed memory. The
generated workflows stayed under the 1 GiB working-set target. Image entropy,
layer contents, simultaneous worker results, screen rendering and available
physical memory affect the peak. The measurements cover document and codec
operations. Frame latency and an 8 GiB reference machine require separate
measurements. Dense multilayer projects may consume substantially more memory
than the sparse overlay fixtures. Operations with an incompressible history
larger than the undo budget remain recoverably limited.

Reproduce the release-sized tests with the release build's
`openpaint_layers_tests` executable, `QT_QPA_PLATFORM=offscreen` and
`OPENPAINT_LARGE_FIXTURES=1`. Run `largePhotoWorkflow:100-megapixels` and
`largePhotoWorkflow:panorama` separately under `/usr/bin/time -v`.
The 100 MP and panorama JPEG import cases also passed offscreen. The
ordinary layer suite checks the 24 MP canvas and round-trips a
generated noisy archive larger than the 32 MiB in-memory staging threshold.
See the [3.1 acceptance plan](../plans/0095-canvas-editing.md).
