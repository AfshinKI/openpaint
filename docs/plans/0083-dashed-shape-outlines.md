# Feature: dashed shape outlines

Status: local validation passed; protected review pending
Feature IDs: F05

## Behavior and implementation

Shape Outline offers No outline, Solid outline (default) and Dashed outline.
The setting affects live shape previews and rasterizes through the existing C++
shape renderer; fill, color, width and opacity retain their semantics. Shape
options exposes the same choice. Cancel leaves artwork intact; Apply is one undo
step. No file format changes or network access.

## Acceptance

- [x] Solid and dashed produce continuous and interrupted strokes respectively.
- [x] Fill and opacity work with dashed outlines; disabled outlines ignore style.
- [x] Live style switching, cancel, commit and undo/redo preserve exact pixels.
- [ ] Menus are keyboard accessible and indicate the active choice.

## Validation and handoff

Qt 6.12.0 Debug build, document/editor suites, shell dashedOutlineMenu, C++/QML
formatting, zero-warning QML lint and repository checks pass. Keyboard navigation
and light/dark screenshots remain release UI checks. Next: protected PR review.
