// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "unicode.h"
enum class LetterCase { First, EachWord, Upper, Lower };
inline void convertCase(QsciScintilla &s,LetterCase mode) {
    QCollator locale;
    ed_case(engine(s),localeOps(locale),int(mode));
}
inline void insertAbove(QsciScintilla &s) { ed_above(engine(s)); }
