# Batchscanner (visor_v600)

Batch film negative scanner for the **Epson Perfection V600**.

It scans the 35 mm negative strips placed in the V600 film holder,
automatically slices them into individual frames, inverts them to positives,
and lets you adjust and save each photo as JPEG.

## Features

### Scanning
- Talks directly to the scanner through **SANE** (uses the `epkowa` driver or,
  if not available, `epsonscan2`), with the transparency unit (TPU).
- **Tira 1** / **Tira 2** (Strip 1 / Strip 2): scans only one of the two
  strips in the film holder.
- **Scan all**: scans both strips in a single pass and splits them.
- Selectable resolution: 600, 1200, 2400 or 4800 DPI.
- Film type: **Black & White** or **Color (negative)**.
- Frame format:
  - **Full frame (24x36)**: 6 photos per strip (12 in total).
  - **Half frame (18x24)**: 12 photos per strip (24 in total), for
    Olympus PEN-style cameras.
- Scanning runs in the background without freezing the UI. The application
  cannot be closed while a scan is in progress.
- Supports 8- and 16-bit scans, in color or grayscale.

### Automatic processing
- Negative-to-positive inversion.
- 4 % safety crop on the edges of each frame (overscan).
- 90° rotation so the photo ends up in landscape orientation.
- **Color**: independent normalization of each channel (removes the orange
  mask of the negative).
- **Black & White**: full desaturation and contrast normalization.

### Per-photo editor
Each frame opens in its own tab with its own "digital development" controls:
- **Brightness**, **contrast**, **gamma**, **red (tint)** and
  **blue (temperature)** controls with real-time preview.
- **Rotate** (90° clockwise) and **Mirror** (horizontal flip) buttons.
- **Save** a single photo with a dialog to choose name and folder.
- Tabs can be closed to discard unwanted photos.

### Saving
- **GUARDAR TODO (Auto)** (Save all): saves all open photos to the default
  folder.
- **GUARDAR TODO EN...** (Save all to...): lets you pick a folder, which
  becomes the new default.
- Photos are numbered sequentially as `SCN000001.jpg`, `SCN000002.jpg`, ...
  continuing from the highest number already in the folder. If `SCN999999`
  is reached, it offers to create an `Archivados_<date>` subfolder.

### Persistent settings
The application remembers between sessions, in the `~/.bscanner` file:
- Destination folder (defaults to the user's Pictures folder).
- Last resolution (DPI), film type and frame format.

```
/home/user/Pictures/Negatives
dpi=1200
film=1
frame=full
```

## Requirements

- Linux with SANE.
- Qt 5 (Widgets, Gui, Core, Concurrent).
- OpenCV 4.
- C++11 compiler (g++) and `make`.
- Epson SANE driver for the V600: **Image Scan! / iscan (`epkowa`)** or
  **Epson Scan 2 (`epsonscan2`)**, available from Epson's support website.

## Installing dependencies

On Debian / Ubuntu:

```bash
sudo apt install build-essential pkg-config \
    qtbase5-dev qtbase5-dev-tools qtchooser \
    libopencv-dev libsane-dev sane-utils
```

Also install the Epson driver (`epsonscan2` package, or `iscan` with the V600
plugin) and check that the scanner is detected:

```bash
scanimage -L
```

## Building

```bash
make
```

This produces the `visor_v600` executable in the project directory.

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

1. Place the negative strips in the V600 film holder (positions 1 and 2).
2. Choose DPI, film type and format (full / half frame).
3. Press **Tira 1**, **Tira 2** or **ESCANEAR ... FOTOS (Todo)** (scan all).
4. Adjust each photo in its tab if needed and close the ones you don't want.
5. Press **GUARDAR TODO (Auto)** or **GUARDAR TODO EN...**.

> Note: the user interface is in Spanish; button names are shown as they
> appear in the application.

## Code structure

| File | Contents |
|---|---|
| `main.cpp` | Qt application entry point. |
| `scanner_app.cpp/.h` | Main window: controls, async scanning, frame slicing, saving and settings. |
| `sane_scanner.cpp/.h` | Scanner access via SANE and reading the image into a `cv::Mat`. |
| `photo_editor.cpp/.h` | Per-photo edit tab (adjustments, rotate, mirror, save). |
| `Makefile` | Build using `pkg-config`, Qt `moc` and linking against `libsane`. |
