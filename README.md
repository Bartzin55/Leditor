# Leditor 0.12.0-alpha

**A lightweight, offline text editor for Linux and Windows.**

Open a file or an entire folder, jump straight to the line you need, and keep several documents open without losing your place. Leditor gives you a clean workspace for notes, configuration files, source code, and everyday UTF-8 text editing.

- **Complete words as you type.** After two characters, QScintilla suggests words from the current document. Move through the list with the arrow keys, press `Enter` or `Tab` to accept, or `Esc` to dismiss. **Edit → Autocomplete** is on by default and remembers your choice.
- **Read PDFs beside your notes.** Open a PDF from **File** or the explorer. Scroll through pages, drag to select text, and press `Ctrl+C` to copy. Use the same zoom controls as for images. Each PDF opens read-only, with only the zoom level in the footer.
- **Spot a file at a glance.** Tabs and the explorer share the same icons. Folders change appearance when expanded. Untitled tabs use the text icon, and [the extension list](assets/icons/extensions.txt) defines which files use the source code icon.
- **Run commands where you work.** Press `Ctrl+J` to bring up a shell in your project folder. Keep a build running in one tab, use another for Git, and hide the whole panel when you need more space.
- **Read code in color.** Leditor recognizes source files by name or extension. Choose a different language for any tab in **View → Syntax Highlighting**. Switch off **Detect language** to open new documents as plain text.
- **Preview images alongside your work.** Open a PNG or JPEG from **File** or the explorer. The read-only preview gives the whole tab to the image. Use the View menu, `Ctrl++`, `Ctrl+-`, `Ctrl+=`, or `Ctrl` and the mouse wheel to zoom.
- **Keep your files within reach.** Browse multiple folders in the built-in file explorer and drag tabs to organize your workspace. Each tab remembers its cursor position, selection, and undo history while it’s open.
- **Find your way through long files.** Press `Ctrl+F` to find and replace text or `Ctrl+G` to jump to a line. Turn on the clickable minimap to see where you are and move around the document. The minimap follows the active syntax colors and switches back to a single color for plain text.
- **Pick up where you left off.** Autosave writes changes to files you’ve already saved. Session restore brings back open tabs, folders, and available drafts. If a file changes on disk, autosave keeps your edits in the editor and leaves the disk copy intact.
- **Make the editor yours.** Choose a light, dark, or system theme. Adjust zoom, line numbers, word wrap, and indentation. Switch the interface between English, Brazilian Portuguese, and Spanish.
- **Edit with fewer keystrokes.** Use bracket matching, automatic delimiter pairing, and commands to change case, sort selected text, or trim trailing whitespace on save.

Leditor runs offline and preserves existing UTF-8 byte order marks and line endings, including mixed line endings within the same file.

