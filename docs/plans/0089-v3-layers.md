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

- [ ] Blend output matches known colors and opacity, including transparent layers.
- [ ] Blend and group changes undo/redo and ORA save/reopen preserve output.
- [ ] Pixel/position locks prevent every relevant mutation; undo still works.
- [ ] Alpha lock preserves coverage across strokes, fills, deletion and previews.
- [ ] Group move and visibility are single commands; layer membership stays contiguous.
- [ ] Malformed blend/group/lock data is rejected without changing an open image.
- [ ] Failure/cancel preserves the original file and document.

## Validation and evidence

Pending targeted layers, document, transform and UI tests.

## Progress and handoff

- [ ] Engine and persistence implementation.
- [ ] Accessible property and group controls.
- [ ] Tests and integration verification.
