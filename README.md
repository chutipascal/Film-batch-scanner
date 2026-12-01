# Batchscanner (visor_v600)

Batch film scanner for the **Epson Perfection V600**: 35 mm negative strips,
mounted slides and 120 medium format film (6x4.5, 6x6, 6x7, 6x9).

It scans the film holder with the transparency unit, finds every frame,
crops it, turns negatives into positives, levels the colours, and lets you
adjust and save each photo as JPEG.

## Features

### Window
Dark, neutral grey theme (as in photo development programs, so the grey
does not change how the photos' colour and brightness are perceived), with
one accent colour for the main action and the selection. Three panels:

- **Left, scanning**: film type, format, resolution and options, the scan
  buttons, a progress bar and the status, and the scanner.
- **Centre**: the selected photo, as large as the window allows.
- **Right, developing**: the selected photo's adjustments, histogram,
  **Save this photo...** and **Open in...**.
- **Bottom**: the film strip with a thumbnail of every scanned photo, and
  **Save all** / **Save all to...** / **Also save RAW (TIFF)**.

The panels can be resized by dragging their borders.

### Scanning
- Talks directly to the scanner through **SANE** with the transparency unit
  (TPU). Backend priority: `epv600` (V600 fork of epkowa) > `epkowa` >
  `epsonscan2`. If the transparency unit or the resolution cannot be set, the
  scan stops with an error instead of scanning the flatbed.
- Film type:
  - **Black & White (negative)**
  - **Color (negative)**
  - **Color slide (positive)**: mounted slides in the slide holder.
- Negative strips:
  - **Strip 1** / **Strip 2**: scans only one of the two strips in the film
    holder (the photos are added to the open ones).
  - **Scan both strips (... photos)**: scans both strips in a single pass
    (replaces the open photos).
  - Frame format: **35 mm full frame (24x36)**, 6 photos per strip, or **35 mm half frame
    (18x24)**, 12 photos per strip, for Olympus PEN-style cameras.
- Slides: **Scan slides (whole holder)** scans the whole transparency unit
  area (68.6 x 242.3 mm on the V600, as reported by the driver) and finds
  every slide.
- **120 medium format (auto)**: 120 film in the medium format holder.
  **Scan 120 film (whole holder)** scans the whole transparency unit area,
  finds each frame from its borders (the gaps of unexposed film between
  frames, which on 120 are not regular) and recognises its format from its
  length along the film (the width is always about 56 mm):

  | Format | Length along the film |
  |---|---|
  | 6x4.5 | ~41.5 mm |
  | 6x6 | ~56 mm |
  | 6x7 | ~69.5 mm |
  | 6x8 | ~76 mm |
  | 6x9 | ~84 mm |

  A strip may mix formats. A frame that matches none (more than 6 mm off) is
  labelled `120`. Works with negatives (black & white or color) and, choosing
  **Color slide (positive)** + **120 medium**, with 120 slide film.
- On startup (and with **Detect scanner**) the app asks the driver which
  resolutions and bit depths it offers with the transparency unit, and fills
  the **DPI** selector with them (V600 with `epv600`: 200, 400, 600, 800,
  1200, 1600, 3200 and 6400 dpi). If no scanner is found, those values are
  offered by default.
- **16-bit color** checkbox: scans with 16 bits per channel, so the levels
  are stretched with smoother tones (the saved JPEG is still 8-bit).
- With `epv600` the scanner itself inverts negatives and removes the orange
  mask (`--film-type "Negative Film"`); slides are scanned as
  `"Positive Film"`. With other drivers the app inverts negatives itself.
- Scanning runs in the background without freezing the UI. The application
  cannot be closed while a scan is in progress.

### Options that depend on the configuration
Options that cannot be used with the current settings are greyed out; the
tooltip says why:
- **16-bit color**: greyed out if the driver does not offer 16 bits at the
  selected resolution, or if a 16-bit scan would not fit in memory.
- **Remove dust**: greyed out for slides (also 120 slide film) and below
  800 dpi.
- **Auto-detect frames**: always on (greyed out) for slides and 120 film,
  which have no fixed positions.
- **Strip 1 / Strip 2**: greyed out for slides and 120 film (the whole
  holder is scanned).
- **35 mm full / half frame**: greyed out for mounted slides (**120 medium format**
  stays available for 120 slide film).
- Scan buttons: greyed out if the scan would not fit in memory (limit: a
  third of the RAM), e.g. the whole holder at 6400 dpi, 16-bit on a small
  machine. Each button's tooltip shows how much memory it needs.

A greyed-out checkbox keeps its saved value and comes back checked when it
becomes available again.

### Automatic processing
- **Frame detection** (**Auto-detect frames**, on by default): finds each
  strip/slide column and each frame in the scan and crops it to the picture,
  trimming the holder, the gaps between frames, the film rebate and slide
  mounts. Very dark frames are recovered from the spacing of the others;
  since their size is guessed, any rows or columns at their edges that are
  holder (e.g. past the end of the film) are trimmed off, up to 15 % per
  side. It
  is a port of `detect()` from `scripts/film-frames.py` in `sane-epv600`,
  run on a 400 dpi copy of the scan so it stays fast at any resolution. For
  slides the film-base search is skipped, so a uniform sky is not mistaken
  for the gap between frames. Differences with the script that make it more
  robust on low-contrast scans: the film-base level (the unexposed film
  between frames) is the darkest uniform level found in at least two
  separate places, not the most frequent one (uniform image areas such as
  skies or walls could win); rows only count as a gap within 0.03 of that
  level; and the strip's typical frame width ignores frames that came out
  almost without width. If no frame is found in a negative scan (or
  the option is off), the fixed positions of the V600 film holder are used,
  with a 4 % safety crop.
- Negative-to-positive inversion (by the driver when possible).
- **Remove dust** (optional, negatives only): removes dust specks from each
  frame before the levels. It is the same heuristic as `film-frames.py
  --dust`: the V600 has no infrared channel (Digital ICE), so it only
  retouches small specks brighter than anything the negative can produce
  (dust is opaque, film never is), filling them from their surroundings.
  Leftover holder at the edges of the crop, which is brighter too, is
  ignored, so it neither raises the threshold nor gets taken for dust. Real
  detail is left alone, but faint dust and most scratches stay. Not offered
  for slides: there dust is no darker than the deepest shadows, so it can't
  be told apart from them. Best results at 1600 dpi and above; slower.
- **Levels** (as `film-frames.py`): stretches the tones between the 0.3 % and
  99.7 % percentiles, ignoring a 3 % border:
  - **Color negative**: each channel on its own, which removes the colour
    cast left after inverting.
  - **Color slide**: the same limits for the three channels, so the slide
    keeps its colours.
  - **Black & White**: converted to pure grey, then levelled.
- 90° rotation so the photo ends up in landscape orientation. 120 frames
  are only rotated when they are taller than wide in the scan (6x7, 6x9);
  6x4.5 is already landscape and 6x6 is square.

### Photos and developing
Each frame appears in the film strip (`1-3` = strip 1, photo 3; `S2` =
slide 2; `M1 6x7` = 120 frame 1, format 6x7). Click a thumbnail to show the
photo large and its own development controls on the right:
- **Tone**: **Brightness**, **Contrast**, **Gamma**; **Color**: **Red
  (tint)** and **Blue (temperature)**, with real-time preview (computed on
  a reduced copy, so it stays fluid at any resolution; saving always uses
  the full resolution). They all start at "no change" (gamma 1.0), so a new
  photo looks exactly as processed.
- **Rotate** (90° clockwise), **Mirror** (horizontal flip) and **Reset**
  (back to no adjustments).
- RGB **histogram** of the photo as shown.
- **Save this photo...** with a dialog to choose name and folder.
- Discard unwanted photos with **Delete** or right-click → **Discard
  photo** in the film strip.

### Saving
- **Save all**: saves all open photos to the default folder.
- **Save all to...**: lets you pick a folder, which becomes the new default.
- Photos are numbered sequentially as `SCN000001.jpg`, `SCN000002.jpg`, ...
  continuing from the highest number already in the folder. If `SCN999999`
  is reached, it offers to create an `Archived_<date>` subfolder.
- **Also save RAW (TIFF)** checkbox: next to each `SCNnnnnnn.jpg`, also
  writes `SCNnnnnnn.tif` with the same number (also when saving a single
  photo, next to the chosen file). It holds the frame **as the scanner
  delivered it**: lossless (LZW), with the scan's bit depth (16 bits per
  channel if **16-bit color** was on), cropped, and inverted to a positive
  for negatives, but without levels, dust removal or the editor's
  adjustments, so it can be developed in another program. Only rotation
  and mirror (the automatic ones and the editor's) are applied, so it has
  the same orientation as the JPEG.
- **Open in...** menu: sends the active photo to **RawTherapee** or
  **darktable** (an entry is greyed out if that program is not installed).
  The photo's RAW is saved as `SCNnnnnnn.tif` in the save folder, with the
  usual numbering, and opened in that program, which keeps its own
  development (`.pp3`, `.xmp`) next to it. The save folder is used instead
  of a temporary folder also because darktable installed as a snap can only
  open files inside your home folder.
- Numbering takes both `.jpg` and `.tif` files into account, so a RAW sent
  to RawTherapee or darktable keeps its number.

### Remote control for Claude (MCP)
An MCP server lets Claude (or any MCP client) drive the **running**
application: change settings, scan, look at the photos, edit them and save
them. Everything happens in the open window, so you see each scan and each
adjustment as Claude makes it.

| Tool | What it does in the app |
|---|---|
| `get_status` | Busy or not, scanner and what its driver offers, current settings (greyed-out options and why), open photos |
| `detect_scanner` | Same as the **Detect scanner** button |
| `set_settings` | Film type, DPI, frame format, 16-bit, dust removal, frame detection, save folder (through the same controls; greyed-out options are remembered and reported in `warnings`) |
| `scan` | Same as **Strip 1**, **Strip 2** or the main scan button (both strips / slides / 120 film); waits until the photos are ready |
| `list_photos` | Open photos (film strip) with their size and adjustments |
| `get_photo` | Selects the photo in the film strip and returns a preview: `version` `processed` (default, as shown in the app) or `raw` (the frame as the scanner delivered it, unprocessed; shown in 8 bits) |
| `adjust_photo` | Moves the photo's controls (brightness, contrast, gamma, red, blue), rotates, mirrors or resets it, and returns the new preview |
| `close_photo` | Discards a photo (removes it from the film strip) |
| `save_photos` | Saves all photos, or one, as `SCNnnnnnn.jpg` to the default or a given folder; with `raw`, also the `SCNnnnnnn.tif` RAW (defaults to the **Also save RAW** checkbox) |
| `open_in_editor` | Same as **Open in...**: saves the active photo (or `photo`) as `SCNnnnnnn.tif` and opens it in `rawtherapee` or `darktable`; `version` `raw` (default, 16-bit if scanned so) or `processed` (with levels, dust removal and adjustments, 8-bit) |

Photos are named as in the film strip (`1-3` = strip 1, photo 3; `S2` = slide 2;
`M1 6x7` = 120 frame 1) or by their 0-based index. In `set_settings`,
`frame` is `full`, `half` or `medium` (120), and `save_raw` sets the
**Also save RAW** checkbox.

How it works:
- The application listens on a local Unix socket that only your user can
  open: `$XDG_RUNTIME_DIR/visor_v600.sock` (override it with the
  `VISOR_V600_SOCKET` environment variable). Hover over the scanner name at
  the right of the options row to see whether it is listening. Only one
  instance of the application can listen at a time.
- `mcp/visor_mcp.py` is the MCP server (stdio). It only uses the Python
  standard library: nothing to install. It forwards each tool call to the
  application through the socket.
- The application must be open; otherwise the tools answer that it is not
  running.
- While the scanner is being detected (a few seconds at startup) requests
  wait; during a scan, requests that change something answer "busy". A scan
  started from Claude reports errors in the tool result instead of a dialog.

Register it in Claude Code (once):

```bash
claude mcp add visor-v600 -- python3 /path/to/bscanner/mcp/visor_mcp.py
```

A scan at high resolution can take several minutes. If Claude Code gives up
waiting before the scan ends, raise its tool timeout, e.g. start it with
`MCP_TOOL_TIMEOUT=3600000 claude`.

### Persistent settings
The application remembers between sessions, in the `~/.bscanner` file:
- Destination folder (defaults to the user's Pictures folder).
- Last resolution (DPI), film type, frame format (`full`, `half` or
  `medium`), 16-bit, dust removal, frame detection and saving RAW.

```
/home/user/Pictures/Negatives
dpi=1600
film=1
frame=full
depth=16
dust=1
detect=1
raw=1
```

`film`: 0 = black & white negative, 1 = color negative, 2 = color slide.

## Requirements

- Linux with SANE.
- Qt 5 (Widgets, Gui, Core, Concurrent).
- OpenCV 4.
- C++11 compiler (g++) and `make`.
- Python 3 (only for the MCP server; standard library only).
- SANE driver for the V600 with transparency unit support: **`sane-epv600`**
  (recommended) or **Image Scan! / iscan (`epkowa`)** with the GT-X820 plugin.
  **Epson Scan 2 (`epsonscan2`)** does not expose the transparency unit on the
  V600, so it cannot be used to scan film.

## Installing dependencies

On Debian / Ubuntu:

```bash
sudo apt install build-essential pkg-config \
    qtbase5-dev qtbase5-dev-tools qtchooser \
    libopencv-dev libsane-dev sane-utils
```

Also install the scanner driver (`sane-epv600`, or `iscan` with the
`iscan-plugin-gt-x820` plugin) and check that the scanner is detected:

```bash
scanimage -L
```

## Building

```bash
make
```

This produces the `visor_v600` executable in the project directory.

The `Makefile` tracks header dependencies (`-MMD -MP`, one `.d` file per
object), so changing a `.h` file rebuilds everything that includes it.

To remove the build artifacts:

```bash
make clean
```

## Running

```bash
./visor_v600
```

### Installing (optional)

There is no `make install` target; just copy the executable to a directory in
your `PATH`, for example:

```bash
install -Dm755 visor_v600 ~/.local/bin/visor_v600
```

### Desktop icon and menu entry

```bash
./install-desktop.sh
```

Creates the **Visor V600** launcher, with its icon (a scanner eating a
negative strip, `icons/visor_v600.svg`), in the applications menu
(`~/.local/share/applications/visor_v600.desktop`) and on the desktop
(the folder given by `xdg-user-dir DESKTOP`). It points to this project
folder, so run it again if the folder is moved. The application also uses
`icons/visor_v600.png` as its window icon, so keep the `icons` folder next
to the executable.

## Quick start

Negative strips:
1. Place the negative strips in the V600 film holder (positions 1 and 2).
2. Choose DPI, film type (black & white or color negative) and format
   (full / half frame).
3. Press **Strip 1**, **Strip 2** or **Scan both strips**.

Slides:
1. Place the mounted slides in the V600 slide holder.
2. Choose DPI and **Color slide (positive)**.
3. Press **Scan slides (whole holder)**.

120 medium format:
1. Place the 120 film in the V600 medium format holder.
2. Choose DPI, the film type (negative, or **Color slide (positive)** for
   120 slide film) and **120 medium format (auto)**.
3. Press **Scan 120 film (whole holder)**.

Then pick each photo in the film strip and adjust it if needed, discard the
ones you don't want (Delete), and press **Save all** or **Save all to...**.

## Code structure

| File | Contents |
|---|---|
| `main.cpp` | Qt application entry point and dark theme. |
| `scanner_app.cpp/.h` | Main window: controls, async scanning, frame processing, saving and settings. |
| `sane_scanner.cpp/.h` | Scanner access via SANE: querying resolutions/bit depths/scan area and reading the image into a `cv::Mat`. |
| `film_frames.cpp/.h` | Frame detection and auto levels (port of `detect()` / `auto_levels()` from `sane-epv600`'s `film-frames.py`). |
| `dust_removal.cpp/.h` | Dust speck removal (port of `remove_dust()` from `film-frames.py`). |
| `photo_editor.cpp/.h` | A photo: its large view, and its development panel (adjustments, rotate, mirror, reset, histogram, save). |
| `photo_strip.cpp/.h` | Film strip of thumbnails; keeps the large view and the development panel in sync with the selected photo. |
| `remote_control.cpp/.h` | Local Unix socket server for remote control (JSON, one request per line). |
| `remote_commands.cpp` | Remote control commands, acting on the window like the user would. |
| `mcp/visor_mcp.py` | MCP server (stdio) for Claude, forwarding to the remote control socket. |
| `icons/visor_v600.svg`, `.png` | Application icon (the PNG is rendered from the SVG). |
| `install-desktop.sh` | Creates the menu entry and desktop icon. |
| `Makefile` | Build using `pkg-config` (Qt Widgets/Concurrent/Network, OpenCV), Qt `moc` and linking against `libsane`. |
