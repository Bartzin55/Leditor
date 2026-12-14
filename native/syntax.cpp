// SPDX-License-Identifier: GPL-3.0-or-later
#include "text_area.h"
#include <Qsci/qscilexercustom.h>
#include <Qsci/qscilexeravs.h>
#include <Qsci/qscilexerbash.h>
#include <Qsci/qscilexerbatch.h>
#include <Qsci/qscilexercmake.h>
#include <Qsci/qscilexercoffeescript.h>
#include <Qsci/qscilexercpp.h>
#include <Qsci/qscilexercsharp.h>
#include <Qsci/qscilexercss.h>
#include <Qsci/qscilexerd.h>
#include <Qsci/qscilexerdiff.h>
#include <Qsci/qscilexeredifact.h>
#include <Qsci/qscilexerfortran.h>
#include <Qsci/qscilexerfortran77.h>
#include <Qsci/qscilexerhtml.h>
#include <Qsci/qscilexeridl.h>
#include <Qsci/qscilexerintelhex.h>
#include <Qsci/qscilexerjava.h>
#include <Qsci/qscilexerjavascript.h>
#include <Qsci/qscilexerjson.h>
#include <Qsci/qscilexerlua.h>
#include <Qsci/qscilexermakefile.h>
#include <Qsci/qscilexermarkdown.h>
#include <Qsci/qscilexermasm.h>
#include <Qsci/qscilexermatlab.h>
#include <Qsci/qscilexernasm.h>
#include <Qsci/qscilexeroctave.h>
#include <Qsci/qscilexerpascal.h>
#include <Qsci/qscilexerperl.h>
#include <Qsci/qscilexerpo.h>
#include <Qsci/qscilexerpostscript.h>
#include <Qsci/qscilexerpov.h>
#include <Qsci/qscilexerproperties.h>
#include <Qsci/qscilexerpython.h>
#include <Qsci/qscilexerruby.h>
#include <Qsci/qscilexerspice.h>
#include <Qsci/qscilexersql.h>
#include <Qsci/qscilexersrec.h>
#include <Qsci/qscilexertcl.h>
#include <Qsci/qscilexertekhex.h>
#include <Qsci/qscilexertex.h>
#include <Qsci/qscilexerverilog.h>
#include <Qsci/qscilexervhdl.h>
#include <Qsci/qscilexerxml.h>
#include <Qsci/qscilexeryaml.h>

