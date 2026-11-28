# Feature: rotate active shapes with a handle

Status: merged in PR #92; release evidence in plan 0087
Feature IDs: F05

## Behavior

An active shape has a rotation grip below its bounds, matching the move grip.
Drag around the shape center to rotate; Shift snaps to 15 degrees. Focused grip
Left/Right adjusts by 1 degree (Shift: 15). Escape cancels the entire preview;
Enter applies it. Shapes remain raster previews, not persistent vector objects.
Rotation, movement and resizing compose in the C++ renderer, without resampling
previous raster previews. Commit is one undo step; selection clipping remains.

## Implementation

Keep a transient affine transform on the GUI-owned Editor shape transaction.
Map the original vector path before rasterization. Bounds/move/resize consume the
same transform; QML forwards pointer angles and owns no pixels. No format migration,
new dependencies or networking. See [architecture](../ARCHITECTURE.md).

## Acceptance

- [x] Drag and keyboard rotate around the center at arbitrary zoom/pan.
- [x] Shape types, fill/outline, opacity and selection clipping remain correct.
- [x] Move/resize after rotation retains the transformed shape and correct bounds.
- [x] Cancel restores exact pixels; commit/undo/redo and save/reopen preserve output.
- [x] Invalid rotations are ignored; fresh shapes start unrotated.

## Validation and handoff

Qt 6.12.0 Debug build, editor/document/transform/canvas suites, and the shell
rotation-handle test at 100% and 125% pass. Regressions cover all shape types,
selection clipping, rotate/move/resize, cancellation, one-step history and PNG save.
Formatting, zero-warning QML lint and repository checks pass. The synthetic light
UI capture was inspected; themed release captures and native desktop checks remain.
Next: protected PR review.

Native X11/OpenGL rotation interaction also passed at 125% desktop scale in a
temporary test window with isolated settings; no live document/settings changed.

## Integrated release status

Included in protected [PR #92](https://github.com/AfshinKI/openpaint/pull/92),
with passing Linux/macOS native, package and lifecycle CI. Earlier pending-review
notes above describe the feature checkpoint. [Release plan 0087](0087-release-2.2.0.md)
records final validation and distinguishes remaining manual platform limits.