The PDF viewer uses [Qt PDF](https://doc.qt.io/qt-6/qtpdf-index.html) and its PDFium engine. Text selection requires an existing text layer. Image-only scans can be viewed and zoomed. Password-protected files cannot be unlocked in Leditor.

## Integrated terminal

The **Terminal** menu sits beside **Window**. Each new shell starts in the active folder in the explorer, even when the sidebar is hidden. With no folder open it starts in your home directory. Changing folders leaves existing terminals in place.

Drag the divider above the terminal to resize it. Find and replace and Go to line open between the document and the terminal. Hiding the panel preserves tabs, scrollback and running processes until you close them or quit Leditor. Terminal sessions are local to the running app and are never replayed on startup.

| Shortcut | Action |
| --- | --- |
| `Ctrl+J` | Show or hide the panel. Create a shell if there are no tabs. |
| `Ctrl+T` | Open a new terminal tab. |
| `Alt+Del` | Close the active terminal while the panel is visible. |
| `Ctrl+Shift+C` / `Ctrl+Shift+V` | Copy the terminal selection or paste into the shell. |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Switch to the next or previous document in tab order. |
| `Ctrl+Shift+O` / `Ctrl+Shift+W` / `Ctrl+Shift+N` | Open, close or create a folder. |

The [Alacritty terminal core](https://github.com/alacritty/alacritty) runs an interactive shell using a PTY on Linux and ConPTY on Windows. Linux uses `$SHELL` or the account shell. Windows uses an absolute executable path from `SHELL` when available, otherwise `ComSpec` (usually `cmd.exe`). Your shell loads its usual interactive startup files. ANSI colors and Unicode are supported. Custom prompt icons require installed fonts with the corresponding glyphs.

A green dot marks a detected child process or an application using the alternate screen. Leditor asks before closing an active job, including when quitting with the panel hidden. Commands implemented inside the shell and detached processes may not be detected. In the terminal, `Ctrl+C` goes to the running program.

## Editor fonts

**View → Fonts** starts with **System Default**, the operating system’s monospaced font. Choose from ten [bundled open-source families](assets/fonts/README.md), including Fira Code, JetBrains Mono, and Source Code Pro. Your choice applies to the text in every editor tab and persists across launches. Menus, line numbers, tabs, and the status bar keep their original fonts.

On Linux, Leditor resolves the generic `monospace` family and checks the actual glyph widths. If the desktop supplies a proportional face, Leditor looks for a verified fixed-width alternative, including the bundled fonts.

To add a font, launch Leditor once, then copy a monospaced `.ttf` or `.otf` file into the appropriate folder.

| Platform | Folder |
| --- | --- |
| Linux | `~/.local/share/Leditor/fonts/` or `$XDG_DATA_HOME/Leditor/fonts/` if configured |
| Windows | `%LOCALAPPDATA%\Leditor\fonts\` |

Reopen **View → Fonts** to refresh the list. Fonts are registered for Leditor only. If a file is unreadable or proportional, selecting it shows a warning and keeps the last valid choice.

## Working with code

**Smart indentation** is on by default in **Edit**. Press Enter to keep the previous line’s tabs and spaces. Backspace removes a level of indentation or a complete Tab converted to spaces. Set the tab width from 1 to 8 spaces.

Open **View → Ruler** to show a vertical guide at column 80 or choose a column from 10 to 200. Characters beyond the limit appear in red. The guide starts hidden and leaves word wrap and file contents unchanged.

The syntax menu includes the native modes in QScintilla 2.14.1, including Rust, C, C++, C#, and Python. Some modes share a scanner. For ambiguous extensions such as `.h` or `.m`, select the desired language manually. A manual choice stays with its open tab. Restored files follow the saved detection preference.

## Build and run

Extract the ZIP archive and open a terminal in the directory containing `Cargo.toml`. Once the native dependencies are installed, run the editor with:

```sh
cargo run
```

Cargo builds the Rust controller and the C++17 bridge to Qt 6, Qt PDF and QScintilla 2. Use Rust 1.85 or newer. The first build downloads the locked terminal dependencies. To prepare for offline builds, run `cargo fetch --locked` once while online, then use `cargo run --locked --offline`. Use QScintilla 2.14.1 for Qt 6 or a compatible release. The Qt libraries (including `Qt6Pdf.dll` on Windows or `libQt6Pdf.so.6` on Linux), the QScintilla shared library and the Qt platform plugin must be installed on the machine running the editor. Include Qt’s JPEG image plugin (`imageformats/qjpeg.dll` on Windows or `imageformats/libqjpeg.so` on Linux) when distributing the application.

### Arch Linux

With Rust and Cargo installed, install the native dependencies:

```sh
sudo pacman -S --needed gcc binutils qt6-base qt6-webengine qscintilla-qt6
```

If you need to install the Rust toolchain through `pacman`, use the `rust` package. For native Wayland support, also install `qt6-wayland`. Run `cargo run` from your graphical session.

### Debian 13

```sh
sudo apt install cargo rustc g++ binutils qt6-base-dev qt6-pdf-dev qmake6 libqscintilla2-qt6-dev
cargo run
```

### Windows x64

Use Windows 10 version 1809 or newer with ConPTY support. Open the **MSYS2 UCRT64** terminal and make sure your MSYS2 packages are up to date. Install Rust, the C++ compiler, and the Qt libraries from the same environment:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-rust mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-qt6-pdf mingw-w64-ucrt-x86_64-qscintilla-qt6
```

In that terminal, go to the extracted project directory and run `cargo run`. UCRT64 puts the required tools and DLLs on the search path. To build an optimized executable, run `cargo build --release`. The resulting `target/release/leditor.exe` depends on the DLLs from that environment.

The build uses `qmake6 -query` to locate Qt headers and libraries. For a custom installation, set `QMAKE6`, `CXX`, and `AR` to point to the corresponding tools.

## Tests

Run `cargo test --locked --offline` after fetching dependencies. The Linux tests include a local PTY, job detection, resizing and text selection. On Linux, run `sh tests/native-checks.sh` from the project root to exercise the Qt and QScintilla integration offscreen, including font loading, syntax colors in the minimap, indentation, the ruler, autocomplete, embedded icons, image previews, PDF zoom and text copying.

## License

Leditor is licensed under the **GNU General Public License v3.0 or later (GPL-3.0-or-later)**. Qt, QScintilla and the Rust crates listed in `Cargo.lock` retain their own licenses. The [bundled fonts](assets/fonts/README.md) are distributed under the SIL Open Font License 1.1. [Read the full license](LICENSE).

## Development Transparency

Most of Leditor's code is generated with the assistance of artificial intelligence, under human supervision.
