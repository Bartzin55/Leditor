// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

struct Window;
struct Bytes { const std::uint8_t *data; std::size_t len; };
enum class Action : int { New, Open, Close, Save, SaveAs, Quit, Duplicate, Rename, CloseAll };
enum class Choice : int { Cancel, Save, Discard };
enum class OpenError : int { Io, InvalidUtf8, TooLarge, NotRegular };
using Dispatch = bool (*)(void *, Window *, Action);

extern "C" {
int ui_run(void *state, Dispatch dispatch, Bytes english, Bytes portuguese, Bytes spanish, Bytes version);
int ui_count(Window *w);
Bytes ui_path(Window *w);
void ui_binary(Window *w, Bytes path, bool pdf);
bool ui_needs_prompt(Window *w);
Choice ui_confirm(Window *w);
Bytes ui_choose(Window *w, bool save, Bytes current);
bool ui_write(Window *w, Bytes path);
void ui_saved(Window *w, Bytes path);
void ui_show_document(Window *w, Bytes path, Bytes text, int eol, bool bom);
void ui_duplicate(Window *w);
Bytes ui_rename_prompt(Window *w);
void ui_file_warning(Window *w,int code,Bytes detail);
void ui_rebind(Window *w,Bytes old,Bytes name);
bool ui_disk_matches(Window *w);
bool ui_confirm_overwrite(Window *w);
bool ui_confirm_close_all(Window *w);
void ui_close(Window *w);
int ui_active(Window *w);
void ui_select(Window *w, int index);
int ui_find(Window *w, Bytes path);
void ui_open_error(Window *w, OpenError kind, Bytes detail);
}
