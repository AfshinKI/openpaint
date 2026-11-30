# OpenPaint installation

Download assets from [GitHub Releases](https://github.com/AfshinKI/openpaint/releases).

This branch prepares v3.0.0, including Windows packages and automatic installation.
The candidate is awaiting review in [PR #94](https://github.com/AfshinKI/openpaint/pull/94);
public downloads remain the latest stable release until approval and publication.

Linux x86_64 and Apple silicon macOS 14.4+. Tested release environments and remaining verification limits are recorded in the
[v2 release evidence](plans/0062-macos-v2-release.md). Keep copies of important originals; crash recovery is not implemented.

## Verify downloads

Download `SHA256SUMS` and the desired assets from the same GitHub release. In that
directory on Linux, run `sha256sum --ignore-missing -c SHA256SUMS`.
Every downloaded entry must report OK. On macOS, compare the digest using
`shasum` as described below. Checksums detect changed bytes; these artifacts do not have
an OpenPaint publisher signature. v3 validates automatic downloads against the
release's HTTPS asset metadata and SHA-256 digest.

## Windows x64 (v3 candidate)

Download `OpenPaint-<version>-windows-x64-setup.exe` for a per-user installation,
or `OpenPaint-<version>-windows-x64-portable.zip` for a portable folder. Compare the
PowerShell output of `Get-FileHash .\OpenPaint-<version>-windows-x64-portable.zip -Algorithm SHA256`
(or the setup filename) with its entry in the release's `SHA256SUMS`.
Windows packages are unsigned. Native build and lifecycle acceptance are recorded
in [the Windows plan](plans/0093-windows-packages.md); no Windows release is
claimed before those checks pass.

The installer uses your local application-data directory, needs no administrator
account and adds Start menu/uninstall entries. For the portable version, extract
the entire ZIP into a folder you own and start `openpaint.exe` at its root.
Keep the `app` directory and accompanying files together. Do not launch the
internal editor directly. Recognized stable installations in either layout stage automatic updates in private
version directories and activate them on a later launch without closing artwork.
Development packages and locations writable by other ordinary users remain manual.

For a manual installer update or uninstall, save work and close every OpenPaint
window first. Setup refuses to modify an installation with running editors.
Remove an installed copy through Windows Apps settings; remove a portable copy
by deleting its folder after closing it. Saved artwork is not removed by the
installer. The portable folder uses your normal user preferences location.

## macOS (Apple silicon)

Download `OpenPaint-<version>-macos-arm64.dmg`. Intel Macs are not included in
this release. Compare `shasum -a 256 OpenPaint-<version>-macos-arm64.dmg` with
its entry in the release's `SHA256SUMS` before opening it.

Open the disk image, drag OpenPaint to Applications, then launch it there.
This build is ad-hoc signed, **not Developer ID signed or Apple notarized**.
If macOS blocks first launch, follow Apple's per-app approval instructions in
[Privacy & Security](https://support.apple.com/en-us/102445), only after checking
the download source and checksum. Do not disable Gatekeeper globally.

Starting with v3, automatic installation is available when both the app and its
parent directory belong to your user and other users cannot write there, such as
a private `Applications` folder inside your home directory. The updater stages a
complete bundle and activates it on a later launch after every editor has closed.
The shared system `/Applications` directory, disk images and translocated apps
retain manual updates. Do not change system directory permissions for the updater.

For manual replacement, save your work and quit OpenPaint, then replace the app
with the newer download. To uninstall, move the application to Trash; artwork is
untouched. Native glass needs no extension or terminal code;
macOS Reduce Transparency turns it off. File/edit shortcuts use Command.

## Ubuntu 24.04 installer

The DEB recipe targets Ubuntu 24.04 amd64. The bundled Qt runtime requires
SSSE3, SSE4.1, SSE4.2 and POPCNT CPU features (also expose these in virtual machines).
Download `OpenPaint-<version>-ubuntu24.04-amd64.deb` and verify its checksum.
Install from the download directory:

```sh
sudo apt install ./OpenPaint-<version>-ubuntu24.04-amd64.deb
```

OpenPaint appears in the application menu and image Open With choices. The package
does not change the default image viewer. Its Qt libraries are private to the app.
APT may download system dependencies; drawing remains offline.

Install a newer downloaded DEB with the same command to update. Save your work and
close OpenPaint first. No OpenPaint APT repository or automatic update feed is
configured. Remove with `sudo apt remove openpaint`; saved artwork is untouched.
Other distributions should use Flatpak or a tested portable build. A `.deb` suffix
alone does not establish Debian or older Ubuntu compatibility.

## Portable Linux archive

Download the `OpenPaint-<version>-linux-x86_64.tar.gz` asset. Extract it with your
archive manager, then run `openpaint` inside the extracted folder. Keep the whole
folder together; bundled libraries are required. No root access, FUSE or installer.
This targets Ubuntu 24.04 and compatible newer x86_64 Linux desktops.

For example, replacing `<version>` with the downloaded release version:

```sh
tar -xzf OpenPaint-<version>-linux-x86_64.tar.gz
./OpenPaint-<version>-linux-x86_64/openpaint
```

Starting with v3, a recognized user-owned portable folder downloads eligible
newer stable versions and activates them on the next launch. The original and
previous runtime are retained for startup rollback. Existing artwork is never
closed for an update. Updates shows download/staging status and offers Retry if
that version failed. Leave the launcher, marker and update directories together.
If the folder is shared, read-only or unrecognized, use manual replacement:
save your work, close OpenPaint and extract a newer release into a new folder.
The sources-and-notices archive is for developers/license compliance, not
installation. `.dmg` files are for macOS, not Linux.

## Historical alpha AppImage

```sh
chmod u+rx OpenPaint-0.1.0-alpha.1-x86_64.AppImage
./OpenPaint-0.1.0-alpha.1-x86_64.AppImage
```

A normal Linux desktop with graphics libraries and a working file portal is
required. If FUSE 2 is unavailable, launch with extraction instead:

```sh
APPIMAGE_EXTRACT_AND_RUN=1 ./OpenPaint-0.1.0-alpha.1-x86_64.AppImage
```

If the runtime reports `Cannot open /proc/self/exe: Permission denied`, ensure
the AppImage has both read and execute permissions using `chmod u+rx` above.
The extraction variable starts with `APPIMAGE`, not `PPIMAGE`. Alternatively use
the portable archive, which does not invoke this runtime.

No root access or installer is required. To update, save your work, close the app,
verify the new download and replace the old AppImage. To uninstall, close it and
remove the AppImage. Images and local custom-color settings remain untouched.

## Flatpak bundle

Install Flatpak using your distribution's normal software manager, then replace
`<version>` with the downloaded version:

```sh
flatpak install --user ./OpenPaint-<version>-x86_64.flatpak
flatpak run io.github.AfshinKI.OpenPaint
```

The first installation obtains the KDE runtime from Flathub and requires an
internet connection. Editing works offline afterward. The app has no network or
broad home-directory permission; open/save dialogs grant selected-file access.
Save and export filenames must include the selected format extension (for example
`drawing.png`). Missing extensions are rejected and the drawing remains unsaved;
retry with the extension included.
This bundle is not a Flathub listing and does not configure an OpenPaint update
feed. Install a newer verified bundle manually to replace it. Stable bundles use
the `stable` branch; old alpha installations use `alpha`. To avoid duplicate menu
entries, uninstall the old alpha branch after saving work:
`flatpak uninstall --user io.github.AfshinKI.OpenPaint//alpha`. Choose one install
format per user so a user Flatpak launcher does not shadow the system DEB.

```sh
flatpak uninstall --user io.github.AfshinKI.OpenPaint
```

Uninstall preserves settings and saved artwork. Runtime removal is a separate
Flatpak operation; do not remove shared runtimes needed by other applications.

## Source and licenses

The combined sources-and-notices archive includes matching OpenPaint source,
bundled third-party sources, dependency inventories and a CycloneDX SBOM. The
portable application also includes license notices. These materials are for
source availability and license compliance; they are not required to run the app.
Older AppImage/Flatpak releases publish these materials as separate assets.

File → Updates shows the installed version and a link to GitHub Releases.
Network-capable builds check automatically at startup, when Updates opens, and
at most daily while running, subject to cooldown/backoff. Flatpak uses explicit
browser links and makes no in-app network requests. v3 Linux portable and Windows
per-user/portable builds can download and stage an update automatically; system
packages retain package-manager ownership. macOS follows the private installation
rules above. Development candidates run but do not auto-install updates.
OpenPaint never forces an editor restart to update.
See [release checks and privacy](PRIVACY.md#release-check-disclosure).
