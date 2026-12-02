# Leditor 1.12.0-alpha

![](assets/leditor.png)

Leditor is a modern and robust text and source code editor for Linux and Windows.

## Installation

**Windows x64** — [Download the latest offline MSI](https://github.com/Bartzin55/Leditor/releases/latest/download/Leditor-x64.msi). Choose English, Portuguese or Spanish, then install for yourself or everyone on the PC.

**Linux** — Binary distribution is not yet available. Download [install.sh](https://raw.githubusercontent.com/Bartzin55/Leditor/main/install.sh) and run `bash install.sh` to automate the local build and installation.

## Features

- Editing text files in UTF-8 format.
- Independent windows with multiple document tabs.
- Integrated file manager: browse, create, copy, move, rename, and delete files and folders
- Light and dark themes.
- Optional autosave.
- Named work sessions, a searchable session manager and last-window restoration.
- In-place Markdown rendering and formatting commands.
- integrated viewing of image files (.jpg and .png) and PDFs.
- Integrated terminal.
- No internet required.

The interface is available in **English, Brazilian Portuguese, and Spanish**.

## Editing Markdown

Open a `.md` file and press **Ctrl+M** or click the blue **M** on the toolbar.
The live renderer shows formatting in the editor while you type. Move the caret
into a formatted span to see its delimiters. Click a rendered table, image,
list or code block to edit its source. Move the caret outside to see the result.
**Ctrl+L** independently toggles read-only mode. With both switches on, the
reading view supports following links and opening local files.

The **Markdown** menu includes headings, emphasis, lists, code, rules and
tables. Emphasis applies to the selection or the word at the caret. In a blank
space it leaves the caret between the markers. Choose a table size in the
10 × 10 grid or press **Ctrl+Shift+T** for two columns and two rows, including
the header. **Ctrl+D** toggles the explorer. The minimap is in the **View** menu.
See **Other → Keyboard shortcuts** for the full list.

## Windows and sessions

Choose **File → New window** or launch Leditor again to open an empty window.
Right-click a document tab and choose **Open in new window** to move the current
text and cursor, including unsaved edits.

With **Other → Restore session** enabled, only the first window restores a
workspace. Closing an earlier window prompts for unsaved documents. The last
window you close determines the folder and tabs restored next time. With
restoration turned off, startup opens an empty editor.

Use **Sessions → Save session** to name the current workspace. **Save session as**
creates another preset. **Close session** returns to the global workspace.
**Recent sessions** lists the ten most recently used presets. **Saved sessions**
lets you search, open, rename, duplicate or delete them. A single click selects
a row and a double click opens it. Selecting a session open in another window
brings that window forward.

For a backup, copy the desired `session-<id>.ini` from Leditor's user data
directory. On Linux the default is `~/.local/share/leditor`. The global
workspace continues to use `session.ini`. Keep the original filename when
restoring a backup. Document paths still refer to the original files.

## What's Next

Leditor's roadmap focuses on richer editing, broader file support, and a more customizable workspace:

- **Language Server Protocol (LSP) support** for language-aware editing tools.
- **Advanced text-editing features** for more demanding workflows.
- **CSV viewer** within the editor.
- **Additional interface languages** and localization.
- **Support for more text encodings.**

These features are planned for future releases and are not included in version 1.12.0-alpha.

## Get Started

See [BUILD.md](BUILD.md) for Linux and Windows build instructions, [DEVELOPMENT.md](DEVELOPMENT.md) for technical notes, and [VALIDATION.md](VALIDATION.md) for test results and current limitations.

## License

[MIT license](LICENSE). See [THIRD_PARTY.md](THIRD_PARTY.md) for dependency licenses and runtime redistribution requirements.

## Development Transparency

Most of Leditor's code is generated with the assistance of artificial intelligence, under human supervision.
