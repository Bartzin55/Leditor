// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include "file_save.h"
#include <QMessageBox>

void Window::notice(const QString &message) {
    auto *dialog = new QMessageBox(QMessageBox::Warning, QStringLiteral("Leditor"), message, QMessageBox::Ok, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

void Window::sessionOptions(QMenu *other) {
    automatic = setting(other, Leditor::tr("Autosave"), "other/autosave", true);
    restore = other->addAction(Leditor::tr("Restore session"));
    restore->setCheckable(true);
    restore->setEnabled(automatic->isChecked());
    restore->setChecked(automatic->isChecked() && prefs.value("other/restore", true).toBool() &&
                        (starting || session.owned()));
    connect(restore, &QAction::toggled, this, [this](bool enabled) {
        if (enabled && !session.acquire()) {
            QSignalBlocker block(restore);
            restore->setChecked(false);
            notice(Leditor::tr("Session storage is busy or unavailable. This window will use normal save prompts."));
            return;
        }
        prefs.setValue("other/restore", enabled);
        if (enabled) scheduleCheckpoint();
        else { checkpointTimer.stop(); session.disable(); missingTabs = {}; missingFolders.clear(); }
    });
    connect(automatic, &QAction::toggled, this, [this](bool enabled) {
        if (!enabled) { restore->setChecked(false); prefs.setValue("other/restore", false); }
        restore->setEnabled(enabled);
        for (int i = 0; i < stack->count(); ++i) {
            auto *area = static_cast<TextArea *>(stack->widget(i));
            if (enabled && area->isModified()) area->autoTimer.start();
            else area->autoTimer.stop();
        }
    });
    other->addSeparator();
}

void Window::autoSave(TextArea *area, bool final) {
    area->autoTimer.stop();
    ed_autosave(this,area,engine(*area),{automatic->isChecked(),session.owned(),
        !area->path.isEmpty(),bool(area->unsupported),area->isModified(),trim->isChecked(),
        area->deferredTrim>=0,!final && area==text && area->hasFocus()});
}
extern "C" void ui_auto_trimmed(void *widget,int line) {
    auto *area=static_cast<TextArea *>(widget);
    area->deferredTrim=line;
    area->autoTimer.stop();
}
extern "C" void ui_auto_write(Window *w,void *widget) {
    auto *area=static_cast<TextArea *>(widget);
    if (area == w->text) w->showSaving(true);
    area->autoError = writeDocument(*area, area->path, true);
    if (area == w->text) w->showSaving(false);
    w->scheduleCheckpoint();
}

void Window::scheduleCheckpoint() {
    if (!starting && session.owned() && restore->isChecked()) checkpointTimer.start();
}

bool Window::checkpoint() {
    if (!session.owned() || !restore->isChecked()) return false;
    QCborArray files, dirs;
    for (int i = 0; i < tabs->count(); ++i) {
        auto *area = static_cast<TextArea *>(tabs->tabData(i).value<QWidget *>());
        QCborMap tab;
        tab[QStringLiteral("path")] = area->path;
        tab[QStringLiteral("alias")] = area->defaultTitle ? QString() : area->displayName;
        tab[QStringLiteral("eol")] = qint64(area->SendScintilla(QsciScintilla::SCI_GETEOLMODE));
        tab[QStringLiteral("bom")] = area->bom;
        tab[QStringLiteral("anchor")] = qint64(area->SendScintilla(QsciScintilla::SCI_GETANCHOR));
        tab[QStringLiteral("caret")] = qint64(area->SendScintilla(QsciScintilla::SCI_GETCURRENTPOS));
        tab[QStringLiteral("zoom")] = area->zoomPercent;
        if (area->unsupported && area->path.isEmpty()) tab[QStringLiteral("unsupported")] = true;
        if (ed_keep_draft(engine(*area),!area->path.isEmpty(),bool(area->unsupported))) {
            tab[QStringLiteral("draft")] = editorBytes(*area).toByteArray();
            tab[QStringLiteral("base")] = area->diskHash;
        }
        files.append(tab);
    }
    for (const auto &entry : missingTabs) files.append(entry);
    QCborMap expanded;
    for (int i = 0; i < folders->count(); ++i) {
        const auto root = folders->tabToolTip(i);
        dirs.append(root);
        expanded[root] = QCborArray::fromStringList(folders->expanded(i));
    }
    for (const auto &dir : missingFolders) dirs.append(dir);
    QCborMap state;
    state[QStringLiteral("version")] = 1;
    state[QStringLiteral("tabs")] = files;
    state[QStringLiteral("folders")] = dirs;
    state[QStringLiteral("expanded")] = expanded;
    state[QStringLiteral("active")] = tabs->currentIndex();
    state[QStringLiteral("folder")] = folders->currentIndex();
    if (session.write(state)) { reportedSessionError.clear(); return true; }
    if (reportedSessionError != session.error) {
        reportedSessionError = session.error;
        notice(Leditor::tr("Could not save the session. Keep this window open or save files manually.\n%1").arg(session.error));
    }
    return false;
}

void Window::restoreLastSession() {
    if (!restore->isChecked()) return;
    QCborMap state;
    if (!session.acquire() || !session.read(state)) {
        session.release();
        QSignalBlocker block(restore);
        restore->setChecked(false);
        notice(Leditor::tr("Session storage is busy or unavailable. This window will use normal save prompts."));
        return;
    }
    for (const auto &entry : state.value(QStringLiteral("folders")).toArray()) {
        const auto path = entry.toString();
        if (QFileInfo(path).isDir()) folders->open(path,
                state.value(QStringLiteral("expanded")).toMap().value(path).toVariant().toStringList());
        else missingFolders.append(path);
    }
    folders->setCurrentIndex(int(state.value(QStringLiteral("folder")).toInteger()));
    const auto files = state.value(QStringLiteral("tabs")).toArray();
    const auto active = state.value(QStringLiteral("active")).toInteger();
    int selected = 0;
    for (qsizetype i = 0; i < files.size(); ++i) {
        const auto tab = files.at(i).toMap();
        const auto path=tab.value(QStringLiteral("path")).toString().toUtf8();
        const auto alias=tab.value(QStringLiteral("alias")).toString().toUtf8();
        const auto draft=tab.value(QStringLiteral("draft")).toByteArray();
        const auto base=tab.value(QStringLiteral("base")).toByteArray();
        const StoredTab record{slice(path),slice(alias),slice(draft),slice(base),
            int(tab.value(QStringLiteral("eol")).toInteger()),int(tab.value(QStringLiteral("zoom")).toInteger(100)),
            tab.value(QStringLiteral("anchor")).toInteger(),tab.value(QStringLiteral("caret")).toInteger(),
            tab.contains(QStringLiteral("draft")),tab.value(QStringLiteral("bom")).toBool(),
            tab.value(QStringLiteral("unsupported")).toBool()};
        if (!ed_restore_tab(this,record)) { missingTabs.append(files.at(i)); continue; }
        if (i == active) selected = tabs->currentIndex();
    }
    if (tabs->count()) tabs->setCurrentIndex(selected);
    if (!missingTabs.isEmpty() || !missingFolders.isEmpty())
        notice(Leditor::tr("Some session paths are unavailable. Leditor will try them again on the next launch."));
}

extern "C" bool ui_restore_open(Window *w,Bytes path) { return w->openPath(decodeUtf8(path)); }
extern "C" void ui_restore_new(Window *w,bool unsupported) {
    if (unsupported) ui_unsupported(w,{});
    else w->invoke(Action::New);
}
extern "C" OpenTab ui_restore_snapshot(Window *w) {
    auto *a=w->text;
    return {engine(*a),slice(editorBytes(*a)),slice(a->diskHash),bool(a->unsupported)};
}
extern "C" void ui_restore_bom(Window *w,bool value) { w->text->bom=value; }
extern "C" void ui_restore_base(Window *w,Bytes base,bool conflict) {
    w->text->diskHash=QByteArray(reinterpret_cast<const char *>(base.data),qsizetype(base.len));
    if (conflict) w->text->autoError=Leditor::tr("File changed or is unavailable on disk. Use Save As to keep your edits.");
}
extern "C" void ui_restore_name(Window *w,Bytes alias) { w->nameDocument({},decodeUtf8(alias)); }
extern "C" void ui_restore_zoom(Window *w,int value) { w->text->setPercent(value); }
extern "C" void ui_restore_schedule(Window *w) { w->text->autoTimer.start(); }
