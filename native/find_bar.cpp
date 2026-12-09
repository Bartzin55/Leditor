// SPDX-License-Identifier: GPL-3.0-or-later
#include "find_bar.h"
#include <QCursor>
#include <QResizeEvent>
#include <QSettings>
#include <QGridLayout>
#include <QScopedValueRollback>
#include <algorithm>

using S = QsciScintilla;

FindBar::FindBar(QWidget *parent) : QWidget(parent) {
    setObjectName("findBar");
    setAttribute(Qt::WA_StyledBackground);
    grid = new QGridLayout(this);
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Minimum);
    grid->setContentsMargins(6,3,6,3);
    grid->setHorizontalSpacing(4); grid->setVerticalSpacing(2);
    find = new QLineEdit;
    replacement = new QLineEdit;
    find->setObjectName("findText"); replacement->setObjectName("replaceText");
    for (auto *field : {find,replacement}) {
        field->setMinimumWidth(54); field->setMaximumWidth(260);
        field->installEventFilter(this);
    }
    previous = new QToolButton; next = new QToolButton;
    previous->setArrowType(Qt::UpArrow); next->setArrowType(Qt::DownArrow);
    previous->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    next->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    replaceOne = new QPushButton; replaceAll = new QPushButton;
    matchCase = new QCheckBox;
    matchCase->setChecked(QSettings().value("search/matchCase",false).toBool());
    message = new QLabel;
    message->setObjectName("searchMessage"); message->setWordWrap(true);
    grid->addWidget(find,0,0); grid->addWidget(previous,0,1); grid->addWidget(next,0,2);
    grid->addWidget(replacement,1,0); grid->addWidget(replaceOne,1,1); grid->addWidget(replaceAll,1,2);
    grid->addWidget(message,0,3,2,1); grid->addWidget(matchCase,0,4,2,1);
    grid->setColumnStretch(0,1); grid->setColumnStretch(3,2);
    refreshTimer.setSingleShot(true);
    connect(&refreshTimer,&QTimer::timeout,this,[this]{ scan(); });
    connect(find,&QLineEdit::textChanged,this,[this]{ scan(true); });
    connect(matchCase,&QCheckBox::toggled,this,[this](bool enabled){
        QSettings().setValue("search/matchCase",enabled);
        scan(true);
    });
    connect(previous,&QToolButton::clicked,this,[this]{ navigate(-1); });
    connect(next,&QToolButton::clicked,this,[this]{ navigate(1); });
    connect(replaceOne,&QPushButton::clicked,this,[this]{ replace(false); });
    connect(replaceAll,&QPushButton::clicked,this,[this]{ replace(true); });
    hide(); translate();
}

void FindBar::translate() {
    find->setPlaceholderText(Leditor::tr("Find")); replacement->setPlaceholderText(Leditor::tr("Replace"));
    find->setAccessibleName(find->placeholderText()); replacement->setAccessibleName(replacement->placeholderText());
    previous->setToolTip(Leditor::tr("Previous match")); next->setToolTip(Leditor::tr("Next match"));
    previous->setAccessibleName(previous->toolTip()); next->setAccessibleName(next->toolTip());
    replaceOne->setText(Leditor::tr("Replace")); replaceAll->setText(Leditor::tr("Replace all"));
    matchCase->setText(Leditor::tr("Case sensitive"));
    updateMessage();
}

void FindBar::attach(TextArea *area) {
    if (area && area->unsupported) area = nullptr;
    if (editor == area) return;
    disconnect(changed); disconnect(moved); clearMarks();
    editor = area;
    if (!area) { hide(); return; }
    for (int i : {Yellow,Green,Ink}) {
        area->indicatorDefine(i == Ink ? S::TextColorIndicator : S::FullBoxIndicator,i);
        area->setIndicatorForegroundColor(i == Ink ? QColor("#141510") :
                                         i == Yellow ? QColor("#ffdf55") : QColor("#77e593"),i);
        area->SendScintilla(S::SCI_INDICSETUNDER,i,1L);
        area->SendScintilla(S::SCI_INDICSETALPHA,i,255L);
        area->SendScintilla(S::SCI_INDICSETOUTLINEALPHA,i,255L);
    }
    changed = connect(area,&S::textChanged,this,[this] {
        if (!editing && !isHidden()) refreshTimer.start(0);
    });
    moved = connect(area,&S::cursorPositionChanged,this,[this] {
        if (editing || isHidden() || refreshTimer.isActive()) return;
        QScopedValueRollback<bool> guard(editing,true);
        if (ed_search_moved(model,engine(*editor))) updateMessage();
    });
    if (!isHidden()) scan();
}

