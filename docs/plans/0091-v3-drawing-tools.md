# Feature: v3 drawing controls

Status: in progress
Feature IDs: F03, F06
Milestone: v3

## User outcome and scope

Add icon previews for solid, dashed, dotted, dash-dot and dash-dot-dot outlines;
brush hardness, spacing, flow and stabilization; saved brush-setting presets; and linear/radial gradients between the current
foreground and background colors. Pixel operations remain in C++, following
[architecture](../ARCHITECTURE.md) and [design](../DESIGN.md).

## Behavior

Outline style updates the retained shape preview and commits as one edit. Existing
solid and dashed settings retain their meaning. Brush settings are captured when
a stroke begins. Hardness softens the tip, spacing controls stamp distance as a
percentage of diameter, and reduced flow builds coverage with repeated stamps up
to the stroke opacity. Defaults retain previous brush output. Built-in settings
presets provide a hard brush, soft brush and spaced stamp. Optional stabilization
integrates pointer motion in distance space, smoothing jitter independently of
event timing and preserving the result when a straight path is subdivided. Its
default is zero. The drawn endpoint trails the pointer; release never adds a
surprise segment to snap it forward, and cancellation restores the original.

Users can save up to 32 named presets locally. A preset retains style, size,
opacity, hardness, spacing, flow and stabilization; names are printable and at
most 64 characters. Saving an existing name replaces that preset. Load and Remove
are explicit actions; invalid stored entries are ignored. Presets do not include
artwork, file paths or foreground/background colors. Loading during an active
stroke or worker is refused. Preference changes never dirty artwork or add undo
commands. The brush dialog scrolls within a small window.

Gradients interpolate premultiplied foreground/background colors and composite on
the active layer, clipped to the selection. A drag defines the linear axis or
radial radius. Zero-length gestures do not paint. The controller displays the drag axis as a view-only guide and renders the
candidate on a cancellable worker after release. Revision checks precede the
single undo command. If finishing a gradient starts a worker, New/Open/Save wait
for that edit to complete instead of using its old pixels; Save reports failure
and can be retried after completion. These tools never use the network.

The maintainer's eraser follow-up adds an independent Round/Square tip choice
beside the existing Paper white/Transparent modes. Round remains the default.
The canvas paints a transparent, contrasting white/black outline centered on the
pointer with the same geometric diameter/side length as the eraser, scaled by
zoom. It uses a view overlay rather than a hardware bitmap cursor so large tips
are not limited by the operating system's cursor dimensions. Panning temporarily
restores the hand cursor. If an oversized outline fully surrounds the clipped
viewport, a small contrasting center cross retains the pointer/preview location;
the footprint itself stays at its true size. While the size slider is adjusted or hovered, the same
outline appears at the center of the visible artwork intersection; it never
changes pixels, saved state or history. Other tools retain their existing preview.

## Acceptance cases

- [x] Each outline style produces distinct deterministic raster output and has a
  matching original icon and accessible text.
- [x] Default brush output remains compatible; hardness, flow and spacing each
  change output, and invalid settings are rejected before painting.
- [x] Brush output is independent of subdivision of a straight pointer path,
  including stabilization; release and cancel never append a hidden endpoint.
- [x] Presets survive a new editor instance, replace by name, remove cleanly,
  reject invalid values and preserve artwork/history. Tests isolate preferences.
- [x] Gradient endpoints, radial distance, transparency and selection clipping
  produce expected pixels; invalid input and cancellation yield no candidate.
- [x] Preview cancel preserves original pixels; commit, undo and redo preserve
  exact output. UI controls are keyboard accessible.
- [x] Eraser round output retains its default geometry; square tips differ at
  corners for odd/even sizes. Both modes clip selection, honor locks, and support
  undo, redo and cancellation. Each stroke captures its size, mode and shape.
- [x] The pointer outline and centered size preview match the eraser's geometric
  footprint at fractional and high zoom, with no filled preview covering artwork.
  Size 128 at 3200% retains a center cue when the outline is entirely offscreen.
- [x] Round/Square and Paper white/Transparent choices are independent and keyboard
  accessible. Hover, slider changes, shape changes and panning never dirty artwork.

## Implementation

Extend the existing brush and shape rasterizers, add a bounded gradient rasterizer,
and expose settings through Editor and the existing shape/brush menus. No external
assets or new dependencies are needed. Imported custom brush-tip images, pressure/tilt, persistent vector gradients and
editable multiple gradient color stops remain separate work. The v3 preset store
saves brush settings, not arbitrary custom brush assets.

## Validation and evidence

Targeted tests include `DrawingToolsTest::brushSettingsAndSampling`,
`strokeStabilizationAndCancellation`, `gradientsAndTransparency`,
`gradientSelectionUndoAndCancel`, `EditorTest::persistentBrushPresets`,
`gradientUndoCancelAndSelection`, and `gradientFileLifecycleWaits`.
These cases passed in the Qt 6.12.1 Debug Linux build. The 24-suite CTest run
passed in 83.25 seconds; the subsequent rebuilt drawing-tools, printing, layers
and editor subset also passed (4.24 seconds). `ShellTest::brushSettingsWorkflow`
exercised keyboard setting changes and saving a named preset while preserving
artwork. The generated minimum-window capture was visually inspected. Native
platform input and final release captures remain release gates.

## Progress and handoff

- [x] Acceptance scope defined before implementation.
- [x] Rasterizers and controls.
- [x] Linux integration and behavioral validation.
- [ ] Native platform and final release validation.

### Eraser follow-up validation (2026-11-30 UTC)

The Qt 6.12.1 Linux Release build passed all 26 CTest suites in 85.99 seconds,
including odd/even tip geometry, diagonal square sweeps, selection holes, locks,
cancel/undo/redo, captured stroke settings, fractional/high-zoom outlines and
keyboard/pointer slider controls. The centered overlay disables Qt anchor rounding
on both its clipping parent and children; the panned-center assertion retains a
0.001-pixel tolerance. At size 128 and 3200% zoom, a center cue remains visible
without reducing the actual footprint. Round raster coverage retains the existing
antialiasing fringe; square geometry has exact bounds. Formatting for 130 C++/QML
files, QML lint, 70 tooling tests and repository checks passed. Native final-head
CI and refreshed release capture verification follow this checkpoint.
