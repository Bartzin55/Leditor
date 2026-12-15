// SPDX-License-Identifier: GPL-3.0-or-later
#include "pdf_view.h"
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QtPdf/QPdfDocumentRenderOptions>
#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>
#include <limits>

namespace {
constexpr int gap = 12;
constexpr int tileSize = 1024;
constexpr qreal pixelsPerPoint = 96.0 / 72.0;
}

PdfView::PdfView(QWidget *parent) : QAbstractScrollArea(parent), document(nullptr) {
    setObjectName("pdfView");
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setCursor(Qt::IBeamCursor);
}

bool PdfView::load(const QString &path) {
    if (document.load(path) != QPdfDocument::Error::None ||
        document.status() != QPdfDocument::Status::Ready || !document.pageCount())
        return false;
    // Check geometry at maximum zoom before converting PDF points to int pixels.
    qreal height = gap;
    for (int i = 0; i < document.pageCount(); ++i) {
        const auto size = document.pagePointSize(i);
        height += std::ceil(size.height() * 8 * pixelsPerPoint) + gap;
        if (!size.isValid() || size.isEmpty() || size.width() > 100000 ||
            size.height() > 100000 || !std::isfinite(height) || height > INT_MAX / 2)
            return false;
        points.append(size);
    }
    layoutPages();
    return true;
}

QPoint PdfView::offset() const {
    return {horizontalScrollBar()->value(), verticalScrollBar()->value()};
}

void PdfView::layoutPages() {
    int width = viewport()->width(), y = gap;
    pages.clear();
    for (const auto &size : points) {
        const auto pixels = (size * scale).toSize().expandedTo(QSize(1, 1));
        width = std::max(width, pixels.width() + 2 * gap);
        pages.append(QRect(QPoint(0, y), pixels));
        y += pixels.height() + gap;
    }
    for (auto &page : pages) page.moveLeft((width - page.width()) / 2);
    horizontalScrollBar()->setPageStep(viewport()->width());
    verticalScrollBar()->setPageStep(viewport()->height());
    horizontalScrollBar()->setRange(0, std::max(0, width - viewport()->width()));
    verticalScrollBar()->setRange(0, std::max(0, y - viewport()->height()));
    viewport()->update();
}

void PdfView::resizeEvent(QResizeEvent *event) {
    QAbstractScrollArea::resizeEvent(event);
    layoutPages();
}

void PdfView::zoom(int percent) {
    if (pages.isEmpty()) return;
    const QPoint center = viewport()->rect().center();
    const auto focus = position(center);
    scale = pixelsPerPoint * percent / 100.0;
    tiles.clear();
    layoutPages();
    const QPoint scroll = pages[focus.page].topLeft() + (focus.point * scale).toPoint() - center;
    horizontalScrollBar()->setValue(scroll.x());
    verticalScrollBar()->setValue(scroll.y());
}

int PdfView::pageAt(int y) const {
    auto it = std::lower_bound(pages.cbegin(), pages.cend(), y,
        [](const QRect &page, int pos) { return page.bottom() < pos; });
    return it == pages.cend() ? int(pages.size()) - 1 : int(it - pages.cbegin());
}

void PdfView::paintEvent(QPaintEvent *) {
    QPainter painter(viewport());
    painter.fillRect(viewport()->rect(), window()->palette().alternateBase());
    if (pages.isEmpty()) return;
    if (pixelRatio != viewport()->devicePixelRatioF()) {
        pixelRatio = viewport()->devicePixelRatioF();
        tiles.clear();
    }
    const auto visible = viewport()->rect().translated(offset());
    painter.translate(-offset());
    for (int i = pageAt(visible.top()); i < pages.size() && pages[i].top() <= visible.bottom(); ++i) {
        if (!pages[i].intersects(visible)) continue;
        painter.save();
        painter.translate(pages[i].topLeft());
        drawPage(painter, i, visible.intersected(pages[i]).translated(-pages[i].topLeft()));
        auto selection = selected.constFind(i);
        if (selection != selected.cend()) {
            painter.scale(scale, scale);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(36, 125, 240, 95));
            for (const auto &box : selection->bounds()) painter.drawPolygon(box);
        }
        painter.restore();
    }
}

