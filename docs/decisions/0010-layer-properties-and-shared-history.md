# ADR 0010: layer properties, pass-through groups and shared history

Status: accepted for v3 implementation; release validation pending
Date: 2026-11-29

## Context

The requested v3 adds blending, organization and protection while the engine
retains full-canvas QImage raster layers. Existing stack history charges identical
shared buffers repeatedly, causing large documents to lose undoable property
changes even when those changes allocate no new pixels.

## Decision

Retain the bounded raster stack and six QPainter source-over blend functions:
Normal, Multiply, Screen, Overlay, Darken and Lighten. Properties and protections
are document state. Pixel locks reject stroke/preview/patch, destructive merge and
delete entry points. Position locks reject content movement and reordering.
Alpha locks retain the source alpha for every changed pixel. Whole-document
geometry changes reject protected layers. Undo bypasses current locks to restore
the exact earlier state.

A nonempty group name identifies one contiguous pass-through group. Membership,
group movement and group visibility are undoable. The pinned Background remains
ungrouped. The first implementation has no nested groups, isolated group blending,
group opacity, empty groups, multi-selection or color labels. Adding a layer inside
a group inherits membership; dragging a layer into another group joins it.

Save one standard OpenRaster `stack` with explicit `isolation="auto"` per group,
standard `svg:*` blend names and version 0.0.6. Import accepts only explicit
pass-through groups with full opacity, rejects unsupported isolation/nesting and
keeps archive/XML/raster bounds. Three boolean attributes in namespace
`https://openpaint.app/ns/layers/1` preserve `pixels-locked`, `position-locked` and
`alpha-locked`; absent attributes default to false. Other applications may discard
these OpenPaint properties. Cross-application compatibility still needs testing.
Merge refuses cases whose backdrop-dependent blending could change their visible
output after flattening.

History accounting counts immutable QImage pixel allocations once by const-buffer
identity across retained commands, plus structural metadata for each snapshot.
Qt copy-on-write gives changed rasters new allocations. Count and memory trimming
remain deterministic, with a 4096-command limit. This reduces redundant accounting;
it does not implement tiles or raise the 32 MP/32-layer/128 MiB resident bounds.

## Alternatives

A hierarchical document tree would permit isolated and nested groups but require
all transforms, selection routing and layer UI to change simultaneously. Group
labels without persistence would not provide a reliable organization workflow.
Charging every shared image as unique is simpler but unnecessarily removes undo
history during property changes.

## Consequences

Group names must be unique across disjoint runs; unsupported imported structures
fail explicitly. Lock state changes dirty the project and require ORA. Layer
properties remain undoable independently. History memory measurement is linear
in the bounded retained history. Targeted tests exercise pixel output, protection,
round-trip persistence, rejected structures and retained large-raster undo history.

Sources: [OpenRaster layer specification](https://github.com/KDE/websites-openraster-org/blob/master/baseline/layer-stack-spec.rst),
[Qt composition modes](https://doc.qt.io/qt-6/qpainter.html#CompositionMode-enum).
See [v3 layer acceptance](../plans/0089-v3-layers.md).
