// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QTabBar>
#include <QMouseEvent>
#include <QToolButton>
#include <QHBoxLayout>
#include <QLabel>

class DocumentBar : public QTabBar {
public:
    DocumentBar() {
        setExpanding(false);
        setUsesScrollButtons(true);
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    }
    QToolButton *decorate(int index, const QString &closeLabel) {
        auto *box = new QWidget;
        auto *row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(1);
        auto *dot = new QLabel(QStringLiteral("●"), box);
        dot->setObjectName("dirtyDot");
        dot->setStyleSheet("color:#f1d85a;background:transparent;");
        dot->setFixedWidth(dot->sizeHint().width());
        dot->clear();
        auto *close = new QToolButton(box);
        close->setText(QStringLiteral("×"));
        close->setAccessibleName(closeLabel);
        close->setToolTip(closeLabel);
        close->setFocusPolicy(Qt::NoFocus);
        close->setFixedSize(17, 17);
        // Reserve button space so hovering never shifts adjacent tabs.
        auto policy = close->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        close->setSizePolicy(policy);
        close->hide();
        row->addWidget(dot);
        row->addWidget(close);
        setTabButton(index, RightSide, box);
        return close;
    }
    void mark(int index, bool dirty) {
        if (auto *box = tabButton(index, RightSide))
            box->findChild<QLabel *>("dirtyDot")->setText(dirty ? QStringLiteral("●") : QString());
    }
protected:
    bool event(QEvent *event) override {
        if (event->type() == QEvent::HoverMove || event->type() == QEvent::Enter ||
            event->type() == QEvent::Leave) {
            int hit = event->type() == QEvent::Leave ? -1 : tabAt(mapFromGlobal(QCursor::pos()));
            for (int i = 0; i < count(); ++i)
                if (auto *box = tabButton(i, RightSide))
                    box->findChild<QToolButton *>()->setVisible(hit == i);
        }
        return QTabBar::event(event);
    }
};
