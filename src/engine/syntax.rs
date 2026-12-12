// SPDX-License-Identifier: GPL-3.0-or-later
//! QScintilla's built-in SCLEX numbers, including languages without a
//! dedicated QsciLexer subclass. Several modes share the C++ scanner.
use super::Bytes;

const MODES: &[(&str, i32, &str)] = &[
    ("Plain text", 1, ""),
    ("A68k", 100, "a68"),
    ("Abaqus", 84, "inp"),
    ("ABL", 83, "p w"),
    ("Ada", 20, "adb ads ada"),
    ("APDL", 61, "apdl"),
    ("ASN.1", 63, "asn asn1"),
    ("ASP", 4, "asp aspx"),
    ("Assembly", 34, "asm s"),
    ("Asymptote", 85, "asy"),
    ("AutoIt", 60, "au3"),
    ("Avenue", 19, "ave"),
    ("AviSynth", 104, "avs avsi"),
    ("Baan", 31, "baan"),
    ("Bash", 62, "sh bash zsh ksh bashrc zshrc profile"),
    ("Batch", 12, "bat cmd"),
    ("BibTeX", 116, "bib"),
    ("BlitzBasic", 66, "bb"),
    ("Bullant", 27, "ant"),
    ("C", 3, "c h"),
    ("C#", 3, "cs csx"),
    ("C++", 3, "cpp cc cxx c++ hh hpp hxx h++ inl ipp tpp ixx"),
    ("C++ (case insensitive)", 35, ""),
    ("Caml", 65, "ml mli mll mly"),
    ("Clarion", 45, "clw"),
    ("Clarion (case insensitive)", 46, ""),
    ("CMake", 80, "cmake"),
    ("COBOL", 92, "cbl cob cpy"),
    ("CoffeeScript", 102, "coffee"),
    ("Configuration", 17, "conf cnf"),
    ("Csound", 74, "csd orc sco"),
    ("CSS", 38, "css scss less"),
    ("D", 79, "d di"),
    ("Diff", 16, "diff patch"),
    ("DMAP", 112, "dmap"),
    ("DMIS", 114, "dmis"),
    ("ECL", 105, "ecl"),
    ("EDIFACT", 121, "edi edifact"),
    ("Eiffel", 23, "e"),
    ("Eiffel (keywords)", 24, ""),
    ("Erlang", 53, "erl hrl"),
    ("Error list", 10, "err"),
    ("EScript", 41, "escript"),
    ("FlagShip", 73, "prg"),
    ("Forth", 52, "forth fth"),
    ("Fortran", 36, "f90 f95 f03 f08 f18"),
    ("Fortran 77", 37, "f for f77"),
    ("FreeBASIC", 75, "bas bi"),
    ("GAP", 81, "gap g"),
    ("Gui4Cli", 58, "gui"),
    ("Haskell", 68, "hs"),
    ("HTML", 4, "htm html xhtml shtml"),
    ("IDL", 3, "idl odl"),
    ("Indentation", 122, ""),
    ("Inno Setup", 76, "iss"),
    ("Intel HEX", 118, "hex ihex"),
    ("Java", 3, "java"),
    ("JavaScript", 3, "js mjs cjs jsx"),
    ("JSON", 120, "json jsonc jsonl"),
    ("KiXtart", 57, "kix"),
    ("KVIrc", 110, "kvs"),
    ("LaTeX", 14, "latex sty cls"),
    ("Lisp", 21, "lisp lsp el cl"),
    ("Literate Haskell", 108, "lhs"),
    ("Lot", 47, "lot"),
    ("Lout", 40, "lt lout"),
    ("Lua", 15, "lua"),
    ("Magik", 87, "magik"),
    ("Makefile", 11, "mk mak make"),
    ("Markdown", 98, "md markdown mdown mkd"),
    ("MASM", 34, "masm"),
    ("MATLAB", 32, "m"),
    ("Maxima", 123, "mac wxm"),
    ("MetaPost", 50, "mp"),
    ("MMIXAL", 44, "mms"),
    ("Modula-2", 101, "mod def"),
    ("Motorola S-Record", 117, "s19 s28 s37 srec mot"),
    ("MS SQL", 55, "tsql"),
    ("MySQL", 89, "mysql"),
    ("NASM", 113, "nasm as"),
    ("Nim", 96, "nim nims"),
    ("nnCron", 26, "tab"),
    ("NSIS", 43, "nsi nsh"),
    ("Octave", 54, "oct"),
    ("Opal", 77, "opal"),
    ("OScript", 106, "os"),
    ("Pascal", 18, "pas pp dpr"),
    ("Perl", 6, "pl pm t pld"),
    ("PHP", 4, "php php3 php4 php5 php7 php8 phtml"),
    ("PHP script", 69, "phps"),
    ("PL/M", 82, "plm"),
    ("PO", 90, "po pot"),
    ("PostScript", 42, "ps eps"),
    ("POV-Ray", 39, "pov"),
    ("PowerBASIC", 51, "pbas"),
    ("PowerPro", 95, "powerpro"),
    ("PowerShell", 88, "ps1 psd1 psm1"),
    ("Properties", 9, "ini cfg properties editorconfig"),
    ("PureBasic", 67, "pb pbi"),
    ("Python", 2, "py pyw pyi pyx pxd"),
    ("R", 86, "r rprofile"),
    ("Rebol", 71, "reb rebol"),
    ("Registry", 115, "reg"),
    ("Ruby", 22, "rb rbw rake gemspec"),
    ("Rust", 111, "rs"),
    ("SAS", 125, "sas"),
    ("Scriptol", 33, "sol"),
    ("Smalltalk", 72, "st"),
    ("Sorcus", 94, "sor"),
    ("Specman", 59, "spe"),
    ("SPICE", 78, "sp spice cir"),
    ("SQL", 7, "sql"),
    ("Standard ML", 97, "sml sig"),
    ("Stata", 124, "do ado mata"),
    ("Structured Text", 109, "sttxt"),
    ("TACL", 93, "tacl"),
    ("TADS 3", 70, "t3"),
    ("TAL", 91, "tal"),
    ("Tcl", 25, "tcl tk"),
    ("TCMD", 103, "btm"),
    ("Tektronix HEX", 119, "tek tehex"),
    ("TeX", 49, "tex"),
    ("Txt2tags", 99, "t2t"),
    ("VBScript", 28, "vbs"),
    ("Verilog", 56, "v vh sv svh"),
    ("VHDL", 64, "vhd vhdl"),
    ("Visual Basic", 8, "vb vba frm"),
    ("Visual Prolog", 107, "pro vip"),
    ("XML", 5, "xml xsd xsl xslt svg qrc ui rss plist"),
    ("YAML", 48, "yaml yml"),
];

