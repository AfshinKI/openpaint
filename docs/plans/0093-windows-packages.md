# Feature: Windows x64 installer and portable archive

Status: in progress; package cleanup verification pending
Feature IDs: F25
Milestone: v3 requested scope

## User outcome and scope

A Windows x64 Qt desktop build with a per-user installer and portable ZIP, both
containing the same audited application/runtime bytes. Linux and macOS outputs
remain required. The Windows automatic update backend and native bootstrapper are
implemented in this PR, with native validation pending. No installer or executable
is Authenticode-signed in this lane; no credentials are stored in the repository.

## Behavior

The installer uses the user's local Programs directory, adds a Start-menu shortcut,
and includes uninstall support. It requires no elevation, changes no associations,
downloads nothing and never terminates the editor or restarts Windows. Users save
and close OpenPaint before upgrading. The ZIP runs after extraction with no install
step. Application settings still use Qt's user configuration location.

The package root contains a native launcher and installation metadata; editor/Qt
runtime files live in `app/`. Updates select a versioned runtime beneath
`.openpaint-updates/`, retaining the original runtime for rollback. The launcher
forwards Unicode arguments and waits for the child, including `--version`. Manual
reinstall resets update selection after successful installation. Setup/uninstall
hold a maintenance mutex, refuse active editors and reject reparse points in the
installation ancestry and runtime/update trees. Uninstall removes generated update
slots, not saved artwork.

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

- [x] MSVC build, QML lint and complete applicable application tests pass on Windows.
- [x] Audits find required Qt/QML, TIFF/ICO/WebP, print support, libarchive/zlib and CRT.
- [x] ZIP launches from an extracted directory with development paths removed.
- [x] Per-user install, same-version reinstall and uninstall complete without deleting user artwork.
- [x] Installer and uninstaller refuse active editors, concurrent maintenance and
      installation-root, ancestor and update-folder junctions.
- [x] Release staging rejects missing/tampered Windows artifacts or mismatched source provenance.
- [ ] Windows desktop draw/save/reopen, print and native file-dialog evidence is recorded.
- [ ] Windows automatic update backend is implemented and validated before claiming v3 automatic updates on Windows.

## Validation and evidence

No Windows host is attached to this local task. Python tooling tests can run here;
MSVC/installer/native application validation must run in the added Windows CI lane.
No build or installer result is claimed until its recorded run passes.
Native CTest coverage includes `windows-launcher-arguments`,
`windows-launcher-lifecycle` and `windows-updates`. The generated probe lifecycle
checks argument/exit forwarding, first-frame health acknowledgement, rollback and
version leases without launching a real artwork document. Package lifecycle smoke
also runs the real deployed editor with SDK search paths removed.

## Progress and handoff

- [x] Packaging implementation and tooling tests.
- [ ] Run Windows CI and fix observed failures.
- [ ] Record native desktop and upgrade evidence before release review.

