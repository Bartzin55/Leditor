// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include <Qsci/qsciscintilla.h>
#include <QEvent>
#include <QKeyEvent>
#include <Qsci/qscistyle.h>
#include <QFontDatabase>
#include <QTimer>
#include <algorithm>
#include <climits>

class TextArea : public QsciScintilla {
public:
    TextArea() {
        setUtf8(true);
        setMargins(1);
        setMarginType(0, TextMarginRightJustified);
        setMarginsBackgroundColor(QColor("#1a1a1a"));
        setMarginsForegroundColor(QColor("#999999"));
        connect(this, &QsciScintilla::linesChanged, this, [this] { updateMargin(); });
        connect(this, &QsciScintillaBase::SCN_UPDATEUI, this, [this](int) { updateCurrentLine(); });
        // A resize or completed wrap layout can reveal rows without a cursor event.
        connect(this, &QsciScintillaBase::SCN_PAINTED, this, [this] { updateNumbers(); });
        setWrapMode(WrapNone);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setPaper(QColor("#121212"));
        setColor(QColor("#f2f2f2"));
        setCaretForegroundColor(QColor("#202020"));
        setCaretLineVisible(true);
        setCaretLineBackgroundColor(QColor("#c0c0c0"));
        caretText = indicatorDefine(TextColorIndicator);
        setIndicatorForegroundColor(QColor("#191919"), caretText);
        SendScintilla(SCI_SETCARETLINEVISIBLEALWAYS, 1);
        const QFont marginFont = font();
        setMarginsFont(marginFont);
        QsciStyle(ActiveNumberStyle, QString(), QColor("#ffda24"), QColor("#1a1a1a"),
                  marginFont).apply(this);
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
            styledLine = -1;
            const int line = SendScintilla(SCI_LINEFROMPOSITION, pos);
            if (linesAdded != 0) fullMeasure = true;
            dirtyFirst = std::min(dirtyFirst, line);
            dirtyLast = std::max(dirtyLast, line);
            measureTimer.start();
        });
        connect(this, &QsciScintillaBase::SCN_ZOOM, this, [this] {
            fullMeasure = true;
            measureTimer.start();
        });
        measureTimer.setSingleShot(true);
        measureTimer.setInterval(20);
        connect(&measureTimer, &QTimer::timeout, this, [this] { measure(); });
    }

    QString path;
    QString displayName;

    void configureIndent(bool spaces, int width) {
        setIndentationsUseTabs(!spaces);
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
        firstNumber = -1;
        updateNumbers();
        fullMeasure = true;
        measureTimer.start();
    }

protected:
    void keyPressEvent(QKeyEvent *event) override {
        const int key = event->key();
        const auto mods = event->modifiers();
        if (event->matches(QKeySequence::Cut)) cutText();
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
            measureTimer.start();
        }
    }

private:
    // Scintilla's number margin has one shared style. Its right-aligned text
    // margin supports a per-line style and shares the engine's wrap/zoom layout.
    static constexpr int ActiveNumberStyle = 40;
    int firstNumber = -1, lastNumber = -1, activeNumber = -1;
    bool showNumbers = true;

    int caretText = -1, styledLine = -1;
    void updateCurrentLine() {
        const int line = SendScintilla(SCI_LINEFROMPOSITION, SendScintilla(SCI_GETCURRENTPOS));
        if (caretText < 0 || line == styledLine) return;
        styledLine = line;
        const long start = SendScintilla(SCI_POSITIONFROMLINE, line);
        const long end = SendScintilla(SCI_GETLINEENDPOSITION, line);
        // A native foreground indicator keeps text legible on the light caret row.
        SendScintilla(SCI_SETINDICATORCURRENT, caretText);
        SendScintilla(SCI_INDICATORCLEARRANGE, 0UL, SendScintilla(SCI_GETLENGTH));
        SendScintilla(SCI_INDICATORFILLRANGE, start, end - start);
    }

    void updateNumbers() {
        if (!showNumbers) return;
        const long visible = SendScintilla(SCI_GETFIRSTVISIBLELINE);
        const int first = SendScintilla(SCI_DOCLINEFROMVISIBLE, visible);
        const int last = std::min<long>(lines() - 1, SendScintilla(SCI_DOCLINEFROMVISIBLE,
                visible + SendScintilla(SCI_LINESONSCREEN) + 1));
        const int active = SendScintilla(SCI_LINEFROMPOSITION, SendScintilla(SCI_GETCURRENTPOS));
        if (first == firstNumber && last == lastNumber && active == activeNumber) return;
        for (int line = first; line <= last; ++line) {
            if (firstNumber >= 0 && line >= firstNumber && line <= lastNumber &&
                line != active && line != activeNumber) continue;
            setMarginText(line, QString::number(line + 1), line == active ? ActiveNumberStyle : STYLE_LINENUMBER);
        }
        firstNumber = first;
        lastNumber = last;
        activeNumber = active;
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
        if (showNumbers) setMarginWidth(0, QString(QString::number(lines()).size() + 1, '9'));
        else setMarginWidth(0, 0);
        firstNumber = -1;
        updateNumbers();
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
