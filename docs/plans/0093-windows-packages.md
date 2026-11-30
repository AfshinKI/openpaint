# Feature: Windows x64 installer and portable archive

Status: in progress; native Windows CI evidence pending
Feature IDs: F25
Milestone: v3 requested scope

## User outcome and scope

A Windows x64 Qt desktop build with a per-user installer and portable ZIP, both
containing the same audited application/runtime bytes. Linux and macOS outputs
remain required. Windows automatic update installation is a separate open backend
requirement; initial packaging does not claim it exists. No installer or executable
is Authenticode-signed in this lane; no credentials are stored in the repository.

## Behavior

The installer uses the user's local Programs directory, adds a Start-menu shortcut,
and includes uninstall support. It requires no elevation, changes no associations,
downloads nothing and never terminates the editor or restarts Windows. Users save
and close OpenPaint before upgrading. The ZIP runs after extraction with no install
step. Application settings still use Qt's user configuration location.

## Implementation

Windows Server 2022 hosted CI uses MSVC 2022, Qt 6.12.1, pinned vcpkg sources for
minimal libarchive/zlib, and the runner's Inno Setup 6.7.1. windeployqt stages Qt/QML
plugins. Only designated Visual C++ redistributable CRT DLLs are copied locally,
never arbitrary compiler-directory DLLs. Runtime files, corresponding open-source
archives, notices, versions and hashes are inventoried. Release promotion requires
Windows tests/package lifecycle and provenance/checksums alongside every prior gate.

Reference documentation: [Qt deployment](https://doc.qt.io/qt-6/windows-deployment.html),
[Microsoft redistributable directories](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files),
[runner inventory](https://github.com/actions/runner-images/blob/main/images/windows/Windows2022-Readme.md),
[Inno architecture selection](https://jrsoftware.org/is6help/topic_setup_architecturesallowed.htm).

## Acceptance cases

- [ ] MSVC build, QML lint and complete applicable application tests pass on Windows.
- [ ] Audits find required Qt/QML, TIFF/ICO/WebP, print support, libarchive/zlib and CRT.
- [ ] ZIP launches from an extracted directory with development paths removed.
- [ ] Per-user install, same-version reinstall and uninstall complete without deleting user artwork.
- [x] Release staging rejects missing/tampered Windows artifacts or mismatched source provenance.
- [ ] Windows desktop draw/save/reopen, print and native file-dialog evidence is recorded.
- [ ] Windows automatic update backend is implemented and validated before claiming v3 automatic updates on Windows.

## Validation and evidence

No Windows host is attached to this local task. Python tooling tests can run here;
MSVC/installer/native application validation must run in the added Windows CI lane.
No build or installer result is claimed until its recorded run passes.

## Progress and handoff

- [x] Packaging implementation and tooling tests.
- [ ] Run Windows CI and fix observed failures.
- [ ] Record native desktop and upgrade evidence before release review.

Local validation: four Windows packaging tests and four release staging/publication
tests passed, including required runtime inventory, ZIP layout, injected version
rejection, debug/path/link rejection and missing/tampered Windows artifacts.
Repository checks and YAML/Python/JSON syntax checks passed. Windows native jobs
have not run yet. Dependencies use a release-only v143 triplet with path mapping
and filename-only PDB references; these checks must pass on the actual CI build.

Initial PR #94 run 46329013297 reached the Windows runner but failed before
compilation because nested cmd.exe quoting broke the Visual Studio path.
The build now invokes Microsoft's documented Launch-VsDevShell.ps1 directly;
a rerun is required. This was infrastructure setup, not native application evidence.
