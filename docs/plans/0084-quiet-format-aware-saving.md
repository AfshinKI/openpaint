# Feature: quiet format-aware saving

Status: local validation passed; protected review pending
Feature IDs: F15

## Behavior and implementation

Save As accepts a filename without an extension and encodes the selected format.
Keep the exact native/portal destination; never append a suffix after permission
is granted. Explicit mismatched extensions still report failure. Extensionless
OpenRaster files reopen by signature and retain project save semantics. Export
success and routine metadata notices no longer open modal messages. Actual failures
and unsaved-work/overwrite protection remain visible. No new network access.

## Acceptance

- [x] Extensionless PNG/OpenRaster save, reopen and repeated save preserve pixels/layers.
- [x] All selected export formats encode successfully without an extension.
- [x] Mismatched extensions and failed saves preserve existing files and dirty state.
- [x] Export success produces no modal notice and never marks the drawing saved.
- [x] QML passes selected formats; failures and unsaved-work prompts still operate.

## Validation and handoff

Qt 6.12.0 Debug build and layers/image-io/editor/shell suites pass, including
extensionless PNG/ORA repeated saves/reopen and all five copy encodings. Formatting,
zero-warning QML lint and repository checks pass. The Open dialog includes All files
for extensionless documents. Native portal interaction remains a release check.
Next: protected PR review.
