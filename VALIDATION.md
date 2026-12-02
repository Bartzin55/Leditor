# Validation — Leditor 1.12.0-alpha

2026-12-02. Built from 1.11.0-alpha, commit `8794771703acc35a44653b4fe9305138e43ff41e`.

| Check | Result |
| --- | --- |
| Linux x86_64, locked offline build and all-targets Cargo check | Passed |
| Default `cargo test --locked --offline` under X11 | 46 passed, 15 optional tests skipped by default |
| Five optional graphical tests, run individually | Passed under Xvfb and Openbox |
| Windows x86_64 GNU Cargo check | Passed using host GTK pkg-config metadata |
| Rust formatting, patch whitespace and Bash installer syntax | Passed |

The new graphical test exercised all four combinations of live rendering and read-only mode. It clicked a rendered table to reveal its Markdown, checked accented text and combined emphasis, saved a live document and compared the exact contents on disk. It tested undo, empty formatting markers, keyboard commands, the 2 × 2 table shortcut and the 10 × 10 grid action. Other graphical tests covered the existing reading view, local and HTTP images, clipboard, find/replace, minimap, and image sizing under zoom. English, Portuguese and Spanish catalog consistency is included in the default suite.

Ten optional tests were not run. GTK/GDK emitted layout and frame timing warnings during optional regression tests. Performance on very large Markdown documents was not benchmarked. Complex blocks expose their Markdown source while being edited. Windows checking covered Rust types and the resource build step only. Native Windows linking, GUI, installer execution and Wayland behavior were not exercised here.

## Previous validation — Leditor 1.11.0-alpha

2026-11-30. Source base: published 1.10.1-alpha, commit
`783a825e40d7008a8e826c167592d1db0d94751d`.

| Check | Result |
| --- | --- |
| Linux x86_64 development build, locked dependencies | Passed |
| Rust formatting, all-target Cargo check and patch whitespace | Passed |
| Default Cargo test suite, Linux X11 | 46 passed, 14 optional tests ignored |
| Three additional graphical tests | Find/replace, focus and minimap; Markdown/read-only and duplication; integrated terminals all passed |
| Two launches of the compiled application | Each produced a separate window in one process, with a private D-Bus and again with the bus unavailable |
| Windows GNU target | Cargo type-check passed with host GTK pkg-config metadata |

Linux tests used Rust 1.100.0, GTK 4.24.1, GtkSourceView 5.18.0, Xvfb
and Openbox. The new graphical test exercises the real window, menus, save
prompts and session manager. It covers moving unsaved text and its cursor,
canceling a close, closing three windows in B/A/C order, restoring C's folder
and draft, empty-name saves, in-place updates, Save As, global fallback,
filtering, duplicate, rename, opening a row, deletion, ten recent entries,
same-session window ownership and startup with restore off.
Additional tests cover restoring a copied preset and two conflicting autosaves.

The optional focus test initially sent a mock motion event to the pointer-focus
controller. It now targets the focus-mode controller, and passed on rerun.
GTK emitted layout measurement warnings during two optional graphical tests.
The remaining eleven optional tests were not run for this release.
No native Windows build, installer run, Windows GUI or Wayland session was
tested here. Windows checking did not link an executable. The source ZIP
contains build instructions for both systems.

## Previous validation — Leditor 1.10.1-alpha

2026-11-22. Tested on Linux x86_64 using GTK 4.24.1 and X11 (Xvfb/Openbox).
The Linux development build, formatting and Cargo checks passed.
The default suite passed 43 tests and skipped 14 optional tests.

Three optional graphical regressions passed individually: integrated terminal
sessions, Explorer mouse/keyboard actions and document tabs/bracket styles.
The terminal test moves the pointer between document, Explorer and terminal
with xdotool, types into the focused panes and switches the live terminal
between both themes. Captured images showed 30-pixel document and terminal
bars with a blue active indicator in both themes. The document tabs regression
emitted one GDK frame-timing warning.

Windows GNU Rust target checking passed using host GTK pkg-config metadata.
Native Windows and Wayland execution were not tested for this patch.

## Previous validation — Leditor 1.10.0-alpha

2026-11-22. Based on 1.9.2-alpha, commit
`5f8f2b6342a9f4e38d95175faa766bc8c7263bd6`. Linux x86_64, Rust 1.100.0,
GTK 4.24.1, GtkSourceView 5.18.0. Graphical checks ran with Xvfb, X11,
Openbox and xdotool.

| Check | Result |
| --- | --- |
| `cargo fmt --all -- --check`, `cargo check --locked --all-targets`, `cargo build --locked` | Passed on Linux (development build) |
| `cargo test --locked`, default parallel runner | 43 passed, 0 failed, 14 optional tests skipped |
| `integrated_terminal_sessions` and `find_replace_focus_and_minimap`, run separately | Both passed |
| Python bootstrap/installer suite | 21 passed with simulated installations |
| Windows GNU target Rust type check | Passed. Used the Windows Rust standard library and resource compiler, with host pkg-config metadata for GTK dependencies. |
| `bash -n install.sh` and `git diff --check` | Passed |

The terminal integration test launches real interactive Bash sessions. It checks
the home directory, a project path containing spaces, loading `.bashrc`, multiple
tabs, the busy indicator, preserving output and completing a job while hidden,
resizing the panel, search and go-to-line, interrupting with Ctrl+C, cancelling
a close and confirming that the foreground job exits after an accepted close.
The last shell exiting hides the panel. A separate unit test checks cursor
position replies after a wide Unicode character and true-color ANSI output.

To repeat the graphical cases from a running X11 desktop with a window manager:

```sh
cargo test --locked --bin leditor integrated_terminal_sessions -- --ignored
cargo test --locked --bin leditor find_replace_focus_and_minimap -- --ignored
```

The Find/Replace regression passed with GTK allocation warnings at small window
sizes and a non-finite adjustment diagnostic in the minimap path. The terminal
regression and default suite completed without those diagnostics. Windows
execution/linking, Wayland, the release build and a clean-machine installation
were not exercised for this version. Terminal icons require the corresponding
font glyphs. The activity indicator detects operating-system processes. Shell
built-ins executing inside the shell itself may leave the indicator off.

## Previous validation — Leditor 1.9.2-alpha

Linux/X11 basic checks passed with GTK 4.24.1: Cargo compilation of all targets,
formatting, the file safety/UI test, and the targeted native mouse/keyboard
test `explorer_pointer_shortcuts_and_clicks`. The latter exercises folder
expansion, single-click selection, double-click open, Ctrl+C with editor focus,
and F2 on both sides of the Explorer boundary. Native Windows and Wayland were
not tested for this patch. The full test suite was not rerun.

## Previous validation — Leditor 1.9.1-alpha

Date: 2026-11-17. Based on published 1.9.0-alpha commit
`edfb47fc1d5c53fbc7e5fc07d6a31d1e14a1cd1f`. No push performed.

## Environment and results

Linux x86_64; Rust/Cargo 1.100.0, GTK 4.24.1, GtkSourceView 5.18.0,
libsoup 3.8.1. Graphical tests used Xvfb/X11, Openbox, xdotool, the Cairo
renderer and a Brazilian keyboard map. Dependencies were installed in a private
build environment; this is not a clean-machine installer validation.

| Check | Result |
| --- | --- |
| `cargo check --locked --all-targets` | Passed |
| `cargo build --locked` (development profile) | Passed |
| `cargo fmt --all -- --check` | Passed |
| `cargo test --locked`, default parallel runner | 42 passed, 0 failed, 12 ignored |
| Ten optional graphical test cases, run individually | 10 passed, 0 failed |
| Python installer/bootstrap tests | 21 passed (mocked installations) |
| `bash -n install.sh`, `git diff --check` | Passed |
| Translation catalogs | 159 matching keys in en-US, pt-BR and es |

There are **52 distinct passing Rust tests**, not counting the isolated child
process's repeated result line as another test. The default UI test remains
part of the ordinary test run; it has not been hidden or marked ignored.

## Image regression and graphical coverage

The regression `images_keep_height_with_text_zoom_and_narrow_windows` uses a
real PNG in a real GTK scroller. It checks that adding/removing 100 lines below
an image preserves its allocation, that 50%/100% zoom scales its height, and
that a narrow window preserves the aspect ratio without collapsing the image.
The same regression was run against the original renderer, where adding text
collapsed the image to zero, and against the corrected renderer, where it passed.
Local and downloaded images use the same sizing widget and zoom state.

These optional cases were executed separately:

- `images_keep_height_with_text_zoom_and_narrow_windows`
- `source_engine_and_tab_navigation`
- `version_160_editing_and_navigation`
- `find_replace_focus_and_minimap`
- `version_170_tabs_and_bracket_styles`
- `version_170_native_completion`
- `version_180_preview_read_only_input_and_duplicate`
- `version_190_clipboard_project_network_and_shortcuts`
- `resize_maximize_and_focus_preserve_editor`
- `native_keyboard_and_map_input`

The default UI test also checks both clipboard path actions and current GTK
color-scheme properties. File-operation tests cover root `/`, nested Unicode
names, spaces, outside-root rejection, parent traversal and visible symlink
names. Light/dark tab screenshots were inspected. The 1.9.0 link-menu test now
scrolls the link into view before a native right-click: retaining the image's
height correctly puts that link below the initial viewport.

## Warnings and limits

The default test run emitted no deprecated `gtk-interface-color-scheme`
recommendation. The optional runs still emitted native GTK/GtkSourceView
messages in this environment:

- `gtk_adjustment_set_value: assertion 'isfinite (value)' failed` during the
  1.9.0 graphical suite (the existing native minimap path).
- `Trying to measure GtkBox ... but it needs at least ...` in constrained layouts.
- `gdk_frame_timings_submitted() called on submitted frame` in some frame updates.

These messages were not suppressed; assertions and test processes completed
successfully. This is not a claim of warning-free operation. Running with
`G_DEBUG=fatal-warnings` may abort on these remaining native messages.

Not validated here: native Windows, native Wayland/COSMIC, GTK 4.12–4.18 fallback,
physical touchpad gestures, the release build profile, or real clean-machine
Linux/Windows installer runs. The optional PDFium/media suite and the public
HTTPS smoke test were not rerun for this update. Network coverage here used a
local HTTP server and the existing image/redirect/error/size-limit tests.

## Reproduction commands

From a graphical session with the dependencies in BUILD.md installed:

```sh
cargo fmt --all -- --check
cargo check --locked --all-targets
cargo build --locked
cargo test --locked
python3 -m unittest discover -s tests -p 'test_*.py'
```

On headless Linux, the default suite can use `xvfb-run -a cargo test --locked`.
For an individual optional test, start a window manager in the test display
and install xdotool where required, then run, for example:

```sh
cargo test --locked --bin leditor images_keep_height_with_text_zoom_and_narrow_windows -- --ignored
cargo test --locked --bin leditor version_190_clipboard_project_network_and_shortcuts -- --ignored
```

GTK tests automatically isolate themselves in child processes. Mouse/keyboard
suites should still run one at a time because display focus is shared. No
`--test-threads=1` workaround is needed by the default suite. See BUILD.md for
Linux/Windows installation and DEVELOPMENT.md for implementation decisions.
