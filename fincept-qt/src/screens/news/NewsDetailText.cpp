#include "screens/news/NewsDetailText.h"

#include "services/news/NewsService.h"

#include <QEvent>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace fincept::screens {

NewsDetailText::NewsDetailText(Translate translate, std::function<QString()> language, QWidget* parent, int timeout_ms)
    : QWidget(parent), translation_(std::move(translate), timeout_ms), language_(std::move(language)) {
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
    translation_.cancel();
    translated_ = false;
    text_->setText(original_.isEmpty() ? tr("No summary or article text available.") : original_);
    action_->setText(tr("TRANSLATE"));
    action_->setToolTip(tr("Send the displayed summary and article text to Google Translate"));
    action_->setEnabled(!original_.isEmpty());
}

void NewsDetailText::translate() {
    action_->setEnabled(false);
    action_->setText(tr("TRANSLATING…"));
    translation_.start(original_, language_(), [this](bool ok, const QString& result) {
        if (!ok) {
            fail();
            return;
        }
        action_->setEnabled(true);
        if (result.trimmed() == original_.trimmed()) {
            action_->setText(tr("TEXT UNCHANGED — RETRY"));
            return;
        }
        translated_ = true;
        text_->setText(result);
        action_->setText(tr("SHOW ORIGINAL"));
        action_->setToolTip({});
    });
}

void NewsDetailText::fail() {
    show_original();
    action_->setText(tr("TRANSLATION FAILED — RETRY"));
}

} // namespace fincept::screens
