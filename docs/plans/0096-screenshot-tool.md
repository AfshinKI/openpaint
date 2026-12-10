# Screenshot capture from the Image toolbar

Status: implementation on the 3.1 editing branch. Feature F28, with F08 and F12. Milestone M4.

## Outcome and acceptance

- Open Screenshot in the Image group. The drawing window gives way to a small
  toolbar with always-visible controls, the editor theme, and glass where supported.
  Choose an area, one monitor, or all monitors, with an optional delay.
- An outline appears directly on the desktop. Start an area on any monitor
  or span a boundary. Ctrl+C copies the area and pastes it into the drawing.
  All monitors starts capture directly. Monitor shows a small thumbnail for
  each display. Names are available to screen readers. Clicking a thumbnail
  starts capture. Escape cancels a pending capture.
- By default a capture pastes into the canvas at the visible origin and preserves
  the clipboard. A separate control enables clipboard copying. Choosing a new
  layer opens the Layers panel. Undo reverses the paste, layer creation and growth.
- Clipboard-only leaves the drawing untouched. A refused permission or failed
  capture returns to the editor. Capture creates no screenshot files.
- Exercise selection by mouse and keyboard, multi-monitor offsets, display
  scale, clipboard delivery and document history using generated pixels.
- On a three-monitor desktop, present the toolbar promptly and accept a new
  area on any display as soon as it appears. A quick second capture should
  reuse the selection windows. Closing the picker must release desktop input.

## Platform behavior

Windows, macOS and X11 capture monitor pixels through Qt. On Wayland and in
Flatpak the desktop portal authorizes the monitors to share. Area and All
monitors use one frame per approved output. Choosing Monitor first reads a
thumbnail from each approved output and releases the PipeWire readers. The
temporary portal session stays open while the user chooses. Selecting a tile
reads a fresh, full-resolution frame from that display and closes the session.
Cancellation also closes the session. OpenPaint hides its toolbar and outlines
before reading previews or the final screenshot.
On X11 without a compositor, a shaped outline leaves the desktop visible and
an input-only window handles dragging and monitor selection.

