#pragma once

#include "ui/theme/Spacing.h"
#include "services/equity/EquityHeadline.h"
#include "screens/news/NewsCompactHeadline.h"

#include <QListWidget>
#include <QVBoxLayout>

namespace fincept::screens {

// The list owns selection, keyboard activation and the URL. Its row widget
// owns both the translation subscription and the publisher/time line.
class WatchlistHeadline final : public QWidget {
    Q_OBJECT
  public:
    WatchlistHeadline(QListWidget* list, const services::equity::NewsArticle& article, const QString& meta)
        : QWidget(list->viewport()), meta_(meta) {
        auto* item = new QListWidgetItem(list);
        item_ = item;
        item->setData(Qt::UserRole + 1, article.url);
        item->setData(Qt::AccessibleTextRole, article.title);
        index_ = list->indexFromItem(item);
        auto* layout = new QVBoxLayout(this);
        const int side = ui::spacing::SM + ui::spacing::XS;
        layout->setContentsMargins(side, ui::spacing::SM, side, ui::spacing::SM);
        layout->setSpacing(ui::spacing::XS);
        auto* label = new QLabel(this);
        label->setObjectName("newsTitle");
        auto* pair = new NewsCompactHeadline(label);
        const auto headline = services::equity_headline(article.title, article.publisher, services::equity::NewsProvider::Auto);
        pair->set_article(headline,
                          article.description.isEmpty() ? meta : meta + QLatin1Char('\n') + article.description);
        layout->addWidget(label);
        source_ = new QLabel(this);
        source_->setTextFormat(Qt::PlainText);
        source_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        source_->setToolTip(meta.toHtmlEscaped());
        layout->addWidget(source_);
        list->setItemWidget(item, this);
        fit();
    }

  protected:
    void changeEvent(QEvent* event) override {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::FontChange)
            fit();
    }

    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        fit();
    }

  private:
    void fit() {
        if (!index_.isValid() || !source_)
            return;
        const auto fm = fontMetrics();
        source_->setText(fm.elidedText(meta_, Qt::ElideRight, qMax(1, width() - 12)));
        const QSize size(0, 3 * fm.height() + 16);
        if (index_.data(Qt::SizeHintRole).toSize() != size)
            item_->setSizeHint(size);
    }

    QListWidgetItem* item_ = nullptr;
    QPersistentModelIndex index_; // invalid once the list has cleared this row
    QString meta_;
    QLabel* source_ = nullptr;
};

} // namespace fincept::screens
