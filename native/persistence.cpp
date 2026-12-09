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
    if (area->unsupported) return;
    if (!automatic->isChecked() || (area->path.isEmpty() && !session.owned())) return;
    if (trim->isChecked() && (area->isModified() || area->deferredTrim >= 0)) {
        area->deferredTrim = line_edits::trim(*area, !final && area == text && area->hasFocus());
        area->autoTimer.stop();
    }
    if (!area->isModified() || area->path.isEmpty()) return;
    if (area == text) showSaving(true);
    area->autoError = writeDocument(*area, area->path, true);
    if (area == text) showSaving(false);
    scheduleCheckpoint();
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
        if (!area->unsupported && (area->path.isEmpty() || area->isModified())) {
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
        const auto path = tab.value(QStringLiteral("path")).toString();
        if (path.isEmpty() && tab.value(QStringLiteral("unsupported")).toBool()) {
            invoke(Action::New);
            text->unsupportedPage(Leditor::tr("Unsupported File format"));
            tabs->setTabTextColor(tabs->currentIndex(),QColor("#ff6868"));
            nameDocument({},tab.value(QStringLiteral("alias")).toString());
        } else if (tab.contains(QStringLiteral("draft"))) {
            bool reopened = !path.isEmpty() && openPath(path);
            if (reopened && text->unsupported) { removeDocument(); reopened = false; }
            if (!reopened) invoke(Action::New);
            const auto draft = tab.value(QStringLiteral("draft")).toByteArray();
            const bool bom = tab.value(QStringLiteral("bom")).toBool();
            const bool changedBytes = editorBytes(*text) != QByteArrayView(draft);
            if (!reopened || changedBytes) text->bom = bom;
            text->SendScintilla(QsciScintilla::SCI_SETEOLMODE, int(tab.value(QStringLiteral("eol")).toInteger()));
            if (reopened && changedBytes) {
                // Only the original on-disk revision is safe to overwrite in the background.
                const auto base = tab.value(QStringLiteral("base")).toByteArray();
                if (base != text->diskHash) text->autoError = Leditor::tr("File changed or is unavailable on disk. Use Save As to keep your edits.");
                text->diskHash = base;
            }
            if (changedBytes) {
                line_edits::replace(*text, 0, text->length(), draft);
            }
            if (!reopened) {
                auto alias = tab.value(QStringLiteral("alias")).toString();
                if (alias.isEmpty() && !path.isEmpty()) alias = QFileInfo(path).fileName();
                nameDocument({}, alias);
            }
            else if (text->isModified() && text->autoError.isEmpty()) text->autoTimer.start();
        } else if (path.isEmpty() || !openPath(path)) {
            missingTabs.append(files.at(i));
            continue;
        }
        text->setPercent(int(tab.value(QStringLiteral("zoom")).toInteger(100)));
        const long len = text->length();
        text->SendScintilla(QsciScintilla::SCI_SETSEL,
                            std::clamp<long>(tab.value(QStringLiteral("anchor")).toInteger(), 0, len),
                            std::clamp<long>(tab.value(QStringLiteral("caret")).toInteger(), 0, len));
        if (i == active) selected = tabs->currentIndex();
    }
    if (tabs->count()) tabs->setCurrentIndex(selected);
    if (!missingTabs.isEmpty() || !missingFolders.isEmpty())
        notice(Leditor::tr("Some session paths are unavailable. Leditor will try them again on the next launch."));
}
