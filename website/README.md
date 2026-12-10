# Project website

The OpenPaint product page is plain HTML/CSS, licensed under GPL-3.0-or-later.
It uses the original app icon and generated project screenshots. Image provenance
is documented in [the asset notes](../docs/assets/README.md). The three stroke
illustrations are original SVG examples, not captured brush output.

## Preview

Run `python3 tools/build_site.py` from the repository root, then
`python3 -m http.server 8000 --directory build/website` and open the local server.
There are no package downloads, external fonts, JavaScript, cookies or analytics.

## GitHub Pages

For a new repository or a reset Pages configuration, select **Settings → Pages → Build and deployment →
Source → GitHub Actions** in the repository. The Project website workflow stages
only the page, selected assets and license; it does not publish the repository
or documentation directory. PRs build but cannot deploy. Main-branch updates to
website inputs deploy through the `github-pages` environment. Restrict that
environment to main in repository settings.

If Pages was not enabled when the main workflow ran, enable it and manually run
Project website on main. The project deployment URL is
<https://afshinki.github.io/openpaint/>; verify the successful deployment before
advertising a new deployment. The v2.2 deployment succeeded and the public page was visually checked at desktop
and 390×844 mobile viewport sizes; see [release evidence](../docs/plans/0087-release-2.2.0.md).
Repository settings are not changed by adding the workflow.

Download links point to the latest GitHub release rather than fixed filenames.
Update page claims when the shipped feature scope changes. Check desktop and
narrow layouts, FAQ keyboard behavior, and relative asset paths before merging.

## Release maintenance

Follow the [release checklist](../docs/RELEASES.md#website-and-readme-release-checklist).
`release.json` records the application version, source commit and screenshot set.
The build rejects a version mismatch with CMake; repository CI runs that check.
Capture filenames identify the verified source release version. Clearly distinguish isolated release-build harness captures from installed-executable captures. Record the
exact rendering conditions in the asset provenance notes; use glass enabled at
40% surface opacity and a staged original backdrop in light and dark mode.
Crop away the surrounding desktop and use transparent rounded outer corners.
Keep plain copy, rounded controls and soft translucent surfaces; preserve contrast
and visible keyboard focus. App screenshots remain real captures, not mockups.
A matching version number is not proof of accurate images: inspect every capture.

## v3.0 release preview

The page uses 23 v3.0.0 captures from source
`6d1b1954449d1c466402df570d692ba999b55f5d`; see [image provenance](../docs/assets/README.md).
The screenshots show the final eraser controls, brush/layer settings and supported
formats with generated artwork. Windows has installer and portable guidance.
Final native checks and stable publication remain recorded in
[the v3 release plan](../docs/plans/0088-version-3.md).

The staged page was visually checked at 1440×1000 and 390×844, including the
Windows download guidance and keyboard-operated Updates FAQ. No horizontal
overflow, broken loaded images or invalid internal anchors were found.

## v3.1 release preview

The 3.1 preview shows the live brush sample, selection rotation, caption border,
Paste as New Layer and a connected radial fill. The gradient example changes
only the sun in the layered landscape. The download buttons continue to use
GitHub's latest stable release. [Capture provenance](../docs/assets/README.md)

The screenshot section shows the standalone live capture toolbar in both themes
(555 × 92), with Canvas selected and Copy to clipboard off. The 1600 × 1200
area preview stages the real toolbar and the draggable outline over a generated
landscape. The toolbar and selection appear together when the tool opens.
The 555 × 180 monitor chooser shows two small screen previews. The mountain
landscape and sailboat are generated fixtures for two different displays.

The 1440 × 1000 desktop and 390 × 844 mobile previews were visually checked in
Chromium. Both layouts fit the viewport, all screenshots loaded, in-page links
resolved and the FAQ opened with Enter. The build and the release-manifest
regression test passed. Public deployment verification follows publication.
