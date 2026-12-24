# lfdata_ui

The lfdata_ui tool is a UI to load, save, and edit config files,
and to invoke the lfdata tool. lfdata_ui is platform independent.

# UI

The screen is divided into three parts:

*   Top left: Screen layout arrangement. This is a canvas where the user can
    drag and drop the UI elements. UI elements are shown as rectangles with
    their name in the center. The renderable frame matches the configured
    output resolution's aspect ratio, and the surrounding area outside the
    renderable area is filled in dark gray. The user can drag and drop elements
    to move them, or drag and drop the bottom right corner to resize them.
*   Top right: UI element properties. These are edit fields that allow changing the values
    of the selected UI element. These include:
    *   Anchor point coordinates
    *   Size
    *   Alignment
    *   Enabled (on/off)
    *   Font
    *   Font size
    *   Visible - start time in ms
    *   Visible - end time in ms
    *   Fade in time in ms
    *   Fade out time in ms
    *   Formatted text
*   Bottom left: The rendered image. This view has a slider and an editable
    millisecond input field to navigate through the game time (clicking the
    rendered image focuses it so Left/Right arrow keys step backward/forward
    one frame), and a dropdown selector to pick the name for the
    player on the video (or none). Underneath that is the actual rendered
    image centered inside a dark gray backdrop (with at least 8 pixels of
    dark gray area in every direction) so the output aspect ratio is clearly
    visible. It is created in-memory or by invoking the `lfdata` executable.
*   Bottom right: Global settings:
    *   A button to load a TDF file. This will pick a file open dialog to pick a TDF file.
    *   Buttons to load or clear an optional background MP4 file, plus a
        `Video Offset` (`MM:SS.mmm`, defaulting to `00:00.000`) so frame 0 of
        the HUD aligns with that timestamp in the video.
    *   Video FPS
    *   Video width and height
    *   A list of all available UI elements. Clicking on one will select it and highlight it in
        the screen layout view, and show its values in the UI element properties view.
    *   A button to generate the video. This will open a file save dialog that picks the target
        file name and allows picking a selected extension (.webm, .mov, .mp4).

There is also a menu on the top. It has a "File" menu which has an "Open Configuration File"
and "Save Configuration File" option.

