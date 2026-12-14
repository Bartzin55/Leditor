// SPDX-License-Identifier: GPL-3.0-or-later
#include "../native/navigation.h"
#include <QApplication>
#include <QMouseEvent>
#include <cstdio>
#include <cstdlib>

static void check(bool pass,const char *caseName) {
    if (!pass) { std::fprintf(stderr,"%s\n",caseName); std::exit(1); }
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QWidget window;
    auto *layout=new QVBoxLayout(&window);
    auto *row=new QHBoxLayout;
    auto *editor=new TextArea;
    auto *map=new Minimap;
    auto *bar=new LineBar;
    row->addWidget(editor); row->addWidget(map);
    layout->addLayout(row); layout->addWidget(bar);
    window.resize(410,300); window.show();
    QString document;
    for (int i=0;i<1000;++i) document+=QStringLiteral("\tá🙂 sample ").repeated(20)+"\r\n";
    editor->setText(document);
    editor->configure(true,true);
    bar->attach(editor); map->attach(editor);
    check(map->isHidden() && bar->isHidden(),"navigation tools initially hidden");
    map->show(); bar->toggle(); app.processEvents();
    auto *field=bar->findChild<QLineEdit *>("lineNumber");
    auto *go=bar->findChild<QPushButton *>();
    check(field && field->hasFocus(),"go to line takes focus");
    field->setText("1002");
    check(!go->isEnabled(),"out-of-range target cannot be submitted");
    field->setText("960"); go->click(); app.processEvents();
    int line=-1,column=-1; editor->getCursorPosition(&line,&column);
    check(line==959 && column==0 && bar->isHidden(),"logical line despite wrapping");
    const long display=editor->SendScintilla(QsciScintilla::SCI_VISIBLEFROMDOCLINE,line);
    check(display>=editor->firstVisibleLine() &&
        display<=editor->firstVisibleLine()+editor->SendScintilla(QsciScintilla::SCI_LINESONSCREEN),
        "destination is visible");
    auto dark=map->grab().toImage();
    editor->colors(Theme::forDark(false));
    check(map->grab().toImage()!=dark,"minimap uses editor theme");
    const QPointF point(7,map->height()-1);
    QMouseEvent click(QEvent::MouseButtonPress,point,map->mapToGlobal(point.toPoint()),
                      Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(map,&click);
    editor->getCursorPosition(&line,&column);
    check(line==1000 && column==0,"last map pixel reaches trailing empty line");
    check(editor->text()==document,"navigation preserves document bytes");
    editor->configure(true,false);
    editor->setText(QStringLiteral("fn main() { let x = 5; } // note\n").repeated(100));
    editor->setCursorPosition(0,0);
    editor->setFirstVisibleLine(0);
    editor->syntax(ed_detect(slice("main.rs")));
    app.processEvents();
    const auto rust = map->grab().toImage();
    check(rust.pixelColor(1,0)!=rust.pixelColor(4,0),"keyword and identifier colors");
    editor->colors(Theme::forDark(true));
    check(map->grab().toImage().pixelColor(1,0)!=rust.pixelColor(1,0),"syntax palette follows theme");
    editor->syntax(0);
    const auto plain = map->grab().toImage();
    check(plain.pixelColor(1,0)==plain.pixelColor(4,0),"plain text clears syntax palette");
    return 0;
}
