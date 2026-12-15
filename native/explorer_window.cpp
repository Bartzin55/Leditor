// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include <QSet>

void Window::explorerLabels() {
    explorerTitle->setText(Leditor::tr("Explorer"));
    for (auto pair : {qMakePair(reveal,Leditor::tr("Toggle File Explorer")),
                      qMakePair(collapse,Leditor::tr("Toggle File Explorer")),
                      qMakePair(newFileButton,Leditor::tr("New file…")),
                      qMakePair(newFolderButton,Leditor::tr("New folder…"))}) {
        pair.first->setAccessibleName(pair.second); pair.first->setToolTip(pair.second);
    }
}
void Window::setExplorer(bool visible) {
    panel->setVisible(visible); reveal->setVisible(!visible);
    prefs.setValue("view/explorer",visible);
}
void Window::trackPaths() {
    QSet<QString> parents;
    for (int i=0;i<stack->count();++i) {
        const auto path=static_cast<TextArea *>(stack->widget(i))->path;
        if (!path.isEmpty()) {
            const QFileInfo file(path);
            parents.insert(file.absolutePath());
            const auto real = file.canonicalFilePath();
            if (!real.isEmpty()) parents.insert(QFileInfo(real).absolutePath());
        }
    }
    for (int i=0; i<folders->count(); ++i) parents.insert(QFileInfo(folders->tabToolTip(i)).absolutePath());
    for (const auto &p : watcher.directories()) if (!parents.remove(p)) watcher.removePath(p);
    if (!parents.isEmpty()) watcher.addPaths(parents.values());
}
void Window::checkPaths() {
    if (busy) { pathTimer.start(100); return; }
    QStringList lost;
    for (int i=0;i<stack->count();++i) {
        const auto path=static_cast<TextArea *>(stack->widget(i))->path;
        if (!path.isEmpty() && !QFileInfo::exists(path)) lost.append(path);
    }
    for (const auto &path : lost) reconcile(path,{});
    for (int i=folders->count()-1;i>=0;--i)
        if (!QFileInfo(folders->tabToolTip(i)).isDir()) folders->closeRoot(i);
}
void Window::reconcile(const QString &oldPath,const QString &replacement) {
    // Copy before mutating an editor whose path may have been passed by reference.
    const QString from=oldPath, to=replacement;
    for (int i=0;i<stack->count();++i) {
        auto *area=static_cast<TextArea *>(stack->widget(i));
        if (!fileops::inside(area->path,from)) continue;
        area->path=fileops::rebased(area->path,from,to);
        if (area->path.isEmpty()) {
            area->autoTimer.stop(); area->diskHash.clear(); area->autoError.clear(); area->defaultTitle=false;
        } else area->displayName=QFileInfo(area->path).fileName();
        if (!area->path.isEmpty()) detectSyntax(area);
        const int tab=tabs->indexOfPage(area);
        tabs->setTabText(tab,QString(area->displayName).replace("&","&&"));
        tabs->setTabIcon(tab, ExplorerIcons::shared().document(area->displayName));
        tabs->setTabToolTip(tab,QDir::toNativeSeparators(area->path));
    }
    folders->reconcileRoots(from,to);
    trackPaths(); activate(); scheduleCheckpoint();
}
