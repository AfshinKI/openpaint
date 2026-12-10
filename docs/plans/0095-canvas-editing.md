# OpenPaint 3.1.0 — editing large pictures and screenshots

Status: release candidate on [PR #95](https://github.com/AfshinKI/openpaint/pull/95).

Feature IDs: F03, F04, F06–F14, F16. Milestones: scoped M3 and M4 work.

## Outcome

A user can open a large picture, paste a Windows snip where they are working,
drag and rotate it, add a bordered caption, paint a smooth curve and fill a
closed shape. The layered project should reopen with the same pixels. Deliver
the requested changes together on `feat/3.1-canvas-editing` in one pull request
against protected `main`.

## Reported behavior and acceptance cases

| Area | What the 3.0 source does | What must work in 3.1 |
| --- | --- | --- |
| Windows snips | Paste requires literal PNG clipboard data. | Copy a rectangular snip of generated artwork with Win+Shift+S and paste directly into the installed Windows editor with Ctrl+V and the Paste action. Accept native clipboard images and PNG. Preserve dimensions, color and supplied alpha. Unsupported or invalid data leaves the drawing intact. |
| Paste while zoomed | A floating paste starts at document pixel (0, 0). | Anchor the paste at the upper-left visible image pixel when Paste is invoked. At Fit this is (0, 0). At 400% with visible origin (1200, 800), a snip starts at (1200, 800). Keep zoom and pan stable. Grow the canvas right/down if necessary to fit the whole snip. Escape restores the original canvas, and one Undo reverses a committed paste and its expansion. |
| Brushes | Nine original tips use spaced stamps. Stroke controls and named presets already exist. | Make the default Brush draw a continuous thin diagonal, a fast S-curve and a clean endpoint at release with a mouse. Use a recorded Windows Paint version as a feel reference for the two calligraphy tips, airbrush, oil, crayon, marker, natural pencil and watercolor. Preserve their distinct edges and grain, explicit spacing, stroke opacity and saved settings. Review generated strokes side by side at normal size and high zoom. |
| Large images | The document checks both 32 million pixels total and 16,384 pixels per side. | Proposed targets are a 10,000 × 10,000 image (100 MP) and a 24,000 × 4,000 panorama. Open, pan, zoom, paint a small stroke, undo, save and reopen at full resolution. Measure peak memory and interaction latency on the 8 GiB reference profile. |
| Layers on large images | Opening Layers on a flat picture tries to add a full-size transparent layer. Two 6000 × 4000 RGBA rasters exceed the 128 MiB layer budget. | On the 24 MP case and the 100 MP target, open Layers, paint on the new transparent layer, toggle it, undo/redo and reopen the saved OpenRaster project. Verify layer order, source pixels and transparency. The panel should still be accessible when an add operation runs out of resources. |
| Replace Matching Color | Global Replace copies the layer and allocates a visited array and a full-canvas queue before it can commit an undo patch. | Replace matching pixels across disconnected islands on the large fixture, including opposite corners. Repeat with a selection containing a hole and with a dense fill. Show progress on long operations and allow cancel. An actual resource failure identifies the limiting resource before any edit is committed. |
| Linear and radial fills | The renderer shades the entire canvas or current selection bounds clipped to its mask. | Default to the connected area of the starting pixel on the active layer, clipped by the selection. In two adjacent closed shapes of the same interior color, only the one where the drag starts receives the gradient. The other shape, exterior and holes retain their pixels. Drag direction or radius still controls the colors even when the endpoint is outside the shape. Offer an explicit whole-layer/selection scope for broad gradients. |
| Selection rotation | Active shapes have a rotation grip. The Image menu can rotate selected pixels in quarter turns. | Give rectangle, lasso, color selections and floating pastes the same free-angle grip. Rotate about the selection center, Shift-snap in 15° steps and allow keyboard operation. Rotate the mask and pixels together. A move followed by several angle adjustments uses the original pixels and commits once. Escape restores the source. |
| Drag selected content | Rectangle and lasso selections already move from inside. A color selection starts a new color pick first, and active shapes rely on a move grip. | A primary-button drag from inside selected pixels or a ready shape moves it from the point grabbed. A click alone leaves it in place. Prioritize handles, preserve lasso holes, and keep polygon point entry available while constructing a shape. Drag an active text box by its frame and keep ordinary caret placement and text selection inside it. Committed shapes and captions can be moved by selecting their raster pixels. |
| Text-box border | The text editing frame is an on-screen guide. | Add **Border** to the text toolbar, default **None**. Reuse the shape line samples for solid, dashed, dotted, dash-dot and dash-dot-dot, with border width and color. Preview the line inside the box with transparent or opaque text background. The border must match the saved pixels after resize, undo/redo and reopen. Text remains editable until commit. |

Clipboard platform references: [Qt image MIME data](https://doc.qt.io/qt-6/qmimedata.html) and [Windows Snipping Tool](https://support.microsoft.com/en-us/windows/apps/use-snipping-tool-to-capture-screenshots).

## Approved additions for the same PR

| Priority | Addition | Acceptance case |
| --- | --- | --- |
| 1 | **Paste as New Layer** | Paste a snip above the active layer at the visible origin. Move it independently, save and reopen it in OpenRaster. Undo restores the previous layer stack and canvas size in one step. |
| 2 | **Live brush sample** | Show a short curved stroke in Brush Settings using the active tip, size, color, hardness, spacing, flow, opacity and stabilization. Changing a setting updates the sample using the same renderer as the canvas. |
| 3 | **Exact selection angle** | Enter an angle such as 12.5° in Selection Options. The grip and numeric field update the same preview, with Enter to apply and Escape to cancel. |

The maintainer requested all three additions together with the ten reported improvements.

## Implementation order

1. **Reproduce and measure.** Record Windows clipboard format names from a snip
   of generated artwork. Exercise fit, pan and fractional display scaling.
   Generate the three image sizes above with transparent areas, closed outlines
   and textured pixels. Record baseline failures, peak resident memory and
   timings for open, first layer, a small brush stroke, Replace, undo and save.
   Compare the estimated document working set with the 1 GiB target. Check that
   the GUI stays responsive and shows progress for jobs taking over 250 ms.
   Record measurements against the existing [performance targets](../QUALITY.md).
2. **Make large edits affordable end to end.** Start with the document's layer
   and history accounting. Prototype sparse transparent tiles, shared immutable
   tiles and reversible changed-tile or span commands. Measure a dense fill
   before settling on a history representation. A 100 MP pair of full RGBA
   snapshots alone needs about 763 MiB against a 256 MiB history budget.
   Bound temporary buffers and local spill if needed. Include viewport
   compositing, brush coverage, image decoding, PNG output and OpenRaster
   export/import in the budget. Validate older projects and preserve the
   original on a failed save. Record the measured design in a successor to
   [the bounded-layer decision](../decisions/0008-bounded-layer-projects.md)
   before increasing the published size envelope.
3. **Build the two fill paths.** Stream global color replacement across tiles.
   Share four-connected seed-region discovery between the bucket and gradients.
   Keep the current edge treatment at boundaries, including across tile seams.
   Read immutable snapshots in workers, recheck revision and layer identity,
   and publish one undoable command. Test transparent pixels, a seed outside
   the selection, cancellation, a stale result and allocation failure.
4. **Fix paste, then selection interaction.** Capture the viewport anchor and
   the native image or PNG payload on the GUI thread. Validate dimensions and
   decode within the document budget. Extend the existing floating transaction
   with a single transform for move, rotation and resize. Test real pointer
   events at fractional scaling, keyboard handles, layer locks and overlapping
   source/destination pixels. Paste as New Layer and the angle field use these
   same commands.
5. **Tune strokes and add caption borders.** Compare sparse and dense input
   along the same generated paths. Tune interpolation, tip coverage and the
   final sample while preserving deliberate texture. Verify a tap, corners,
   quick turns, cancellation and one-step undo. Use the C++ text renderer for
   border preview and commit. Test a wrapped, partially formatted caption with
   a border at two zoom levels. Bind the proposed live sample to the brush engine.
6. **Validate and prepare the minor update.** Exercise the complete snip-to-ORA
   workflow on native Windows and the existing clipboard formats on Linux and
   macOS. Run the repo checks, tooling tests, CMake build, format/QML lint and
   CTest. Check keyboard access, both themes, and protected CI on the final
   head. Update the menu spec, feature status, changelog, README, website and
   fresh release captures from the tested build following the
   [release checklist](../RELEASES.md).

## Evidence and next step

Planning baseline: `7682f82` on `main`. Source inspection identified the clipboard
format check and fixed origin in [EditorSelection.cpp](../../src/app/EditorSelection.cpp),
gesture precedence in [Editor.cpp](../../src/app/Editor.cpp), layer limits in
[Document.cpp](../../src/document/Document.cpp), and the differing fill paths in
[Fill.cpp](../../src/tools/Fill.cpp) and [Gradient.cpp](../../src/tools/Gradient.cpp).
The branch implements the reported changes and all three additions. Linux Release
fixtures exercised the 100 MP image and the panorama through editing, undo, and
an OpenRaster round trip. See the [measurements](../decisions/0012-large-raster-edits.md).
The brush controls and engine have generated stroke tests. Direct comparison
with Windows Paint and an installed Snipping Tool walkthrough require a Windows
desktop. The native Windows clipboard suite uses generated DIB and PNG payloads.

### Linux integration checks

- The Qt 6.12.1 release candidate passed all 29 Linux CTest suites, C++/QML
  formatting and QML lint. All 74 Python tooling tests, repository checks and
  website staging passed. Three screenshot suites also passed under sanitizers.
- The GCC AddressSanitizer and UndefinedBehaviorSanitizer build passed all 26
  suites with a private, disconnected CUPS endpoint. With the host printer
  connection, the printing assertions passed and LeakSanitizer reported 280
  bytes in the system CUPS printer-description cache at exit.
- Four shell workflows covered clipboard paste, rotation, text borders and brush
  settings on a private X11 display at 125% and 200% scale.
- The Release capture harness generated 31 images from application source
  `9ed4be1`, including the unlabeled monitor chooser. The staged page was
  reviewed in light and dark themes at 1440 px and 390 px widths.
  [Capture provenance](../assets/README.md).
- A private CMake Release installation on Ubuntu 24.04.5 x86_64 reported
  OpenPaint 3.1.0. On a 1600 × 1000 X11 desktop, native mouse input drew a
  two-segment stroke on a generated 640 × 360 PNG. Ctrl+S changed 1,105 pixels.
  A fresh editor process reopened the PNG and its entire 301 × 112 rendered
  stroke region matched the saved drawing. This exercised the staged executable
  with Qt 6.12.1, xcompmgr and Mesa. The distribution packages have separate
  installation and inventory jobs in the release workflow.

### Stable release

The version in CMake, package metadata and the gallery is 3.1.0. The protected
PR collects current platform and package checks. After integration, the stable
workflow on `main` takes `release_version=3.1.0`, builds the packages and
publishes its verified artifacts. The release record on the same PR links the
workflow, tag, public download verification and Pages deployment as they finish.
[PR checks and release record](https://github.com/AfshinKI/openpaint/pull/95)
and [release workflow](../../.github/workflows/ci.yml).

Physical macOS screen-recording permission, an installed Windows Snipping Tool
walkthrough, and a direct brush comparison with Windows Paint remain manual
checks. The [screenshot plan](0096-screenshot-tool.md) records the native
desktop and portal tests that were run.

## Ideas for a later update

- **Select Connected Color** would select the patch of similar color under the
  pointer. For example, clicking inside one of two white balloons would select
  just that balloon. The tolerance control could reuse the fill tool's settings.
- **Zoom to Selection** would fit the selected pixels in the viewport, making a
  small snip or detail easy to edit on a large canvas.
