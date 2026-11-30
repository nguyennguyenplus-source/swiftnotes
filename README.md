<div align="center">

<img src="docs/images/logo.svg" alt="Swift Note S" width="120">

# Swift Note S

**Write naturally. Ink that keeps up with your pen.**

A fast, lightweight handwriting and note-taking app for students, teachers and anyone who thinks with a stylus.

[Download](#download) · [Features](#features) · [Shortcuts](#keyboard-shortcuts) · [FAQ](#faq)

<img src="docs/images/hero.png" alt="Swift Note S main window" width="900">

</div>

---

## Why Swift Note S?

- **Ink that feels like paper.** Strokes follow your pen with almost no delay, stay razor-sharp at any zoom level, and look the same while you write and after you lift the pen.
- **Light on your computer.** It starts quickly, uses little memory, and uses no CPU while you are not writing, so it will not drain your laptop battery.
- **Made for study and STEM.** Perfect shapes, 3D solids, graph paper, rulers and PDF annotation are built in.
- **Your notes are yours.** Everything is saved in one open `.swnote` file, with automatic background saving and no cloud account required.
- **Vietnamese first-class.** Type with UniKey, EVKey or the Windows Vietnamese keyboard (Telex/VNI) directly in text boxes.

## Features

### Natural writing

Pen, pencil, calligraphy and highlighter, each with adjustable color, thickness and pressure sensitivity. Built-in stabilization smooths shaky lines without rounding off sharp corners.

<img src="docs/images/writing.png" alt="Handwriting with different pens" width="800">

### Erase exactly what you want

Erase a whole stroke or just the part you touch. After erasing, the app switches back to your pen automatically. You can also erase pencil strokes only and leave pens and highlights untouched.


### Perfect shapes in one gesture

Draw roughly and hold the pen, and your sketch snaps into a clean shape. Shapes stay editable: resize, rotate, change corner radius and color at any time.

14 shapes are included: lines, arrows, rectangles, ellipses, triangles, diamond, parallelogram, pentagon, hexagon, 2D axes, and **3D cube and pyramid** with automatic dashed hidden edges, which is ideal for geometry notes.

<img src="docs/images/shapes.png" alt="Editable shapes and 3D solids" width="800">

### Text, with Vietnamese typing built in

Click anywhere to add a text box. Choose from 7 fonts, bold, italic, underline, alignment and bullet lists.


### Select, move and format

Drag a box around anything to select strokes, shapes, text and images together. A floating bar appears next to your selection for quick color, thickness, style, duplicate and delete. Pasted images can be moved, rotated and cropped without losing the original.

<img src="docs/images/select.png" alt="Selection and floating toolbar" width="800">

### Blackboard mode

Switch to a dark canvas in one key press. Black and gray ink flips to white while your blue, red, green and highlight colors stay the same. Export a clean white PDF for printing, or a blackboard PDF, from the same note.

<table>
<tr>
<td><img src="docs/images/blackboard-light.png" alt="Light mode"></td>
<td><img src="docs/images/blackboard-dark.png" alt="Blackboard mode"></td>
</tr>
</table>

### PDF annotation and export

Open a PDF and write on top of it. Export your notes to PDF with everything kept as sharp vector graphics, or to PNG.


### Multiple pages and quick navigation

A page sidebar shows thumbnails of every page. Drag to scroll with smooth momentum, jump to a page, and add pages as you go.


## Download

> Swift Note S is in active development (`v0.7.0`). Installers will be published on the [Releases](https://github.com/nguyennguyenplus-source/swiftnotes/releases) page.

| Platform | Status |
|---|---|
| Windows 10 / 11 (64-bit) | Available first |
| Linux | In development |

**Recommended:** a Windows device with a pen or touch screen. Mouse and trackpad also work.

## Keyboard shortcuts

| Key | Action | Key | Action |
|---|---|---|---|
| `I` | Pen | `T` | Text |
| `E` | Eraser | `S` | Select |
| `G` | Shapes | `B` | Blackboard mode |
| `Shift` + draw | Straight line | `Space` + drag | Pan canvas |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo | `Ctrl+S` | Save |
| `Ctrl+D` | Duplicate | `Ctrl+V` | Paste text or image |
| `Ctrl` + scroll | Zoom | `Ctrl+0` | Reset zoom to 100% |

## Coming soon

- Close-up writing area with palm guard
- Vertical spacer: insert or remove space between your notes
- Linux version
- Import `.xopp` files from Xournal++

## FAQ

**Is it free?**
Yes, for personal, educational and other noncommercial use. See [License](#license).

**Do I need an account or internet connection?**
No. Swift Note S works fully offline and stores your notes on your own computer.

**Where are my notes stored?**
In `.swnote` files you choose. The original PDF is embedded unchanged, so your annotations never alter it.

**Which pens are supported?**
Any Windows Ink-compatible stylus (Surface Pen, Wacom, Huion, XP-Pen, and active pens on touch laptops).

## Feedback

Found a bug or have an idea? Please open an [issue](https://github.com/nguyennguyenplus-source/swiftnotes/issues).

## License

Swift Note S is licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). It is free for noncommercial use, and commercial use requires separate permission. Bundled fonts and icons keep their own open-source licenses.

<sub>Built with Rust and C++20 · Direct2D / DirectWrite · `.swnote` document format</sub>
