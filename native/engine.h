// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bridge.h"
#include <climits>
#include <Qsci/qsciscintilla.h>
#include <QByteArray>

struct Sci {
    const void *widget;
    void (*read)(const void *,intptr_t,intptr_t,char *,bool);
    intptr_t (*send)(const void *,unsigned,intptr_t,intptr_t);
};
inline Sci engine(const QsciScintilla &area) {
    return {&area, [](const void *p,intptr_t start,intptr_t end,char *out,bool styled) {
        static_cast<const QsciScintilla *>(p)->SendScintilla(
            styled ? QsciScintilla::SCI_GETSTYLEDTEXT : QsciScintilla::SCI_GETTEXTRANGE,
            static_cast<long>(start),static_cast<long>(end),out);
    }, [](const void *p,unsigned msg,intptr_t w,intptr_t l)->intptr_t {
        return static_cast<const QsciScintilla *>(p)->SendScintilla(msg,
            static_cast<unsigned long>(w),reinterpret_cast<void *>(l));
    }};
}
inline Bytes slice(QByteArrayView data) {
    return {reinterpret_cast<const uint8_t *>(data.data()),size_t(data.size())};
}
struct TextCounts { int lines; int64_t columns,characters; };
struct StatsCache;
struct SearchModel;
struct SearchBounds {int left,right,bottom;};
struct SearchResults {int current,total,replaced,status;};
extern "C" {
void ed_outdent(Sci);
void ed_tab(Sci);
bool ed_remove_tab(Sci);
void ed_above(Sci);
int ed_trim(Sci,bool);
bool ed_pair(Sci,unsigned);
StatsCache *ed_stats_new();
void ed_stats_free(StatsCache *);
void ed_stats_invalidate(StatsCache *);
void ed_stats_changed(StatsCache *,Sci,int,int);
TextCounts ed_stats(StatsCache *,Sci,bool);
SearchModel *ed_search_new();
void ed_search_free(SearchModel *);
void ed_search_clear(SearchModel *,Sci);
void ed_search_scan(SearchModel *,Sci,Bytes,bool,SearchBounds,bool);
SearchResults ed_search_results(const SearchModel *);
bool ed_search_moved(SearchModel *,Sci);
void ed_search_next(SearchModel *,Sci,int);
void ed_search_replace(SearchModel *,Sci,Bytes,bool,SearchBounds,Bytes,bool);
int ed_line(Bytes,int);
void ed_jump(Sci,int);
void ed_map_draw(Sci,uint8_t *,int,int);
int ed_map_y(int,int,int);
void ed_map_click(Sci,int,int,int,int);
}

// Snapshot values borrowed only for the synchronous Rust controller call.
struct StoredTab {
    Bytes path,alias,draft,base;
    int eol,zoom;
    int64_t anchor,caret;
    bool hasDraft,bom,unsupported;
};
struct OpenTab {
    Sci sci;
    Bytes content,hash;
    bool unsupported;
};
struct AutoSave {
    bool enabled,recovery,named,unsupported,dirty,trim,deferred,typing;
};
extern "C" {
bool ed_restore_tab(Window *,StoredTab);
void ed_autosave(Window *,void *,Sci,AutoSave);
bool ed_keep_draft(Sci,bool named,bool unsupported);
void ed_load(Sci,Bytes,int);
}
struct MarginRange { int first=-1,last=-1,active=-1; };
struct WidthCache { int widestLine=0,widest=0,first=INT_MAX,last=0; bool full=true; };
struct WheelStep { int percent; double remainder; bool snap; };
extern "C" {
MarginRange ed_numbers(Sci,MarginRange,intptr_t,intptr_t);
WidthCache ed_measure(Sci,WidthCache);
void ed_width_hint(Sci,WidthCache);
WheelStep ed_wheel(int,double,int,int);
}
extern "C" Bytes ed_format(Bytes);
struct SyntaxMode { Bytes name; int lexer; Bytes words; };
extern "C" SyntaxMode ed_mode(size_t);
extern "C" size_t ed_detect(Bytes filename);
extern "C" void ed_ruler(Sci,int column,int first,int last);
extern "C" void ed_newline(Sci);
