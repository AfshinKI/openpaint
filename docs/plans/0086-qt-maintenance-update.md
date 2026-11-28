# Release prerequisite: Qt 6.12.1 maintenance update

Status: merged in PR #92; release evidence in plan 0087

The 2026-11-28 pre-release dependency review found Qt 6.12.1, published November 24,
with security fixes in qtbase, qtdeclarative and qtsvg, all used by OpenPaint.
See the [official release notes](https://code.qt.io/cgit/qt/qtreleasenotes.git/about/qt/6.12.1/release-note.md).
Update the native CI/packaging SDK and source manifests together. Preserve the
Qt 6.8 API floor, checksum enforcement and all existing CI gates. Flatpak retains
its pinned distribution runtime; no unreviewed runtime replacement is implied.

Acceptance: official source checksum endpoints match downloaded archives; local
native build/tests and formatting/lint pass; Linux/macOS packaging and lifecycle
CI pass. Historical evidence stays labeled with the SDK originally tested.
Official per-archive SHA-256 endpoints supplied all five source pins. The isolated
Linux SDK installed successfully. Release build and all 20 CTest suites pass
(78.37 s); all 44 Python tooling tests, C++/QML formatting, zero-warning QML lint
and repository checks pass. Existing staged libarchive headers and system runtime
were supplied explicitly; no system dependency was installed or replaced.
Full source-download verification and macOS/Linux package/lifecycle checks remain
hosted CI gates. Next: protected PR review and validation of the integrated release.

## Integrated release status

Included in protected [PR #92](https://github.com/AfshinKI/openpaint/pull/92),
with passing Linux/macOS native, package and lifecycle CI. Earlier pending-review
notes above describe the feature checkpoint. [Release plan 0087](0087-release-2.2.0.md)
records final validation and distinguishes remaining manual platform limits.
