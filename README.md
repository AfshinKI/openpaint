# OpenPaint

**A familiar paint app for Linux and macOS.**

Sketch, paint and make quick image edits with a clean desktop interface.
Free and open source. Editing works offline—no account or telemetry.

[**Download the latest release**](https://github.com/AfshinKI/openpaint/releases/latest) ·
[Installation guide](docs/INSTALL.md) ·
[Report an issue](https://github.com/AfshinKI/openpaint/issues)

## OpenPaint 2.2.0

Screenshots are cropped to the app window with rounded outer corners.

### Light mode

![OpenPaint 2.2.0 in light mode](docs/assets/openpaint-2.2.0-light.png)

### Dark mode

![OpenPaint 2.2.0 in dark mode](docs/assets/openpaint-2.2.0-dark.png)

*Captured from the OpenPaint v2.2.0 release UI with glass enabled at 40% surface
opacity, generated demo artwork and a staged original gradient backdrop. See [capture provenance](docs/assets/README.md).
The isolated capture harness uses generated artwork and a staged backdrop; it does not demonstrate desktop compositor blur. Unsupported glass configurations use opaque surfaces.*

## Make it yours

- Draw with brushes, pencil, fill, shapes, splines and mixed-font text.
- Rotate active shapes with a handle and choose solid or dashed outlines.
- Paste larger images to expand the canvas automatically, with one-step undo.
- Select by rectangle, free-form outline or matching color; copy, move, crop, resize and rotate.
- Add, reorder, hide, duplicate and merge layers; save editable OpenRaster projects.
- Save As PNG, JPEG, BMP, WebP or monochrome BMP; keep editable layers in OpenRaster.
  Filenames without extensions use the selected format, without extra success popups.
- Use pixel rulers and optional alignment guides; drag a region or choose a preset to zoom.
- Adjust drawing opacity, fill disconnected matching colors, undo/redo and right-drag to pan.
- Adjust supported glass appearance; native packages check for stable releases automatically.

## Install

Linux x86_64: choose the **Ubuntu 24.04 .deb** for app-menu integration,
**Flatpak** for other distributions, or the **portable archive**.
Apple silicon Macs: use the **DMG** on **macOS 14.4 or newer**. The build is
ad-hoc signed, without Apple notarization; see the first-launch instructions.
See the [installation guide](docs/INSTALL.md) for requirements, checksums and updates.

Crash recovery, printing, AI tools and automatic update installation are not included.
macOS uses native glass; Linux glass depends on desktop support.

## v3 development

The [v3 implementation plan](docs/plans/0088-version-3.md) tracks new drawing and
layer controls, printing/formats, canvas navigation, lightweight background
removal, automatic update installation and Windows installer/portable packages.
These changes are under review in [draft PR #94](https://github.com/AfshinKI/openpaint/pull/94);
v3 has not been released. The screenshots and downloads above remain v2.2.0.

[Website source and publishing](website/README.md) ·
[Build from source](docs/BUILD.md) · [Contribute](CONTRIBUTING.md) ·
[Roadmap](docs/ROADMAP.md) · [GPL-3.0-or-later](LICENSE)

OpenPaint is an independent project, not affiliated with Microsoft.