namespace {
// In QScintilla 2.14.1 the Maxima scanner can colour one byte past a
// trailing token (two for an unfinished escape). Run that native scanner
// against a padded, private document. Never add padding to the user's text.
class Maxima final : public QsciLexerCustom {
    using S = QsciScintillaBase;
    S scratch;
public:
    explicit Maxima(QObject *parent) : QsciLexerCustom(parent) {
        scratch.SendScintilla(S::SCI_SETUNDOCOLLECTION, 0);
        scratch.SendScintilla(S::SCI_SETLEXER, S::SCLEX_MAXIMA);
    }
    const char *language() const override { return "Maxima"; }
    QString description(int style) const override {
        return style >= 0 && style <= 7 ? QString::number(style) : QString();
    }
    void styleText(int start, int end) override {
        if (end <= start) return;
        // Include preceding lines for multi-line comments and strings.
        auto bytes = editor()->bytes(0, end);
        bytes.resize(end);
        bytes.append("    ");
        scratch.SendScintilla(S::SCI_CLEARALL);
        scratch.SendScintilla(S::SCI_ADDTEXT, bytes.size(), bytes.constData());
        scratch.SendScintilla(S::SCI_COLOURISE, 0UL, long(end));
        QByteArray styled(qsizetype(end - start) * 2 + 2, 0);
        scratch.SendScintilla(S::SCI_GETSTYLEDTEXT, start, end, styled.data());
        for (qsizetype i = 0; i < end - start; ++i) styled[i] = styled[2*i+1];
        startStyling(start);
        editor()->SendScintilla(S::SCI_SETSTYLINGEX, end-start, styled.constData());
    }
};

// Prefer Qt's language-specific wrappers for keyword tables and properties.
// The other SCLEX modes are exposed directly by the same Scintilla engine.
QsciLexer *wrapper(const QByteArray &name, QObject *owner) {
    if (name == "AviSynth") return new QsciLexerAVS(owner);
    if (name == "Bash") return new QsciLexerBash(owner);
    if (name == "Batch") return new QsciLexerBatch(owner);
    if (name == "C") return new QsciLexerCPP(owner);
    if (name == "C#") return new QsciLexerCSharp(owner);
    if (name == "C++") return new QsciLexerCPP(owner);
    if (name == "C++ (case insensitive)") return new QsciLexerCPP(owner, true);
    if (name == "CMake") return new QsciLexerCMake(owner);
    if (name == "CoffeeScript") return new QsciLexerCoffeeScript(owner);
    if (name == "CSS") return new QsciLexerCSS(owner);
    if (name == "D") return new QsciLexerD(owner);
    if (name == "Diff") return new QsciLexerDiff(owner);
    if (name == "EDIFACT") return new QsciLexerEDIFACT(owner);
    if (name == "Fortran") return new QsciLexerFortran(owner);
    if (name == "Fortran 77") return new QsciLexerFortran77(owner);
    if (name == "HTML" || name == "ASP" || name == "PHP") return new QsciLexerHTML(owner);
    if (name == "IDL") return new QsciLexerIDL(owner);
    if (name == "Intel HEX") return new QsciLexerIntelHex(owner);
    if (name == "Java") return new QsciLexerJava(owner);
    if (name == "JavaScript") return new QsciLexerJavaScript(owner);
    if (name == "JSON") return new QsciLexerJSON(owner);
    if (name == "Lua") return new QsciLexerLua(owner);
    if (name == "Makefile") return new QsciLexerMakefile(owner);
    if (name == "Markdown") return new QsciLexerMarkdown(owner);
    if (name == "MASM") return new QsciLexerMASM(owner);
    if (name == "MATLAB") return new QsciLexerMatlab(owner);
    if (name == "Motorola S-Record") return new QsciLexerSRec(owner);
    if (name == "Maxima") return new Maxima(owner);
    if (name == "NASM") return new QsciLexerNASM(owner);
    if (name == "Octave") return new QsciLexerOctave(owner);
    if (name == "Pascal") return new QsciLexerPascal(owner);
    if (name == "Perl") return new QsciLexerPerl(owner);
    if (name == "PO") return new QsciLexerPO(owner);
    if (name == "PostScript") return new QsciLexerPostScript(owner);
    if (name == "POV-Ray") return new QsciLexerPOV(owner);
    if (name == "Properties") return new QsciLexerProperties(owner);
    if (name == "Python") return new QsciLexerPython(owner);
    if (name == "Ruby") return new QsciLexerRuby(owner);
    if (name == "SPICE") return new QsciLexerSpice(owner);
    if (name == "SQL") return new QsciLexerSQL(owner);
    if (name == "Tcl") return new QsciLexerTCL(owner);
    if (name == "Tektronix HEX") return new QsciLexerTekHex(owner);
    if (name == "TeX") return new QsciLexerTeX(owner);
    if (name == "Verilog") return new QsciLexerVerilog(owner);
    if (name == "VHDL") return new QsciLexerVHDL(owner);
    if (name == "XML") return new QsciLexerXML(owner);
    if (name == "YAML") return new QsciLexerYAML(owner);
    return nullptr;
}
}

