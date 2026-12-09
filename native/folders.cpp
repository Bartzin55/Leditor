// SPDX-License-Identifier: GPL-3.0-or-later
#include "folders.h"
#include <QClipboard>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QTabBar>
#include <QUuid>

using C = FileCommand;
namespace {
const char cutMarker[] = "application/x-leditor-cut";
QString parentFor(const QString &path) {
    return QFileInfo(path).isDir() ? path : QFileInfo(path).absolutePath();
}
QString title(C command, bool folder = false) {
    switch (command) {
        case C::NewFile: return Leditor::tr("New file…");
        case C::NewFolder: return Leditor::tr("New folder…");
        case C::Rename: return Leditor::tr("Rename…");
        case C::Cut: return Leditor::tr("Cut");
        case C::Copy: return Leditor::tr("Copy");
        case C::Paste: return Leditor::tr("Paste");
        case C::Duplicate: return Leditor::tr("Duplicate");
        case C::Delete: return Leditor::tr("Delete");
        case C::Absolute: return folder ? Leditor::tr("Copy path") : Leditor::tr("Copy absolute path");
        case C::Relative: return Leditor::tr("Copy relative path");
    }
    return {};
}
}

Folders::Folders() {
    setDocumentMode(true); setTabsClosable(true); tabBar()->setAutoHide(true);
    setStyleSheet("QTreeView {background:#303030;color:#ededed;border:0;} QTreeView::item:selected {background:#686868;color:white;}");
    connect(this, &QTabWidget::tabCloseRequested, this, [this](int i){ closeRoot(i); });
    connect(this, &QTabWidget::currentChanged, this, [this]{ if (changed) changed(); });
}
void Folders::closeRoot(int i) {
    if (i < 0 || i >= count()) return;
    auto *page = widget(i); removeTab(i); page->deleteLater();
    if (changed) changed();
}
void Folders::open(QString path, const QStringList &expandedDirs) {
    path = QFileInfo(path).absoluteFilePath();
    if (!QFileInfo(path).isDir()) return;
    for (int i = 0; i < count(); ++i) if (QFileInfo(tabToolTip(i)) == QFileInfo(path)) {
        setCurrentIndex(i); return;
    }
    auto *page = new ExplorerTree(path);
    page->command = [this,page](C op, QString p){ run(op, p, page->root); };
    page->moveItem = [this](QString from, QString dir) {
        transfer(from, QDir(dir).filePath(QFileInfo(from).fileName()), true);
    };
    page->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(page, &QWidget::customContextMenuRequested, this, [this,page](QPoint pos){ context(page,pos); });
    connect(page,&QTreeView::doubleClicked,this,[this,page](const QModelIndex &i) {
        const auto info = page->files->fileInfo(page->filter->mapToSource(i));
        if (!info.isDir() && openFile) openFile(info.absoluteFilePath());
    });
    page->setProperty("expandedDirs", expandedDirs);
    auto remember = [this,page](const QModelIndex &i, bool expand) {
        const auto path = page->files->filePath(page->filter->mapToSource(i));
        auto entries = page->property("expandedDirs").toStringList();
        if (expand && !entries.contains(path)) entries.append(path);
        if (!expand) entries.removeAll(path);
        page->setProperty("expandedDirs",entries);
        if (changed) changed();
    };
    connect(page,&QTreeView::expanded,page,[remember](const QModelIndex &i){remember(i,true);});
    connect(page,&QTreeView::collapsed,page,[remember](const QModelIndex &i){remember(i,false);});
    for (const auto &dir : expandedDirs)
        page->setExpanded(page->filter->mapFromSource(page->files->index(dir)),true);
    const int i = addTab(page,QDir(path).dirName().isEmpty() ? path : QDir(path).dirName());
    setTabToolTip(i,path); setCurrentIndex(i);
    if (changed) changed();
}
void Folders::context(ExplorerTree *page, QPoint pos) {
    const auto i = page->indexAt(pos);
    if (i.isValid()) page->setCurrentIndex(i);
    const auto path = i.isValid() ? page->selected() : page->root;
    const bool folder = QFileInfo(path).isDir();
    QMenu menu(this);
    auto add = [&](C cmd) {
        auto *act = menu.addAction(title(cmd,folder));
        if (cmd == C::Paste) act->setEnabled(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls());
        connect(act,&QAction::triggered,this,[this,cmd,path,root=page->root]{ run(cmd,path,root); });
    };
    if (folder) { add(C::NewFile); add(C::NewFolder); menu.addSeparator(); }
    for (C cmd : {C::Rename,C::Cut,C::Copy,C::Paste}) add(cmd);
    if (!folder) add(C::Duplicate);
    add(C::Delete); menu.addSeparator(); add(C::Absolute); if (!folder) add(C::Relative);
    menu.exec(page->viewport()->mapToGlobal(pos));
}
void Folders::error(const QString &message) { QMessageBox::warning(this,Leditor::tr("File Explorer"),message); }

