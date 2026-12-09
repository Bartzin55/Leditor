// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "language.h"
#include "text_area.h"
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>

class Footer : public QWidget {
    QGridLayout *grid;
    QWidget *left;
    QLabel *totals, *cursor, *status, *metadata;
    enum class Layout { Wide, TwoRows, Stacked };
    Layout mode = Layout::Wide;
    static QString format(const QString &name) {
        const QString ext = QFileInfo(name).suffix().toLower();
        QString type;
        if (ext == "md" || ext == "markdown") type = "Markdown";
        else if (ext == "c" || ext == "h") type = "C";
        else if (ext == "cpp" || ext == "cc" || ext == "cxx" || ext == "hpp") type = "C++";
        else if (ext == "rs") type = "Rust";
        else if (ext == "py") type = "Python";
        else if (ext == "js" || ext == "mjs") type = "JavaScript";
        else if (ext == "json") type = "JSON";
        else if (ext == "html" || ext == "htm") type = "HTML";
        else if (ext == "css") type = "CSS";
        else if (ext == "xml") type = "XML";
        else if (ext == "toml") type = "TOML";
        else type = Leditor::tr("Plain text");
        return ext.isEmpty() ? type : QStringLiteral("%1 (.%2)").arg(type, ext);
    }
    void arrange() {
        // Equal side columns keep the status centered even when the labels differ in length.
        const int sides = std::max(left->sizeHint().width(), metadata->sizeHint().width());
        const int available = width() - 32;
        Layout next = Layout::Wide;
        if (available < sides * 2 + status->sizeHint().width()) {
            next = available >= left->sizeHint().width() + metadata->sizeHint().width()
                ? Layout::TwoRows : Layout::Stacked;
        }
        if (next == mode) return;
        mode = next;
        for (QWidget *w : {left, static_cast<QWidget *>(status), static_cast<QWidget *>(metadata)})
            grid->removeWidget(w);
        if (mode == Layout::Stacked) {
            grid->addWidget(left, 0, 0, 1, 3, Qt::AlignLeft);
            grid->addWidget(status, 1, 0, 1, 3, Qt::AlignCenter);
            grid->addWidget(metadata, 2, 0, 1, 3, Qt::AlignRight);
        } else if (mode == Layout::TwoRows) {
            grid->addWidget(left, 0, 0, Qt::AlignLeft);
            grid->addWidget(metadata, 0, 2, Qt::AlignRight);
            grid->addWidget(status, 1, 0, 1, 3, Qt::AlignCenter);
        } else {
            grid->addWidget(left, 0, 0, Qt::AlignLeft);
            grid->addWidget(status, 0, 1, Qt::AlignCenter);
            grid->addWidget(metadata, 0, 2, Qt::AlignRight);
        }
    }
    QLabel *label(const char *id) {
        auto *out = new QLabel(this);
        QFont footerFont = font();
        if (footerFont.pointSizeF() > 0)
            footerFont.setPointSizeF(footerFont.pointSizeF() * 0.9);
        else if (footerFont.pixelSize() > 0)
            footerFont.setPixelSize(qMax(1, qRound(footerFont.pixelSize() * 0.9)));
        out->setFont(footerFont);
        out->setObjectName(id);
        out->setTextFormat(Qt::PlainText);
        return out;
    }
protected:
    void resizeEvent(QResizeEvent *e) override { QWidget::resizeEvent(e); arrange(); }
public:
    Footer() {
        setObjectName("footer");
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setStyleSheet("QLabel {color:#c9c9c9;} QLabel#saveStatus {padding:0 3px;}");
        totals = label("totals"); cursor = label("cursorStats");
        status = label("saveStatus"); metadata = label("fileInfo");
        left = new QWidget(this);
        auto *row = new QHBoxLayout(left);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(14);
        row->addWidget(totals); row->addWidget(cursor);
        grid = new QGridLayout(this);
        grid->setContentsMargins(6, 3, 6, 3);
        grid->setVerticalSpacing(1);
        grid->setColumnStretch(0, 1); grid->setColumnStretch(2, 1);
        grid->addWidget(left, 0, 0, Qt::AlignLeft);
        grid->addWidget(status, 0, 1, Qt::AlignCenter);
        grid->addWidget(metadata, 0, 2, Qt::AlignRight);
    }
    void refresh(TextArea &editor, bool saving) {
        using S = QsciScintilla;
        const bool selected = !editor.SendScintilla(S::SCI_GETSELECTIONEMPTY);
        const long pos = editor.SendScintilla(S::SCI_GETCURRENTPOS);
        const auto n = selected ? editor.stats.selection() : editor.stats.document();
        const QLocale locale;
        totals->setText(Leditor::tr("Ln: %1 · Col: %2 · Ch: %3")
            .arg(locale.toString(n.lines), locale.toString(qlonglong(n.columns)), locale.toString(qlonglong(n.characters))));
        const QString style = selected ? QStringLiteral("color:#8ed6ff") : QString();
        if (totals->styleSheet() != style) totals->setStyleSheet(style);
        cursor->setText(Leditor::tr("Cur. Ln: %1 · Cur. Col: %2")
            .arg(locale.toString(qlonglong(editor.SendScintilla(S::SCI_LINEFROMPOSITION, pos) + 1)),
                 locale.toString(qlonglong(editor.SendScintilla(S::SCI_GETCOLUMN, pos) + 1))));
        const bool dirty = editor.isModified();
        status->setText(saving ? Leditor::tr("◌ Saving…") : dirty && !editor.autoError.isEmpty() ? Leditor::tr("⚠ Autosave failed") : dirty ? Leditor::tr("⚠ There are unsaved changes") : QString());
        status->setToolTip(dirty ? editor.autoError : QString());
        const QString ink = dirty && !saving ? QStringLiteral("color:#ffe88b") : QString();
        if (status->styleSheet() != ink) status->setStyleSheet(ink);
        const long eol = editor.SendScintilla(S::SCI_GETEOLMODE);
        metadata->setText(Leditor::tr("Encoding: %1 · EOL: %2 · Format: %3 · Zoom: %4%").arg("UTF-8",
                  eol == S::SC_EOL_CRLF ? "CRLF" : eol == S::SC_EOL_CR ? "CR" : "LF", format(editor.displayName),
                  locale.toString(editor.zoomPercent)));
        arrange();
    }
};
