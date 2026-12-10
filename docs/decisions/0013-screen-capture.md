# ADR 0013 — capture still images in memory

Status: accepted for the 3.1 editing branch. Date: 2026-12-10.

## Context

A screenshot may contain private desktop content. An area can span screens
with different resolutions and scales. The editor and the capture toolbar must
be absent from the acquired frames.

## Decision

Capture after tool windows are hidden. Use the Qt screen backend on Windows,
macOS and X11. macOS checks Screen Recording permission before acquiring
pixels. On Wayland and in Flatpak, request monitor sources from the ScreenCast
portal and consume one local PipeWire frame per authorized stream. Native
permission dialogs retain control of which monitors the user shares.

Describe the monitors without reading pixels when opening the toolbar. Show
a transparent, screen-sized selection surface on each physical display. Use
the same geometry to validate the authorized monitors and crop the captured
image. On X11 without compositing, shape the visible window to the outline and
receive gestures through an input-only window. Write the clipboard only when
the selected output requests it. For canvas destinations, publish a single
undoable paste at the saved viewport origin. A stale drawing or a failed paste
preserves the drawing. When copying was requested, the completed screenshot
is still available on the clipboard.

Wayland fullscreen windows must obscure underlying applications. When XWayland
is available, run the same toolbar and outline using the X11 window roles.
Exchange configuration, geometry and downsized thumbnails over the picker's private pipes.
While the thumbnail chooser is open, retain the portal grant. Release the
preview readers after sampling, then use the same grant for a fresh frame
from the selected display. Cancellation closes the session.
Render against the editor's monitor layout so the native editor can use the
returned rectangle directly for the permitted portal capture. If the output
layouts cannot be matched, the native toolbar accepts exact coordinates.
[Wayland fullscreen surface semantics](https://wayland.app/protocols/xdg-shell#xdg_toplevel:request:set_fullscreen).

## Consequences

Linux builds require Qt DBus and PipeWire. The stream-based path avoids the
file URI returned by the screenshot portal. Desktop permissions, clipboard
ownership and display scaling need platform-specific validation. On Wayland,
the controller waits for keyboard focus on a visible app window before setting
the clipboard. The portable Linux bundle ships its matching PipeWire client
modules, and the Ubuntu DEB uses system packages. REA is a
development research tool and is separate from the shipped application.

[ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html)
and [capture acceptance cases](../plans/0096-screenshot-tool.md).
