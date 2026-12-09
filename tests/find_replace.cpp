// SPDX-License-Identifier: GPL-3.0-or-later
#include "../native/find_bar.h"
#include <QApplication>
#include <cstdio>
#include <cstdlib>

static void check(bool passed,const char *what) {
    if (!passed) { std::fprintf(stderr,"%s\n",what); std::exit(1); }
}
static void enter(QWidget *field, Qt::KeyboardModifiers mods = {}) {
    QKeyEvent event(QEvent::KeyPress,Qt::Key_Return,mods);
    QApplication::sendEvent(field,&event);
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QWidget window;
    auto *layout = new QVBoxLayout(&window);
    auto *editor = new TextArea;
    auto *bar = new FindBar;
    layout->addWidget(editor); layout->addWidget(bar);
    window.show();
    const QString original = QString::fromUtf8("🙂 áB\r\náB áB");
    editor->setText(original); editor->setCursorPosition(0,0);
    bar->attach(editor); bar->toggle();
    auto *find = bar->findChild<QLineEdit *>("findText");
    auto *replace = bar->findChild<QLineEdit *>("replaceText");
    auto *status = bar->findChild<QLabel *>("searchMessage");
    find->setText("áB");
    check(status->text()=="1 of 3 results","initial count");
    enter(find,Qt::ShiftModifier);
    check(status->text()=="3 of 3 results","backward wrap");
    replace->setText("áBáB");
    enter(replace,Qt::ShiftModifier);
    check(editor->text()==QString::fromUtf8("🙂 áBáB\r\náBáB áBáB"),"replace original UTF-8 matches exactly once");
    check(status->text()=="All 3 occurrences were replaced.","batch confirmation");
    editor->undo(); check(editor->text()==original,"one undo restores batch and original EOL");
    find->setText("missing"); check(status->text()=="No results found","no results");
    find->setText("🙂");
    replace->clear(); enter(replace);
    check(editor->text()==QString::fromUtf8(" áB\r\náB áB"),"empty replacement deletes one complete grapheme");
    bar->toggle(); check(bar->isHidden(),"toggle closes search");
    return 0;
}
