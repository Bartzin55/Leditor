// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include "document_stats.h"
#include "text_commands.h"
#include "line_edits.h"
#include <Qsci/qscicommandset.h>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <functional>
#include <cmath>
#include <Qsci/qsciscintilla.h>
#include <QEvent>
#include <QKeyEvent>
#include <QFontDatabase>
#include <QTimer>
#include <QPainter>
#include <algorithm>
#include <climits>

class TextArea : public QsciScintilla {
public:
    TextArea() {
        setUtf8(true);
        for (auto id : {QsciCommand::ZoomIn, QsciCommand::ZoomOut}) {
            if (auto *cmd = standardCommands()->find(id)) {
                cmd->setKey(0);
                cmd->setAlternateKey(0);
            }
        }
        setMargins(0);
        gutter = new QWidget(this);
        gutter->setObjectName("lineNumbers");
        gutter->installEventFilter(this);
        connect(this, &QsciScintilla::linesChanged, this, [this] { updateMargin(); });
        connect(this, &QsciScintillaBase::SCN_PAINTED, gutter, qOverload<>(&QWidget::update));
        setWrapMode(WrapNone);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setPaper(QColor("#121212"));
        setColor(QColor("#f2f2f2"));
        setCaretForegroundColor(Qt::white);
        setCaretLineVisible(true);
        setCaretLineBackgroundColor(QColor("#292929"));
        SendScintilla(SCI_SETCARETLINEVISIBLEALWAYS, 1);
        const QFont marginFont = font();
        setMarginsFont(marginFont);
        baseSize = SendScintilla(SCI_STYLEGETSIZEFRACTIONAL, 0);
        setMatchedBraceForegroundColor(QColor("#ffda24"));
        setMatchedBraceBackgroundColor(QColor("#292929"));
        SendScintilla(SCI_STYLESETBOLD, STYLE_BRACELIGHT, 1L);
        SendScintilla(SCI_STYLESETUNDERLINE, STYLE_BRACELIGHT, 1L);
        setWhitespaceForegroundColor(QColor("#464646"));
        setIndentationGuidesForegroundColor(QColor("#454545"));
        setIndentationGuidesBackgroundColor(QColor("#121212"));
        SendScintilla(SCI_SETWHITESPACESIZE, 2);
        setSelectionBackgroundColor(QColor("#205993"));
        setSelectionForegroundColor(Qt::white);
        SendScintilla(SCI_SETMARGINLEFT, 0UL, 6L);
        SendScintilla(SCI_SETENDATLASTLINE, 1);
        SendScintilla(SCI_SETSCROLLWIDTH, 1);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        // Scintilla's width tracking only grows and only measures painted lines.
        // Measure edited lines with its own layout (tabs, Unicode, font metrics).
        connect(this, &QsciScintillaBase::SCN_MODIFIED, this,
                [this](int pos, int type, const char *, int, int linesAdded,
                       int, int, int, int, int) {
            if (!(type & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))) return;
            stats.changed(pos, linesAdded);
            const int line = SendScintilla(SCI_LINEFROMPOSITION, pos);
            if (linesAdded != 0) fullMeasure = true;
            dirtyFirst = std::min(dirtyFirst, line);
            dirtyLast = std::max(dirtyLast, line);
            measureTimer.start(20);
        });
        connect(this, &QsciScintillaBase::SCN_ZOOM, this, [this] {
            fullMeasure = true;
            measureTimer.start(20);
        });
        measureTimer.setSingleShot(true);
        measureTimer.setInterval(20);
        connect(&measureTimer, &QTimer::timeout, this, [this] { measure(); });
    }

    DocumentStats stats{*this};
    bool defaultTitle = true;
    QTimer autoTimer;
    bool bom = false, autoPairs = false;
    int deferredTrim = -1;
    QString autoError;
    QByteArray diskHash;
    int zoomPercent = 100, baseSize = 1000;
    std::function<void(int)> zoomChanged;
    void setPercent(int value) {
        zoomPercent = std::clamp(value, 5, 800);
        const int scaled = std::max(1, qRound(baseSize * zoomPercent / 100.0));
        for (int style : {0, int(STYLE_DEFAULT), int(STYLE_LINENUMBER),
                          int(STYLE_BRACELIGHT), int(STYLE_BRACEBAD), int(STYLE_INDENTGUIDE)})
            SendScintilla(SCI_STYLESETSIZEFRACTIONAL, style, scaled);
        updateMargin();
        // Reuse the widest measured line while the wheel is moving.
        // Coalesce the exact full measurement until the gesture goes idle.
        if (wrapMode() == WrapNone && widestLine < lines())
            SendScintilla(SCI_SETSCROLLWIDTH, std::max(1, lineWidth(widestLine) + 1));
        fullMeasure = true;
        measureTimer.start(180);
        if (zoomChanged) zoomChanged(zoomPercent);
    }
    void visuals(bool matching, bool whitespace, bool guides) {
        setBraceMatching(matching ? SloppyBraceMatch : NoBraceMatch);
        if (!matching) SendScintilla(SCI_BRACEHIGHLIGHT, -1L, -1L);
        setWhitespaceVisibility(whitespace ? WsVisible : WsInvisible);
        SendScintilla(SCI_SETINDENTATIONGUIDES, guides ? SC_IV_LOOKBOTH : SC_IV_NONE);
    }
    QString path;
    QString displayName;

    void configureIndent(bool spaces, int width) {
        setIndentationsUseTabs(!spaces);
        if (tabWidth() != width) stats.invalidate();
        setTabWidth(width);
        setIndentationWidth(width);
        fullMeasure = true;
        measureTimer.start();
    }

    void cutText() {
        if (hasSelectedText()) cut();
        else SendScintilla(SCI_LINECUT);
    }
    void copyText() { SendScintilla(SCI_COPYALLOWLINE); }

    void configure(bool numbers, bool wrap) {
        showNumbers = numbers;
        updateMargin();
        setWrapMode(wrap ? WrapWord : WrapNone);
        if (!wrap) { fullMeasure = true; measureTimer.start(); }
    }

    void loadText(Bytes text, int eol) {
        SendScintilla(SCI_SETUNDOCOLLECTION, 0);
        SendScintilla(SCI_CLEARALL);
        if (text.len)
            SendScintilla(SCI_ADDTEXT, text.len, reinterpret_cast<const char *>(text.data));
        SendScintilla(SCI_SETUNDOCOLLECTION, 1);
        SendScintilla(SCI_EMPTYUNDOBUFFER);
        SendScintilla(SCI_SETEOLMODE, eol);
        SendScintilla(SCI_GOTOPOS, 0);
        SendScintilla(SCI_SETXOFFSET, 0);
        SendScintilla(SCI_SETSAVEPOINT);
        gutter->update();
        fullMeasure = true;
        measureTimer.start();
    }

