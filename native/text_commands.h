// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Qsci/qsciscintilla.h>
#include <QRegularExpression>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <vector>

enum class LetterCase { First, EachWord, Upper, Lower };

inline QString capitalize(QString value, bool eachWord) {
    static const QRegularExpression letter(QStringLiteral("\\p{L}"));
    if (!eachWord) {
        const auto match = letter.match(value);
        if (match.hasMatch())
            value.replace(match.capturedStart(), match.capturedLength(), match.captured().toUpper());
        return value;
    }
    QTextBoundaryFinder words(QTextBoundaryFinder::Word, value);
    QString result;
    qsizetype copied = 0;
    do {
        if (words.boundaryReasons().testFlag(QTextBoundaryFinder::StartOfItem)) {
            const qsizetype begin = words.position();
            const qsizetype end = words.toNextBoundary();
            if (end < 0) break;
            const auto match = letter.match(QStringView(value).sliced(begin, end - begin).toString());
            if (match.hasMatch()) {
                const qsizetype pos = begin + match.capturedStart();
                result += QStringView(value).sliced(copied, pos - copied);
                result += match.captured().toUpper();
                copied = pos + match.capturedLength();
            }
            continue;
        }
        if (words.toNextBoundary() < 0) break;
    } while (words.position() < value.size());
    result += QStringView(value).sliced(copied);
    return result;
}

inline void convertCase(QsciScintilla &editor, LetterCase mode) {
    using S = QsciScintilla;
    const long caret = editor.SendScintilla(S::SCI_GETCURRENTPOS);
    long a = editor.SendScintilla(S::SCI_GETSELECTIONSTART);
    long b = editor.SendScintilla(S::SCI_GETSELECTIONEND);
    const bool selected = !editor.SendScintilla(S::SCI_GETSELECTIONEMPTY);
    if (!selected) {
        a = editor.SendScintilla(S::SCI_WORDSTARTPOSITION, caret, 1L);
        b = editor.SendScintilla(S::SCI_WORDENDPOSITION, caret, 1L);
        if (a == b) return;
        editor.SendScintilla(S::SCI_SETSEL, a, b);
    }
    const bool atEnd = caret == b;
    const long offset = editor.SendScintilla(S::SCI_COUNTCHARACTERS, a, caret);
    struct Range { int index; long start, end; bool reverse; };
    std::vector<Range> ranges;
    const int count = editor.SendScintilla(S::SCI_GETSELECTIONS);
    for (int i = 0; i < count; ++i) {
        const long anchor = editor.SendScintilla(S::SCI_GETSELECTIONNANCHOR, i);
        const long cursor = editor.SendScintilla(S::SCI_GETSELECTIONNCARET, i);
        if (anchor != cursor)
            ranges.push_back({i, std::min(anchor, cursor), std::max(anchor, cursor), cursor < anchor});
    }
    std::sort(ranges.begin(), ranges.end(), [](const Range &x, const Range &y) { return x.start > y.start; });
    editor.beginUndoAction();
    for (const Range &range : ranges) {
        const long length = range.end - range.start;
        const QByteArray bytes = editor.bytes(range.start, range.end);
        // The bundled Scintilla case commands handle ASCII. Use Qt's Unicode
        // mappings for accented letters and length-changing cases such as ß.
        if (count == 1 && (mode == LetterCase::Upper || mode == LetterCase::Lower) &&
            std::all_of(bytes.cbegin(), bytes.cend(), [](unsigned char c) { return c < 128; })) {
            editor.SendScintilla(mode == LetterCase::Upper ? S::SCI_UPPERCASE : S::SCI_LOWERCASE);
            b = editor.SendScintilla(S::SCI_GETSELECTIONEND);
            continue;
        }
        const QString before = QString::fromUtf8(bytes.constData(), length);
        QString after;
        switch (mode) {
            case LetterCase::Upper: after = before.toUpper(); break;
            case LetterCase::Lower: after = before.toLower(); break;
            default: after = capitalize(before, mode == LetterCase::EachWord); break;
        }
        if (after == before) continue;
        const QByteArray replacement = after.toUtf8();
        editor.SendScintilla(S::SCI_SETTARGETSTART, range.start);
        editor.SendScintilla(S::SCI_SETTARGETEND, range.end);
        editor.SendScintilla(S::SCI_REPLACETARGET, replacement.size(), replacement.constData());
        b = range.start + replacement.size();
        editor.SendScintilla(S::SCI_SETSELECTIONNANCHOR, range.index, range.reverse ? b : range.start);
        editor.SendScintilla(S::SCI_SETSELECTIONNCARET, range.index, range.reverse ? range.start : b);
    }
    editor.endUndoAction();
    if (!selected) {
        const long pos = atEnd ? b : std::min(b, editor.SendScintilla(S::SCI_POSITIONRELATIVE, a, offset));
        editor.SendScintilla(S::SCI_GOTOPOS, pos);
    }
}

inline void insertAbove(QsciScintilla &editor) {
    using S = QsciScintilla;
    const long line = editor.SendScintilla(S::SCI_LINEFROMPOSITION, editor.SendScintilla(S::SCI_GETCURRENTPOS));
    const long start = editor.SendScintilla(S::SCI_POSITIONFROMLINE, line);
    editor.beginUndoAction();
    editor.SendScintilla(S::SCI_GOTOPOS, start);
    editor.SendScintilla(S::SCI_NEWLINE);
    editor.SendScintilla(S::SCI_GOTOPOS, start);
    editor.endUndoAction();
}
