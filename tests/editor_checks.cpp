// SPDX-License-Identifier: GPL-3.0-or-later
// Run with an offscreen Qt platform. See README.md.
#include "../native/text_area.h"
#include <QApplication>
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char *message) {
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    TextArea area;
    using S = QsciScintilla;
    area.configureIndent(false, 4);
    area.setText(QStringLiteral("á\t🙂\r\nxy\nz"));
    const auto all = area.stats.document();
    check(all.lines == 3 && all.columns == 5 && all.characters == 9, "UTF-8, tabs and CRLF");
    area.SendScintilla(S::SCI_SETSEL, 11UL, 2L);
    const auto slice = area.stats.selection();
    check(slice.lines == 2 && slice.columns == 4 && slice.characters == 6, "backward selection");
    area.configureIndent(false, 8);
    check(area.stats.document().columns == 9, "tab stop invalidation");
    area.SendScintilla(S::SCI_SETSEL, 2UL, 11L);
    area.removeSelectedText();
    check(area.stats.document().characters == 3 && area.stats.document().columns == 1, "remove longest row");
    area.undo();
    check(area.stats.document().characters == 9 && area.stats.document().columns == 9, "undo invalidation");

    area.setText(QStringLiteral("Straße  café"));
    area.setCursorPosition(0, 6);
    convertCase(area, LetterCase::Upper);
    check(area.text() == QStringLiteral("STRASSE  café"), "case expansion at right word edge");
    area.setCursorPosition(0, 8);
    convertCase(area, LetterCase::Lower);
    check(area.text() == QStringLiteral("STRASSE  café"), "inter-word whitespace");
    area.setCursorPosition(0, 9);
    convertCase(area, LetterCase::First);
    check(area.text() == QStringLiteral("STRASSE  Café"), "left word edge");
    area.setText(QStringLiteral("luz e ação"));
    area.selectAll();
    convertCase(area, LetterCase::EachWord);
    check(area.selectedText() == QStringLiteral("Luz E Ação"), "title case keeps selection");
    area.undo();
    check(area.text() == QStringLiteral("luz e ação"), "one undo restores the entire selection");

    area.setEolMode(S::EolWindows);
    area.setText(QStringLiteral("one\r\ntwo"));
    area.setCursorPosition(1, 1);
    insertAbove(area);
    check(area.text() == QStringLiteral("one\r\n\r\ntwo"), "insert above with CRLF");
    area.undo();
    check(area.text() == QStringLiteral("one\r\ntwo"), "undo insert above");
    area.setText("z\r\nb\na\rEnd");
    area.setSelection(0, 0, 3, 0);
    line_edits::sortLines(area);
    check(area.text() == "a\r\nb\nz\rEnd", "stable line sort with original separators");
    area.undo();
    check(area.text() == "z\r\nb\na\rEnd", "undo line sort");
    area.setText("keep:cb\r\na!");
    area.setSelection(0, 5, 1, 1);
    line_edits::sortCharacters(area);
    check(area.text() == "keep:ab\r\nc!", "character sort preserves selection bounds and CRLF");
    area.setText("a  \r\nb\t");
    area.setCursorPosition(1, 2);
    check(line_edits::trim(area, true) == 1 && area.text() == "a\r\nb\t", "typing whitespace is deferred");
    line_edits::trim(area, false);
    check(area.text() == "a\r\nb", "explicit save trims last line");
    area.setText("word");
    area.selectAll();
    check(line_edits::pair(area, '(') && area.text() == "(word)" && area.selectedText() == "word",
          "pair around selection");
    area.undo();
    check(area.text() == "word", "undo a pair as one edit");
    area.setPercent(135);
    check(area.SendScintilla(S::SCI_STYLEGETSIZEFRACTIONAL, 0) ==
          area.SendScintilla(S::SCI_STYLEGETSIZEFRACTIONAL, S::STYLE_LINENUMBER), "proportional margin zoom");
    area.resize(480, 240);
    area.setText(QStringLiteral("sample\n").repeated(120));
    area.show();
    app.processEvents();
    for (bool wrap : {false,true}) {
        area.configure(false,wrap);
        check(area.marginWidth(0) == 0, "disable line numbers");
        area.configure(true,wrap);
        area.setCursorPosition(91,0);
        area.ensureCursorVisible();
        app.processEvents();
        area.viewport()->repaint();
        check(area.marginWidth(0) > 0 && area.SendScintilla(S::SCI_GETMARGINRIGHT) < area.marginWidth(0),
              "numbers use Scintilla's left margin");
        check(area.SendScintilla(S::SCI_MARGINGETSTYLE,91) == 255 &&
              area.SendScintilla(S::SCI_MARGINGETTEXT,91) == 2, "active line 92 in the left margin");
    }
    return 0;
}
