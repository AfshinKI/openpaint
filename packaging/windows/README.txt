OpenPaint for Windows x64

Portable: extract the entire ZIP, then run openpaint.exe. Keep the launcher, app/ runtime and
metadata together. The application uses normal per-user Windows settings.
Installer: installs for the current user without administrator privileges.
Save your artwork and close OpenPaint before installing a newer version.
Uninstall removes installed application files, not your separately saved artwork.

This build is not Authenticode signed. Compatible automatic updates are staged
in versioned folders beside the launcher. The original app/ runtime is retained
for rollback. Updates activate on the next launch; no running editor is restarted.

Runtime dependencies
- Qt 6.12.1: LGPL/GPL components; corresponding sources and license notices ship
  in the matching windows-sources-and-notices archive.
- libarchive: BSD-style license. zlib: zlib license. See licenses/.
- Visual C++ runtime: only app-local CRT DLLs from Visual Studio's designated
  redistributable directory are included. Redistribution is governed by the
  Microsoft Visual Studio license and redistributable terms:
  https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files
- The Windows Universal CRT and system libraries are supplied by Windows.

No Microsoft Paint code, icons, fonts, or screenshots are included.
