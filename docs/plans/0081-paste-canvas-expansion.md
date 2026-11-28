# Feature: expand the canvas for pasted images

Status: merged in PR #92; release evidence in plan 0087
Feature IDs: F12, F13
Target: next minor release

## User outcome and behavior

Pasting a larger image grows each canvas dimension only as needed, without scaling
or clipping the source. Existing pixels remain at their original coordinates.
New background space uses the selected background color; other layers extend
transparently. The floating paste remains movable. Escape restores the original
canvas, layers and selection. Apply records expansion and paste as one undo step.
Limits and allocation failures leave the original document intact. No networking.

## Implementation

Extend the GUI-owned Document preview transaction to hold an optional original
layer stack when canvas dimensions grow. Reuse stack history on commit and restore
that stack on cancellation. Editor paste requests expansion before compositing.
See [architecture](../ARCHITECTURE.md) and [controls](../MENUS.md).

## Acceptance cases

- [x] Larger width, height or both expand; smaller images never shrink the canvas.
- [x] Layer pixels, properties, background extension and source alpha are preserved.
- [x] Cancel restores dimensions/selection; one undo/redo restores the full edit.
- [x] Invalid or over-budget expansion leaves pixels and history unchanged.
- [x] Saved/reopened images retain the expanded bounds and pasted pixels.

## Validation and handoff

Qt 6.12.0 Debug build passed. Clipboard and document suites pass including new
expansion, cancel, one-step history, background alpha, memory-limit and PNG reopen
cases. Layers, transform, canvas, editor and shell-editing suites pass. C++/QML
formatting, zero-warning QML lint and repository checks pass. Hosted CI and manual
desktop inspection remain pending.
Next: protected PR review/merge.
Other requested slices: tip cursors; dashed outlines; quiet format-aware saves;
shape rotation handle; release preparation with fresh captures and gated packages.

## Integrated release status

Included in protected [PR #92](https://github.com/AfshinKI/openpaint/pull/92),
with passing Linux/macOS native, package and lifecycle CI. Earlier pending-review
notes above describe the feature checkpoint. [Release plan 0087](0087-release-2.2.0.md)
records final validation and distinguishes remaining manual platform limits.