protected:
    void wheelEvent(QWheelEvent *event) override {
        if (!(event->modifiers() & Qt::ControlModifier)) { QsciScintilla::wheelEvent(event); return; }
        event->accept();
        if (snap.isValid() && snap.elapsed() < 180) return;
        const double step = event->pixelDelta().y() ? event->pixelDelta().y() / 12.0 : event->angleDelta().y() / 24.0;
        wheelRemainder += step;
        const int whole = int(wheelRemainder);
        if (!whole) return;
        wheelRemainder -= whole;
        int next = zoomPercent + whole;
        if ((zoomPercent < 100 && next >= 100) || (zoomPercent > 100 && next <= 100)) {
            next = 100; wheelRemainder = 0; snap.start();
        }
        setPercent(next);
    }
    void keyPressEvent(QKeyEvent *event) override {
        const int key = event->key();
        const auto mods = event->modifiers();
        if ((mods & Qt::ControlModifier) && !(mods & (Qt::AltModifier | Qt::MetaModifier)) &&
            (key == Qt::Key_Plus || key == Qt::Key_Minus || key == Qt::Key_Equal)) {
            setPercent(key == Qt::Key_Equal ? 100 : zoomPercent + (key == Qt::Key_Plus ? 5 : -5));
        } else if (autoPairs && !(mods & (Qt::ControlModifier | Qt::MetaModifier)) &&
                   event->text().size() == 1 && line_edits::pair(*this, event->text().front())) {
            event->accept();
        } else if ((key == Qt::Key_Return || key == Qt::Key_Enter) &&
            (mods & ~Qt::KeypadModifier) == Qt::ShiftModifier) insertAbove(*this);
        else if (event->matches(QKeySequence::Cut)) cutText();
        else if (event->matches(QKeySequence::Copy)) copyText();
        else if (event->matches(QKeySequence::Paste)) paste();
        else if ((key == Qt::Key_Backtab || key == Qt::Key_Tab) &&
                 (mods == Qt::ShiftModifier || (key == Qt::Key_Backtab && !mods))) {
            outdent();
        } else if (key == Qt::Key_Tab && !mods) {
            const long start = SendScintilla(SCI_GETSELECTIONSTART);
            const long end = SendScintilla(SCI_GETSELECTIONEND);
            if (SendScintilla(SCI_LINEFROMPOSITION, start) != SendScintilla(SCI_LINEFROMPOSITION, end)) {
                SendScintilla(SCI_TAB);
            } else {
                const QByteArray unit = indentationsUseTabs() ? QByteArray(1, '\t')
                                                            : QByteArray(indentationWidth(), ' ');
                SendScintilla(SCI_REPLACESEL, unit.constData());
            }
        } else {
            QsciScintilla::keyPressEvent(event);
            return;
        }
        event->accept();
    }

    void changeEvent(QEvent *event) override {
        QsciScintilla::changeEvent(event);
        if (event->type() == QEvent::FontChange) {
            fullMeasure = true;
            measureTimer.start(20);
        }
    }

