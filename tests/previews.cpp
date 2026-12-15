// SPDX-License-Identifier: GPL-3.0-or-later
#include "../native/explorer_icons.h"
#include "../native/pdf_view.h"
#include "../native/text_area.h"
#include <QApplication>
#include <QClipboard>
#include <QPdfWriter>
#include <QScrollBar>
#include <QTemporaryDir>
#include <cassert>

static void completion() {
    TextArea area;
    area.show();
    area.autocomplete(true);
    auto type = [&](int key, QString text = {}) {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
        QApplication::sendEvent(&area, &event);
        QApplication::processEvents();
    };
    auto prefix = [&] {
        area.setText("leditorExample\n");
        area.setCursorPosition(1, 0);
        type(Qt::Key_L, "l");
        type(Qt::Key_E, "e");
    };
    for (auto key : {Qt::Key_Tab, Qt::Key_Return}) {
        prefix();
        assert(area.isListActive());
        type(key);
        assert(area.text(1) == "leditorExample");
    }
    prefix();
    area.autocomplete(false);
    assert(!area.isListActive());
    prefix();
    assert(!area.isListActive() && area.text(1) == "le");
}

static void icons(const QString &directory) {
    const auto &provider = ExplorerIcons::shared();
    assert(provider.document({}).cacheKey() == provider.document("readme.md").cacheKey());
    assert(provider.icon(QFileInfo("MAIN.CS")).cacheKey() == provider.document("main.rs").cacheKey());
    assert(provider.document("a.pdf").cacheKey() != provider.document("a.bin").cacheKey());
    const auto folder = provider.icon(QFileInfo(directory));
    const auto closed = folder.pixmap(24, 24, QIcon::Normal, QIcon::Off);
    const auto open = folder.pixmap(24, 24, QIcon::Normal, QIcon::On);
    assert(!closed.isNull() && !open.isNull() && closed.toImage() != open.toImage());
}

static void preview(const QString &directory) {
    const auto path = directory + "/sample.pdf";
    {
        QPdfWriter pdf(path);
        pdf.setResolution(72);
        pdf.setPageSize(QPageSize(QSizeF(360, 240), QPageSize::Point));
        pdf.setPageMargins(QMarginsF(), QPageLayout::Point);
        QPainter painter(&pdf);
        painter.setFont(QFont("Sans Serif", 18));
        painter.drawText(40, 55, "Leditor PDF");
        pdf.newPage();
        painter.drawText(40, 55, "Second page");
    }
    TextArea area;
    area.resize(800, 500);
    auto *view = new PdfView(area.viewport());
    const bool loaded = view->load(path);
    assert(loaded);
    area.showPreview(view, [view](int p) { view->zoom(p); });
    area.configure(true, true);
    area.show();
    QApplication::processEvents();
    assert(area.preview() && area.isReadOnly() && area.marginWidth(0) == 0);
    auto *vp = view->viewport();
    for (int percent : {100, 125}) {
        area.setPercent(percent);
        QApplication::processEvents();
        view->verticalScrollBar()->setValue(0);
        const qreal scale = percent / 75.0;
        const auto left = (vp->width() - qRound(360 * scale)) / 2;
        auto drag = [&](QEvent::Type type, int x) {
            QPointF pos(left + x * scale, 12 + 48 * scale);
            QMouseEvent event(type, pos, vp->mapToGlobal(pos), Qt::LeftButton,
                type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(vp, &event);
        };
        drag(QEvent::MouseButtonPress, percent == 100 ? 38 : 185);
        drag(QEvent::MouseButtonRelease, percent == 100 ? 185 : 38);
        QApplication::clipboard()->clear();
        QKeyEvent copy(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier);
        QApplication::sendEvent(view, &copy);
        assert(QApplication::clipboard()->text() == "Leditor PDF");
    }
    area.setPercent(800);
    assert(view->horizontalScrollBar()->maximum() > 2000);
    assert(!view->grab().isNull());
    PdfView invalid;
    assert(!invalid.load(directory + "/missing.pdf"));
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir directory;
    assert(directory.isValid());
    completion();
    icons(directory.path());
    preview(directory.path());
}
