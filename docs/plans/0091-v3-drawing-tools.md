# Feature: v3 drawing controls

Status: in progress
Feature IDs: F03, F06
Milestone: v3

## User outcome and scope

Add icon previews for solid, dashed, dotted, dash-dot and dash-dot-dot outlines;
brush hardness, spacing and flow; and linear/radial gradients between the current
foreground and background colors. Pixel operations remain in C++, following
[architecture](../ARCHITECTURE.md) and [design](../DESIGN.md).

## Behavior

Outline style updates the retained shape preview and commits as one edit. Existing
solid and dashed settings retain their meaning. Brush settings are captured when
a stroke begins. Hardness softens the tip, spacing controls stamp distance as a
percentage of diameter, and reduced flow builds coverage with repeated stamps up
to the stroke opacity. Defaults retain previous brush output. Built-in settings
presets provide a hard brush, soft brush and spaced stamp.

Gradients interpolate premultiplied foreground/background colors and composite on
the active layer, clipped to the selection. A drag defines the linear axis or
radial radius. Zero-length gestures do not paint. The controller owns preview,
cancellation and the single undo boundary. These tools never use the network.

## Acceptance cases

- [ ] Each outline style produces distinct deterministic raster output and has a
  matching original icon and accessible text.
- [ ] Default brush output remains compatible; hardness, flow and spacing each
  change output, and invalid settings are rejected before painting.
- [ ] Brush output is independent of subdivision of a straight pointer path.
- [ ] Gradient endpoints, radial distance, transparency and selection clipping
  produce expected pixels; invalid input and cancellation yield no candidate.
- [ ] Preview cancel preserves original pixels; commit, undo and redo preserve
  exact output. UI controls are keyboard accessible.

## Implementation

Extend the existing brush and shape rasterizers, add a bounded gradient rasterizer,
and expose settings through Editor and the existing shape/brush menus. No external
assets or new dependencies are needed. Persistent custom brushes and stylus input
remain separate work.

## Validation and evidence

Pending targeted engine tests and integrated editor/UI checks.

## Progress and handoff

- [x] Acceptance scope defined before implementation.
- [ ] Rasterizers and controls.
- [ ] Integration and validation.