private:
    QWidget *gutter = nullptr;
    bool showNumbers = true;
    QElapsedTimer snap;
    double wheelRemainder = 0;

    void positionGutter() {
        const QRect view = viewport()->geometry();
        gutter->setGeometry(view.right() + 1, view.top(), viewportMargins().right(), view.height());
    }

    void resizeEvent(QResizeEvent *event) override {
        QsciScintilla::resizeEvent(event);
        if (gutter) positionGutter();
    }

    bool eventFilter(QObject *object, QEvent *event) override {
        if (object != gutter || event->type() != QEvent::Paint)
            return QsciScintilla::eventFilter(object, event);
        QPainter painter(gutter);
        painter.fillRect(gutter->rect(), QColor("#1a1a1a"));
        QFont numberFont = font();
        numberFont.setPointSizeF(SendScintilla(SCI_STYLEGETSIZEFRACTIONAL, STYLE_LINENUMBER) / 100.0);
        painter.setFont(numberFont);
        const long top = SendScintilla(SCI_GETFIRSTVISIBLELINE);
        const int first = SendScintilla(SCI_DOCLINEFROMVISIBLE, top);
        const int last = std::min<long>(lines() - 1, SendScintilla(SCI_DOCLINEFROMVISIBLE,
                                              top + SendScintilla(SCI_LINESONSCREEN) + 1));
        const int active = SendScintilla(SCI_LINEFROMPOSITION, SendScintilla(SCI_GETCURRENTPOS));
        const int height = SendScintilla(SCI_TEXTHEIGHT, 0);
        for (int line = first; line >= 0 && line <= last; ++line) {
            const long pos = SendScintilla(SCI_POSITIONFROMLINE, line);
            const int y = SendScintilla(SCI_POINTYFROMPOSITION, 0UL, pos);
            painter.setPen(line == active ? QColor("#ffda24") : QColor("#999999"));
            painter.drawText(QRect(0, y, gutter->width() - 3, height),
                             Qt::AlignRight | Qt::AlignVCenter, QString::number(line + 1));
        }
        return true;
    }

    void outdent() {
        const long start = SendScintilla(SCI_GETSELECTIONSTART);
        const long end = SendScintilla(SCI_GETSELECTIONEND);
        const int first = SendScintilla(SCI_LINEFROMPOSITION, start);
        int last = SendScintilla(SCI_LINEFROMPOSITION, end);
        if (last > first && end == SendScintilla(SCI_POSITIONFROMLINE, last)) --last;
        beginUndoAction();
        for (int line = first; line <= last; ++line) {
            const long begin = SendScintilla(SCI_POSITIONFROMLINE, line);
            const long stop = std::min(SendScintilla(SCI_GETLINEINDENTPOSITION, line),
                                       SendScintilla(SCI_FINDCOLUMN, line, indentationWidth()));
            if (stop > begin) SendScintilla(SCI_DELETERANGE, begin, stop - begin);
        }
        endUndoAction();
    }

    void updateMargin() {
        const auto digits = QString(QString::number(lines()).size(), '9').toLatin1();
        const int width = showNumbers ? SendScintilla(SCI_TEXTWIDTH, STYLE_LINENUMBER, digits.constData()) + 6 : 0;
        setViewportMargins(0, 0, width, 0);
        positionGutter();
        gutter->setVisible(showNumbers);
        gutter->update();
    }
    QTimer measureTimer;
    int widestLine = 0, widest = 0;
    int dirtyFirst = INT_MAX, dirtyLast = 0;
    bool fullMeasure = true;

    int lineWidth(int line) const {
        const long end = SendScintilla(SCI_GETLINEENDPOSITION, line);
        const long start = SendScintilla(SCI_POSITIONFROMLINE, line);
        return SendScintilla(SCI_POINTXFROMPOSITION, 0UL, end)
             - SendScintilla(SCI_POINTXFROMPOSITION, 0UL, start);
    }
    void measure() {
        if (wrapMode() != WrapNone) return;
        const int last = lines() - 1;
        if (!fullMeasure && dirtyFirst <= widestLine && widestLine <= dirtyLast) {
            // A shorter former maximum can expose a different widest line.
            fullMeasure = lineWidth(widestLine) < widest;
        }
        int first = dirtyFirst, end = std::min(last, dirtyLast);
        if (fullMeasure) { first = 0; end = last; widest = 0; widestLine = 0; }
        for (int line = first; line <= end; ++line) {
            int width = lineWidth(line);
            if (width >= widest) { widest = width; widestLine = line; }
        }
        SendScintilla(SCI_SETSCROLLWIDTH, std::max(1, widest + 1));
        dirtyFirst = INT_MAX;
        dirtyLast = 0;
        fullMeasure = false;
    }
};
