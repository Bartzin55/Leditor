// SPDX-License-Identifier: GPL-3.0-or-later
#include "../native/text_area.h"
#include <QApplication>
#include <Qsci/qscilexer.h>
#include <QTemporaryDir>
#include <cassert>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    using S = QsciScintilla;
    TextArea area;
    area.resize(720, 360);
    area.show();
    auto key = [&](Qt::Key k) {
        QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
        QApplication::sendEvent(&area, &press);
        app.processEvents();
    };
    auto overflow = [&](int byte) { return area.SendScintilla(S::SCI_INDICATORVALUEAT,11,byte) != 0; };
    area.setText("fn hello() { let n = 42; } // note");
    const auto original = area.text();
    for (size_t i=1; ed_mode(i).name.len; ++i) {
        area.syntax(i);
        if (ed_mode(i).lexer == S::SCLEX_MAXIMA) {
            assert(area.lexer() && QString(area.lexer()->language()) == "Maxima");
            app.processEvents();
            assert(area.SendScintilla(S::SCI_GETSTYLEAT,0) == 6);
        } else if (area.SendScintilla(S::SCI_GETLEXER) != ed_mode(i).lexer) {
            qFatal("Unexpected lexer for %s: %ld instead of %d", decodeUtf8(ed_mode(i).name).toUtf8().constData(),
                   area.SendScintilla(S::SCI_GETLEXER),ed_mode(i).lexer);
        }
        assert(area.text() == original);
    }
    area.syntax(ed_detect(slice("code.py")));
    area.colors(Theme::forDark(true));
    assert(area.SendScintilla(S::SCI_STYLEGETBACK,S::STYLE_DEFAULT) == 0x121212);
    area.syntax(ed_detect(slice("main.rs")));
    assert(area.SendScintilla(S::SCI_GETSTYLEAT,0) == 6);
    assert(area.SendScintilla(S::SCI_GETSTYLEAT,3) != 6);
    area.colors(Theme::forDark(false));
    assert(area.SendScintilla(S::SCI_STYLEGETFORE,6) != area.SendScintilla(S::SCI_STYLEGETFORE,0));
    area.setPercent(155);
    assert(area.SendScintilla(S::SCI_STYLEGETSIZEFRACTIONAL,6) == area.SendScintilla(S::SCI_STYLEGETSIZEFRACTIONAL,0));
    area.setEolMode(S::EolWindows);
    area.configureIndent(true,4);
    area.setText("  \tfn main() {");
    area.SendScintilla(S::SCI_GOTOPOS, area.length());
    key(Qt::Key_Return);
    assert(area.text() == "  \tfn main() {\r\n  \t");
    area.undo();
    assert(area.text() == "  \tfn main() {");
    area.setText("");
    for (int width : {1,4,8}) {
        area.configureIndent(true,width);
        key(Qt::Key_Tab);
        key(Qt::Key_Tab);
        assert(area.length() == width*2);
        key(Qt::Key_Backspace);
        assert(area.length() == width);
        key(Qt::Key_Backspace);
        assert(area.length() == 0);
    }
    area.setText("abc");
    area.setCursorPosition(0,3);
    area.configureIndent(true,4);
    key(Qt::Key_Tab);
    key(Qt::Key_Tab);
    key(Qt::Key_Backspace);
    assert(area.text() == "abc    ");
    key(Qt::Key_Backspace);
    assert(area.text() == "abc");
    area.configureIndent(true,4,false);
    key(Qt::Key_Tab);
    key(Qt::Key_Backspace);
    assert(area.text() == "abc   ");
    area.setText("    x");
    area.setCursorPosition(0,5);
    key(Qt::Key_Return);
    assert(area.text() == "    x\r\n");
    area.configureIndent(false,4);
    area.setText("\t12345éX\n1234567890");
    area.configure(true,true);
    area.ruler(true,10);
    assert(area.wrapMode() == S::WrapWord && area.edgeColumn() == 10);
    assert(!overflow(6) && overflow(8) && !overflow(9));
    area.SendScintilla(S::SCI_DELETERANGE,1,1);
    app.processEvents();
    assert(!overflow(7));
    area.undo();
    app.processEvents();
    assert(overflow(8));
    area.ruler(false,10);
    assert(!overflow(8) && area.wrapMode() == S::WrapWord);
    area.syntax(0);
    assert(area.SendScintilla(S::SCI_GETLEXER) == S::SCLEX_NULL);
    QTemporaryDir dir;
    QImage picture(120,80,QImage::Format_RGB32);
    picture.fill(Qt::blue);
    for (auto ext : {"png","jpg"}) {
        const auto filename = dir.filePath(QString("test.")+ext);
        assert(picture.save(filename));
        TextArea viewer;
        QImage decoded = ImageCanvas::load(filename);
        assert(decoded.size() == picture.size());
        viewer.showImage(decoded);
        viewer.configure(true,false);
        viewer.setPercent(200);
        assert(viewer.image->size()==QSize(240,160));
        assert(viewer.isReadOnly() && !viewer.marginWidth(0));
    }
}
