## New in {VERSION}

- Solid, dash, dot, dash-dot and dash-dot-dot shape outlines have visual icons.
- Brushes gain hardness, spacing, flow, stabilization and up to 32 locally saved
  presets. Linear and radial gradients follow a dragged direction or radius.
- Round and square erasers show their footprint at the pointer and a centered
  size-slider preview. Paper white and Transparent remain independent choices.
- Layers gain Normal, Multiply, Screen, Overlay, Darken and Lighten blending,
  named pass-through groups, and pixel, position and alpha locks. Supported
  properties persist in OpenRaster projects with undo/redo.
- A canvas grid and navigator thumbnail help position detailed work. Shared
  raster history accounting reduces redundant memory charges on larger documents;
  existing image and memory limits remain in place.
- Print and print preview fit the visible image to one page without changing the
  document. PDF export produces a single raster page at 96 dpi.
- Import/export single-image TIFF and ICO; ICO export supports up to 256×256 pixels
  without automatic scaling. Import a restricted static SVG subset as pixels.
  Export true one-bit black/white PNG or BMP with thresholding and no dithering.
- Remove plain, edge-connected backgrounds locally with adjustable tolerance,
  cancellation and undo. This uses perimeter color, without an AI model or
  person/object recognition.
- Windows x64 now has a per-user installer and portable ZIP. Eligible stable v3
  installations on Linux, Windows and macOS can stage automatic updates for the
  next launch without restarting open artwork.

## Downloads

- **Windows x64:** run `OpenPaint-{VERSION}-windows-x64-setup.exe` for a per-user
  installation, or extract `OpenPaint-{VERSION}-windows-x64-portable.zip` and run
  its top-level `openpaint.exe`. Keep the complete folder together. These binaries
  are not Authenticode-signed.
- **macOS 14.4+ / Apple silicon:** open `OpenPaint-{VERSION}-macos-arm64.dmg` and
  copy OpenPaint to your chosen application folder. The app is ad-hoc signed,
  not Developer ID signed or Apple notarized. Intel Macs are not included.
  `OpenPaint-{VERSION}-macos-arm64-update.zip` is the complete bundle used by the
  updater; the DMG is the normal installation download.
- **Ubuntu 24.04 / amd64:** install
  `OpenPaint-{VERSION}-ubuntu24.04-amd64.deb` using `sudo apt install ./OpenPaint-{VERSION}-ubuntu24.04-amd64.deb`.
- **Other Linux desktops / x86_64:** install `OpenPaint-{VERSION}-x86_64.flatpak`
  with `flatpak install --user ./OpenPaint-{VERSION}-x86_64.flatpak`.
  The KDE runtime comes from Flathub; this is not a Flathub listing.
- **Portable Linux:** extract `OpenPaint-{VERSION}-linux-x86_64.tar.gz` and run
  `openpaint` inside. Keep the complete folder together. Ubuntu 24.04-compatible
  libraries and SSSE3, SSE4.1, SSE4.2 and POPCNT CPU features are required by native
  Linux packages.

Download `SHA256SUMS` and compare your file's SHA-256 with its entry. On Linux use
`sha256sum --ignore-missing -c SHA256SUMS`; on macOS use `shasum -a 256`; on Windows
use PowerShell `Get-FileHash -Algorithm SHA256`. Checksums detect corruption and
are not publisher signatures. `OpenPaint-{VERSION}-sources-and-notices.tar`
contains matching source, licenses and inventories for all formats.

## Updates and limits

Upgrading from v2 requires installing v3 manually once. Stable v3 downloads newer
stable updates automatically for recognized user-owned Linux portable folders,
Windows portable/per-user installations and eligible user-owned macOS bundles.
Updates use GitHub HTTPS metadata, exact byte counts and SHA-256 checks, then
activate on a later launch with startup rollback. Running artwork is never saved,
discarded or restarted by the updater. A future public v3-to-newer upgrade is
separate from the generated lifecycle tests used for this release.

Linux system packages and Flatpak retain their package-manager/manual workflow.
Shared, unsafe or read-only locations and development builds do not self-update.
On macOS, both the app and its parent must be user-owned with private write
authority; shared `/Applications`, disk images and translocated apps remain
manual installations. No quarantine attributes or system security settings are
removed. See the installation guide for first-launch instructions and update
eligibility.

Editing stays offline, without accounts or telemetry. Update requests send no
artwork or document paths. A printer selected explicitly may be a network printer.
Physical printing, independent desktop acceptance and cross-application OpenRaster
interchange are not certified by automated tests. SVG is raster import, groups
are non-nested organizational containers, and TIFF is single-image only. Crash
recovery and semantic background segmentation remain unavailable; save frequently
and keep important originals. Glass defaults to 40% surface opacity and respects
existing preferences; unsupported transparency configurations use opaque surfaces.