fn detect(filename: &str) -> usize {
    let name = filename.to_ascii_lowercase();
    let special = match name.as_str() {
        "makefile" | "gnumakefile" | "bsdmakefile" => "Makefile",
        "cmakelists.txt" => "CMake",
        "gemfile" | "rakefile" => "Ruby",
        _ if filename.ends_with(".C") || filename.ends_with(".H") => "C++",
        _ => {
            let Some((_, ext)) = name.rsplit_once('.') else {
                return 0;
            };
            return MODES
                .iter()
                .position(|(_, _, suffixes)| suffixes.split_ascii_whitespace().any(|s| s == ext))
                .unwrap_or(0);
        }
    };
    MODES.iter().position(|m| m.0 == special).unwrap_or(0)
}

// The raw Scintilla lexers take space-separated keyword sets. Qt provides
// these itself for the languages with QsciLexer wrappers.
fn keywords(name: &str) -> &'static str {
    match name {
        "Rust" => "as async await break const continue crate dyn else enum extern false fn for gen if impl in let loop match mod move mut pub ref return self Self static struct super trait true type union unsafe use where while abstract become box do final macro override priv try typeof unsized virtual yield",
        "PowerShell" => "begin break catch class continue data define do dynamicparam else elseif end enum exit filter finally for foreach from function if in param process return switch throw trap try until using var while workflow",
        "PHP script" => "abstract and as break case catch class clone const continue declare default do echo else elseif empty endfor endforeach endif endwhile enum eval exit extends false final finally fn for foreach function global if implements include include_once instanceof interface isset match namespace new null or print private protected public readonly require require_once return static switch throw trait true try unset use var while xor yield",
        "Visual Basic" | "VBScript" => "and as boolean byref byte byval call case class const date dim do double each else elseif end error exit false for function get goto if in integer is long loop mod new next not nothing object on option or private public redim return select set string sub then to true until variant wend while with",
        "R" => "if else repeat while function for in next break TRUE FALSE NULL Inf NaN NA",
        "Haskell" | "Literate Haskell" => "as case class data default deriving do else hiding if import in infix infixl infixr instance let module newtype of qualified then type where",
        "Lisp" => "and begin car cdr cond cons defconstant define defmacro defun defvar do else eq if lambda let list loop nil not or progn quote set setq t when",
        "Caml" => "and as assert begin class do done downto else end exception external false for fun function functor if in include inherit let match method module mutable new object of open or private rec sig struct then to true try type val virtual when while with",
        "Ada" => "abort abs abstract accept access aliased all and array at begin body case constant declare delay do else elsif end entry exception exit for function generic goto if in is limited loop mod new not null of or others out package pragma private procedure raise range record rem return reverse select separate subtype task then type use when while with xor",
        "Erlang" => "after and andalso band begin bnot bor bsl bsr bxor case catch cond div end fun if let not of or orelse receive rem try when xor",
        "Nim" => "addr and as asm bind block break case cast concept const continue converter defer discard distinct div do elif else end enum except export finally for from func if import in include interface is iterator let macro method mod not object of or out proc raise ref return static template try type var when while xor yield",
        "MySQL" | "MS SQL" => "add all alter and as asc begin by case column create database default delete desc distinct drop else end exists from group having in index inner insert into is join key left like limit not null on or order outer primary references right select set table then union unique update values view when where",
        _ => "",
    }
}

