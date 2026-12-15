// SPDX-License-Identifier: GPL-3.0-or-later
#include "terminal.h"
#include "file_ops.h"
#include "fonts.h"
#include "tab_bar.h"
#include "theme.h"
#include <QAbstractScrollArea>
#include <QClipboard>
#include <QInputMethodEvent>
#include <QMessageBox>
#include <QPainter>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimer>

namespace {
struct Terminal;
struct Size { uint16_t cols, rows, width, height; };
struct Glyph {
    Bytes text;
    uint32_t fg, bg;
    uint16_t x, y;
    bool wide, bold, italic, underline, dim, selected, cursor;
};
struct Viewport { int history, offset; };

extern "C" {
Terminal *ed_term_open(Bytes, Size, Bytes *);
void ed_term_free(Terminal *);
bool ed_term_busy(const Terminal *);
int ed_term_poll(const Terminal *);
void ed_term_resize(Terminal *, Size);
void ed_term_input(const Terminal *, Bytes, bool);
void ed_term_select(const Terminal *, size_t, size_t, bool, bool);
void ed_term_scroll(const Terminal *, int);
Bytes ed_term_copy(const Terminal *);
Viewport ed_term_draw(Terminal *, bool, void *, void (*)(void *, Glyph));
}

QByteArray encodeKey(const QKeyEvent &event) {
    const int k = event.key();
    const auto mods = event.modifiers();
    if (mods.testFlag(Qt::ControlModifier) && !mods.testFlag(Qt::AltModifier)) {
        if (k >= Qt::Key_A && k <= Qt::Key_Z) return QByteArray(1,char(k - Qt::Key_A + 1));
        if (k == Qt::Key_Space || k == Qt::Key_At) return QByteArray(1,0);
        if (k >= Qt::Key_BracketLeft && k <= Qt::Key_Underscore) return QByteArray(1,char(k - 64));
    }
    switch (k) {
    case Qt::Key_Return: case Qt::Key_Enter: return "\r";
    case Qt::Key_Backspace: return "\x7f";
    case Qt::Key_Escape: return "\x1b";
    case Qt::Key_Tab: return "\t";
    case Qt::Key_Backtab: return "\x1b[Z";
    case Qt::Key_Delete: return "\x1b[3~";
    case Qt::Key_Insert: return "\x1b[2~";
    case Qt::Key_PageUp: return "\x1b[5~";
    case Qt::Key_PageDown: return "\x1b[6~";
    }
    const int index = QList<int>{Qt::Key_Up,Qt::Key_Down,Qt::Key_Right,Qt::Key_Left,Qt::Key_Home,Qt::Key_End}.indexOf(k);
    if (index >= 0) {
        int m = 1 + (mods.testFlag(Qt::ShiftModifier) ? 1 : 0)
            + (mods.testFlag(Qt::AltModifier) ? 2 : 0) + (mods.testFlag(Qt::ControlModifier) ? 4 : 0);
        auto prefix = m == 1 ? QByteArray("\x1b[") : QByteArray("\x1b[1;") + QByteArray::number(m);
        return prefix + "ABCDHF"[index];
    }
    if (k >= Qt::Key_F1 && k <= Qt::Key_F4)
        return QByteArray("\x1bO") + char('P' + k - Qt::Key_F1);
    if (k >= Qt::Key_F5 && k <= Qt::Key_F12) {
        constexpr int codes[] = {15,17,18,19,20,21,23,24};
        return QByteArray("\x1b[") + QByteArray::number(codes[k - Qt::Key_F5]) + "~";
    }
    auto text = event.text().toUtf8();
    if (!text.isEmpty() && mods == Qt::AltModifier) text.prepend('\x1b');
    return text;
}
}

