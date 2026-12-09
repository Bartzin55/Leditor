// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "file_ops.h"
#include "explorer_icons.h"
#include <QSortFilterProxyModel>
#include <QDrag>
#include <QDragMoveEvent>
#include <QFileSystemModel>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QTimer>
#include <QTreeView>
#include <QUrl>
#include <functional>

enum class FileCommand { NewFile, NewFolder, Rename, Cut, Copy, Paste, Duplicate, Delete, Absolute, Relative };

// Expose the root itself and its descendants, without showing siblings.
class RootFilter : public QSortFilterProxyModel {
    QString root;
public:
    explicit RootFilter(QString path, QObject *parent) : QSortFilterProxyModel(parent), root(path) {}
protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override {
        auto *fs = static_cast<QFileSystemModel *>(sourceModel());
        const auto path = fs->filePath(fs->index(row, 0, parent));
        return fileops::inside(path, root) || fileops::inside(root, path);
    }
};

// Qt can deliver a local drag without exposing its source widget on some backends.
class ExplorerDragData final : public QMimeData {
public:
    explicit ExplorerDragData(const QString &path) { setUrls({QUrl::fromLocalFile(path)}); }
};

class ExplorerTree : public QTreeView {
public:
    QFileSystemModel *files;
    QString root;
    RootFilter *filter;
    std::function<void(FileCommand, QString)> command;
    std::function<void(QString, QString)> moveItem;
    explicit ExplorerTree(const QString &path) : files(new QFileSystemModel(this)), root(path) {
        files->setFilter(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        static ExplorerIcons icons;
        files->setIconProvider(&icons);
        filter = new RootFilter(path, this);
        filter->setSourceModel(files);
        setModel(filter);
        const auto rootIndex = filter->mapFromSource(files->setRootPath(root));
        setRootIndex(rootIndex.parent());
        setExpanded(rootIndex, true);
        setCurrentIndex(rootIndex);
        setHeaderHidden(true);
        for (int col = 1; col < files->columnCount(); ++col) setColumnHidden(col, true);
        setEditTriggers(NoEditTriggers);
        setSelectionMode(SingleSelection);
        setExpandsOnDoubleClick(false);
        setUniformRowHeights(true);
        setDragDropMode(DragDrop);
        setAcceptDrops(true);
        setDragEnabled(true);
        setDefaultDropAction(Qt::MoveAction);
        hover.setSingleShot(true);
        connect(&hover,&QTimer::timeout,this,[this] {
            if (!target.isEmpty()) expand(filter->mapFromSource(files->index(target)));
        });
        connect(this, &QTreeView::clicked, this, [this](const QModelIndex &i) {
            if (files->isDir(filter->mapToSource(i))) setExpanded(i, !isExpanded(i));
        });
    }
    QString selected() const { return currentIndex().isValid() ? files->filePath(filter->mapToSource(currentIndex())) : root; }
    QString directoryAt(const QPoint &point) const {
        const auto i = indexAt(point);
        if (!i.isValid()) return root;
        return files->isDir(filter->mapToSource(i)) ? files->filePath(filter->mapToSource(i)) : files->fileInfo(filter->mapToSource(i)).absolutePath();
    }
protected:
    static bool shortcut(QKeyEvent *e, FileCommand &action) {
        if (e->matches(QKeySequence::Copy)) action = FileCommand::Copy;
        else if (e->matches(QKeySequence::Cut)) action = FileCommand::Cut;
        else if (e->matches(QKeySequence::Paste)) action = FileCommand::Paste;
        else if (e->modifiers() == Qt::NoModifier && e->key() == Qt::Key_Delete) action = FileCommand::Delete;
        else if (e->modifiers() == Qt::NoModifier && (e->key() == Qt::Key_F2 || e->key() == Qt::Key_F12)) action = FileCommand::Rename;
        else return false;
        return true;
    }
    bool event(QEvent *e) override {
        if (e->type() == QEvent::ShortcutOverride) {
            FileCommand op;
            if (shortcut(static_cast<QKeyEvent *>(e), op)) { e->accept(); return true; }
        }
        return QTreeView::event(e);
    }
    void mousePressEvent(QMouseEvent *e) override {
        const auto index = indexAt(e->position().toPoint());
        if (e->button() == Qt::LeftButton && index.isValid()) setCurrentIndex(index);
        QTreeView::mousePressEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        FileCommand op;
        if (shortcut(e, op)) {
            if (currentIndex().isValid() || op == FileCommand::Paste) command(op, selected());
            e->accept();
        } else QTreeView::keyPressEvent(e);
    }
    void startDrag(Qt::DropActions) override {
        if (!currentIndex().isValid()) return;
        QDrag drag(this);
        drag.setMimeData(new ExplorerDragData(selected()));
        drag.setPixmap(files->fileIcon(filter->mapToSource(currentIndex())).pixmap(20,20));
        drag.exec(Qt::MoveAction);
    }
    bool canDrop(const QDropEvent *event) const {
        const auto *mime = event->mimeData();
        return mime && (dynamic_cast<ExplorerTree *>(event->source()) || dynamic_cast<const ExplorerDragData *>(mime))
               && mime->urls().size() == 1 && mime->urls().first().isLocalFile();
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (canDrop(e)) { e->setDropAction(Qt::MoveAction); e->accept(); }
    }
    void dragMoveEvent(QDragMoveEvent *e) override {
        if (!canDrop(e)) return;
        const QString source = e->mimeData()->urls().first().toLocalFile();
        const QString dir = directoryAt(e->position().toPoint());
        const QFileInfo info(source);
        if ((info.isDir() && fileops::inside(QFileInfo(dir).canonicalFilePath(), info.canonicalFilePath())) ||
            fileops::occupied(QDir(dir).filePath(info.fileName()))) {
            hover.stop(); target.clear(); e->ignore();
        } else {
            if (target != dir) { target = dir; hover.start(550); }
            e->setDropAction(Qt::MoveAction); e->accept();
        }
        const auto y = e->position().y();
        if (y < 18 || y > viewport()->height()-18) {
            auto *bar = verticalScrollBar();
            bar->setValue(bar->value() + (y < 18 ? -bar->singleStep() : bar->singleStep()));
        }
        viewport()->update();
    }
    void dragLeaveEvent(QDragLeaveEvent *e) override { hover.stop(); target.clear(); viewport()->update(); e->accept(); }
    void dropEvent(QDropEvent *e) override {
        hover.stop(); target.clear(); viewport()->update();
        if (!canDrop(e)) return;
        moveItem(e->mimeData()->urls().first().toLocalFile(), directoryAt(e->position().toPoint()));
        e->setDropAction(Qt::MoveAction); e->accept();
    }
    void paintEvent(QPaintEvent *e) override {
        QTreeView::paintEvent(e);
        if (target.isEmpty()) return;
        QRect row = visualRect(filter->mapFromSource(files->index(target)));
        if (!row.isValid()) row = viewport()->rect();
        QPainter p(viewport()); p.setPen(QPen(QColor("#74b7ef"), 2));
        p.drawRect(row.adjusted(1,1,-2,-2));
    }
private:
    QString target;
    QTimer hover;
};
