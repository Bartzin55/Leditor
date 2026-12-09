// SPDX-License-Identifier: GPL-3.0-or-later
use super::Bytes;
#[no_mangle]
unsafe extern "C" fn ed_format(extension: Bytes) -> Bytes {
    let name = match extension.text() {
        "md" | "markdown" => "Markdown",
        "c" | "h" => "C",
        "cpp" | "cc" | "cxx" | "hpp" => "C++",
        "rs" => "Rust",
        "py" => "Python",
        "js" | "mjs" => "JavaScript",
        "json" => "JSON",
        "html" | "htm" => "HTML",
        "css" => "CSS",
        "xml" => "XML",
        "toml" => "TOML",
        _ => "",
    };
    name.into()
}
