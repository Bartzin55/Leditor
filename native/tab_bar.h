// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QTabBar>
#include <QMouseEvent>
#include <QApplication>
#include <QToolButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <cstdlib>

class DocumentBar : public QTabBar {
public:
    DocumentBar() {
        setObjectName("documentTabs");
        setIconSize(QSize(17, 17));
        setDrawBase(false);
        setMovable(true);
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
    int indexOfPage(QWidget *page) const {
        for (int i = 0; i < count(); ++i)
            if (tabData(i).value<QWidget *>() == page) return i;
        return -1;
    }
protected:
    // Some Windows styles reserve the scroll buttons' minimum width even
    // with one short tab. Size the strip to that tab, keeping + adjacent.
    QSize minimumSizeHint() const override {
        const auto hint = QTabBar::minimumSizeHint();
        return count() == 1 ? hint.boundedTo(sizeHint()) : hint;
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            previousPage = tabData(currentIndex()).value<QWidget *>();
            pressPosition = event->position().toPoint();
            dragging = false;
        }
        QTabBar::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if ((event->buttons() & Qt::LeftButton) &&
            std::abs(event->position().toPoint().x() - pressPosition.x()) >= QApplication::startDragDistance())
            dragging = true;
        QTabBar::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        QTabBar::mouseReleaseEvent(event);
        if (event->button() == Qt::LeftButton && dragging && previousPage) {
            const int index = indexOfPage(previousPage);
            if (index >= 0) setCurrentIndex(index);
        }
        dragging = false;
    }
    bool event(QEvent *event) override {
        if (isMovable() && (event->type() == QEvent::HoverMove || event->type() == QEvent::Enter ||
            event->type() == QEvent::Leave)) {
            int hit = event->type() == QEvent::Leave ? -1 : tabAt(mapFromGlobal(QCursor::pos()));
            for (int i = 0; i < count(); ++i)
                if (auto *box = tabButton(i, RightSide))
                    box->findChild<QToolButton *>()->setVisible(hit == i);
        }
        return QTabBar::event(event);
    }
private:
    QPointer<QWidget> previousPage;
    QPoint pressPosition;
    bool dragging = false;
};
