# C4D Marking Menu

[简体中文](README.md) | English

A Maya-style marking menu plugin built for Cinema 4D. Hold and flick your mouse button in the **3D Viewport, Object Manager, Node Editor, Attribute/Material Manager, Timeline, Texture UV Editor**, and 10+ other C4D windows to open context-specific radial menus—while preserving native short-click context menus and viewport navigation.

- **Platform**: Windows x64
- **Supported Versions**: Cinema 4D **2023 / 2024 / 2025 / 2026 / 2027** (recommended minimum: 2023.0.1, 2024.3.2+, 2025.0.1, 2026.0.0, 2027.0.0)

## Preview

| Right-Click Marking Menu | Ctrl + Right-Click |
| :---: | :---: |
| ![Preview 1](<image/image (1).png>) | ![Preview 2](<image/image (2).png>) |
| **Shift + Right-Click** | **Menu Editor (Multi-Window & Live Preview)** |
| ![Preview 3](<image/image (3).png>) | ![Preview 5](<image/image (5).png>) |
| **Preset Library (Primary & Submenu Presets)** | **General & Style Settings** |
| ![Preview 6](<image/image (6).png>) | ![Preview 7](<image/image (7).png>) |

---

## Features

- **Multi-Window Context Targeting (16 C4D Window Categories)**: Create dedicated menus for the **3D Viewport, Object Manager, Node Editor, Attribute Manager, Material Manager/Editor, Timeline (Dope Sheet / F-Curve), Asset Browser, Layer/Coordinate/Structure/Take Managers, Picture Viewer, Texture UV Editor, and Other Windows**. The same shortcut can be bound cleanly across different windows without conflict. Built-in docked panel region tracking lets you right-click any docked panel on the first click without left-clicking to focus it first.
- **Customizable Shortcut Sets (Up to 16) × 4 Editing Modes**: Ships with **RMB**, **Ctrl + RMB**, and **Shift + RMB** by default, and lets you freely combine **Right / Middle / Side Mouse Buttons (X1, X2)**, modifiers (`Ctrl` / `Shift` / `Alt`), and **62 Hold Keyboard Keys** (5-row compact QWERTY grid, one-click key capture, and quick clear) across up to 16 sets. In the 3D Viewport, customize menus independently for **Point / Edge / Polygon / Object** modes or batch-edit multiple modes at once.
- **Zero-Conflict Native Controls**: Each window has independent **Enable** and **Native RMB Menu** toggles so short right-clicks continue opening C4D's native context menu, and native navigation (`Alt + RMB`, etc.) stays intact. To keep C4D's native plain-RMB drag-select in the 3D Viewport, simply rebind the plain RMB set to `X + RMB` / Middle / Side button or toggle it off.
- **Flexible 8 Radial Directions + Multi-Column Lower Bar + Dual Preset Libraries**: Any of the 8 radial direction slots can be removed or re-added as needed; the lower section supports up to 32 buttons arranged in **1–4 columns**, and any button can open a submenu of up to 128 items (1–4 columns). Save and reuse entire menus via **Primary Menu Presets** (up to 64) or reusable **Saved Submenu Groups** (up to 64).
- **Resizable Multi-Column Live Preview & Drag-and-Drop Editing**: Features a resizable **Windows | Shortcuts | Live Preview | Editor** layout with persisted column widths. Drag commands directly from Cinema 4D's **Command Manager (`Shift+F12`)** onto preview buttons or editor lists (including the Submenu Editor) to replace or append items; long-press and drag in the Live Preview to reorder/swap buttons, or right-click to cut, copy, and paste across shortcut sets.
- **All-Command Search & Native Categories**: Pick from built-in C4D categories (Edit Modes, Spline, Mesh, Generator, Deformer, Field, Tags, Modeling Tools, MoGraph, etc.), search all built-in and third-party plugin commands with relevance ranking, or bind directly by Command ID / Sub-ID.
- **Appearance Customization & Bilingual UI**: Customize menu radius, cancel zone, display delay, corner radius, button size, font size, native C4D icon scale, background transparency, and color themes (both global defaults and per-button overrides). Full **Chinese / English** localization with automatic Cinema 4D language detection.
- **Cross-Panel Transparent Overlay & High-DPI Support**: Independent transparent overlay renders cleanly across panel borders without clipping and automatically shifts away from screen edges. Fully adapted for Windows 125%–200% High-DPI scaling and multi-monitor setups.
- **Ready Out of the Box, Portable Backups & Update Checker**: Includes a built-in default configuration ready for immediate use. Export and import `.c4dmenu` files containing all windows, shortcut sets, 4-mode menus, styles, and primary/submenu presets (also includes `Default-Configuration.c4dmenu`). Built-in GitHub update checker supports silent checks on each Cinema 4D startup and manual checks with in-app release notes and direct download links.

---

## Download & Installation

Download the latest release from the [**Releases**](https://github.com/CG-Bai/c4d-marking-menu/releases) page (please close Cinema 4D before installing or upgrading):

### Option 1: Windows One-Click Installer (Recommended)

<p>
  <img src="image/image%20(8).png" width="800" alt="C4D Marking Menu Installer" />
</p>

1. Download and double-click **`C4D-Marking-Menu-2023-2027-v0.23.1-Setup.exe`** (click "Yes" on the UAC prompt to allow administrator permissions).
2. The installer automatically detects installed Cinema 4D 2023–2027 versions and paths (you can also add custom directories manually).
3. Select the target versions and click **Install** (supports clean upgrades over older versions and one-click uninstall while keeping your personal menu settings intact).
4. Launch Cinema 4D and open **Extensions → C4D Marking Menu · Settings** from the top menu bar.

### Option 2: Manual ZIP Installation

1. Download **`C4D-Marking-Menu-2023-2027-v0.23.1.zip`**.
   > **Tip**: If Cinema 4D does not load the plugin after manual extraction, right-click the `.zip` file before extracting → **Properties** → check **Unblock** at the bottom → click OK, then extract again.
2. Extract the archive and open the folder matching your Cinema 4D version:
   - **Cinema 4D 2023 / 2024 / 2025**: Open the corresponding `2023`, `2024`, or `2025` folder.
   - **Cinema 4D 2026 & 2027**: Open the **`2026-2027`** folder (both share the same official Maxon ABI).
3. Copy the entire **`c4d_marking_menu`** folder into your Cinema 4D installation's or preferences directory's `plugins` folder.
   > **Note**: Place only one `c4d_marking_menu` folder per Cinema 4D version. Do not copy the archive root or all four version folders into `plugins`, or Cinema 4D will report duplicate plugin IDs.

---

## Basic Usage

- **Trigger & Execute**: In any enabled C4D window (3D Viewport by default), hold `RMB` (or `Ctrl + RMB` / `Shift + RMB` / your custom trigger), flick toward the target button, and release to run the command or switch tools.
- **Open Submenus**: Hover over a submenu button to expand its items automatically, move to the desired item, and release to execute.
- **Cancel**: Move back into the center circle, release over an empty area, or press `Esc`.
- **Edit & Save**: The settings window is organized into **Menu Editor**, **Presets**, and **General & Style** tabs. Add target windows, customize triggers, drag-and-drop commands, and manage primary/submenu presets, then click **Save & Apply** at the bottom right to save to disk. Use **Export Full Config / Import Config** to transfer `.c4dmenu` backups between machines, and check for plugin updates anytime under **General & Style**.
