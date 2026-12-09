// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "explorer_tree.h"
#include <QTabWidget>

class Folders : public QTabWidget {
public:
    std::function<void(QString)> openFile;
    std::function<void()> changed;
    std::function<void(QString, QString)> pathsChanged;
    std::function<bool(QString)> pending;
    Folders();
    ExplorerTree *tree(int i) const { return static_cast<ExplorerTree *>(widget(i)); }
    QStringList expanded(int i) const { return tree(i)->property("expandedDirs").toStringList(); }
    void open(QString path, const QStringList &expandedDirs = {});
    void closeRoot(int index);
    void createIn(const QString &parent, bool directory, bool openRoot = false);
    void createSelected(bool directory);
    void run(FileCommand command, const QString &path, QString root);
    void reconcileRoots(const QString &from, const QString &to);
private:
    QByteArray cutToken;
    void transfer(const QString &from, const QString &to, bool move);
    void error(const QString &message);
    void context(ExplorerTree *tree, QPoint pos);
};