void Folders::createSelected(bool directory) {
    if (currentIndex() >= 0) createIn(parentFor(tree(currentIndex())->selected()),directory);
}
void Folders::createIn(const QString &parent, bool directory, bool openRoot) {
    bool ok;
    const auto name = QInputDialog::getText(this,title(directory ? C::NewFolder : C::NewFile),
                                            Leditor::tr("New name"),QLineEdit::Normal,{},&ok);
    if (!ok) return;
    if (!fileops::validName(name)) { error(Leditor::tr("Invalid source or file name.")); return; }
    const auto path = QDir(parent).filePath(name);
    if (directory) {
        if (!QDir(parent).mkdir(name)) { error(Leditor::tr("Could not create the folder. Check its name and permissions.")); return; }
        if (openRoot) open(path);
    } else {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { error(file.errorString()); return; }
        file.close(); if (openFile) openFile(path);
    }
}
void Folders::transfer(const QString &from, const QString &to, bool move) {
    const auto problem = fileops::transfer(from,to,move);
    if (!problem.isEmpty()) { error(problem); return; }
    if (move && pathsChanged) pathsChanged(from,to);
}
void Folders::run(C cmd, const QString &path, QString root) {
    auto *board = QApplication::clipboard();
    const QFileInfo info(path);
    if (cmd == C::Absolute || cmd == C::Relative) {
        auto value = QDir::toNativeSeparators(path);
        if (cmd == C::Relative) value = QDir(root).dirName() + "//" + QDir(root).relativeFilePath(path);
        board->setText(value); return;
    }
    if (cmd == C::NewFile || cmd == C::NewFolder) { createIn(parentFor(path), cmd == C::NewFolder); return; }
    if (!fileops::occupied(path)) { error(Leditor::tr("This item no longer exists.")); return; }
    if (cmd == C::Cut || cmd == C::Copy) {
        auto *data = new QMimeData; data->setUrls({QUrl::fromLocalFile(path)});
        cutToken.clear();
        if (cmd == C::Cut) { cutToken = QUuid::createUuid().toByteArray(); data->setData(cutMarker,cutToken); }
        board->setMimeData(data); return;
    }
    if (cmd == C::Paste) {
        const auto *data = board->mimeData();
        if (!data || data->urls().size() != 1 || !data->urls().first().isLocalFile()) return;
        const QString from = data->urls().first().toLocalFile();
        const QString to = QDir(parentFor(path)).filePath(QFileInfo(from).fileName());
        const bool move = !cutToken.isEmpty() && data->data(cutMarker) == cutToken;
        const auto problem = fileops::transfer(from,to,move);
        if (!problem.isEmpty()) error(problem);
        else if (move) { cutToken.clear(); board->clear(); pathsChanged(from,to); }
    } else if (cmd == C::Duplicate) {
        transfer(path,fileops::duplicatePath(path),false);
    } else if (cmd == C::Rename) {
        bool ok;
        auto name = QInputDialog::getText(this,title(cmd),Leditor::tr("New name"),QLineEdit::Normal,info.fileName(),&ok);
        if (!ok || name == info.fileName()) return;
        if (!fileops::validName(name)) { error(Leditor::tr("Invalid source or file name.")); return; }
        transfer(path,info.dir().filePath(name),true);
    } else if (cmd == C::Delete) {
        if (QDir(path).isRoot()) { error(Leditor::tr("Invalid source or file name.")); return; }
        QString prompt = Leditor::tr("Move this item to the trash?\n%1").arg(QDir::toNativeSeparators(path));
        if (pending && pending(path)) prompt += "\n\n" + Leditor::tr("Open tabs have unsaved edits. Their contents will be kept as drafts.");
        if (QMessageBox::question(this,title(cmd),prompt,QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel) != QMessageBox::Yes) return;
        QFile file(path);
        if (!file.moveToTrash()) { error(file.errorString()); return; }
        pathsChanged(path,{});
    }
}
void Folders::reconcileRoots(const QString &from,const QString &to) {
    for (int i=count()-1; i>=0; --i) {
        const auto root = tabToolTip(i);
        if (!fileops::inside(root,from)) {
            if (!fileops::inside(from,root)) continue;
            auto dirs = expanded(i);
            QStringList keep;
            for (const auto &dir : dirs) {
                const auto next = fileops::rebased(dir,from,to);
                if (next.isEmpty() || !fileops::inside(next,root)) continue;
                keep.append(next);
                if (next != dir) {
                    auto *page = tree(i);
                    page->expand(page->filter->mapFromSource(page->files->index(next)));
                }
            }
            tree(i)->setProperty("expandedDirs",keep);
            continue;
        }
        auto dirs = expanded(i);
        for (auto &dir : dirs) dir=fileops::rebased(dir,from,to);
        closeRoot(i);
        if (!to.isEmpty()) open(fileops::rebased(root,from,to),dirs);
    }
}
