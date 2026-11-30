# Feature: v3 layer blending, groups and protection

Status: in progress
Feature IDs: F12, F13, F14
Milestone: v3

## User outcome and scope

Layer properties gain Normal, Multiply, Screen, Overlay, Darken and Lighten;
named, contiguous pass-through groups; and pixel, position and alpha locks.
Groups are organizational containers, not isolated compositing groups. A group
can be moved or hidden together. Nested groups and group opacity are outside
this first implementation. OpenRaster retains the supported properties.

## Behavior

All changes are document commands with undo/redo and saved-revision tracking.
Pixel locks block drawing, paste, destructive operations and deletion. Position
locks block movement, reorder and geometric transforms. Alpha lock preserves
existing coverage during painting and patch/preview updates. Whole-canvas
geometry changes refuse protected layers rather than silently changing them.
Group membership is edited in Properties; matching names join existing groups.
The pinned Background is never grouped. No data leaves the device.

## Implementation

C++ owns compositing, validation and locks. QML edits bounded properties. ORA
uses standard blend names, one nested pass-through stack per group and explicit
OpenPaint attributes for locks. Unsupported group composition is rejected.

## Acceptance cases

- [x] Blend output matches known colors and opacity, including transparent layers.
- [x] Blend and group changes undo/redo and ORA save/reopen preserve output.
- [x] Pixel/position locks prevent tested mutation paths; undo still works.
- [x] Alpha lock preserves coverage across strokes, fills, deletion and previews.
- [x] Group move and visibility are single commands; layer membership stays contiguous.
- [x] Malformed blend/group/lock data is rejected without changing an open image.
- [x] Failure/cancel preserves the original file and document.

## Validation and evidence

The local Qt 6.12.1 Debug CTest run passed all 24 registered suites, including
layers, document, transform and editor lifecycle tests (83.25 seconds).
The properties UI was exercised in `layersWorkflow` and its generated-artwork
capture was visually inspected. This is Linux development evidence; native
Windows/macOS and cross-application OpenRaster acceptance remain separate gates.

`LayersTest::sharedHistoryBudget` retained 100 layer renames on two 1024×1024
rasters using 8,440,956 history bytes, below its 9 MiB acceptance bound. The old
per-command accounting charged the shared rasters repeatedly. Undo/redo and
eviction remain tested; image/layer memory limits have not been increased.

## Progress and handoff

- [x] Engine and persistence implementation.
- [x] Accessible property and group controls.
- [x] Linux tests and integration verification.
- [ ] Native platform and cross-application acceptance.
