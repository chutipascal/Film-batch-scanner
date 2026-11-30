# Batchscanner (visor_v600)

Batch film scanner for the **Epson Perfection V600**: 35 mm negative strips
and mounted slides.

It scans the film holder with the transparency unit, finds every frame,
crops it, turns negatives into positives, levels the colours, and lets you
adjust and save each photo as JPEG.

## Features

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
    holder (the photos are added to the open tabs).
  - **SCAN ... PHOTOS (All)**: scans both strips in a single pass (replaces
    the open tabs).
  - Frame format: **Full frame (24x36)**, 6 photos per strip, or **Half frame
    (18x24)**, 12 photos per strip, for Olympus PEN-style cameras.
- Slides: **SCAN SLIDES (whole holder)** scans the whole transparency unit
  area (68.6 x 242.3 mm on the V600, as reported by the driver) and finds
  every slide.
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
- **Remove dust**: greyed out below 800 dpi.
- **Auto-detect frames**: always on (greyed out) for slides, which have no
  fixed positions.
- **Strip 1 / Strip 2** and the frame format: greyed out for slides.
- Scan buttons: greyed out if the scan would not fit in memory (limit: a
  third of the RAM), e.g. the whole holder at 6400 dpi, 16-bit on a small
  machine. Each button's tooltip shows how much memory it needs.

A greyed-out checkbox keeps its saved value and comes back checked when it
becomes available again.

### Automatic processing
- **Frame detection** (**Auto-detect frames**, on by default): finds each
  strip/slide column and each frame in the scan and crops it to the picture,
  trimming the holder, the gaps between frames, the film rebate and slide
  mounts. Very dark frames are recovered from the spacing of the others. It
  is a port of `detect()` from `scripts/film-frames.py` in `sane-epv600`,
  run on a 400 dpi copy of the scan so it stays fast at any resolution. For
  slides the film-base search is skipped, so a uniform sky is not mistaken
  for the gap between frames. If no frame is found in a negative scan (or
  the option is off), the fixed positions of the V600 film holder are used,
  with a 4 % safety crop.
- Negative-to-positive inversion (by the driver when possible).
- **Remove dust** (optional): removes dust specks from each frame before the
  levels. It is the same heuristic as `film-frames.py --dust`: the V600 has
  no infrared channel (Digital ICE), so it only retouches small specks
  brighter (negatives) / darker (slides) than anything the film can produce,
  filling them from their surroundings. Real detail is left alone, but faint
  dust and most scratches stay. Best results at 1600 dpi and above; slower.
- **Levels** (as `film-frames.py`): stretches the tones between the 0.3 % and
  99.7 % percentiles, ignoring a 3 % border:
  - **Color negative**: each channel on its own, which removes the colour
    cast left after inverting.
  - **Color slide**: the same limits for the three channels, so the slide
    keeps its colours.
  - **Black & White**: converted to pure grey, then levelled.
- 90° rotation so the photo ends up in landscape orientation.
- **Negatives**: also flipped vertically, because the V600 delivers them
  mirrored and upside down; after this, text in the photo reads correctly.
  Slides are not flipped.

### Per-photo editor
Each frame opens in its own tab (`1-3` = strip 1, photo 3; `S2` = slide 2)
with its own "digital development" controls:
- **Brightness**, **contrast**, **gamma**, **red (tint)** and
  **blue (temperature)** controls with real-time preview.
- **Rotate** (90° clockwise) and **Mirror** (horizontal flip) buttons.
- **Save** a single photo with a dialog to choose name and folder.
- Tabs can be closed to discard unwanted photos.

### Saving
- **SAVE ALL (Auto)**: saves all open photos to the default folder.
- **SAVE ALL TO...**: lets you pick a folder, which becomes the new default.
- Photos are numbered sequentially as `SCN000001.jpg`, `SCN000002.jpg`, ...
  continuing from the highest number already in the folder. If `SCN999999`
  is reached, it offers to create an `Archived_<date>` subfolder.

### Persistent settings
The application remembers between sessions, in the `~/.bscanner` file:
- Destination folder (defaults to the user's Pictures folder).
- Last resolution (DPI), film type, frame format, 16-bit, dust removal and
  frame detection.

```
/home/user/Pictures/Negatives
dpi=1600
film=1
frame=full
depth=16
dust=1
detect=1
```

`film`: 0 = black & white negative, 1 = color negative, 2 = color slide.

## Requirements

- Linux with SANE.
- Qt 5 (Widgets, Gui, Core, Concurrent).
- OpenCV 4.
- C++11 compiler (g++) and `make`.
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

The `Makefile` does not track header dependencies: after changing a `.h`
file, rebuild everything with `make clean && make`.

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

## Quick start

Negative strips:
1. Place the negative strips in the V600 film holder (positions 1 and 2).
2. Choose DPI, film type (black & white or color negative) and format
   (full / half frame).
3. Press **Strip 1**, **Strip 2** or **SCAN ... PHOTOS (All)**.

Slides:
1. Place the mounted slides in the V600 slide holder.
2. Choose DPI and **Color slide (positive)**.
3. Press **SCAN SLIDES (whole holder)**.

Then adjust each photo in its tab if needed, close the ones you don't want,
and press **SAVE ALL (Auto)** or **SAVE ALL TO...**.

## Code structure

| File | Contents |
|---|---|
| `main.cpp` | Qt application entry point. |
| `scanner_app.cpp/.h` | Main window: controls, async scanning, frame processing, saving and settings. |
| `sane_scanner.cpp/.h` | Scanner access via SANE: querying resolutions/bit depths/scan area and reading the image into a `cv::Mat`. |
| `film_frames.cpp/.h` | Frame detection and auto levels (port of `detect()` / `auto_levels()` from `sane-epv600`'s `film-frames.py`). |
| `dust_removal.cpp/.h` | Dust speck removal (port of `remove_dust()` from `film-frames.py`). |
| `photo_editor.cpp/.h` | Per-photo edit tab (adjustments, rotate, mirror, save). |
| `Makefile` | Build using `pkg-config`, Qt `moc` and linking against `libsane`. |
