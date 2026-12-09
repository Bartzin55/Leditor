// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include <Qsci/qsciscintilla.h>
#include <QEvent>
#include <QFontDatabase>
#include <QTimer>
#include <algorithm>
#include <climits>

class TextArea : public QsciScintilla {
public:
    TextArea() {
        setUtf8(true);
        setMargins(1);
        setMarginType(0, NumberMargin);
        setMarginLineNumbers(0, true);
        setMarginsBackgroundColor(QColor("#1a1a1a"));
        setMarginsForegroundColor(QColor("#999999"));
        connect(this, &QsciScintilla::linesChanged, this, [this] { updateMargin(); });
        setWrapMode(WrapNone);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setPaper(QColor("#121212"));
        setColor(QColor("#f2f2f2"));
        setCaretForegroundColor(Qt::white);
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
        fullMeasure = true;
        measureTimer.start();
    }

protected:
    void changeEvent(QEvent *event) override {
        QsciScintilla::changeEvent(event);
        if (event->type() == QEvent::FontChange) {
            fullMeasure = true;
            measureTimer.start();
        }
    }

private:
    bool showNumbers = true;
    void updateMargin() {
        if (showNumbers) setMarginWidth(0, QString(QString::number(lines()).size() + 1, '9'));
        else setMarginWidth(0, 0);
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