class TerminalView final : public QAbstractScrollArea {
    Terminal *session = nullptr;
    const QFont mono = systemMonospace();
    const QFontMetrics metrics{mono};
    const int cw = qMax(1, metrics.horizontalAdvance('M')), ch = qMax(1, metrics.height());
    bool dark;
    QRect caret;
    Size dimensions() const {
        return {uint16_t(qBound(2,(viewport()->width()-8)/cw,4096)),
                uint16_t(qBound(1,(viewport()->height()-4)/ch,2048)), uint16_t(cw),uint16_t(ch)};
    }
    void send(const QByteArray &bytes, bool paste = false) {
        if (!bytes.isEmpty()) ed_term_input(session,fileops::utf8(bytes),paste);
        viewport()->update();
    }
    void select(QMouseEvent *e, bool start) {
        const auto pt = e->position().toPoint() - QPoint(4,2);
        int x = qMax(0,pt.x());
        ed_term_select(session,x/cw,qMax(0,pt.y())/ch,x%cw >= cw/2,start);
        viewport()->update();
    }
public:
    explicit TerminalView(bool dark) : dark(dark) {
        setObjectName("terminalView");
        setFrameShape(QFrame::NoFrame);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_InputMethodEnabled);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setMinimumSize(60,2*ch+4);
        viewport()->setCursor(Qt::IBeamCursor);
        viewport()->setAutoFillBackground(false);
        connect(verticalScrollBar(),&QScrollBar::valueChanged,this,[this](int value) {
            auto *bar = verticalScrollBar();
            if (session) ed_term_scroll(session,bar->maximum()-value-offset);
            offset = bar->maximum()-value;
            viewport()->update();
        });
    }
    ~TerminalView() override { ed_term_free(session); }
    bool start(const QString &path, QString &label) {
        Bytes result{};
        session = ed_term_open(fileops::utf8(path.toUtf8()),dimensions(),&result);
        label = QString::fromUtf8(fileops::take(result));
        return session != nullptr;
    }
    bool busy() const { return session && ed_term_busy(session); }
    bool poll() {
        const int state = session ? ed_term_poll(session) : 0;
        if (state > 0 && isVisible()) viewport()->update();
        return state >= 0;
    }
    void setDark(bool value) { dark = value; viewport()->update(); }
protected:
    int offset = 0;
    void resizeEvent(QResizeEvent *e) override {
        QAbstractScrollArea::resizeEvent(e);
        if (session && isVisible()) ed_term_resize(session,dimensions());
    }
    void showEvent(QShowEvent *e) override {
        QAbstractScrollArea::showEvent(e);
        if (session) ed_term_resize(session,dimensions());
    }
    void paintEvent(QPaintEvent *) override {
        const auto theme = Theme::forDark(dark);
        QPainter painter(viewport());
        painter.fillRect(viewport()->rect(),QColor(theme.paper));
        if (!session) return;
        struct Paint { TerminalView *view; QPainter &p; Theme theme; } paint{this,painter,theme};
        const auto view = ed_term_draw(session,dark,&paint,[](void *ctx,Glyph g) {
            auto &[v,p,theme] = *static_cast<Paint *>(ctx);
            QRect box(4+g.x*v->cw,2+g.y*v->ch,(1+int(g.wide))*v->cw,v->ch);
            if (g.cursor) v->caret = box;
            QColor fg = QColor::fromRgb(g.fg), bg = QColor::fromRgb(g.bg);
            if (g.selected) { bg = QColor(theme.selection); fg = Qt::white; }
            if (g.cursor && v->hasFocus()) std::swap(fg,bg);
            p.fillRect(box,bg);
            if (g.dim) fg.setAlpha(165);
            p.setPen(fg);
            QFont font = v->mono;
            font.setBold(g.bold); font.setItalic(g.italic); font.setUnderline(g.underline);
            p.setFont(font);
            p.drawText(box.left(),box.top()+v->metrics.ascent(),
                       QString::fromUtf8(reinterpret_cast<const char *>(g.text.data),g.text.len));
            if (g.cursor && !v->hasFocus()) p.drawRect(box.adjusted(0,0,-1,-1));
        });
        auto *bar = verticalScrollBar();
        const QSignalBlocker blocked(bar);
        offset = view.offset;
        bar->setRange(0,view.history);
        bar->setPageStep(dimensions().rows);
        bar->setValue(view.history-offset);
    }
    void scrollContentsBy(int,int) override { viewport()->update(); }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton) { setFocus(); select(e,true); }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (e->buttons() & Qt::LeftButton) select(e,false);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton) select(e,false);
    }
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override {
        if (q==Qt::ImCursorRectangle) return caret;
        return QAbstractScrollArea::inputMethodQuery(q);
    }
    void inputMethodEvent(QInputMethodEvent *e) override { send(e->commitString().toUtf8()); e->accept(); }
    bool event(QEvent *e) override {
        if (e->type()==QEvent::ShortcutOverride) {
            auto *key = static_cast<QKeyEvent *>(e);
            if (key->modifiers()==Qt::ControlModifier && (key->key()==Qt::Key_F || key->key()==Qt::Key_G))
                return false;
            e->accept();
            return true;
        }
        if (e->type()==QEvent::KeyPress) {
            auto *key = static_cast<QKeyEvent *>(e);
            const bool clipboard = key->modifiers()==(Qt::ControlModifier|Qt::ShiftModifier);
            if (clipboard && key->key()==Qt::Key_C) {
                const auto bytes = fileops::take(ed_term_copy(session));
                if (!bytes.isEmpty()) qApp->clipboard()->setText(QString::fromUtf8(bytes));
            } else if (clipboard && key->key()==Qt::Key_V) {
                send(qApp->clipboard()->text().toUtf8(),true);
            } else send(encodeKey(*key));
            e->accept(); return true;
        }
        if (e->type()==QEvent::FocusIn || e->type()==QEvent::FocusOut) viewport()->update();
        return QAbstractScrollArea::event(e);
    }
};

