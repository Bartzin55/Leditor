#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Run from the project root on Linux. Use the same Qt tree as the Cargo build.
set -eu
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
inc=$("${QMAKE6:-qmake6}" -query QT_INSTALL_HEADERS)
libs=$("${QMAKE6:-qmake6}" -query QT_INSTALL_LIBS)
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"
# The native harness links the application's real Rust engine.
rustc --edition=2021 --crate-type staticlib --crate-name leditor_engine \
    src/engine/mod.rs -o "$out/libengine.a"
export XDG_DATA_HOME="$out/data"
for test in previews fonts features editor_checks explorer_files find_replace navigation; do
    set -- "tests/$test.cpp" native/syntax.cpp native/fonts.cpp
    case "$test" in
        previews) set -- "$@" native/pdf_view.cpp ;;
        find_replace) set -- "$@" native/find_bar.cpp ;;
        navigation) set -- "$@" native/navigation.cpp ;;
    esac
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -fPIC "$@" "$out/libengine.a" \
        -I"$inc" -I"$inc/QtCore" -I"$inc/QtGui" -I"$inc/QtWidgets" \
        -L"$libs" -lqscintilla2_qt6 -lQt6Widgets -lQt6Pdf -lQt6Gui -lQt6Core \
        -ldl -lpthread -o "$out/$test"
    "$out/$test"
    echo "PASS $test"
done
