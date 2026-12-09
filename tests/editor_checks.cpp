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
    return 0;
}