// Ask Qt PDF (PDFium) for visible tiles only, even at 800% and high DPI.
void PdfView::drawPage(QPainter &painter, int page, const QRect &visible) {
    const QSize full = pages[page].size() * pixelRatio;
    const QRect clip = QRectF(visible.x() * pixelRatio, visible.y() * pixelRatio,
        visible.width() * pixelRatio, visible.height() * pixelRatio).toAlignedRect();
    painter.fillRect(visible, Qt::white);
    for (int y = clip.top() / tileSize; y <= clip.bottom() / tileSize; ++y) {
        for (int x = clip.left() / tileSize; x <= clip.right() / tileSize; ++x) {
            const QRect tile(x * tileSize, y * tileSize, tileSize, tileSize);
            const QRect part = tile.intersected(QRect(QPoint(), full));
            if (part.isEmpty()) continue;
            const quint64 id = (quint64(page) << 32) | (quint64(y) << 16) | quint64(x);
            if (!tiles.contains(id)) {
                QPdfDocumentRenderOptions options;
                if (part.size() != full) {
                    options.setScaledSize(full);
                    // The Qt PDF transform uses right()-left() and bottom()-top().
                    options.setScaledClipRect(part.adjusted(0, 0, 1, 1));
                }
                QImage image = document.render(page, part.size(), options);
                if (image.isNull()) continue;
                image.setDevicePixelRatio(pixelRatio);
                const int cost = int(image.sizeInBytes());
                tiles.insert(id, new QImage(std::move(image)), cost);
            }
            if (auto *image = tiles.object(id))
                painter.drawImage(QPointF(part.topLeft()) / pixelRatio, *image);
        }
    }
}

PdfView::Position PdfView::position(QPoint mouse) const {
    const QPoint pos = mouse + offset();
    const int page = pageAt(pos.y());
    return {page, QPointF(pos - pages[page].topLeft()) / scale};
}

void PdfView::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || pages.isEmpty()) return;
    setFocus(Qt::MouseFocusReason);
    selected.clear();
    dragText.clear();
    anchor = position(event->pos());
    viewport()->update();
}

void PdfView::mouseMoveEvent(QMouseEvent *event) {
    if (anchor.page < 0 || !(event->buttons() & Qt::LeftButton)) return;
    if (event->pos().y() < 0 || event->pos().y() >= viewport()->height())
        verticalScrollBar()->setValue(offset().y() + (event->pos().y() < 0 ? -24 : 24));
    selectTo(event->pos());
}

void PdfView::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || anchor.page < 0) return;
    selectTo(event->pos());
    anchor.page = -1;
    dragText.clear();
}

// Hit testing needs a point inside the text, including when the drag ends in
// the margin. Use the actual text boxes rather than guessing a font size.
static QPointF textPoint(const QList<QPolygonF> &boxes, QPointF p) {
    qreal distance = std::numeric_limits<qreal>::max();
    QPointF best = p;
    for (const auto &box : boxes) {
        const auto r = box.boundingRect();
        if (r.isEmpty()) continue;
        const qreal inset = std::min(0.25, r.width() / 2);
        const QPointF hit(std::clamp(p.x(), r.left()+inset, r.right()-inset), r.center().y());
        const auto d = std::abs(hit.y()-p.y()) + std::abs(hit.x()-p.x()) * 0.05;
        if (d < distance) { distance = d; best = hit; }
    }
    return best;
}

void PdfView::selectTo(QPoint mouse) {
    Position first = anchor, last = position(mouse);
    selected.clear();
    viewport()->update();
    if (first.page == last.page && first.point == last.point) return;
    if (first.page > last.page) std::swap(first, last);
    for (int page = first.page; page <= last.page; ++page) {
        // Never extract a whole page again for every mouse movement.
        auto it = dragText.constFind(page);
        if (it == dragText.cend()) it = dragText.insert(page, document.getAllText(page));
        const auto &all = it.value();
        const auto boxes = all.bounds();
        if (boxes.isEmpty()) continue;
        if (page == anchor.page) {
            const auto r = all.boundingRectangle();
            // Dragging over an image or an empty margin must not select distant text.
            if (anchor.point.y() < r.top() - 5 || anchor.point.y() > r.bottom() + 5) return;
        }
        if ((page != first.page && page != last.page) || all.text().size() == 1) {
            selected.insert(page, all);
            continue;
        }
        const auto head = boxes.first().boundingRect();
        const auto tail = boxes.last().boundingRect();
        auto start = page == first.page ? textPoint(boxes, first.point)
                                       : QPointF(head.left()+0.1, head.center().y());
        auto end = page == last.page ? textPoint(boxes, last.point)
                                     : QPointF(tail.right()-0.1, tail.center().y());
        if (start.y() > end.y() || (start.y() == end.y() && start.x() > end.x()))
            std::swap(start, end);
        auto selection = document.getSelection(page, start, end);
        if (selection.isValid()) selected.insert(page, selection);
    }
}

bool PdfView::event(QEvent *event) {
    if (event->type() == QEvent::ShortcutOverride &&
        static_cast<QKeyEvent *>(event)->matches(QKeySequence::Copy)) {
        event->accept();
        return true;
    }
    return QAbstractScrollArea::event(event);
}

void PdfView::keyPressEvent(QKeyEvent *event) {
    if (!event->matches(QKeySequence::Copy)) return QAbstractScrollArea::keyPressEvent(event);
    QStringList lines;
    for (const auto &selection : std::as_const(selected)) lines.append(selection.text());
    if (!lines.isEmpty()) QApplication::clipboard()->setText(lines.join('\n'));
    event->accept();
}
