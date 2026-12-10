# OpenPaint

**A familiar paint app for Linux, macOS and Windows.**

Sketch, paint and make quick image edits with a clean desktop interface.
Free and open source. Editing works offline—no account or telemetry.

[**Download the latest release**](https://github.com/AfshinKI/openpaint/releases/latest) ·
[Installation guide](docs/INSTALL.md) ·
[Report an issue](https://github.com/AfshinKI/openpaint/issues)

## OpenPaint 3.1.0

Version 3.1 adds smoother round and calligraphy strokes, free rotation for
selections, bordered captions and paste placement at the visible corner of a
zoomed canvas. Linear and radial fills follow the connected area where the drag
starts. Linux release-build tests opened, edited and reopened a 100-megapixel
layered image. [3.1 plan and validation](docs/plans/0095-canvas-editing.md)

### Light mode

![OpenPaint 3.1.0 in light mode](docs/assets/openpaint-3.1.0-light.png)

### Dark mode

![OpenPaint 3.1.0 in dark mode](docs/assets/openpaint-3.1.0-dark.png)

*Captured from the OpenPaint v3.1.0 UI with glass enabled at 40% surface
opacity, generated demo artwork and a staged original gradient backdrop. See [capture provenance](docs/assets/README.md).*

## Make it yours

- Choose **Image → Take screenshot** to frame an area on any display. Press **Ctrl+C** to copy the area and paste it into your drawing. **Monitor** lets you choose a display by its thumbnail, and **All monitors** starts the whole-desktop capture in one click. Ordinary captures go to the canvas with clipboard copying off by default.
- Draw with brushes, pencil, shapes and splines. Add a mixed-font caption with an optional colored border.
- Preview brush hardness, spacing, flow and stabilization as you adjust them, then save a named preset.
- Erase with round or square tips, accurate size outlines and a centered slider preview.
- Fill a connected area with a linear or radial gradient, or switch to the whole layer or selection.
- Rotate active shapes with a handle and choose solid, dashed, dotted, dash-dot or dash-dot-dot outlines.
- Paste an image at the visible corner or choose Paste as New Layer. The canvas expands to fit.
- Drag selected pixels to move them, then use the rotation handle or enter a precise angle.
- Blend layers with six modes, organize named groups and protect pixels, position or alpha.
  Add, reorder, hide, duplicate and merge layers; save editable OpenRaster projects.
- Import/export PNG, JPEG, BMP, WebP, TIFF and ICO; rasterize static SVG on import.
  Export PDF or exact black/white 1-bit PNG/BMP; keep editable layers in OpenRaster.
  Filenames without extensions use the selected format, without extra success popups.
- Use pixel rulers, optional alignment guides, a canvas grid and navigator thumbnail.
  Drag a region or choose a preset to zoom.
- Adjust drawing opacity, fill disconnected matching colors, undo/redo and right-drag to pan.
- Preview and print the visible image, fitted to one page.
- Remove plain, border-connected backgrounds locally, with an adjustable tolerance.
- Adjust supported glass appearance; native packages check for stable releases automatically.

## Install

Linux x86_64: choose the **Ubuntu 24.04 .deb** for app-menu integration,
**Flatpak** for other distributions, or the **portable archive**.
Apple silicon Macs: use the **DMG** on **macOS 14.4 or newer**. The build is
ad-hoc signed, without Apple notarization; see the first-launch instructions.
On Windows x64, run the **per-user installer** or extract the **portable ZIP**
and start `openpaint.exe` in the extracted folder. For portable Linux, run
`./openpaint` from the extracted folder. Keep the accompanying files together.
See the [installation guide](docs/INSTALL.md) for requirements, checksums and updates.

Recognized stable, user-owned installations stage eligible updates for a later launch,
without closing open artwork. Package-managed builds retain their package manager.
Publisher signing is not included; download integrity uses HTTPS and SHA-256.
Crash recovery and semantic AI cutouts are not included.
macOS uses native glass; Linux glass depends on desktop support.

The [v3 implementation and acceptance plan](docs/plans/0088-version-3.md) records
validation and platform limits. macOS automatic installation requires a user-owned app and parent
directory, such as a private Applications folder inside your home directory;
shared/read-only locations retain manual installation. Native updater acceptance
is recorded in the plan.

[Website source and publishing](website/README.md) ·
[Build from source](docs/BUILD.md) · [Contribute](CONTRIBUTING.md) ·
[Roadmap](docs/ROADMAP.md) · [GPL-3.0-or-later](LICENSE)

OpenPaint is an independent project, not affiliated with Microsoft.
