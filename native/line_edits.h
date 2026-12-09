// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Qsci/qsciscintilla.h>
#include <QCollator>
#include <QTextBoundaryFinder>
#include <algorithm>

namespace line_edits {
using S = QsciScintilla;
inline QByteArray bytes(S &s, long a, long b) {
    auto data = s.bytes(a, b);
    data.resize(b - a); // QScintilla includes space for a terminating NUL.
    return data;
}
inline void replace(S &s, long a, long b, const QByteArray &value) {
    s.SendScintilla(S::SCI_SETTARGETSTART, a);
    s.SendScintilla(S::SCI_SETTARGETEND, b);
    s.SendScintilla(S::SCI_REPLACETARGET, value.size(), value.constData());
}

inline void sortLines(S &s) {
    if (s.SendScintilla(S::SCI_GETSELECTIONEMPTY)) return;
    long a = s.SendScintilla(S::SCI_GETSELECTIONSTART), b = s.SendScintilla(S::SCI_GETSELECTIONEND);
    if (s.SendScintilla(S::SCI_SELECTIONISRECTANGLE)) {
        a = s.SendScintilla(S::SCI_GETRECTANGULARSELECTIONANCHOR);
        b = s.SendScintilla(S::SCI_GETRECTANGULARSELECTIONCARET);
        if (a > b) std::swap(a,b);
    }
    const int first = s.SendScintilla(S::SCI_LINEFROMPOSITION, a);
    const int last = s.SendScintilla(S::SCI_LINEFROMPOSITION, b - (s.SendScintilla(S::SCI_SELECTIONISRECTANGLE) ? 0 : 1));
    if (last <= first) return;
    QList<QString> lines;
    QList<QByteArray> endings;
    for (int i = first; i <= last; ++i) {
        const long start = s.SendScintilla(S::SCI_POSITIONFROMLINE, i);
        const long end = s.SendScintilla(S::SCI_GETLINEENDPOSITION, i);
        lines.append(QString::fromUtf8(bytes(s, start, end)));
        if (i < last) endings.append(bytes(s, end, s.SendScintilla(S::SCI_POSITIONFROMLINE, i + 1)));
    }
    QCollator order;
    order.setCaseSensitivity(Qt::CaseInsensitive);
    const auto original = lines;
    std::stable_sort(lines.begin(), lines.end(), order);
    if (lines == original) return;
    QByteArray result;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        result += lines[i].toUtf8();
        if (i < endings.size()) result += endings[i];
    }
    const long start = s.SendScintilla(S::SCI_POSITIONFROMLINE, first);
    const long end = s.SendScintilla(S::SCI_GETLINEENDPOSITION, last);
    s.beginUndoAction();
    replace(s, start, end, result);
    s.SendScintilla(S::SCI_SETSEL, start, end);
    s.endUndoAction();
}

inline void sortCharacters(S &s) {
    if (s.SendScintilla(S::SCI_GETSELECTIONEMPTY)) return;
    QCollator order;
    order.setCaseSensitivity(Qt::CaseInsensitive);
    s.beginUndoAction();
    for (int i = 0; i < s.SendScintilla(S::SCI_GETSELECTIONS); ++i) {
        const long a = s.SendScintilla(S::SCI_GETSELECTIONNSTART, i);
        const long b = s.SendScintilla(S::SCI_GETSELECTIONNEND, i);
        if (a == b) continue;
        const bool reversed = s.SendScintilla(S::SCI_GETSELECTIONNCARET, i) == a;
        const QString source = QString::fromUtf8(bytes(s, a, b));
        QList<QString> parts, letters;
        QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme, source);
        qsizetype start = 0, end;
        while ((end = boundaries.toNextBoundary()) >= 0) {
            const QString part = source.mid(start, end - start);
            if (part.startsWith('\r') || part.startsWith('\n')) parts.append(part);
            else { parts.append(QString()); letters.append(part); }
            start = end;
        }
        std::stable_sort(letters.begin(), letters.end(), order);
        QString result;
        qsizetype next = 0;
        for (const auto &part : parts) result += part.isNull() ? letters[next++] : part;
        if (result == source) continue;
        replace(s, a, b, result.toUtf8());
        s.SendScintilla(S::SCI_SETSELECTIONNANCHOR, i, reversed ? b : a);
        s.SendScintilla(S::SCI_SETSELECTIONNCARET, i, reversed ? a : b);
    }
    s.endUndoAction();
}

// Keep a space being typed at the caret during background saves. A subsequent
// cursor move, explicit save or session close completes the deferred cleanup.
inline int trim(S &s, bool keepTyping) {
    const long caret = s.SendScintilla(S::SCI_GETCURRENTPOS);
    const int current = s.SendScintilla(S::SCI_LINEFROMPOSITION, caret);
    int deferred = -1;
    s.beginUndoAction();
    for (int i = s.lines() - 1; i >= 0; --i) {
        const long end = s.SendScintilla(S::SCI_GETLINEENDPOSITION, i);
        long from = end;
        while (from > 0) {
            const auto ch = s.SendScintilla(S::SCI_GETCHARAT, from - 1);
            if (ch != ' ' && ch != '\t') break;
            --from;
        }
        if (from == end) continue;
        if (keepTyping && i == current && caret >= from) deferred = i;
        else s.SendScintilla(S::SCI_DELETERANGE, from, end - from);
    }
    s.endUndoAction();
    return deferred;
}

inline bool pair(S &s, QChar ch) {
    if (s.SendScintilla(S::SCI_GETSELECTIONS) != 1 || s.isReadOnly()) return false;
    const QString opens = QStringLiteral("([{'\""), closes = QStringLiteral(")]}'\"");
    const int kind = opens.indexOf(ch);
    if (kind < 0 && !closes.contains(ch)) return false;
    const long a = s.SendScintilla(S::SCI_GETSELECTIONSTART), b = s.SendScintilla(S::SCI_GETSELECTIONEND);
    const bool quote = ch == '\'' || ch == '"';
    if (quote && a == b) {
        long pos = a;
        while (pos > 0 && s.SendScintilla(S::SCI_GETCHARAT, pos - 1) == '\\') --pos;
        if ((a - pos) % 2) return false;
    }
    if (a == b && closes.contains(ch) && s.SendScintilla(S::SCI_GETCHARAT, b) == ch.unicode()) {
        s.SendScintilla(S::SCI_GOTOPOS, b + 1);
        return true;
    }
    if (kind < 0) return false;
    if (quote && a == b && a > 0 && s.SendScintilla(S::SCI_WORDSTARTPOSITION, a, 1L) < a)
        return false;
    const bool reversed = s.SendScintilla(S::SCI_GETCURRENTPOS) == a;
    s.beginUndoAction();
    s.SendScintilla(S::SCI_INSERTTEXT, b, QString(closes[kind]).toUtf8().constData());
    s.SendScintilla(S::SCI_INSERTTEXT, a, QString(ch).toUtf8().constData());
    s.SendScintilla(S::SCI_SETSEL, (reversed ? b : a) + 1, (reversed ? a : b) + 1);
    s.endUndoAction();
    return true;
}
}
