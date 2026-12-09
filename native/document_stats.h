// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Qsci/qsciscintilla.h>
#include <algorithm>
#include <map>
#include <vector>

struct TextCounts {
    int lines = 0;
    long columns = 0;
    long characters = 0;
};

// A cached row is a logical line, independent of wrapping or the viewport.
class DocumentStats {
    using S = QsciScintilla;
    struct Row { long columns, characters; };
    const S &editor;
    std::vector<Row> rows;
    std::map<long, int> widths;
    long total = 0;
    bool valid = false;

    int lineAt(long pos) const { return editor.SendScintilla(S::SCI_LINEFROMPOSITION, pos); }
    long start(int line) const { return editor.SendScintilla(S::SCI_POSITIONFROMLINE, line); }
    long end(int line) const { return editor.SendScintilla(S::SCI_GETLINEENDPOSITION, line); }
    long col(long pos) const { return editor.SendScintilla(S::SCI_GETCOLUMN, pos); }
    long chars(long a, long b) const { return editor.SendScintilla(S::SCI_COUNTCHARACTERS, a, b); }

    void measure(int line) {
        const long eol = end(line);
        const long next = line + 1 < editor.lines() ? start(line + 1) : eol;
        Row &row = rows[line];
        row = {col(eol), chars(start(line), eol) + next - eol};
        ++widths[row.columns];
        total += row.characters;
    }
    void ensure() {
        if (valid) return;
        rows.resize(editor.lines());
        widths.clear();
        total = 0;
        for (int line = 0; line < editor.lines(); ++line) measure(line);
        valid = true;
    }
public:
    explicit DocumentStats(const S &editor) : editor(editor) {}
    void invalidate() { valid = false; }
    void changed(long pos, int delta) {
        if (!valid) return;
        const int oldSize = static_cast<int>(rows.size());
        const int size = editor.lines();
        if (size - oldSize != delta) { invalidate(); return; }
        // Include neighbours: edits at CR/LF boundaries can split or join a CRLF.
        const int line = lineAt(pos);
        const int first = std::max(0, line - 1);
        const int oldEnd = std::min(oldSize, line + 2 + std::max(0, -delta));
        for (int i = first; i < oldEnd; ++i) {
            auto width = widths.find(rows[i].columns);
            if (--width->second == 0) widths.erase(width);
            total -= rows[i].characters;
        }
        if (delta > 0) rows.insert(rows.begin() + first, delta, Row{});
        if (delta < 0) rows.erase(rows.begin() + first, rows.begin() + first - delta);
        for (int i = first; i < oldEnd + delta; ++i) measure(i);
    }

    TextCounts document() {
        ensure();
        return {editor.lines(), widths.rbegin()->first, total};
    }

    TextCounts range(long a, long b) {
        if (a >= b) return {};
        ensure();
        const int first = lineAt(a), last = lineAt(b - 1);
        if (a == 0 && b == editor.length()) return {last + 1, widths.rbegin()->first, total};
        TextCounts result{last - first + 1, 0, 0};
        for (int i = first; i <= last; ++i) {
            if (i > first && i < last) {
                result.columns = std::max(result.columns, rows[i].columns);
                result.characters += rows[i].characters;
                continue;
            }
            const long eol = end(i);
            const long from = std::max(a, start(i));
            const long to = i < last ? start(i + 1) : b;
            const long x = std::min(from, eol), y = std::min(to, eol);
            result.columns = std::max(result.columns, col(y) - col(x));
            result.characters += chars(x, y) + (to - from) - (y - x);
        }
        return result;
    }
    TextCounts selection() {
        // Scintilla represents a rectangular selection as one interval per row.
        const int count = editor.SendScintilla(S::SCI_GETSELECTIONS);
        TextCounts result;
        for (int i = 0; i < count; ++i) {
            const auto part = range(editor.SendScintilla(S::SCI_GETSELECTIONNSTART, i),
                                    editor.SendScintilla(S::SCI_GETSELECTIONNEND, i));
            result.lines += part.lines;
            result.columns = std::max(result.columns, part.columns);
            result.characters += part.characters;
        }
        return result;
    }
};
