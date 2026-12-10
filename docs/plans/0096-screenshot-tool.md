# Screenshot capture from the Image toolbar

Status: implementation on the 3.1 editing branch. Feature F28, with F08 and F12. Milestone M4.

## Outcome and acceptance

- Open Screenshot in the Image group. The drawing window gives way to a small
  toolbar. Choose an area, one monitor, or all monitors, with an optional delay.
- Select a rectangle across the captured desktop or select a monitor. Escape
  restores the editor and preserves its document and the existing clipboard.
- A successful capture copies the image to the system clipboard. By default it
  also pastes at the visible canvas origin. Choosing a new layer opens the
  Layers panel. Undo reverses the paste, including layer creation and growth.
- Clipboard-only leaves the drawing untouched. A refused permission or failed
  capture returns to the editor. Capture creates no screenshot files.
- Exercise selection by mouse and keyboard, multi-monitor offsets, display
  scale, clipboard delivery and document history using generated pixels.

## Platform behavior

Windows, macOS and X11 capture monitor pixels through Qt. On Wayland and in
Flatpak the desktop portal authorizes the monitors to share for one frame;
the app releases the stream after acquiring the frame. The region chooser
works on a frozen image so no toolbar or selection decoration is pasted.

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

Two independent Qt 6.12.1 applications on a nested GNOME Mutter 46 compositor
confirmed that a hidden Wayland client could lose a clipboard write. Restoring
the capture window and waiting for keyboard focus allowed the other application
to paste the new image. The controller retains the image during that handoff.

The native Image-button workflow also matched every pixel of a generated
desktop after hiding OpenPaint at 125% and 200% X11 scale. In both runs the
editor restored normal, maximized and fullscreen windows. The nested Wayland
workflow exercised the toolbar, clipboard, canvas and layer destinations.
Platform CI contains a native Windows primary-screen fixture that draws its
own test image. Physical macOS screen-permission and mixed-display walkthroughs
require a desktop session.
