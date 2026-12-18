#pragma once

#include "services/news/NewsHeadlineService.h"
#include "services/news/NewsService.h"

#include <QEvent>
#include <QLabel>
#include <QPushButton>

namespace fincept::screens {

inline QString news_headline_tooltip(const services::NewsHeadline& title, const QString& meta = {}) {
    auto lines = title.lines(true);
    if (!meta.isEmpty())
        lines << meta;
    for (auto& line : lines)
        line = line.toHtmlEscaped();
    return QStringLiteral("<qt>") + lines.join(QStringLiteral("<br>")) + QStringLiteral("</qt>");
}

/// Shared by the drawer, related stories, brief and paged breaking banner.
/// Keep the native control's click handling, keyboard focus and QSS styling.
class NewsCompactHeadline final : public QObject {
    Q_OBJECT
  public:
    explicit NewsCompactHeadline(QLabel* label) : NewsCompactHeadline(label, nullptr) {
        label->setTextFormat(Qt::PlainText);
    }

    NewsCompactHeadline(QPushButton* button, const services::NewsArticle& article, const QString& prefix = {},
                        const QString& meta = {})
        : NewsCompactHeadline(button, button) {
        prefix_ = prefix;
        set_article(article, meta);
    }

    void set_article(const services::NewsArticle& article, const QString& meta = {}) {
        article_ = article;
        meta_ = meta;
        refresh();
    }

  protected:
    bool eventFilter(QObject*, QEvent* event) override {
        switch (event->type()) {
            case QEvent::FontChange:
            case QEvent::Resize:
                fit();
                break;
            case QEvent::Show:
                needs_request_ = true;
                break;
            case QEvent::Paint:
                // A scroll area may contain hundreds of bookmarks. Only request
                // a translation once a row actually comes into view.
                if (needs_request_)
                    refresh(true);
                break;
            default:
                break;
        }
        return false;
    }

  private:
    NewsCompactHeadline(QWidget* widget, QPushButton* button) : QObject(widget), widget_(widget), button_(button) {
        widget_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        widget_->setMinimumWidth(40);
        widget_->installEventFilter(this);
        auto& service = services::NewsHeadlineService::instance();
        connect(&service, &services::NewsHeadlineService::updated, this,
                [this](const QString& feed, const QString& headline) {
                    if (article_.feed_id == feed && article_.headline == headline)
                        render(services::NewsHeadlineService::instance().lookup(article_));
                });
        connect(&service, &services::NewsHeadlineService::consent_changed, this, [this](const QString& feed) {
            if (article_.feed_id == feed)
                refresh();
        });
    }

    void refresh(bool painting = false) {
        auto& service = services::NewsHeadlineService::instance();
        needs_request_ = !painting;
        render(painting ? service.request(article_) : service.lookup(article_));
        if (!painting)
            widget_->update();
    }

    void render(const services::NewsHeadline& title) {
        lines_ = title.lines();
        widget_->setToolTip(news_headline_tooltip(title, meta_));
        widget_->setAccessibleDescription(lines_.join(QLatin1Char('\n')));
        fit();
    }

    void fit() {
        const auto fm = widget_->fontMetrics();
        widget_->setMinimumHeight(2 * (fm.height() + 2) + (button_ ? 8 : 0));
        const int available = qMax(1, widget_->contentsRect().width() - (button_ ? 14 : 2));
        QStringList fitted;
        for (const auto& line : std::as_const(lines_)) {
            const auto text = (fitted.isEmpty() ? prefix_ : QString()) + line.simplified();
            fitted << fm.elidedText(text, Qt::ElideRight, available);
        }
        QString text = fitted.join(QLatin1Char('\n'));
        if (button_)
            button_->setText(text.replace(QLatin1Char('&'), QStringLiteral("&&")));
        else
            static_cast<QLabel*>(widget_)->setText(text);
    }

    QWidget* widget_;
    QPushButton* button_;
    services::NewsArticle article_;
    QString prefix_;
    QString meta_;
    QStringList lines_;
    bool needs_request_ = true;
};

} // namespace fincept::screens
