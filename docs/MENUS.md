# Menu and control specification

The shipped [alpha corrections](plans/0028-alpha-ui-polish.md) superseded the
earlier shared custom-palette, Swap-button and left-rail targets. Later v1/v2
revisions appear below; [FEATURES.md](FEATURES.md) records current shipped scope
and [the roadmap](ROADMAP.md#release-progression) indexes superseded decisions.

This is the visual and interaction contract, including explicitly deferred work. It does not
mark features as shipped; [FEATURES.md](FEATURES.md) remains the status ledger.
Static layouts establish placement and visible choices, not runtime behavior,
exact dimensions, hidden submenu contents or keyboard semantics. Items below
remain planned unless the ledger says otherwise.

## Shared layout

Use a compact menu row above the grouped command toolbar. File, Edit and View sit
on the left, followed immediately by quick Save, Undo and Redo actions with a
small separator. The Image and Help menus are removed; image commands remain in the ribbon and
Updates/About are in File. Share is
deferred until desktop sharing is implemented. Place What's new and Settings at the far right. F1 opens About for keyboard access. Window controls remain
native platform decorations, separate from application actions. Core editing needs
no account; an account/profile button is not an OpenPaint requirement.

The command groups run left to right: Selection, Image, Tools, Brushes, Shapes,
Colors, optional intelligent tools, Layers. Use thin vertical dividers and short
captions below groups. Dense icon grids replace rows of text buttons. A selected
tool has a rounded inset background and accent outline. Small chevrons identify
menus; a toolbar-collapse chevron sits at the far right.

Keep the current 112px toolbar, 20px icons in 32px buttons and 24px dense color
targets as OpenPaint sizing tokens, not measurements of another application.
Future groups must fit through deliberate overflow/collapse behavior rather than
shrinking labels. Do not expose decorative buttons for unavailable features.

Menus have rounded dark/light surfaces, a consistent left icon/check column,
left-aligned labels, right-aligned shortcut hints, and submenu chevrons at the
right edge. Separators divide related commands. Highlighted rows are rounded and
inset from the panel border. Disabled actions retain their place with muted text
and icons; they must not look selected. Keyboard focus remains visible.

## File

Preserve this grouping and order when the corresponding capabilities exist:

| Group | Entries, in order | Layout and implementation notes |
| --- | --- | --- |
| Documents | New; Open; Import to canvas; Recent; Save; Save as; Save as project | Import, Recent and Save as are submenu entries. Use familiar document/folder/save icons. Recent is local and clearable. Import modifies the current document through undoable commands. |
| Output | Print; Share | Print has a submenu affordance; its exact entries are not established. Linux output/sharing requires an explicit action and platform integration. |
| Desktop | Set as desktop background | A separate, availability-dependent submenu. Defer until Linux desktop integration is scoped; do not add a dead placeholder. |
| Information | Image properties | Separate from output commands. Ctrl+E is the target shortcut; dialog contents need a feature specification. |
| Application | Exit | Bottom row with a close icon; uses the unsaved-document guard. |

New/Open/Save use Ctrl+N/Ctrl+O/Ctrl+S. Current OpenPaint Ctrl+Shift+S remains Save
As. The layered-project workflow must resolve its shortcut deliberately before
adding Save as project: do not silently reassign the current shortcut or bind two
commands to it. Editable project storage uses the architecture's .ora contract;
this menu is not a promise of proprietary project-format support.

Save-as formats, recent-file presentation, import choices, print options and
properties fields still need individual behavior plans. Failed import/save must
preserve artwork, and New/Open/Exit retain Save/Discard/Cancel handling.

## Edit

The compact clipboard menu orders Cut (Ctrl+X), Copy (Ctrl+C), Paste (Ctrl+V), Paste as New Layer,
then a separator and Copy visible layers (Ctrl+Shift+C). Each row has its own
clipboard-related icon. Undo/Redo remain quick actions in the top row; retaining
accessible menu equivalents in OpenPaint is allowed.

Cut/Paste are undoable edits. Copy visible layers requires a defined compositing
and selection contract in M3. Empty selection/clipboard states disable affected
actions without hiding them. Normal text editing shortcuts continue to work in
text fields. Clipboard ownership, transparency and external-app interchange need
behavioral tests; menu labels alone do not establish those semantics.

## View

| Order | Entry | Presentation |
| --- | --- | --- |
| 1 | Zoom | Magnifier and submenu chevron; exact preset list remains unspecified. |
| 2 | Rulers | Ctrl+R hint; toggle with visible state. |
| 3 | Gridlines | Ctrl+G hint; toggle with visible state. |
| 4 | Status bar | Checkmark when enabled. |
| 5 | Always show toolbar | Checked persistent-toolbar mode, separated from display aids. |
| 6 | Automatically hide toolbar | Alternative to persistent-toolbar mode. |
| 7 | Full screen | Expansion icon and F11 hint, after a separator. |
| 8 | Thumbnail | Small image icon; preview contents, docking and navigation need specification. |

Toolbar modes are mutually exclusive. Auto-hide must retain menu/keyboard access,
restore focus predictably and avoid moving the image in document coordinates.
Do not infer auto-hide timing or thumbnail behavior until tested and specified.

## Selection and image groups

Selection uses a prominent dashed-rectangle icon with a dropdown below it. The
menu order is Rectangle, Free-form, By color (magic wand), separator, Select all (Ctrl+A), Invert
selection, Transparent selection, then Delete (Delete). Rectangle has a rounded
selected row. Invert/Delete may be disabled when no suitable selection exists.
Transparent selection must expose its on/off state when implemented; its pixel
and background-color rules need explicit tests.

The Image group uses two rows: Crop and Rotate above Resize/Skew and Flip,
with an Invert colors contrast icon alongside both rows. Invert colors edits only
the active visible layer, clipped to the selection when present, preserving alpha.
It is one undoable command and is disabled during active edits and workers.
Rotate and Flip each have a direct default action and an adjacent dropdown.
Rotation offers right 90°, left 90° and 180°; Flip offers horizontal and vertical. Plan Crop, Rotate, Flip, Resize/Skew
and background removal against their existing feature IDs. Unlabeled glyphs do
not prove exact commands, angle lists or enabled-state rules. Specify those in the
feature plan before wiring an icon to a command. Background removal stays in M6.

## Tools, brushes and shapes

The Tools group is a two-row, three-column icon grid: Pencil, Fill, Text on the
first row; Eraser, Color picker, Magnifier on the second. Use original symbols and
accessible names/tooltips. Tool options should not force the whole toolbar to
expand in height.

Brushes use one brush icon and a dropdown. The menu is a tall rounded list with
names at left and original sample strokes at right, in this order:

1. Brush
2. Calligraphy brush
3. Calligraphy pen
4. Airbrush
5. Oil brush
6. Crayon
7. Marker
8. Natural pencil
9. Watercolor brush

Samples communicate stroke character and share a common preview width. They must
be generated by OpenPaint or independently authored. This list establishes UI
inventory, not pressure response, blending equations, texture fidelity or default
sizes. Implement each brush with its own input/undo/performance acceptance cases.

Shapes occupy a compact outlined-icon matrix with small overflow/scroll cues and
adjacent outline/fill/style controls. The visible vocabulary includes straight
and curved lines, oval, rectangle, rounded rectangle, polygonal/triangular shapes,
diamond, pentagon, hexagon, directional arrows, stars and speech bubbles. This is
not an exhaustive shape catalog; partially visible items and unlabeled secondary
controls need confirmation. Shape defaults, constrained drawing, stroke/fill
options and preview commit/cancel belong in the implementation plan.

## Colors

Stack two larger color circles to the left of two rows of ten basic
swatches. A third row always shows ten custom slots, with hollow circles for
empty positions. A colorful edit-colors action sits beside the grid; the Colors
caption is below. A filled swatch and an empty slot are distinct states, not
missing UI. Clicking either large circle selects it for color editing: top always
means drawing color, bottom always means background/fill. It does not swap roles.
Basic and filled custom swatches assign the selected circle. Empty slots open a
chooser draft. OK applies and adds a new color to the first empty slot in both
palettes; skip each full palette independently. Right-click or Shift+F10/Menu
provides explicit slot replacement. No Swap button is needed.

The rounded Edit colors dialog has a large square hue/saturation spectrum on the
left, a narrow tall selected-color preview, a vertical brightness slider, then a
HEX field, RGB/HSV selector and three numeric channels with labels to their right.
Below are a 12-by-4 Basic colors grid and a 6-by-4 Custom colors grid with an add
button. A separate footer contains two broad side-by-side OK and Cancel buttons.
Keep the dialog usable at the minimum window size without clipping its footer.

OpenPaint offers a custom-color management menu and an explicit session-lifetime
hint. The ribbon holds 10 colors and the editor 24. Both start empty on launch;
no palette settings are read or written. Existing colors do not consume another
slot on acceptance. Explicit editor Add/Replace/Remove/Clear acts immediately
within this session; Cancel discards the draft but not these explicit actions.

## Workspace and status bar

Active shapes, ready text boxes and selections expose four small square corner
handles with fixed 16px hit targets at every zoom level. Drag previews bounds;
release resizes the active preview. Text reflows at its existing font size.
Selection handles transform the pixels and mask from the original source. Repeated resizing
commits as one undoable edit. Escape during dragging discards that drag; preview
Cancel restores the original artwork. Focused handles support arrow keys (Shift
for 10px). Committed raster marks must first be selected.

Use a broad neutral workspace around a rectangular, sharp-cornered image. Canvas
resize handles are small squares at all four corners when no selection or editing
preview is active. Dragging previews crop/expansion; releasing commits one undoable
canvas-size change without resampling. The opposite corner stays fixed in document
space. New space uses the background color, retaining existing pixel alpha.
Escape cancels a drag; arrow keys resize by 1px (Shift: 10px). The canvas refits
after commit. Dimensions are limited to 16384 per side and 32MP overall. A left-side floating rail holds narrow 36px rounded Size (1–128 px) and Opacity
(0–100%) slider panels, with original stroke/droplet icons and accent thumbs.
Numeric values appear in tooltips; accessible names retain each role and range. Size appears
for pencil, brush, eraser and shapes; opacity appears for pencil, brush, fill and shapes. Both support
keyboard arrows and are disabled while busy. Fill uses exact color matching with automatic smooth edges. The rail consumes pointer input without painting through
its margins and does not resize or reposition the canvas.

The bottom status strip separates cursor/selection information from image size.
The right side groups fit-to-window, a percentage dropdown, zoom-out, a horizontal
zoom slider and zoom-in. Fractional percentage display should remain readable.
The percentage button opens a styled preset menu: 25, 50, 100,
200, 400, 800 and 1600%. The slider retains its full 1–3200% range. It shows the current rounded zoom
from the slider, Fit and other zoom controls, even between presets. Canvas operations still belong to undoable document commands;
view-only changes never dirty the drawing.

## Settings

Settings is a full application page with a back arrow and heading, preserving the
open document. Use a wide main settings column and a narrower About column on
large windows, stacking them on smaller windows. Appearance contains an expandable
rounded App theme card with Light, Dark and Use system setting radio choices.
Only one choice is active; system mode follows desktop changes.

The About column contains app name/version and links for license, privacy and
third-party acknowledgements, plus an explicit feedback action. OpenPaint does
not display or persist a session identifier. Feedback must not silently send logs,
artwork or diagnostics. The product's Updates section follows [RELEASES.md](RELEASES.md).

A separate generated-content settings card is a later M6 concern. Its intended
role is a clearly explained watermark/export preference with a dropdown; the
complete option list and export effects require a separate contract. Do not add
an inactive AI settings card before the corresponding feature ships. Current
persistent themes are not yet a complete Settings-page implementation.

## What's new

A small announcement/megaphone action near Settings opens an optional, dismissible
feature-discovery surface. Use a rounded large dialog, heading at top left,
close control at top right, a narrow vertical topic list on the left, and a large
preview/detail card on the right. The active topic has a subtle filled row and
accent edge. Each topic has a brief title/description; its detail card combines
original demonstration media, explanation and an optional relevant action.

Populate it only with shipped OpenPaint capabilities and local bundled content.
No sign-in gate, marketing copy or external service dependency is required. AI
creation/erase topics remain deferred; Layers is eligible when implemented.
Do not open this surface automatically or initiate network requests. Treat it as
optional discovery work after core editing/release readiness, not a new M1 gate.

## Implementation review checklist

Before adding a menu or group, record its feature IDs, command ownership, enabled
states, keyboard/accessibility behavior, focus restoration and minimum-size
layout. Test mutations for undo/cancel/save fidelity, use the shared rounded
controls, and generate synthetic light/dark evidence from OpenPaint itself.

Keep the visible inventory separate from assumptions. Unopened submenus, dynamic
interactions, numeric limits, brush rendering, AI availability and exact parity
remain unverified until their own acceptance cases pass. Update the ledger and
this contract together when deliberate Linux-specific choices change the layout.

## Floating text controls

Selecting Text shows a non-modal toolbar immediately below the ribbon: font,
size, bold/italic/underline/strikeout, alignment and opaque background. Formatting
controls do not commit the active text box. Clicking the canvas/workspace outside
the box applies it as one undoable raster edit and consumes that click, without
starting another text box. Clicking inside keeps editing; right-button/middle-button/Space pan
does not commit. Escape cancels and Ctrl+Enter remains a keyboard commit shortcut.
The text Apply/Options footer buttons are removed; other tools retain theirs.

### Ribbon action feedback

Image, Tools, Brushes and Shapes controls have transparent, borderless idle
surfaces. Hover, pressed, selected and keyboard-focus states remain visible.
Selection uses the rectangle, lasso or magic-wand icon matching its current mode. Rotate
and Flip retain the last operation for the current session: their main buttons
repeat it, with matching direction/angle icons, tooltips and accessible names.
Their dropdowns continue to expose all operations. Defaults are right 90° and
horizontal flip. These choices do not persist between launches.

Selection is a compact vertical split control with a 26px icon: the icon activates the current
selection mode, and the lower arrow opens its menu. Both share one rounded accent
outline when Selection is active; idle state has no outline. Each half retains
hover feedback, and keyboard focus strengthens the shared outline.

Eyedropper hover shows a 28px color square offset beside the pointer tip, with
checkerboard backing for transparency. It hides outside the image/canvas and
when another tool is selected. Hover does not sample into either working color
or change artwork/history; clicking retains the existing sampling behavior.

Choosing Fill or Gradient from Selection keeps the selected area, including
lasso holes, as a limit on the fill. Other drawing tools dismiss the selection
on a tool change. An existing floating move or paste commits first as one edit.
Busy transforms block tool changes.

Edit colors uses a 26px multicolor circular icon with no idle square
outline. A checkerboard option directly below selects transparent background
color and activates the background editing target; foreground is unchanged.
Transparent/partially transparent swatches show checkerboard backing, distinct
from empty custom slots. Choosing another color restores an opaque background.
This sets the working background/fill color, including new canvas space; it does
not erase existing pixels or add a document history entry.

Cut/Delete and the source area vacated by moved or transformed selections use the
current background color, including its alpha. Irregular masks preserve pixels
outside the selection. Undo restores the original pixels. The two color-option
icons sit between the three palette rows; the transparency icon is 22px, with separate 28px circular controls.

Brushes has a centered 28px icon: main activation selects the retained brush;
the separate lower arrow opens brush styles. Pencil remains independent. Brush
shows opacity below size in the left rail. The ribbon shape gallery is seven
columns by three rows, exposing all 20 shapes without scrolling.

The menu row ends with Check for updates and Settings icon buttons. Settings
exposes System/Light/Dark appearance. The update shortcut opens the existing
Updates screen (automatic startup/open checks with cooldown/backoff on network-capable
builds; manual browser links for Flatpak; installation remains manual).

Brushes mirrors Selection: the icon and lower arrow share one rounded accent
outline when active and a stronger shared keyboard-focus outline. Idle has no
outline; each half retains hover/pressed feedback and its separate action.

Menu-row Save, Undo and Redo use flat idle surfaces with no outlines. Undo/Redo
use mirrored original curved-arrow icons; hover and keyboard focus remain visible.

The full-shape popup button is removed from the ribbon because all shapes are
visible in the gallery. Separate icon-and-chevron controls open Outline and Fill
menus. Outline offers None/Solid/Dashed outline; Fill offers None/Solid fill. These
reflect the supported renderer styles and update active shape previews.

Outline and Fill choices are exclusive: activating the already selected entry
keeps its checkmark. Ribbon group captions share a common bottom baseline,
including Selection and Brushes.

## Save/export filename safety

Save and Export accept either the selected format's extension or no extension.
The dialogs preserve the exact filename authorized by the desktop portal and do
not append extensions after selection. An explicit mismatched extension reports
failure and preserves the drawing and saved state. Extensionless destinations
use the selected encoding, including OpenRaster projects.

Updates checks automatically on startup and opening, respecting cooldowns, with a compact status and View releases/Get update action. There is no check button or checkbox. A newer stable release produces a dismissible in-app notice; it never interrupts or restarts editing. Flatpak retains manual browser links. The v3 download controls and eligibility are specified below.

Settings includes Glass appearance with a persistent toggle, 40–100% surface opacity slider, Restore defaults and Close. Defaults are enabled/40%; disabling restores opaque surfaces. No artwork edit or history entry occurs.

Fill always cleans a one-pixel same-color antialias fringe without expanding flood connectivity. Color tolerance is fixed at zero.

Fill has no floating options panel.

Canvas midpoint handles resize one axis: left/right change width, top/bottom change height. Corners retain two-axis resizing. The decorative image outline is removed; handle and preview feedback remains.
## Selection dismissal

An outside click dismisses existing selection bounds and consumes the gesture;
pending moved/pasted pixels commit first. A subsequent gesture creates a new
selection. Outside clicks commit retained non-polygon shapes without creating
another shape. Polygon vertex entry is unchanged. Ctrl+A activates Selection and
selects the entire canvas after committing non-text previews; focused text fields
retain their own Select All. Busy operations block this action.

## Frosted appearance

Glass appearance uses a continuous translucent window base with separate tinted
bars. Floating controls blur lower app layers on shader-capable renderers; menus
and dialogs also include the fixed bars and floating controls beneath them.
Popup backdrops are flattened to prevent sharp content leaking through the blur.
Software rendering uses solid popups. The paper/checkerboard, text, and icons keep
their own opacity; appearance changes do not affect artwork or undo history.

Floating menus retain at least 72% neutral tint for readable labels over strong
background colors, while the interface opacity setting remains 40% by default. The shape gallery and footer buttons
have transparent idle backgrounds when glass is enabled, with hover and focus
feedback preserved. Disabling glass or choosing 100% restores opaque surfaces.
The startup client size is 1449 × 1008; the minimum remains 1024 × 640.

Desktop blur is supplied by the compositor, not by screen capture. GNOME requires
an extension such as Blur My Shell; it is not installed or configured by OpenPaint.
Without desktop blur, transparency alone remains visible. This is frosted glass,
not optical refraction. See [implementation and validation](plans/0039-window-transparency.md)
and [rendering decision](decisions/0005-local-panel-blur.md).

Theme selection (System/Light/Dark), glass enabled state and surface opacity persist
across restarts. Inline text displays a blinking caret at the scaled font height.
The Updates dialog uses explicit theme text colors and brighter dark-mode buttons.

Development font picker: a shared searchable dialog previews installed families.
Arrow keys browse, Space selects, Enter applies, and Escape cancels. Applying a
family preserves size/style and returns to the active text preview.
Development text editing uses a dashed black/white box outline and a blinking
black caret immediately in an empty box at the scaled text height; neither overlay is saved in the artwork.
Development Linux windows use 12px rounded bottom client corners and matching input masks;
top corners stay square, and other platforms receive no custom corner mask.
maximized/fullscreen edges are square. Native decorations remain desktop-owned.
Development glass selection uses stronger neutral frost and light outlines instead
of green fills. Software rendering uses tint/outline; desktop blur stays compositor-owned.
Updates identifies the designer as Afshin Kashani, PhD, P.Eng beneath the version.


Development refinements retain the 40–100% glass range with a 40% default and no
separate tint control. Flat toolbar buttons stay clear when idle; selected controls
use stronger frost and light outlines. Checkmarks use neutral frosted colors, and
selected color swatches use a bright outer ring without recoloring the swatch.
The font picker retains its searchable per-family previews.

Pencil, brush and eyedropper cursors identify the active tool over the canvas,
with white contrast edges and icon-tip hotspots. The eraser uses its footprint outline. Right-button/Space/middle-button panning
uses a hand and restores the tool cursor afterward. Shape controls show a solid
filled drop when solid fill is active, and a small × on the outline icon when
outline is off. See [refinement acceptance](plans/0050-appearance-refinements.md).

Eraser modes are Paper white (opaque white, independent of the background/fill
swatch) and Transparent. The dropdown also offers Round and Square tips; choosing
a tip activates the eraser without changing its mode. Round remains the default.
The canvas cursor is an unfilled white/black outline centered on the erase point,
with diameter or side length equal to the Size value multiplied by canvas zoom.
The same outline appears at the center of the visible artwork while hovering or
adjusting the Size slider, including keyboard changes. Neither preview changes
artwork or undo history. Panning, leaving the canvas, disabling it, or starting a
worker hides the pointer outline. Left-button strokes retain undo/redo and
cancellation; right-button/Space/middle-button gestures pan.
See [eraser acceptance](plans/0091-v3-drawing-tools.md).

The eraser button shows a small filled patch in Paper white mode; Transparent
uses the hollow eraser. Mode choices retain those icons; tip choices show an
original circle or square outline. Both choices are independent and accessible.

The selected original Open palette application icon has light and dark variants.
The running window and Updates dialog follow Light/Dark/System immediately. The
installed launcher icon is the light variant; shell-controlled launcher/dock icons
may not follow an application's theme preference.

Spline is a separate open multi-point shape, alongside the two-bend Curve. Click or
drag the first segment, then click to add points. Backspace removes the last point;
Enter applies and Escape cancels. It interpolates the clicked points smoothly,
uses outline color/width, and ignores fill. Endpoints and overall bounds remain
editable; undo/redo and PNG saving use the existing document pipeline.
See [icon and spline acceptance](plans/0052-icon-and-spline.md).

## Development welcome, glass setup and Updates

Welcome to OpenPaint appears once regardless of blur capability, with Start
creating, Get involved and a real app picture. Escape/Start creating persist its
dismissal. Startup waits for an idle editor with no drawing transaction or popup.
Get involved opens the contribution guide only after a click.

Enable Glass is a separate on-demand panel opened from Appearance or Updates.
While requirements are unmet, the glass checkbox is unchecked and disabled, with
an Enable Glass button beneath it. Saved glass intent is retained. Setup compares
rounded real app corners, shows a small selectable command with a copy icon when
applicable, and provides Check again and Close. Use Glass appears when ready.
Appearance retains a Glass setup button when ready; Copy setup remains available
to repair flickering with live blur and full desktop redraws. Setup explains the
possible desktop-wide GPU/performance cost and backs up the original settings.
Unverified systems keep the opaque appearance without a guessed command or
package warning. No setup panel opens automatically.

Updates places a concise status, release action and attribution on the left and an angled real
app image on the right. The content scrolls within small windows; narrow layouts
stack the columns. Enable Glass appears in its footer only while glass is unavailable and does not start a release
check. See [plan 0054](plans/0054-blur-onboarding-design.md).

## Select by color

Select → By color uses a magic-wand icon and the accessible label “Select by color”
on the main button. Each left click replaces the mask with every pixel of the
sampled exact color across the image, including disconnected areas and alpha.
It ignores the previous selection as a sampling constraint. Dragging is inert;
right clicks and clicks outside the canvas preserve the mask. This mode supersedes
the usual outside-selection dismissal gesture. Rectangle/free-form keep that
gesture. Arrow keys move selected pixels; copy, delete, invert and resize use the
existing mask workflow. Escape cancels a pending scan or clears a finished mask.
Selection alone never changes saved pixels. No tolerance/additive mode is offered.

Font family, size, bold, italic, underline and strikeout apply to highlighted text.
Without a highlight they affect newly typed characters at the current caret, not
existing text. The font picker retains the highlight and returns focus; Cancel
leaves formatting unchanged. Changing one property preserves other mixed styles.
Alignment, text color and opaque background remain box-wide. Local text undo/redo
includes formatting; committing rasterizes all runs into one document edit.

The color editor OK/Cancel footer shares the dialog glass surface without a separate opaque panel.

## Development layered documents

Layers is available at the end of the ribbon and in View. Opening it for the first
time on a flat document adds a transparent layer, undoably. A narrow thumbnail rail
shows ordinary layers above a divider and a fixed Background tile. Hover/focus
reveals each tile's top-right eye; a cross indicates hidden content. Drag ordinary tiles to
reorder without moving the background. There are no persistent text action buttons
or property fields in the rail. A circular + button in the header adds a layer.
The larger ribbon button has its own separator; the rail follows glass settings with rounded corners and an inset matching the toolbar.

Right-click a tile or blank rail for icon-labelled New layer, Show/Hide, Duplicate, Merge down,
Delete, Move up/down, Properties and Picker: sample visible layers. Ctrl+Shift+N
adds a layer; Shift+F10 opens tile options; F2 opens name/opacity properties;
Alt+Up/Down provides keyboard reordering. Background cannot move or be deleted.
Layer commands are guarded during active edits/workers. Copy visible layers uses
Ctrl+Shift+C and copies the selection from the visible composite; ordinary Copy
and Cut use the active layer. The selection mask and color-key option apply to both.

Ctrl+S saves losslessly: layer structure or non-default properties require .ora;
Save As (Ctrl+Shift+S) offers OpenRaster alongside PNG for a flat image. Existing
.ora projects keep their format. Export copy flattens visible layers and never
marks the project saved. The Open dialog includes .ora. Filename extensions are
validated without changing a portal-granted destination.

The Text tool spans the Tools group's two rows. Colored tool icons retain
their original palette in menus; Fill and Brush ribbon previews follow the currently
selected drawing color, including foreground/background switching and transparency.

Footer zoom uses a horizontal slider between minus/plus, with percentage and Fit
to its left. Range remains 1–3200%, with logarithmic travel, keyboard adjustment
and synchronization with wheel/shortcuts/Fit. Image-group icons use the prior
monochrome artwork. Blur setup provides Copy setup and optional Show setup code. Check again verifies
actual extension configuration; it never treats package installation as readiness.

Canvas right-button hold-and-drag pans with a closed-hand cursor, replacing
secondary-color drawing/sampling on the canvas. Release or grab/focus loss restores
the tool cursor. Only the viewport moves; artwork and undo history stay unchanged.
Layer and palette context menus retain their right-click actions.

Text, Fill, Selection and Shape use tool-icon cursors with a cross
hotspot. Shape cursors follow the chosen shape. The glyph is offset from the
cross so it does not obscure the action point; panning retains the hand cursor.
Adjusting Size or Opacity shows a temporary circle over the visible canvas. Its
diameter follows brush size and canvas zoom, with primary color and tool opacity;
a faint outline remains visible at zero opacity. It stays while hovering/dragging
the slider and for 900ms after keyboard adjustment, without painting or consuming
canvas input. This is a size/color sample, not a textured brush-tip simulation.
Fit uses the space to the right of visible floating width/opacity controls, with
normal canvas padding. Ordinary zoom and pan can still move artwork beneath the
controls. Minimum window width is at least 1024px and expands with the ribbon’s
measured content so Layers remains visible.
Tools includes Zoom to region: drag a rectangle over artwork to fit it in the
viewport. Escape cancels; tiny drags leave zoom unchanged. It changes only the
view and synchronizes the existing zoom slider and percentage readout.
Fill offers Contiguous fill (default) and Replace matching color from a compact
right dropdown. Replace matching color affects matching pixels across the active
layer, limited by the current selection, with the same undo and smooth-edge
behavior. Both original icons share a bucket; a continuous patch identifies Contiguous fill
and separated patches identify Replace matching color. Mode resets on launch.
Fill recolors the background contribution at recognized antialiased line edges,
keeping the line color and smooth coverage rather than leaving the old background
as a halo. Inference is local and never grows the connected flood region; arbitrary
painted gradients and ambiguous edge colors may remain unchanged.
Canvas expansion applies the selected background/fill color (including alpha) to
new space on the bottom background layer. New space on drawing layers remains
transparent. This also applies when resizing by dragging canvas corners or edges.
Drawing opacity is shared across these tools for the session. Shape preview opacity
updates live; pencil strokes and fill jobs capture it when they begin. A value of
0% changes no pixels, and 100% preserves the existing full-strength rendering.
Shape previews show a compact floating Options / Apply / Cancel toolbar below the
ribbon and rulers. These actions no longer occupy the footer for shapes. Selection
and text footer behavior is unchanged; Enter/Escape still apply/cancel shapes.
Updates includes “Skip this version” when a newer release is available. It is
disabled while checking or once skipped. The choice persists across launches;
only that version’s notice is suppressed, and its manual download remains available.
### Smart guides (v2.1)

View → Smart guides toggles optional canvas-edge/center snapping, initially off.
Drag selections normally or use the move grip above active selection/shape/text
bounds. Hold Ctrl to bypass snapping. The focused grip accepts arrow keys (1 px),
Shift+arrow (10 px), and Escape to cancel the preview. See [plan 0070](plans/0070-smart-guides.md).
v2.1 adds top/left pixel rulers with adaptive ticks and pointer
markers, toggled together from View → Rulers (Ctrl+R / Command+R). They follow
canvas pan/zoom and do not modify artwork. Alignment snapping remains separate.
[Implementation and validation](plans/0069-canvas-rulers.md).
Save As offers PNG/OpenRaster document saving and explicit image-copy
choices (JPEG, BMP, monochrome 1-bit BMP, WebP, and layered PNG). Copies retain
the editable document's saved state. [Acceptance](plans/0068-save-as-image-formats.md).

Save As/Export format options share the glass dialog and menu controls. The
full-width format list marks the active choice; “Choose location…” advances to
the system file picker. The dialog explains saving versus exporting a copy without changing document state.
About displays build version, Linux/macOS scope and approved developer
credit, with explicit website/contact buttons. Contact opens public GitHub Issues;
no private email is published. [Acceptance](plans/0067-about-project-details.md).
v2.1 ribbon sizing: Image/Tools icons use 20px glyphs within existing
32px targets; Selection and Brushes use 24px. Other icon families keep
their existing sizes. [Implementation and validation](plans/0066-ribbon-icon-size.md).

Paste accepts native clipboard images and PNG. Both Paste and Paste as New Layer
start at the upper-left visible canvas pixel when invoked. A paste that extends
past the right or bottom edge expands the canvas to fit at native resolution.
Expansion and paste form one undo step; Escape restores the original dimensions.
New background space uses the background/fill color; other layers stay transparent.

Pencil, brush and eyedropper cursors use the visible icon tip as their drawing or
sampling point, with white contrast edging and no detached crosshair. The eraser
uses its scaled footprint outline; other tool cursors retain the cross marker. Panning restores the same tool cursor.

Shape outlines support No outline, Solid outline and Dashed outline, including
live previews and the Shape options dialog. [Plan 0083](plans/0083-dashed-shape-outlines.md).

Save As and Export accept extensionless filenames using the selected format,
without changing the portal-granted path. Extensionless OpenRaster is detected
by its ZIP signature and retains project save behavior. Routine export/metadata
notices do not open modals; failures and unsaved-work prompts remain.
[Plan 0084](plans/0084-quiet-format-aware-saving.md).

Active shapes, selections and floating pastes have a rotation grip below their bounds: drag to rotate, Shift to
snap by 15°, or focus and use Left/Right (Shift: 15°). Enter applies and Escape
cancels. A transient C++ affine transform composes rotation/move/resize before
rasterization, preserving one-step history. [Plan 0085](plans/0085-shape-rotation-handle.md).

Selection Options also accepts angles in tenths of a degree. Drag inside selected
pixels or a live shape to move it. On a point-based shape, a click adds a point
and an interior drag moves the established path. Text boxes move from their
frame. The text toolbar's Border button shows the current pattern and starts
at None. Its menu previews each of the five shape line patterns using the
same icons as the ribbon, with a separate width and a color swatch. The border stays
inside the text box and follows its resize.

## v3 development controls (pending release)

Outline menus show original line-pattern icons for Solid, Dashed, Dotted,
Dash-dot and Dash-dot-dot. The selected icon appears on the ribbon; No outline
remains available. Shape Options uses the same pattern inventory.

Brushes → Brush settings opens hardness (0–100%), spacing (1–200% of diameter),
flow (0–100%) and stabilization controls, quick presets and named preset Save,
Load and Remove actions. Up to 32 named presets retain brush settings locally.
Brush Settings displays a live stroke using the current controls. Settings affect subsequent strokes;
existing artwork is unchanged. Stroke opacity remains the whole-stroke ceiling.

Edit → Gradient offers Linear and Radial. Drag from the first color to the second
(or center to radius), using the foreground/background pair. The direction line
is transient. Release renders on a worker inside the four-connected matching
region at the start of the drag, clipped to the current selection. Turn off
the connected-area option to shade the whole layer or selection.
Escape cancels the drag or pending render. A completed gradient is one undo step.
Edit → Remove plain background opens a tolerance control (0–255, default 24)
and explicitly explains its plain, border-connected background limitation.

Layer Properties adds blend mode, group name and pixel/position/alpha locks.
Contiguous named groups support moving and visibility together. These properties
are undoable and saved with OpenRaster. Groups are one-level pass-through groups;
unsupported nested/isolated stacks are rejected rather than flattened silently.

View → Canvas grid toggles a grid; Grid spacing offers 1/8/16/32/64 pixels. Lines
hide when spacing is below six viewport pixels to prevent a dense overlay.
View → Navigator toggles a composite thumbnail with visible viewport outline.
Click/drag to pan or focus it and use arrows (10 pixels; Shift 100). Neither
control changes artwork, undo history or saved state.

File → Print / Print preview use the native printer interface and a frozen visible
composite, fitted to printable page bounds. The platform Print shortcut is enabled
only with no active edit. Cancel preserves the document. Save As/Export add TIFF,
ICO, PDF and one-bit PNG. ICO export requires at most 256×256 pixels and does not
silently resize. One-bit output is thresholded without dithering or gray edges.


### v3 Updates controls

Eligible stable Linux portable, Windows per-user/portable and private macOS
installations automatically download an eligible newer stable release after a
successful check. Updates shows download progress and Cancel download; the same
cancel action remains available during verification/staging. Cancellation or failure
leaves the installed runtime intact and enables Retry update for that version.
Automatic retries wait for an explicit retry or a newer release.

After staging, the status explains that the update opens on the next launch;
there is no forced restart or save/discard action. macOS activation additionally
waits for every editor to close. Skip this version suppresses both the notice
and automatic download, but is disabled while busy or after staging. It cannot
undo a selected update. View releases/Get update remains an explicit browser
link, including for skipped versions and manually managed installations.

The dialog discloses GitHub HTTPS downloads, SHA-256 integrity checks and the lack
of publisher signing. Development packages and unsafe/shared/read-only locations
remain manual; Linux system packages and Flatpak retain package ownership. These
are candidate behaviors; native acceptance is tracked in the
[update plan](plans/0092-v3-automatic-updates.md) and
[macOS plan](plans/0094-macos-automatic-updates.md).

## Image → Screenshot

The camera button opens a small toolbar styled like the main ribbon. Theme
and surface opacity follow Appearance settings. Mode, monitor, delay, output,
clipboard, capture and cancel are accessible directly in the toolbar.

- **Area** starts with a rectangle on the display containing the editor. Drag
  to frame the region, drag inside it to move it, or drag a corner to resize.
  Start on any monitor and extend the selection across monitor boundaries.
  Arrow keys move the box and Shift+arrow keys resize it. **Ctrl+C** captures
  the area, copies it to the clipboard and pastes it into the drawing.
  The shortcut applies to this capture only.
- **Monitor** shows a small thumbnail of each available display. Click the
  thumbnail or focus it and press Enter to take a fresh screenshot and return
  to the editor. Display names are available to screen readers. A monitor icon
  identifies a display whose preview is unavailable.
- **All monitors** starts a capture of the whole desktop directly. Both monitor
  actions use the chosen output and honor an explicitly selected delay.

On Wayland, OpenPaint uses XWayland for the live outline when it can match
the displays. If the outline is unavailable, **Area** shows editable **X**,
**Y**, **Width**, and **Height** fields in logical desktop coordinates.
Choose the display's position and size under **Place on monitor** to center
the area on that display, or enter coordinates
directly. Displays to the left of or above the origin can use negative
coordinates. Wayland compositors that support layer-shell also offer
**Pick area** when the `slurp` utility is installed and coordinates match.
**Monitor** still offers the thumbnail chooser, and **All monitors** includes
the whole layout.

**Canvas** pastes at the visible canvas origin. **New layer** adds the shot
above the active layer and opens Layers. Clipboard copying starts off for
canvas and new-layer captures. Enable **Copy to clipboard** to keep a copy or
choose **Clipboard only** to leave the drawing untouched. A capture creates
no screenshot file. Escape cancels. Capture hides the outlines and toolbar
before reading pixels. On Wayland, opening **Monitor** asks which displays
to share for the thumbnails and final capture. The permission session closes
when you finish or leave the chooser.
