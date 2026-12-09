// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Qsci/qsciscintilla.h>
#include "unicode.h"
#include <QCollator>
#include <QTextBoundaryFinder>
#include <algorithm>

namespace line_edits {
using S = QsciScintilla;
inline void replace(S &s, long a, long b, const QByteArray &value) {
    s.SendScintilla(S::SCI_SETTARGETSTART, a);
    s.SendScintilla(S::SCI_SETTARGETEND, b);
    s.SendScintilla(S::SCI_REPLACETARGET, value.size(), value.constData());
}

inline void sortLines(S &s) {
    QCollator locale;
    ed_sort_lines(engine(s),localeOps(locale));
}
inline void sortCharacters(S &s) {
    QCollator locale;
    ed_sort_chars(engine(s),localeOps(locale));
}
inline int trim(S &s,bool keepTyping) { return ed_trim(engine(s),keepTyping); }
inline bool pair(S &s,QChar ch) { return ed_pair(engine(s),ch.unicode()); }
}
