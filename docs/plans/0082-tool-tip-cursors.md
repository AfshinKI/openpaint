# Fix: drawing and sampling at tool tips

Status: local validation passed; protected review pending
Feature IDs: F01

Acceptance: pencil, brush and eyedropper place their action hotspot at the visible
icon tip, without a detached crosshair. White contrast edging remains. Hotspots
stay in logical pixels at scaled displays; Space/middle/right pan restores the
same cursor. Other tools retain their crosshairs. Saved pixels and history are
unchanged by cursor selection. Validate shell cursor and pointer tests plus scale
checks; then submit this independent slice for protected review.

Qt 6.12.0 Debug build, shell toolCursorsAndIndicators/toolIconCursors at 100%
and 125%, canvas suite, formatting and repository checks pass. The synthetic
cursor capture was inspected: detached crosses remain only on other tools.
Native compositor cursor appearance remains a release desktop check.