#[repr(C)]
struct Mode {
    name: Bytes,
    lexer: i32,
    words: Bytes,
}

#[no_mangle]
extern "C" fn ed_mode(index: usize) -> Mode {
    let &(name, lexer, _) = MODES.get(index).unwrap_or(&("", 1, ""));
    Mode {
        name: name.into(),
        lexer,
        words: keywords(name).into(),
    }
}
#[no_mangle]
unsafe extern "C" fn ed_detect(filename: Bytes) -> usize {
    detect(filename.text())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn covers_scintilla_and_sorts_modes() {
        assert_eq!(MODES[0].0, "Plain text");
        for pair in MODES[1..].windows(2) {
            assert!(pair[0].0.to_lowercase() < pair[1].0.to_lowercase());
        }
        for id in 1..=125 {
            if !matches!(id, 13 | 29 | 30) {
                assert!(MODES.iter().any(|m| m.1 == id), "SCLEX {id}");
            }
        }
        for &(name, _, exts) in MODES {
            for ext in exts.split_ascii_whitespace() {
                assert_eq!(MODES[detect(&format!("foo.{ext}"))].0, name);
            }
        }
    }
    #[test]
    fn filenames_and_unknowns() {
        for (file, expected) in [
            ("main.rs", "Rust"),
            ("a.PY", "Python"),
            ("test.C", "C++"),
            ("Makefile", "Makefile"),
            ("CMakeLists.txt", "CMake"),
            (".bashrc", "Bash"),
            ("README", "Plain text"),
            ("data.unknown", "Plain text"),
        ] {
            assert_eq!(MODES[detect(file)].0, expected);
        }
    }
}
