// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.h"
class DocumentStats {
    Sci editor;
    StatsCache *cache = ed_stats_new();
public:
    explicit DocumentStats(const QsciScintilla &s) : editor(engine(s)) {}
    DocumentStats(const DocumentStats &) = delete;
    ~DocumentStats() { ed_stats_free(cache); }
    void invalidate() { ed_stats_invalidate(cache); }
    void changed(int pos,int delta) { ed_stats_changed(cache,editor,pos,delta); }
    TextCounts document() { return ed_stats(cache,editor,false); }
    TextCounts selection() { return ed_stats(cache,editor,true); }
};