Wayland fullscreen surfaces obscure other windows. OpenPaint therefore uses
a separate XWayland picker when it can match the display layout. Hovering over
the button, focusing it with the keyboard, or pressing it can start the helper
in the background. It waits for activation before opening windows or receiving
capture settings, and exits after two seconds if unused. If that picker
is unavailable, the native Wayland toolbar accepts an exact rectangle in logical
desktop coordinates, a monitor from the display list, or the whole desktop.
On layer-shell compositors with `slurp` installed and compositor coordinate
units, **Pick area** accepts a pointer drag and returns signed coordinates. Its
transparent overlay allows the desktop to remain visible during selection.
Escape returns to the toolbar with the previous area.
Selecting Monitor requests permission for its previews. Area and All monitors
request permission when capture starts. The standard Wayland
Screenshot portal returns a file URI and cannot supply just selection coordinates.
[Wayland fullscreen protocol](https://wayland.app/protocols/xdg-shell#xdg_toplevel:request:set_fullscreen)
and [Screenshot portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html).
The optional selector accepts a format string for coordinate output.
[slurp manual](https://github.com/emersion/slurp/blob/master/slurp.1.scd).

GNOME's area selector and screen mode informed the controls. OpenPaint uses the
destination selected in its own toolbar.
[GNOME screenshot help](https://help.gnome.org/gnome-help/screen-shot-record.html).

## Reference investigation

REA MCP 7.0.0 statically analyzed the screenshot module from the installed
GNOME Shell 46.0 on Ubuntu 24.04. It identified the stage snapshot in
`ScreenshotUI.open`, the area and screen mode controls, the capture-button and
keyboard handlers, and the PNG clipboard output. The analysis did not acquire
a desktop image. The module SHA-256 was
`7a5bbdee0adcdea4426e84900ee05b41b0fab02fc6c7b852ebc29e9102bea645`.
The capture UI and implementation here are original OpenPaint code.
[REA](https://github.com/morluto/rea) and
[GNOME Shell 46 screenshot module](https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/46.0/js/ui/screenshot.js).

## Verification

Generated tests exercise cropped pixels across display boundaries, source
resolution and transparency, canvas expansion and one-step undo, clipboard-only,
cancellation and a drawing replaced during selection. On a private X11 display
the capture backend read two generated full-screen windows at 125% scale.
A private D-Bus and PipeWire setup returned a generated 128 × 64 frame through
a portal-authorized descriptor and closed the session. The same source worked
with the staged portable client modules.

A private portal and a generated 320 × 240 PipeWire video source exercised
the monitor chooser with a single permission grant. The first remote produced
a 213 × 160 preview. Opening another remote on the same session after choosing
the monitor returned a fresh 320 × 240 image with changed pixels. Cancellation
and attempts to select an unshared output closed the session before a second
read.

The installed GNOME screen-sharing portal on a private nested Mutter 46
desktop displayed one consent dialog. Sharing the generated 1280 × 800
display produced a 240 × 150 thumbnail of blue stripes. The fresh screenshot
showed the fixture's later red phase at full resolution. The portal closed
the session after capture.

On the isolated GNOME 46 desktop, repeated clicks took about 113 ms to show a
fresh XWayland helper's first frame. With the pointer resting on the Screenshot
button before the click, six release-build runs presented the toolbar in
12–27 ms after button release. The unused-helper test checks silent expiry
without a capture request and verifies an active picker outlives its
preparation timeout.

In a separate GNOME Wayland test, the XWayland picker rendered both expected
fixture colors in its thumbnail. Clicking the tile pasted the newer pixels;
Undo restored the drawing. Denying the preview produced a monitor icon and
Cancel preserved the document. A two-display gallery fixture checks painted
pixels in both thumbnail tiles against their respective sources.

Two independent Qt 6.12.1 applications on a nested GNOME Mutter 46 compositor
confirmed that a hidden Wayland client could lose a clipboard write. Restoring
the capture window and waiting for keyboard focus allowed the other application
to paste the new image. The controller retains the image during that handoff.

On private X11 screens, repainting a generated window changed the pixels
inside the open selection immediately. Native XTEST events dragged an area,
switched modes and pressed Capture. The pasted image matched the generated
desktop pixel for pixel on bare Xvfb and at 200% scale with xcompmgr. The
two-screen test also dragged across the display boundary and switched the
outlined monitor. The shell restored normal, maximized and fullscreen editor
windows. A 480 × 360 logical screen accommodated all capture controls.

The output tests cover the previous clipboard contents with copying off,
explicit clipboard copies with both canvas destinations, and clipboard-only.
On two independent X11 displays, a native pointer drag and Ctrl+C on the
second display returned its exact global rectangle and requested both outputs.
With Blur My Shell enabled in a private GNOME session, the toolbar retained
glass and the fullscreen utility outline remained clear. A changing stripe
pattern matched inside and outside the outline and across the pasted image.
The native Windows primary-screen fixture uses its own generated image.
Physical macOS screen-permission and mixed-display walkthroughs require a
desktop session.

With XWayland disabled on a nested GNOME 46 desktop, the native toolbar exposed
editable area coordinates. With Blur My Shell enabled for OpenPaint, ten samples
of 2,000 pixels outside the toolbar retained the exact alternating fixture colors.
Native pointer and key events set all four fields and committed a new width with
Ctrl+C. A generated frame produced a 234 × 76 clipboard image and an undoable paste.

On Sway 1.9, two private 1024 × 768 outputs ran without XWayland. The
compositor displayed a 594 × 194 floating toolbar. Escape cancelled a
slurp 1.5 area drag. A second drag on the output at (−1024, −64) selected
183 × 118 at (−969, 26). Ctrl+C pasted and copied a generated frame at
the selected dimensions. A separate test checks cross-monitor rectangles,
desktop gaps, invalid coordinates and arithmetic bounds.

In paired Release runs on a private GNOME X11 desktop with three 2560 × 1440
screens and Blur My Shell enabled, the first toolbar frame took 99–104 ms,
compared with 145–163 ms before the change. Repeat opens took about 34–36 ms,
down from 91–103 ms. These are fixture measurements. The window cache released
all three selection windows after ten seconds of inactivity. The bare and
composited X11 tests reopened the cached selection and checked the pasted
desktop pixels after a native pointer drag.
