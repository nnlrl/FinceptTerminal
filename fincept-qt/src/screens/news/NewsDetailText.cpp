#include "screens/news/NewsDetailText.h"

#include "services/news/NewsService.h"

#include <QEvent>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace fincept::screens {

NewsDetailText::NewsDetailText(Translate translate, std::function<QString()> language, QWidget* parent, int timeout_ms)
    : QWidget(parent), translate_(std::move(translate)), language_(std::move(language)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    action_ = new QPushButton(this);
    action_->setObjectName("newsDetailOpenBtn");
    action_->setMinimumHeight(24);
    layout->addWidget(action_);
    text_ = new QLabel(this);
    text_->setObjectName("newsDetailSummary");
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::PlainText);
    layout->addWidget(text_);
    timeout_.setSingleShot(true);
    timeout_.setInterval(timeout_ms);
    connect(&timeout_, &QTimer::timeout, this, &NewsDetailText::fail);
    connect(action_, &QPushButton::clicked, this, [this]() {
        if (translated_)
            show_original();
        else
            this->translate();
    });
}

void NewsDetailText::set_article(const services::NewsArticle& article) {
    original_ = article.detail_text.isNull() ? article.summary : article.detail_text;
    if (original_.trimmed() == article.headline.trimmed() || original_.trimmed().isEmpty())
        original_.clear();
    show_original();
}

void NewsDetailText::hideEvent(QHideEvent* event) {
    show_original();
    QWidget::hideEvent(event);
}

void NewsDetailText::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange)
        show_original();
    QWidget::changeEvent(event);
}

void NewsDetailText::show_original() {
    // The same article can be closed and reopened while its request is in flight.
    ++generation_;
    timeout_.stop();
    translated_ = false;
    text_->setText(original_.isEmpty() ? tr("No summary or article text available.") : original_);
    action_->setText(tr("TRANSLATE"));
    action_->setToolTip(tr("Send the displayed summary and article text to Google Translate"));
    action_->setEnabled(!original_.isEmpty());
}

void NewsDetailText::translate() {
    action_->setEnabled(false);
    action_->setText(tr("TRANSLATING…"));
    translate_part(0, language_(), {});
}

void NewsDetailText::translate_part(qsizetype start, const QString& target, QString result) {
    // Keep long bodies in bounded, sequential requests. A failed or abandoned
    // reading never replaces the original with a partial result.
    constexpr qsizetype limit = 4000;
    qsizetype end = std::min(start + limit, original_.size());
    if (end < original_.size()) {
        const auto space = QStringView(original_).sliced(start, limit).lastIndexOf(QLatin1Char(' '));
        if (space > limit / 2)
            end = start + space + 1;
        else if (original_.at(end).isLowSurrogate())
            --end;
    }
    timeout_.start();
    auto reply = [self = QPointer(this), request = ++generation_, target, end, result = std::move(result)](
                      bool ok, QString text, QString) mutable {
        if (!self || self->generation_ != request)
            return;
        if (!ok || text.trimmed().isEmpty()) {
            self->fail();
            return;
        }
        result += text;
        if (end < self->original_.size()) {
            if (self->original_.at(end - 1).isSpace() && !result.back().isSpace())
                result += QLatin1Char(' ');
            self->translate_part(end, target, std::move(result));
            return;
        }
        self->timeout_.stop();
        self->action_->setEnabled(true);
        if (result.trimmed() == self->original_.trimmed()) {
            self->action_->setText(tr("TEXT UNCHANGED — RETRY"));
            return;
        }
        self->translated_ = true;
        self->text_->setText(result);
        self->action_->setText(tr("SHOW ORIGINAL"));
        self->action_->setToolTip({});
    };
    translate_(original_.mid(start, end - start), target, std::move(reply));
}

void NewsDetailText::fail() {
    show_original();
    action_->setText(tr("TRANSLATION FAILED — RETRY"));
}

} // namespace fincept::screens
