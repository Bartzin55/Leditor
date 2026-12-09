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
    ed_explorer(this,directory ? C::NewFolder : C::NewFile,fileops::utf8(parent.toUtf8()),{},openRoot);
}
void Folders::transfer(const QString &from, const QString &to, bool move) {
    const auto problem = fileops::transfer(from,to,move);
    if (!problem.isEmpty()) { error(problem); return; }
    if (move && pathsChanged) pathsChanged(from,to);
}
void Folders::run(C cmd, const QString &path, QString root) {
    ed_explorer(this,cmd,fileops::utf8(path.toUtf8()),fileops::utf8(root.toUtf8()),false);
}
extern "C" Bytes folder_prompt(Folders *f,C cmd,Bytes initial) {
    bool ok;
    const auto name=QInputDialog::getText(f,title(cmd),Leditor::tr("New name"),QLineEdit::Normal,
        QString::fromUtf8(reinterpret_cast<const char *>(initial.data),qsizetype(initial.len)),&ok);
    if (!ok) return {};
    f->reply=name.toUtf8();
    return fileops::utf8(f->reply);
}
static QString textOf(Bytes bytes) {
    return QString::fromUtf8(reinterpret_cast<const char *>(bytes.data),qsizetype(bytes.len));
}
extern "C" void folder_error(Folders *f,Bytes message) {
    const auto key=textOf(message).toUtf8();
    f->error(Leditor::tr(key.constData()));
}
extern "C" void folder_open(Folders *f,Bytes path,bool directory) {
    if (directory) f->open(textOf(path)); else if (f->openFile) f->openFile(textOf(path));
}
extern "C" void folder_changed(Folders *f,Bytes from,Bytes to) {
    if (f->pathsChanged) f->pathsChanged(textOf(from),textOf(to));
}
extern "C" void folder_clip_text(Bytes text) { QApplication::clipboard()->setText(textOf(text)); }
extern "C" void folder_clip_file(Folders *f,Bytes path,bool cut) {
    auto *data=new QMimeData;
    data->setUrls({QUrl::fromLocalFile(textOf(path))});
    f->cutToken.clear();
    if (cut) { f->cutToken=QUuid::createUuid().toByteArray(); data->setData(cutMarker,f->cutToken); }
    QApplication::clipboard()->setMimeData(data);
}
extern "C" Bytes folder_clip_read(Folders *f,bool *move) {
    const auto *data=QApplication::clipboard()->mimeData();
    if (!data || data->urls().size()!=1 || !data->urls().first().isLocalFile()) return {};
    *move=!f->cutToken.isEmpty() && data->data(cutMarker)==f->cutToken;
    f->reply=data->urls().first().toLocalFile().toUtf8();
    return fileops::utf8(f->reply);
}
extern "C" void folder_clip_clear(Folders *f) { f->cutToken.clear(); QApplication::clipboard()->clear(); }
extern "C" bool folder_trash(Folders *f,Bytes item) {
    const auto path=textOf(item);
    QString prompt=Leditor::tr("Move this item to the trash?\n%1").arg(QDir::toNativeSeparators(path));
    if (f->pending && f->pending(path)) prompt+="\n\n"+Leditor::tr("Open tabs have unsaved edits. Their contents will be kept as drafts.");
    if (QMessageBox::question(f,title(C::Delete),prompt,QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return false;
    QFile file(path);
    if (file.moveToTrash()) return true;
    f->error(file.errorString());
    return false;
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
