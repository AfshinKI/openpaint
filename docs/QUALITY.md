# Quality and validation

Current checks cover repository content, layered document/history, image/project
codecs, controller lifecycle, release-check policy, blur support and the native
editor UI. Automatic update installation is not implemented.

## Check selection

| Change | Required evidence |
| --- | --- |
| Documentation/templates | Repository checks; inspect rendering and factual/status claims |
| Tooling/check scripts | Focused positive and negative tests; repo checks |
| Document/tool/command | Qt unit tests: normal, boundary, undo/redo, cancellation |
| File/project codec | Round-trip and malformed/oversized input; original survives failure |
| UI/input | Relevant Qt Quick tests, manual keyboard checks, synthetic screenshots |
| Worker/render code | Revision/race/lifetime tests, sanitizers, relevant benchmarks |
| Network/updater | Fake transport/clock/filesystem, adversarial cases in RELEASES.md |
| Packaging | Install, launch, save, upgrade, uninstall on clean target environments |

Run targeted checks first, then the affected full suite. Record what actually ran;
don't repeat unrelated suites without a reason. Never accept empty test discovery
as evidence that application behavior passes.

## Fixture and comparison rules

Generate small deterministic images (gradients, alpha edges, shapes, noise) with a
fixed seed. Store provenance beside any third-party fixture. No real user artwork
or private photos. Pixel-exact comparisons apply to deterministic core operations;
fonts, platform rasterization, and scaling use documented tolerances and separate
manual review. Fix locale/font/test environment before comparing UI captures.

Every durable editing command gets apply → undo → redo equivalence checks. Test
dirty state at the saved revision, history trimming, and branches after undo. File
tests include truncated files, bad dimensions, unexpected metadata, failed writes,
disk full, invalid color profiles, and import/export alpha conversion.

Headless tests use an offscreen Qt backend where appropriate. They do not replace
real Wayland/X11, clipboard/portal, GPU fallback, accessibility, stylus, or print
tests. Prefer public control interfaces and stable test IDs to coordinate clicking.

## Initial limits and performance targets

These are targets. [M1 measurements and limitations](plans/0009-m1-closure.md)
record actual results, including the strict frame-budget miss. At M1, record a reproducible machine
profile (CPU, RAM, GPU/driver, compositor, Qt version, scale) without serials,
private names, or paths. Baseline: contemporary 4-core x86_64, 8 GiB RAM, integrated
graphics, SSD, 1920×1080 display at 60 Hz. Name exact hardware when measured.

| Scenario | Initial target |
| --- | --- |
| Warm start to editable blank document | < 1 second on recorded reference machine |
| 2048×2048 brush drag, one layer | p95 frame time ≤ 16.7 ms; input-to-visible p95 ≤ 32 ms |
| Pan/zoom a 4096×4096 document with eight raster layers | p95 frame time ≤ 33 ms |
| Long fill/load/save | GUI responsive; progress visible if operation exceeds 250 ms |
| Undo memory | Default history budget 256 MiB; trim oldest commands safely |

Use monotonic instrumentation and at least 30 measured repetitions after warm-up
for discrete operations. Record frame/input traces for sustained strokes; report
percentiles and environment. Document regressions, rather than tuning tests to pass.

The 3.1 import envelope is 32,767 pixels per dimension and 100 million pixels
total. The estimated document working-set target is 1 GiB including decoded layers. Estimate
before allocation, account for temporary buffers and undo, and allow stricter
limits on low-memory systems. A single operation larger than the undo budget
must warn before committing or refuse; it must not silently become non-undoable.
Revisit limits with measurements and a documented decision, not arbitrary removal.

## CI progression

Today: Python content checks and native shell builds/tests run on every PR/push,
with read-only tokens. CI covers GCC 13 Debug, Clang 18 Release and ASan/UBSan with
Qt 6.12.1, formatting and QML lint. Packaging CI builds AppImage and restricted
Flatpak, Ubuntu DEB and Apple silicon DMG review artifacts. Ordinary PR/push
runs do not publish releases; explicit release dispatch promotes only checked
artifacts. macOS CI also runs Cocoa/Metal input/render and native glass tests. Dependabot checks workflow dependencies weekly.
The GCC Debug lane additionally runs the shell suite on isolated X11/software at
100%, 125%, 150% and 200% scale. Xvfb prevents live-desktop pointer interference;
it is not compositor, GPU or physical-device validation. Tests synchronize and
grab the rendered window before coordinate actions instead of requiring an extra
frame when the requested state may already have rendered.
Layer project tests cover bounded ZIP/XML rejection, round-trips and failed atomic saves.
Dedicated parser fuzz targets with bounded corpora remain a later M3 gate. M4 adds representative UI smoke
tests. M5 adds artifact and updater gates. Sanitizers run in separate compatible
jobs; known external-library exceptions must be narrow and documented.

## Manual release walkthrough

Start clean; create a drawing, resize, select/copy/paste, add text and shapes, add
layers, undo/redo, export PNG/JPEG and save/reopen `.ora`. Check light/dark, scaling,
keyboard navigation, clipboard between apps, file portals and offline behavior on
the release platforms. Test manual package replacement after saving and closing
the app. Use generated files only and record actual results.

Crash recovery, pressure input, printing, full Orca certification and signed
automatic upgrade/failure handling belong to future roadmap gates. Do not count
them as passing v2 behaviors or deliberately crash a user session with unsaved work.

Review image metadata, diagnostics, binary paths, license inventory, known bugs,
and all advertised features before a stable release. See [ROADMAP.md](ROADMAP.md)
for the gate; a checklist with unchecked items is not a release approval.

Layered editing caps the stack at 32 layers and 800 MiB of logical RGBA data.
The 256 MiB undo budget includes retained pixels, tile differences and structural
metadata. Test large images through open, layer creation, editing, undo, save and
reopen, and record peak memory for the complete process. Archive entry counts,
dimensions, entry sizes and aggregate expansion remain bounded. See the
[3.1 decision](decisions/0012-large-raster-edits.md) for measurements and remaining limits.