The Windows test environment now points Qt's offscreen FreeType backend at the
runner's existing system fonts. This does not copy fonts into the repository or
packages; deployed-package smoke tests remove this test override and use the
native Windows platform. Qt 6.12.1's [offscreen backend](https://github.com/qt/qtbase/blob/v6.12.1/src/plugins/platforms/offscreen/qoffscreenintegration.cpp#L64-L73)
and [font-directory selection](https://github.com/qt/qtbase/blob/v6.12.1/src/gui/text/qplatformfontdatabase.cpp#L361-L370)
establish the missing setup; the next native run must show whether it resolves
the observed text assertions.

The PNG failure fixture now makes the existing file read-only on Windows,
preserving the parent-directory permission case on Unix. Windows explicitly
[ignores the read-only attribute on directories](https://learn.microsoft.com/en-us/windows/win32/fileio/file-attribute-constants).
Both paths retain the same failed-save/original-bytes assertions and restore the
original permissions. The Linux PNG suite passed after this adjustment; Windows
acceptance remains pending rather than inferred from the documentation.

Local validation: four Windows packaging tests and four release staging/publication
tests passed, including required runtime inventory, ZIP layout, injected version
rejection, debug/path/link rejection and missing/tampered Windows artifacts.
Repository checks and YAML/Python/JSON syntax checks passed. Windows native jobs
now pass compilation, style/lint, all 26 CTests and the installer/portable
lifecycle assertions. Final generated-fixture cleanup remains open as recorded below.
Dependencies use a release-only v143 triplet with path mapping
and filename-only PDB references; these checks must pass on the actual CI build.

Initial PR #94 run 46329013297 reached the Windows runner but failed before
compilation because nested cmd.exe quoting broke the Visual Studio path.
The build now invokes Microsoft's documented Launch-VsDevShell.ps1 directly.
Run 46329690657 passed that setup, then aqt 3.3.0 failed to resolve the new
Windows compiler-specific Qt repositories. Windows tooling now pins upstream
aqt commit `4c759852b1108cc801d8e24979136b895b5155d4`, which includes the
[merged compatibility fix](https://github.com/miurahr/aqtinstall/pull/1000).
An isolated local metadata query using that exact commit successfully listed
Qt 6.12.1 MSVC 2022 archives and the imageformats module. Native build/package
validation still requires the next CI run; setup success is not application evidence.

Run 46331132902 completed Qt/dependency setup and most MSVC compilation, then
stopped in the update-network test because a Windows header macro expanded
`std::min`. The call is now macro-safe. Its compiler diagnostics also showed that
MSVC requires `/experimental:deterministic` to honor `/pathmap`; both application
and dependency builds enable that companion option. Native tests, installer
compilation and package lifecycle checks still await the next successful build.

[Run 46335046174](https://github.com/AfshinKI/openpaint/actions/runs/46335046174)
on commit `0b757d0d9f9c1130c534303c5dda6beb91952dd8` completed dependency setup
and linked `openpaint.exe`. The final shell-test compilation failed because
`psapi.h` preceded its required `windows.h` declarations. The headers now use
separate include groups that preserve the required order under clang-format.
No ignored `/pathmap` warnings appeared in this build. This records application
linking only: native CTest, installer compilation and package lifecycle checks
remain pending until a complete Windows run passes.

[Run 46336478844](https://github.com/AfshinKI/openpaint/actions/runs/46336478844)
on commit `7c3250659412f2a13184f09430bcb4c2642d308a` passed the corrected SDK
header includes, then exposed the SDK's legacy `near` macro in a screenshot
fixture variable. That local image is now named `mountainRidge`; the shell test
also undefines the unused `near`, `far`, `small` and `interface` aliases after the
SDK includes. The remaining `min`/`max` uses are protected by `NOMINMAX`.
The application and other test executables linked; the shell-test object remained
the final build blocker. Native test and packaging evidence is still pending.

[Run 46338010513](https://github.com/AfshinKI/openpaint/actions/runs/46338010513)
on commit `81e6b46e20ebf8c5aa637452cc1066d634d92fd7` compiled and linked all
372 build steps, including the shell tests, and passed QML lint. The next check
reported differences for every QML file. Qt's formatter writes stdout through a
Windows CRT text stream; the checker now formats a temporary copy in place with
explicit Unix newlines and compares its raw bytes, preserving the original and
exact whitespace checks. Five local tooling tests and the real Linux formatter
check passed. Windows style/lint and CTest failures are now collected while the
remaining tests and packaging run for diagnosis; any failure still fails the job.
Compilation failures still stop immediately. Native CTest and package lifecycle
validation remain pending on the next Windows run.

[Run 46339328192](https://github.com/AfshinKI/openpaint/actions/runs/46339328192)
on commit `3b32b252ed1b45925527472a47d41d79eed26aeb` passed compilation,
formatting and QML lint, then passed 20 of 26 native CTests. Failing tests were
`windows-updates`, `updates`, `text`, `png-io`, `shell-text` and
`windows-launcher-lifecycle`. The QtTest failures lacked assertion output, so
Windows test targets now use console execution plus independent per-test text
logs; CI prints and retains those logs and CTest results even after failure.
Packaging reached the dependency audit: the pinned vcpkg zlib deploys `libz.dll`,
while the audit incorrectly required `zlib1.dll`. The required filename now
matches the actual deployed dependency, and all four local Windows package tests
pass. Native assertion diagnosis and successful package lifecycle remain open.

[Run 46341987577](https://github.com/AfshinKI/openpaint/actions/runs/46341987577)
on commit `c369689698f96e2b4ab8c46e0e9ad2405e37b5c7` passed 24 of 26 CTests,
including all editor/text/PNG suites and the native launcher lifecycle. Detailed
logs show printing 6/6, image interchange 20/20 and PNG persistence 26/26, with
no skipped cases. Only the two updater suites failed. Runtime dependency and
privacy audits, native staged-editor startup and portable ZIP creation passed.
Inno Setup 6.7.1 then rejected the unsupported `NativeUInt` script type; its
[registered `DWORD_PTR` type](https://github.com/jrsoftware/issrc/blob/is-6_7_1/Projects/Src/Compiler.ScriptFunc.pas)
now declares the null security-attributes
argument. Other external API declarations use supported `THandle`, `LongInt`,
`LongWord` and `String` types; mutex and path guards are unchanged. Installer
compilation and install/reinstall/uninstall validation still require a passing run.

Installer review found that checking only `app/` and `.openpaint-updates/` would
miss a junction in the installation root or its ancestors. Before traversing
either tree, setup/uninstall now inspect at most 65 lexical directory components
up to the volume root. Reparse points, non-directory components and inspection
failures are rejected; ordinary DOS short-name aliases remain allowed. Generated
lifecycle fixtures replace both the installation root and its parent with
junctions, require installation and uninstall refusal, and compare every target
file hash before restoring the original directory. Native execution is pending.

[Run 46344265741](https://github.com/AfshinKI/openpaint/actions/runs/46344265741)
on commit `8a22a913fe1dbaef3874fd96e8bc55fe1367eff7` passed 25 of 26 CTests and compiled the installer successfully
in 21.110 seconds. Initial installation then exited with code 5 (installation
abort, not the code 7 used for a preparation refusal). Its full setup log was not
retained. Static inspection found a concrete path limit: the longest notice path
was 258 characters in staging and 264 under the unchanged installation fixture;
Inno 6.7.1 uses [plain CreateFile](https://github.com/jrsoftware/issrc/blob/is-6_7_1/Projects/Src/Shared.FileClass.pas)
without a [longPathAware manifest opt-in](https://github.com/jrsoftware/issrc/blob/is-6_7_1/Projects/Src/SetupLdrAndSetup.XPTheme-x86.manifest).
Windows notice files now use short content-hash filenames, with an index mapping
every original archive path and checksum to unchanged bytes. Full source archives
remain unchanged. Setup and uninstall now receive distinct retained `/LOG` files;
nonzero exits print the log tail, and path guards log the exact rejection class
without weakening checks. Six local packaging tests pass, including indexed notice
preservation and retained Unicode failure logs. A new native run must establish
whether the path correction resolves installation and complete all guard cases.

[Run 46346212749](https://github.com/AfshinKI/openpaint/actions/runs/46346212749)
on commit `48bd76b678553f7ea10a10e8b4fde7d74469d4a2` passed all 26 CTests in
125.83 seconds and compiled the installer in 24.031 seconds. Initial setup,
same-version reinstall, update-pointer reset, editor/maintenance mutex rejection,
root/parent/update-directory junction rejection with preserved target bytes,
uninstall with preserved outside artwork, and extracted portable startup all
passed their assertions. The job then failed during temporary fixture deletion
because `qsvgicon.dll` was still locked after smoke-process termination. This is
not a passing packaging job. Smoke teardown now captures handles for the generated
process tree, checks executable paths and process creation time to reject PID
reuse, terminates only that root tree, and waits for every captured process with
a shared 10-second deadline. Canonical paths preserve DOS-alias compatibility;
already-exited processes are accepted. Cleanup then retries only permission
failures for at most 10 seconds; persistent locks and other errors still fail the
job. Sixteen local package tests pass, covering bounded waits, closed handles,
capture failure teardown, already-exited trees, transient-lock removal and
persistent-error propagation. Native confirmation of final cleanup and
completed compliance/inventory artifact creation remain pending.

[Run 46348665680](https://github.com/AfshinKI/openpaint/actions/runs/46348665680)
on commit `e38e39b` passed all 26 CTests in 113.92 seconds. Staged-editor smoke
then failed its new descendant-image ownership check before installer compilation;
the original error did not identify the rejected image. Rejection now reports
JSON-escaped root/child/parent PIDs, queried image, canonical image and canonical
package directory. Static review confirmed that [Python's Windows realpath](https://github.com/python/cpython/blob/3.12/Lib/ntpath.py)
can preserve an input extended path prefix, making aliases fail lexical
containment. A bounded ancestor-directory identity comparison now accepts such
aliases only when they identify the actual package directory; foreign or
uninspectable directories remain rejected. No system-helper exception was added.
Seventeen local package tests pass, including alias identity and rejection
diagnostics. Native evidence must still establish the actual rejected image or
successful teardown and complete packaging; this run is not a packaging pass.

Process-tree review also identified [Windows' retained creator PID behavior](https://devblogs.microsoft.com/oldnewthing/20150403-00/?p=44313):
an older orphan can name a newly reused parent PID. Capture now verifies the root
first and follows an edge only after comparing the child's creation time with its
verified parent's. Older orphan branches are discarded before image inspection;
creation after the snapshot and foreign package images remain errors. Teardown
uses `TerminateProcess` on retained verified handles, stopping supervisors before
their children to prevent replacement launches, and [waits for completion](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-terminateprocess).
It no longer asks `taskkill /T` to reconstruct membership outside that handle set.
Capture failure terminates only the original `Popen` child through its retained
handle and preserves the error. Eighteen local packaging tests pass, including
older foreign orphans beneath both root and editor, their unvisited descendants,
and termination limited to verified handles. Native validation remains pending.

[Run 46350729879](https://github.com/AfshinKI/openpaint/actions/runs/46350729879)
on commit `c810` passed all 26 Windows CTests in 131.72 seconds. Job
`141623444965` then rejected `C:\Windows\System32\conhost.exe` during staged
smoke capture (root PID 1864, child PID 5108, reported parent PID 1992). The
creation-time edge filter above was not yet included in that run, so the log
cannot distinguish an old orphan from a new helper. Foreign-image diagnostics
now include child creation time, verified parent creation time and snapshot time.
No helper allowlist was added. All 18 local package tests and 70 tooling tests
pass; native validation of the prepared filter and exact-handle teardown remains
pending, and packaging is not yet a passing gate.

[Run 46354011187](https://github.com/AfshinKI/openpaint/actions/runs/46354011187),
Windows job `141633816353`, passed all 26 CTests in 115.93 seconds. The new
diagnostics showed a real console-host descendant: root PID 8004, editor PID 7896
created at FILETIME `134404873866702667`, and `System32\conhost.exe` PID 3216
created at `134404873866719242`, 1.6575 milliseconds later. Snapshot time was
`134404873916570199`. This was not an old orphan. Microsoft's [console-host design](https://github.com/microsoft/terminal/blob/main/doc/specs/%23492%20-%20Default%20Terminal/spec.md)
explains why a console application can create this server even with
`CREATE_NO_WINDOW`. The editor target lacked the [GUI executable setting](https://doc.qt.io/qt-6/cmake-get-started.html);
only the launcher had it. The editor now explicitly uses `WIN32_EXECUTABLE TRUE`,
while console test targets retain their logging behavior.

Packaging additionally reads bounded [PE headers](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format)
for both the launcher and editor and requires the x64 GUI subsystem before
startup. Generated GUI, console, truncated, invalid and excessive-offset/header
fixtures pass in all 21 local packaging tests. No foreign-process or system-helper
exception was added. The next native run must verify GUI-entrypoint command-line
output through the launcher's inherited handles, startup and the complete
installer/portable lifecycle before packaging is considered passed.

The same [run 46331132902](https://github.com/AfshinKI/openpaint/actions/runs/46331132902)
on commit `3087fbde29fcdcd46252a9706bfa3fbe1693ef03` passed all 93 macOS arm64
CTest tests and the pre-updater DMG audit/fresh-copy startup. This is separate
platform evidence and does not validate Windows compilation or either platform's
new automatic-update packaging.
