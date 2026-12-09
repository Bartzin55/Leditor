// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QFileSystemModel>
#include <QSet>
#include <QStringList>
#include <QHeaderView>
#include <QTabWidget>
#include <QTreeView>
#include <functional>

// Each open folder has its own root. Opening a file goes through the same
// controller as File > Open, including UTF-8 checks and duplicate detection.
class Folders : public QTabWidget {
    QFileSystemModel *model;
public:
    std::function<void(QString)> openFile;
    std::function<void()> changed;
    Folders() {
        model = new QFileSystemModel(this);
        model->setReadOnly(true);
        setTabsClosable(true);
        setDocumentMode(true);
        hide();
        connect(this, &QTabWidget::tabCloseRequested, this, [this](int i) {
            auto *old = widget(i);
            removeTab(i);
            old->deleteLater();
            setVisible(count() > 0);
            if (changed) changed();
        });
        connect(this, &QTabWidget::currentChanged, this, [this] { if (changed) changed(); });
    }
    QStringList expanded(int tab) const { return widget(tab)->property("expandedDirs").toStringList(); }
    void open(QString path, const QStringList &expandedDirs = {}) {
        const QFileInfo info(path);
        if (!info.isDir()) return;
        path = info.absoluteFilePath();
        for (int i = 0; i < count(); ++i) {
            if (QFileInfo(tabToolTip(i)) == info) { setCurrentIndex(i); return; }
        }
        auto *tree = new QTreeView;
        tree->setModel(model);
        tree->setRootIndex(model->setRootPath(path));
        tree->setHeaderHidden(true);
        for (int c = 1; c < model->columnCount(); ++c) tree->setColumnHidden(c, true);
        tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tree->setProperty("expandedDirs", expandedDirs);
        auto remember = [this, tree](const QModelIndex &idx, bool open) {
            const auto path = model->filePath(idx);
            auto paths = tree->property("expandedDirs").toStringList();
            if (open && !paths.contains(path)) paths.append(path);
            if (!open) paths.removeAll(path);
            tree->setProperty("expandedDirs", paths);
            if (changed) changed();
        };
        connect(tree, &QTreeView::expanded, tree, [remember](const QModelIndex &i) { remember(i, true); });
        connect(tree, &QTreeView::collapsed, tree, [remember](const QModelIndex &i) { remember(i, false); });
        for (const auto &dir : expandedDirs) {
            const auto idx = model->index(dir);
            if (idx.isValid()) tree->setExpanded(idx, true);
        }
        connect(tree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
            if (!model->isDir(index) && openFile) openFile(model->filePath(index));
        });
        const int i = addTab(tree, info.fileName().isEmpty() ? path : info.fileName());
        setTabToolTip(i, path);
        setCurrentIndex(i);
        show();
        if (changed) changed();
    }
};
