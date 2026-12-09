// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QColor>

// Semantic colours shared by Qt widgets and Scintilla's independent paint engine.
struct Theme {
    const char *window, *panel, *paper, *ink, *muted, *border, *button, *margin, *line;
    const char *accent, *tint, *selection, *gold, *error, *success, *spaces, *guide;
    static Theme forDark(bool dark) {
        if (dark) return {"#232323","#303030","#121212","#f2f2f2","#b5b5b5","#505050","#393939",
                          "#1a1a1a","#292929","#8ed6ff","#365b80","#205993","#ffda24","#ff8181",
                          "#83e6a0","#505050","#454545"};
        return {"#f3f4f6","#eaedf1","#ffffff","#20242a","#515b68","#aeb8c3","#e2e7ed",
                "#f0f2f5","#edf3f9","#125589","#d2e6f8","#246799","#805800","#aa2735",
                "#166035","#a2abb6","#c5cdd6"};
    }
};
