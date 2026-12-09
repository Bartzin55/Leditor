# Leditor 0.8.0-alpha

**A lightweight, offline text editor for Linux and Windows.**

Open a file or an entire folder, jump straight to the line you need, and keep several documents open without losing your place. Leditor gives you a clean workspace for notes, configuration files, source code, and everyday UTF-8 text editing.

- **Keep your files within reach.** Browse multiple folders in the built-in file explorer and drag tabs to organize your workspace. Each tab remembers its cursor position, selection, and undo history while it’s open.
- **Find your way through long files.** Press `Ctrl+F` to find and replace text or `Ctrl+G` to jump to a line. Turn on the clickable minimap to see where you are and move around the document.
- **Pick up where you left off.** Autosave writes changes to files you’ve already saved. Session restore brings back open tabs, folders, and available drafts. If a file changes on disk, autosave keeps your edits in the editor and leaves the disk copy intact.
- **Make the editor yours.** Choose a light, dark, or system theme. Adjust zoom, line numbers, word wrap, and indentation. Switch the interface between English, Brazilian Portuguese, and Spanish.
- **Edit with fewer keystrokes.** Use bracket matching, automatic delimiter pairing, and commands to change case, sort selected text, or trim trailing whitespace on save.

Leditor runs offline and preserves existing UTF-8 byte order marks and line endings, including mixed line endings within the same file.

## Build and run

Extract the ZIP archive and open a terminal in the directory containing `Cargo.toml`. Once the native dependencies are installed, run the editor with:

```sh
cargo run
```

Cargo builds the Rust controller and the C++17 bridge to Qt 6 and QScintilla 2. The project uses no external crates and can also be built and run with `cargo run --locked --offline`. The Qt and QScintilla shared libraries and the Qt platform plugin must be installed on the machine running the editor.

### Arch Linux

With Rust and Cargo installed, install the native dependencies:

```sh
sudo pacman -S --needed gcc binutils qt6-base qscintilla-qt6
```

If you need to install the Rust toolchain through `pacman`, use the `rust` package. For native Wayland support, also install `qt6-wayland`. Run `cargo run` from your graphical session.

### Debian 13

```sh
sudo apt install cargo rustc g++ binutils qt6-base-dev qmake6 libqscintilla2-qt6-dev
cargo run
```

### Windows x64

Open the **MSYS2 UCRT64** terminal and make sure your MSYS2 packages are up to date. Install Rust, the C++ compiler, and the Qt libraries from the same environment:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-rust mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-qscintilla-qt6
```

In that terminal, go to the extracted project directory and run `cargo run`. UCRT64 puts the required tools and DLLs on the search path. To build an optimized executable, run `cargo build --release`. The resulting `target/release/leditor.exe` depends on the DLLs from that environment.

The build uses `qmake6 -query` to locate Qt headers and libraries. For a custom installation, set `QMAKE6`, `CXX`, and `AR` to point to the corresponding tools.

## License

Leditor is licensed under the **GNU General Public License v3.0 or later (GPL-3.0-or-later)**. Qt and QScintilla retain their own licenses. [Read the full license](LICENSE).

## AI-assisted development

Much of Leditor’s code is written with the help of generative AI under human supervision. The project maintainer sets the direction, reviews changes, and decides what gets released.