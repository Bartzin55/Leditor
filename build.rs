// SPDX-License-Identifier: GPL-3.0-or-later
use std::{env, ffi::OsString, path::PathBuf, process::Command};

fn tool(var: &str, default: &str) -> OsString {
    println!("cargo:rerun-if-env-changed={var}");
    env::var_os(var).unwrap_or_else(|| default.into())
}

fn qt_path(qmake: &OsString, key: &str) -> PathBuf {
    let output = Command::new(qmake)
        .args(["-query", key])
        .output()
        .expect("qmake6 is required. Install the Qt 6 development tools or set QMAKE6.");
    assert!(output.status.success(), "qmake6 could not query {key}");
    String::from_utf8(output.stdout)
        .expect("Invalid Qt path")
        .trim()
        .into()
}

fn run(command: &mut Command) {
    let result = command
        .status()
        .unwrap_or_else(|error| panic!("{command:?}: {error}"));
    assert!(result.success(), "{command:?} failed with {result}");
}

fn main() {
    println!("cargo:rerun-if-changed=native");
    let qmake = tool("QMAKE6", "qmake6");
    let cxx = tool("CXX", "g++");
    let ar = tool("AR", "ar");
    let headers = qt_path(&qmake, "QT_INSTALL_HEADERS");
    let libraries = qt_path(&qmake, "QT_INSTALL_LIBS");
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let windows = env::var("CARGO_CFG_TARGET_OS").unwrap() == "windows";
    if windows {
        assert_eq!(
            env::var("CARGO_CFG_TARGET_ENV").unwrap(),
            "gnu",
            "Use the MSYS2 UCRT64 Rust toolchain (see README.md)"
        );
    }
    let mut archive = Command::new(ar);
    archive.arg("crs").arg(out.join("libleditor_ui.a"));
    for source in [
        "window",
        "pdf_view",
        "menus",
        "terminal",
        "fonts",
        "persistence",
        "folders",
        "explorer_window",
        "themes",
        "find_bar",
        "navigation",
        "syntax",
    ] {
        let object = out.join(format!("{source}.o"));
        let mut compile = Command::new(&cxx);
        compile.args(["-std=c++17", "-O2", "-Wall", "-Wextra"]);
        compile.arg(if windows { "-DQSCINTILLA_DLL" } else { "-fPIC" });
        for dir in ["", "QtCore", "QtGui", "QtWidgets"] {
            compile.arg("-I").arg(headers.join(dir));
        }
        run(compile
            .arg("-c")
            .arg(format!("native/{source}.cpp"))
            .arg("-o")
            .arg(&object));
        archive.arg(object);
    }
    run(&mut archive);
    println!("cargo:rustc-link-search=native={}", out.display());
    println!("cargo:rustc-link-search=native={}", libraries.display());
    println!("cargo:rustc-link-lib=static=leditor_ui");
    for lib in [
        "qscintilla2_qt6",
        "Qt6Widgets",
        "Qt6Pdf",
        "Qt6Gui",
        "Qt6Core",
        "stdc++",
    ] {
        println!("cargo:rustc-link-lib=dylib={lib}");
    }
}