TerminalPanel::TerminalPanel() {
    setObjectName("terminalPanel");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4,0,4,0);
    layout->setSpacing(1);
    auto *row = new QHBoxLayout;
    tabs = new DocumentBar;
    tabs->setObjectName("terminalTabs");
    tabs->setMovable(false);
    row->addWidget(tabs);
    plus = new QToolButton;
    plus->setText("+");
    row->addWidget(plus);
    row->addStretch();
    layout->addLayout(row);
    pages = new QStackedWidget;
    layout->addWidget(pages,1);
    timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this] { refresh(); });
    connect(plus,&QToolButton::clicked,this,[this] { open(); });
    connect(tabs,&QTabBar::currentChanged,this,[this](int i) {
        if (auto *v = page(i)) {
            pages->setCurrentWidget(v);
            if (!isHidden()) v->setFocus();
        }
    });
    hide();
}

TerminalView *TerminalPanel::page(int i) const {
    return static_cast<TerminalView *>(tabs->tabData(i).value<QWidget *>());
}

void TerminalPanel::translate() {
    plus->setAccessibleName(Leditor::tr("Open new terminal"));
    plus->setToolTip(plus->accessibleName());
    for (int i=0; i<tabs->count(); ++i) {
        auto *close = tabs->tabButton(i,QTabBar::RightSide)->findChild<QToolButton *>();
        close->setAccessibleName(Leditor::tr("Close terminal"));
        close->setToolTip(close->accessibleName());
    }
}

void TerminalPanel::setDark(bool value) {
    dark = value;
    for (int i=0; i<tabs->count(); ++i) page(i)->setDark(value);
}

void TerminalPanel::display(bool show) {
    setVisible(show);
    if (show) page(tabs->currentIndex())->setFocus();
    visibilityChanged(show);
}

void TerminalPanel::toggle() {
    if (!tabs->count()) open();
    else display(isHidden());
}

void TerminalPanel::open() {
    const auto path = directory();
    auto *v = new TerminalView(dark);
    auto *previous = pages->currentWidget();
    pages->addWidget(v);
    pages->setCurrentWidget(v);
    show();
    QString label;
    if (!v->start(path,label)) {
        delete v;
        if (previous) pages->setCurrentWidget(previous);
        display(previous != nullptr);
        QMessageBox::warning(this,"Leditor",Leditor::tr("Could not open the terminal in %1.\n%2").arg(path,label));
        return;
    }
    const int i = tabs->addTab(label + " " + QString::number(++serial));
    tabs->setTabData(i,QVariant::fromValue<QWidget *>(v));
    auto *close = tabs->decorate(i,Leditor::tr("Close terminal"));
    close->show();
    connect(close,&QToolButton::clicked,this,[this,v] { remove(v); });
    tabs->setCurrentIndex(i);
    display(true);
    if (!timer->isActive()) timer->start(33);
}

void TerminalPanel::refresh() {
    if (confirming) return;
    const bool checkJobs = (++ticks % 10 == 0);
    for (int i=tabs->count()-1; i>=0; --i) {
        auto *v = page(i);
        if (!v->poll()) remove(v);
        else if (checkJobs && !isHidden()) tabs->mark(i,v->busy());
    }
}

bool TerminalPanel::confirm() {
    QScopedValueRollback<bool> guard(confirming,true);
    return QMessageBox::warning(window(),"Leditor",
        Leditor::tr("Closing the terminal will interrupt running processes. Continue?"),
        QMessageBox::Yes | QMessageBox::Cancel,QMessageBox::Cancel) == QMessageBox::Yes;
}

bool TerminalPanel::confirmExit() {
    for (int i=0; i<tabs->count(); ++i)
        if (page(i)->busy()) return confirm();
    return true;
}

void TerminalPanel::closeCurrent() {
    if (!isHidden()) remove(page(tabs->currentIndex()));
}

void TerminalPanel::remove(TerminalView *v) {
    if (!v || (v->busy() && !confirm())) return;
    tabs->removeTab(tabs->indexOfPage(v));
    pages->removeWidget(v);
    delete v;
    if (!tabs->count()) {
        timer->stop();
        display(false);
    } else if (!isHidden()) pages->currentWidget()->setFocus();
}
