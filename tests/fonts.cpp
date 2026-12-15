// SPDX-License-Identifier: GPL-3.0-or-later
#include "../native/fonts.h"
#include "../native/text_area.h"
#include <QApplication>
#include <QTemporaryDir>
#include <cassert>

int main(int argc, char **argv) {
    QTemporaryDir storage;
    assert(storage.isValid());
    qputenv("XDG_DATA_HOME", storage.path().toUtf8());
    QApplication app(argc,argv);
    FontCatalog catalog;
    QDir dir(catalog.path());
    assert(dir.absolutePath().startsWith(storage.path()));
    const auto names = catalog.families();
    assert(names.size() == 10 && names.first() == "Anonymous Pro" && names.last() == "Space Mono");
    TextArea editor;
    auto face = [&](int style) {
        char family[256] = {};
        editor.SendScintilla(QsciScintilla::SCI_STYLEGETFONT,style,family);
        return QString::fromUtf8(family);
    };
    const auto margin = face(QsciScintilla::STYLE_LINENUMBER);
    const auto initial = face(0);
    auto equalWidths = [&] {
        return editor.SendScintilla(QsciScintilla::SCI_TEXTWIDTH, 0UL, "iiiiiiiiii") ==
               editor.SendScintilla(QsciScintilla::SCI_TEXTWIDTH, 0UL, "WWWWWWWWWW");
    };
    assert(initial == systemMonospace().family() && equalWidths());
    editor.setText("fn main() {}");
    editor.setSelection(0,3,0,7);
    editor.setPercent(145);
    for (const auto &name : names) {
        assert(catalog.supports(name));
        editor.editorFont(name);
        editor.syntax(ed_detect(slice("test.rs")));
        assert(face(0)==name && face(6)==name && face(QsciScintilla::STYLE_LINENUMBER)==margin);
        assert(editor.selectedText()=="main" && editor.zoomPercent==145);
        editor.syntax(0);
    }
    editor.editorFont({});
    assert(face(0)==initial && equalWidths());
    // Use a stand-in for a dropped corrupt file and verify that it is untouched.
    QFile bad(dir.filePath("broken.OTF"));
    assert(bad.open(QIODevice::WriteOnly));
    bad.write("OTTOinvalid");
    bad.close();
    catalog.refresh();
    assert(catalog.families().contains("broken.OTF") && !catalog.supports("broken.OTF"));
    assert(bad.size()==11);
    assert(bad.remove());
    catalog.refresh();
    assert(catalog.families()==names);
}
