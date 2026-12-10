## New in {VERSION}

- **Screenshot** in the Image toolbar captures an area, one monitor by thumbnail,
  or all monitors. Paste into the drawing, add a new layer and open Layers, or
  copy to the clipboard. Ctrl+C copies the selected area and pastes it into
  the drawing. OpenPaint creates no screenshot file automatically.
- On Wayland, choose which monitors to share in the system permission dialog.
  Where the desktop cannot display a drag outline, the toolbar accepts exact
  area coordinates.
- Paste a Windows snip or another clipboard image at the upper-left corner of
  the visible canvas. **Paste as New Layer** keeps the pasted pixels separate.
  The canvas grows to fit, and one Undo reverses the committed paste and growth.
- Edit images up to 100 megapixels with a maximum of 32,767 pixels per side.
  Add a transparent layer to a large image or use **Replace Matching Color**
  across disconnected areas. Layer and history memory budgets still apply.
- Linear and radial gradients fill the connected area under the starting
  pixel. Choose the whole layer or selection when you want a broader gradient.
- Brush strokes follow the pointer more smoothly. Brush Settings shows a live
  stroke sample using the current tip and settings.
- Drag selected pixels and active shapes from where you grab them. Rotate a
  selection with its handle or enter an exact angle in Selection Options.
- Text boxes start with no border. The text toolbar offers line samples for
  solid, dashed, dotted and mixed patterns, plus border width and color.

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
discarded or restarted by the updater.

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