void FindBar::toggle() {
    if (!isHidden()) {
        hide(); clearMarks();
        if (editor) editor->setFocus();
    } else if (editor) {
        show(); layout()->activate();
        find->setFocus(Qt::ShortcutFocusReason); find->selectAll();
        QCursor::setPos(find->mapToGlobal(find->rect().center()));
        scan(true);
    }
}

void FindBar::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    const bool narrow = width() < 650;
    if (narrow == compact) return;
    compact = narrow;
    grid->removeWidget(message); grid->removeWidget(matchCase);
    if (compact) {
        grid->addWidget(message,2,0,1,3);
        grid->addWidget(matchCase,3,0,1,3,Qt::AlignLeft);
    } else {
        grid->addWidget(message,0,3,2,1);
        grid->addWidget(matchCase,0,4,2,1);
    }
    grid->setColumnStretch(3,compact ? 0 : 2);
}

bool FindBar::eventFilter(QObject *object,QEvent *event) {
    if (event->type() == QEvent::ShortcutOverride) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_G && key->modifiers() == Qt::ControlModifier) return false;
        event->accept(); return true;
    }
    if (event->type() != QEvent::KeyPress) return QWidget::eventFilter(object,event);
    auto *key = static_cast<QKeyEvent *>(event);
    const auto mods = key->modifiers() & ~Qt::KeypadModifier;
    if (key->matches(QKeySequence::Find)) toggle();
    else if (!mods && (key->key()==Qt::Key_Up || key->key()==Qt::Key_Down))
        (object == find ? replacement : find)->setFocus();
    else if ((key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) &&
             (!mods || mods==Qt::ShiftModifier)) {
        if (object == find) navigate(mods ? -1 : 1);
        else replace(bool(mods));
    } else return QWidget::eventFilter(object,event);
    key->accept(); return true;
}

SearchBounds FindBar::bounds() const {
    const auto rect=editor->viewport()->rect();
    return {editor->marginWidth(0)+6,rect.right(),rect.bottom()};
}
void FindBar::clearMarks() {
    refreshTimer.stop();
    QScopedValueRollback<bool> guard(editing,true);
    if (editor) ed_search_clear(model,engine(*editor));
}
void FindBar::scan(bool go) {
    refreshTimer.stop();
    if (!editor || isHidden()) return;
    QScopedValueRollback<bool> guard(editing,true);
    ed_search_scan(model,engine(*editor),slice(find->text().toUtf8()),matchCase->isChecked(),bounds(),go);
    updateMessage();
}
void FindBar::navigate(int step) {
    if (!editor) return;
    if (refreshTimer.isActive()) scan();
    QScopedValueRollback<bool> guard(editing,true);
    ed_search_next(model,engine(*editor),step);
    updateMessage();
}
void FindBar::replace(bool all) {
    if (!editor) return;
    if (refreshTimer.isActive()) scan();
    QScopedValueRollback<bool> guard(editing,true);
    ed_search_replace(model,engine(*editor),slice(find->text().toUtf8()),matchCase->isChecked(),
        bounds(),slice(replacement->text().toUtf8()),all);
    updateMessage();
}
void FindBar::updateMessage() {
    const auto result=ed_search_results(model);
    QString text, role;
    if (result.status==1) { text=Leditor::tr("One occurrence was replaced."); role="notice"; }
    else if (result.status==2) { text=Leditor::tr("All %1 occurrences were replaced.").arg(result.replaced); role="notice"; }
    else if (result.status==3) { text=Leditor::tr("The replacement exceeds the document size limit."); role="error"; }
    else if (find->text().isEmpty()) text=Leditor::tr("Search for a term");
    else if (!result.total) { text=Leditor::tr("No results found"); role="error"; }
    else { text=Leditor::tr("%1 of %2 results").arg(result.current).arg(result.total); role="success"; }
    if (message->property("role").toString() != role) {
        message->setProperty("role",role); message->style()->unpolish(message); message->style()->polish(message);
    }
    message->setText(text);
    for (auto *b : {static_cast<QAbstractButton *>(previous),static_cast<QAbstractButton *>(next),
                    static_cast<QAbstractButton *>(replaceOne),static_cast<QAbstractButton *>(replaceAll)})
        b->setEnabled(result.total > 0);
}
