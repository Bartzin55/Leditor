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
        if (editing || isHidden() || refreshTimer.isActive() || hits.isEmpty()) return;
        const long pos = editor->SendScintilla(S::SCI_GETCURRENTPOS);
        auto it = std::upper_bound(hits.cbegin(),hits.cend(),pos,
                                  [](long p,Match m){ return p < m.start; });
        if (it != hits.cbegin() && pos < (it-1)->end) {
            int index = int(it-hits.cbegin())-1;
            if (index != current) choose(index,false);
        }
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
    if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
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

void FindBar::paint(int indicator, Match range, bool fill) {
    editor->SendScintilla(S::SCI_SETINDICATORCURRENT,indicator);
    editor->SendScintilla(fill ? S::SCI_INDICATORFILLRANGE : S::SCI_INDICATORCLEARRANGE,
                          range.start,range.end-range.start);
}
void FindBar::clearMarks() {
    refreshTimer.stop();
    if (editor && !hits.isEmpty()) {
        Match doc{0,editor->length()};
        for (int i : {Yellow,Green,Ink}) paint(i,doc,false);
    }
    hits.clear(); current = -1; status = Status::Results;
}

int FindBar::nearViewport() const {
    const auto posAt = [this](int x,int y) {
        return editor->SendScintilla(S::SCI_POSITIONFROMPOINT,x,y);
    };
    const int left = editor->marginWidth(0) + 6;
    const QRect view = editor->viewport()->rect();
    const long top = std::max(0L,posAt(left,0));
    long bottom = posAt(view.right(),view.bottom());
    if (bottom < top) bottom = editor->length();
    auto begin = std::lower_bound(hits.cbegin(),hits.cend(),top,[](Match m,long p){return m.end <= p;});
    auto end = std::upper_bound(begin,hits.cend(),bottom,[](long p,Match m){return p < m.start;});
    const long caret = editor->SendScintilla(S::SCI_GETCURRENTPOS);
    const long anchor = std::clamp(caret,top,bottom);
    // Prefer a match already in view, including a line that is only partly visible.
    if (begin == end) { begin = hits.cbegin(); end = hits.cend(); }
    auto it = std::lower_bound(begin,end,anchor,[](Match m,long p){return m.end <= p;});
    if (it == end) --it;
    else if (it != begin && anchor < it->start && anchor - (it-1)->end < it->start - anchor) --it;
    return int(it-hits.cbegin());
}

void FindBar::scan(bool go) {
    clearMarks();
    if (!editor || isHidden()) return;
    const auto needle = find->text().toUtf8();
    const int length = editor->length();
    if (!needle.isEmpty()) {
        editor->SendScintilla(S::SCI_SETSEARCHFLAGS,matchCase->isChecked() ? S::SCFIND_MATCHCASE : 0);
        for (long pos = 0; pos < length;) {
            editor->SendScintilla(S::SCI_SETTARGETSTART,pos);
            editor->SendScintilla(S::SCI_SETTARGETEND,length);
            long start = editor->SendScintilla(S::SCI_SEARCHINTARGET,needle.size(),needle.constData());
            if (start < 0) break;
            pos = editor->SendScintilla(S::SCI_GETTARGETEND);
            if (pos <= start) break;
            hits.append({int(start),int(pos)});
            paint(Yellow,hits.last(),true); paint(Ink,hits.last(),true);
        }
    }
    if (!hits.isEmpty()) choose(nearViewport(),go);
    updateMessage();
}
void FindBar::choose(int index,bool go) {
    if (current >= 0) { paint(Green,hits[current],false); paint(Yellow,hits[current],true); }
    current=index;
    paint(Yellow,hits[index],false); paint(Green,hits[index],true);
    if (go) {
        QScopedValueRollback<bool> guard(editing,true);
        editor->SendScintilla(S::SCI_GOTOPOS,hits[index].start);
        editor->SendScintilla(S::SCI_SCROLLCARET);
    }
    status=Status::Results; updateMessage();
}
void FindBar::navigate(int step) {
    if (refreshTimer.isActive()) scan();
    if (!hits.isEmpty()) choose((current + step + hits.size()) % hits.size(),true);
}
void FindBar::replace(bool all) {
    if (refreshTimer.isActive()) scan();
    if (!editor || editor->isReadOnly() || current < 0) return;
    QScopedValueRollback<bool> guard(editing,true);
    const auto bytes = replacement->text().toUtf8();
    const int first = all ? 0 : current;
    const int last = all ? int(hits.size())-1 : current;
    qint64 size = editor->length();
    for (int i=first;i<=last;++i) size += bytes.size()-(hits[i].end-hits[i].start);
    if (size >= INT_MAX) { message->setText(Leditor::tr("The replacement exceeds the document size limit.")); return; }
    const long resume = hits[first].start+bytes.size();
    replaced = last-first+1;
    editor->beginUndoAction();
    for (int i=last;i>=first;--i) line_edits::replace(*editor,hits[i].start,hits[i].end,bytes);
    editor->endUndoAction();
    scan();
    if (!all && !hits.isEmpty()) {
        auto it = std::lower_bound(hits.cbegin(),hits.cend(),resume,[](Match m,long p){return m.start<p;});
        choose(it == hits.cend() ? 0 : int(it-hits.cbegin()),true);
    }
    status = all ? Status::AllReplaced : Status::OneReplaced; updateMessage();
}
void FindBar::updateMessage() {
    QString text, role;
    if (status==Status::OneReplaced) { text=Leditor::tr("One occurrence was replaced."); role="notice"; }
    else if (status==Status::AllReplaced) { text=Leditor::tr("All %1 occurrences were replaced.").arg(replaced); role="notice"; }
    else if (find->text().isEmpty()) text=Leditor::tr("Search for a term");
    else if (hits.isEmpty()) { text=Leditor::tr("No results found"); role="error"; }
    else { text=Leditor::tr("%1 of %2 results").arg(current+1).arg(hits.size()); role="success"; }
    if (message->property("role").toString() != role) {
        message->setProperty("role",role); message->style()->unpolish(message); message->style()->polish(message);
    }
    message->setText(text);
    for (auto *b : {static_cast<QAbstractButton *>(previous),static_cast<QAbstractButton *>(next),
                    static_cast<QAbstractButton *>(replaceOne),static_cast<QAbstractButton *>(replaceAll)})
        b->setEnabled(!hits.isEmpty());
}
