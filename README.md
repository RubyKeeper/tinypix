# TinyPix

A lightweight, fast, and portable image editor for Linux (Linux Mint / Ubuntu / Debian), written in pure C11 with GTK3, Cairo, Pango, Fontconfig, and libwebp.

![TinyPix Screenshot](assets/screenshot.png)

## Features

- **Core Editing:** Crop with darkened background overlay, rule-of-thirds grid, resize handles and aspect presets; Image Resize with aspect ratio lock; Canvas Size with 3×3 anchor; 90° rotation and horizontal/vertical flipping; Color Adjustments (brightness, contrast, saturation, grayscale, invert) with live preview.
- **Image Layers:** Overlay images from files, clipboard (`Ctrl+V`), or Drag-and-Drop on top of the current image; move, resize with 8 handles (aspect lock on corners, `Shift` for free resize) or exact pixels, crop individual layers, rotate/flip, adjust color and opacity, toggle visibility, reorder, and merge down.
- **Drawing & Annotations:** Freehand pen, semi-transparent highlighter, line, arrow, rectangle/ellipse (outline or filled), plus region pixelation and blur for redacting sensitive details.
- **Editable Text Layers:** Add multiple multiline text layers, reorder layers, drag them directly on the canvas, and adjust font family, size, bold/italic styles, alignment, text color, customizable outline color, and drop shadow in real time.
- **Portable & System Fonts:** Automatically loads system fonts and custom `.ttf` / `.otf` fonts from a local `fonts/` directory next to the binary, plus on-the-fly folder loading via Fontconfig.
- **Fast Workflow:** New blank canvas (`Ctrl+N`), Drag-and-Drop (opens image when empty, adds layers when an image is already open), recent files menu, image metadata viewer, clipboard support (`Ctrl+C` / `Ctrl+V`), cursor-centered zoom, panning (drag or `Space`+Drag / middle mouse), Undo/Redo history, and accurate unsaved changes confirmation.
- **Format Support:** Opens PNG, JPEG, BMP, WebP, and GIF; saves to **PNG**, **JPEG** (quality 10–100), **WebP** (quality 10–100, lossless at 100), and **BMP**.
- **Portable:** Single native binary using standard system desktop libraries, with `lib/` supported as an optional fallback directory for any non-system libraries.

## Quick Start (Prebuilt Release Archive)

**Requirements:** x86_64 Linux with glibc 2.35+ and GTK 3 (Ubuntu 22.04+, Linux Mint 21+, Debian 12+). All runtime dependencies (GTK, Cairo, Pango, Fontconfig, `libwebp`) are already part of the standard GTK 3 desktop stack on these systems; `lib/` is checked as a fallback only if a library is missing from the system.

### Portable Run (No Installation)

Download the prebuilt archive (`tinypix-vX.Y.Z-linux-x86_64.tar.gz`) from the GitHub **Releases** page, extract it anywhere, and run immediately:

```bash
tar -xzf tinypix-*.tar.gz
cd tinypix
./tinypix
```

You can also pass an image path directly:

```bash
./tinypix path/to/image.png
```

### Install & Uninstall

To install TinyPix for the current user (`~/.local/bin`, application menu entry, icon, and file manager **Open With** integration — no `sudo` required), run from the extracted release folder:

```bash
./install.sh
```

To install system-wide into `/usr/local`:

```bash
sudo PREFIX=/usr/local ./install.sh
```

To uninstall:

```bash
./uninstall.sh
# or for a system-wide installation:
sudo PREFIX=/usr/local ./uninstall.sh
```

> **Tip:** If you prefer to keep the binary inside its extracted folder without copying it to `~/.local/bin`, you can run `./register.sh` instead to only create the desktop menu entry pointing to the current folder.

## Portable Fonts

Place any `.ttf` or `.otf` font files into the `fonts/` directory next to the `tinypix` binary — they will be loaded automatically on startup alongside your system fonts. You can also load any additional font directory on the fly using the folder button on the text toolbar.

## Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| `Ctrl + N` | New blank canvas |
| `Ctrl + O` | Open image |
| `Ctrl + S` / `Ctrl + Shift + S` | Save / Save As |
| `Ctrl + C` / `Ctrl + V` | Copy / Paste from clipboard (as a new layer when an image is open) |
| `Ctrl + Shift + V` | Paste from clipboard as a new canvas |
| `Ctrl + Z` / `Ctrl + Shift + Z` / `Ctrl + Y` | Undo / Redo |
| `Ctrl + Mouse Wheel` | Zoom in / out at cursor |
| `Drag (View mode)` / `Space + Drag` / `Middle Drag` | Pan canvas |
| `Ctrl + 0` / `1` | Fit to window / 100% zoom |
| `C` | Crop tool (`Enter` to apply, `Esc` to cancel) |
| `L` | Image layers tool (arrows / `Shift+Arrows` nudge, `Delete` removes layer) |
| `R` | Resize image (or active layer in Layers mode) |
| `A` | Color adjustments (or active layer in Layers mode) |
| `B` | Drawing & annotations tool |
| `T` | Text layers tool (`Delete` to remove active layer) |
| `[` / `]` | Rotate 90° left / right (or active layer in Layers mode) |
| `H` / `V` | Flip horizontal / vertical (or active layer in Layers mode) |
| `Ctrl + Q` | Quit |

## Building from Source

### Dependencies (Linux Mint / Ubuntu / Debian)

```bash
sudo apt update
sudo apt install build-essential libgtk-3-dev libfontconfig1-dev libwebp-dev
```

### Compile, Install & Run

```bash
make
./tinypix
```

Install from source:

```bash
# For the current user (~/.local)
make install-user
make uninstall-user

# System-wide (/usr/local)
sudo make install
sudo make uninstall
```

To run the unit tests:

```bash
make test
```

Icons (crop, resize, and the application icon) live in `data/icons/` and are compiled into the binary via GResource, so `glib-compile-resources` (part of `libglib2.0-dev-bin`, pulled in by `libgtk-3-dev`) is required.

To build the portable release archive (`tinypix-vX.Y.Z-linux-x86_64.tar.gz`):

```bash
make dist VERSION=1.0.1
```

For a debug build with AddressSanitizer and UndefinedBehaviorSanitizer:

```bash
make debug
```

## License

This project is released into the public domain under [The Unlicense](LICENSE). You are free to copy, modify, publish, use, compile, sell, or distribute this software for any purpose, commercial or non-commercial, and by any means.