void TextArea::syntax(size_t index) {
    if (nonText() || syntaxIndex == index) return;
    const auto mode = ed_mode(index);
    if (!mode.name.len) return;
    syntaxIndex = index;
    auto *old = lexer();
    if (old) {
        setLexer(nullptr);
        delete old;
    }
    SendScintilla(SCI_SETLEXER, SCLEX_NULL);
    SendScintilla(SCI_CLEARDOCUMENTSTYLE);
    const auto name = QByteArray::fromRawData(reinterpret_cast<const char *>(mode.name.data), mode.name.len);
    if (auto *provider = wrapper(name, this)) {
        provider->setDefaultFont(font());
        provider->setFont(font());
        setLexer(provider);
    } else {
        SendScintilla(SCI_SETLEXER, mode.lexer);
        if (mode.words.len) {
            QByteArray words(reinterpret_cast<const char *>(mode.words.data), mode.words.len);
            SendScintilla(SCI_SETKEYWORDS, mode.lexer == SCLEX_PHPSCRIPT ? 4UL : 0UL, words.constData());
        }
        if (mode.lexer == SCLEX_RUST)
            SendScintilla(SCI_SETKEYWORDS, 1UL, "bool char f32 f64 i8 i16 i32 i64 i128 isize str u8 u16 u32 u64 u128 usize Option Result String Vec Some None Ok Err");
    }
    if (!lexer()) setFont(font());
    SendScintilla(SCI_STYLESETBOLD, STYLE_BRACELIGHT, 1L);
    SendScintilla(SCI_STYLESETUNDERLINE, STYLE_BRACELIGHT, 1L);
    setAutoIndent(false);
    setMarginsFont(font());
    QsciStyle(ActiveNumberStyle, QString(), QColor(theme.gold), QColor(theme.margin), font()).apply(this);
    colors(theme);
    editorFont(selectedFamily);
    setPercent(zoomPercent);
    if (rulerColumn) ruler(true, rulerColumn);
    SendScintilla(SCI_COLOURISE, 0UL, -1L);
}

void TextArea::syntaxColors() {
    const bool dark = QColor(theme.paper).lightness() < 128;
    const QColor ink(theme.ink), paper(theme.paper);
    const QColor tones[] = {ink, QColor(theme.success), QColor(theme.accent),
        QColor(dark ? "#edb178" : "#954308"), QColor(dark ? "#d3a3ff" : "#7823a9"),
        QColor(dark ? "#82d4ec" : "#065595"), QColor(dark ? "#f4adcb" : "#a21a52")};
    const int id = ed_mode(syntaxIndex).lexer;
    SendScintilla(SCI_STYLESETBACK, STYLE_DEFAULT, paper);
    SendScintilla(SCI_STYLESETFORE, STYLE_DEFAULT, ink);
    // Keep the editor's fixed pitch and background, including on the caret line.
    for (int i = 0; i < ActiveNumberStyle; ++i) {
        if (i >= STYLE_DEFAULT && i <= STYLE_LASTPREDEFINED) continue;
        QColor foreground;
        if (lexer() && id != SCLEX_MAXIMA) {
            const auto base = lexer()->defaultColor(i);
            if (!base.isValid() || base.hsvSaturation() < 40) foreground = ink;
            else foreground = QColor::fromHsv(base.hsvHue(), dark ? 98 : 195, dark ? 246 : 139);
        } else if (id == SCLEX_RUST) {
            // SCE_RUST_* groups: comments, numbers, keywords, strings, identifiers.
            const int tone = i >= 1 && i <= 4 ? 1 : i == 5 ? 3 : i == 6 ? 4 :
                i >= 7 && i <= 12 ? 2 : i == 17 || i == 19 ? 5 :
                i == 13 || i == 14 || i == 15 || (i >= 21 && i <= 23) ? 3 : 0;
            foreground = tones[tone];
        } else {
            foreground = i ? tones[1 + (i - 1) % 6] : ink;
        }
        SendScintilla(SCI_STYLESETFORE, i, foreground);
        SendScintilla(SCI_STYLESETBACK, i, paper);
    }
}
