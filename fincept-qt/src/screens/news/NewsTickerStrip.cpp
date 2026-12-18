#include "screens/news/NewsTickerStrip.h"

#include "screens/news/NewsCompactHeadline.h"
#include "screens/news/NewsLabels.h"
#include "services/news/NewsFeedParse.h"
#include "ui/theme/Theme.h"
#include "ui/theme/ThemeManager.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QTextLayout>
#include <QTextOption>
#include <QToolTip>

#include <algorithm>
#include <cmath>
#include <limits>

namespace fincept::screens {

namespace {
// Shapes `text` once, exactly as QPainter::drawText(QPointF, QString) would on
// `device` (plain text, one unwrapped line, `dir` as the base direction), with
// glyph positions re-based on the baseline: drawGlyphRun(QPointF(x, baseline))
// then puts every glyph where drawText(QPointF(x, baseline), text) did.
QList<QGlyphRun> news_ticker_layout_runs(const QString& text, const QFont& font, Qt::LayoutDirection dir,
                                         QPaintDevice* device) {
    QTextLayout layout(text, font, device);
    QTextOption opt;
    opt.setWrapMode(QTextOption::NoWrap);
    opt.setTextDirection(dir);
    layout.setTextOption(opt);
    layout.beginLayout();
    QTextLine line = layout.createLine();
    qreal ascent = 0;
    if (line.isValid()) {
        line.setLineWidth(std::numeric_limits<int>::max() / 128);
        line.setPosition(QPointF(0, 0));
        ascent = line.ascent();
    }
    layout.endLayout();
    QList<QGlyphRun> runs = layout.glyphRuns();
    for (auto& run : runs) {
        QList<QPointF> positions = run.positions();
        for (auto& pos : positions)
            pos.ry() -= ascent;
        run.setPositions(positions);
    }
    return runs;
}
} // namespace

NewsTickerStrip::NewsTickerStrip(QWidget* parent)
    : QWidget(parent), ticker_font_(ui::fonts::font(-1)), ticker_fm_(ticker_font_) {
    setObjectName("newsTickerStrip");
    refresh_font();
    refresh_colors();
    auto& service = services::NewsHeadlineService::instance();
    connect(&service, &services::NewsHeadlineService::updated, this,
            [this](const QString& feed, const QString& headline) { refresh_matching(feed, headline, false); });
    connect(&service, &services::NewsHeadlineService::consent_changed, this,
            [this](const QString& feed) { refresh_matching(feed, {}, true); });

    connect(&scroll_timer_, &QTimer::timeout, this, [this]() {
        offset_ += 1.0;
        if (total_width_ > 0 && offset_ >= total_width_)
            offset_ = 0;
        request_visible();
        update();
    });
    // Timer interval set but NOT started — parent manages via pause/resume (P3)
    scroll_timer_.setInterval(50); // 20fps

    connect(&ui::ThemeManager::instance(), &ui::ThemeManager::theme_changed, this, [this](const ui::ThemeTokens&) {
        refresh_colors();
        refresh_font();
        update();
    });
}

void NewsTickerStrip::refresh_colors() {
    source_color_ = QColor(ui::colors::CYAN());
    headline_color_ = QColor(ui::colors::TEXT_SECONDARY());
    for (auto& entry : entries_)
        entry.tag_color = ui::colors::legible_color(QColor(services::priority_color(entry.article.priority)));
}

void NewsTickerStrip::refresh_font() {
    ticker_font_ = ui::fonts::font(-1);
    ticker_fm_ = QFontMetrics(ticker_font_);
    setFixedHeight(2 * (ticker_fm_.height() + 2) + 6);
    total_width_ = 0;
    for (auto& entry : entries_) {
        layout_entry(entry);
        total_width_ += entry.total_width;
    }
    if (offset_ >= total_width_)
        offset_ = 0;
    request_visible();
}

void NewsTickerStrip::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    refresh_font();
}

void NewsTickerStrip::layout_entry(TickerEntry& entry) {
    const auto title = services::NewsHeadlineService::instance().lookup(entry.article);
    const auto lines = title.lines();
    entry.tooltip = news_headline_tooltip(title, entry.article.source);
    const auto source = ticker_fm_.elidedText(entry.source_text, Qt::ElideRight, width() / 4);
    entry.tag_width = ticker_fm_.horizontalAdvance(entry.tag_text);
    entry.source_width = ticker_fm_.horizontalAdvance(source);
    const int limit = std::max(80, width() - entry.tag_width - entry.source_width - 2 * SEGMENT_GAP - 8);
    const auto first = ticker_fm_.elidedText(lines.value(0).simplified(), Qt::ElideRight, limit);
    const auto second = ticker_fm_.elidedText(lines.value(1).simplified(), Qt::ElideRight, limit);
    entry.headline_width = std::max(ticker_fm_.horizontalAdvance(first), ticker_fm_.horizontalAdvance(second));
    entry.total_width = entry.tag_width + entry.source_width + 2 * SEGMENT_GAP + entry.headline_width + ITEM_SPACING;
    entry.tag_runs = news_ticker_layout_runs(entry.tag_text, ticker_font_, layoutDirection(), this);
    entry.source_runs = news_ticker_layout_runs(source, ticker_font_, layoutDirection(), this);
    entry.headline_runs = news_ticker_layout_runs(first, ticker_font_, layoutDirection(), this);
    entry.second_runs = news_ticker_layout_runs(second, ticker_font_, layoutDirection(), this);
}

void NewsTickerStrip::refresh_matching(const QString& feed, const QString& headline, bool consent_changed) {
    int x = 0;
    bool changed = false;
    for (auto& entry : entries_) {
        if (entry.article.feed_id == feed && (consent_changed || entry.article.headline == headline)) {
            changed = true;
            const int previous = entry.total_width;
            if (consent_changed)
                entry.requested = false;
            layout_entry(entry);
            total_width_ += entry.total_width - previous;
            // A late translation to the left must not move the story under the cursor.
            if (x + previous <= offset_)
                offset_ += entry.total_width - previous;
        }
        x += entry.total_width;
    }
    if (changed) {
        if (offset_ >= total_width_)
            offset_ = 0;
        if (consent_changed && underMouse())
            QToolTip::hideText();
        request_visible();
        update();
    }
}

void NewsTickerStrip::request_visible() {
    if (!isVisible())
        return;
    double x = -offset_;
    for (auto& entry : entries_) {
        // Include the wrapped copy at the right edge of the viewport.
        const bool visible = (x + entry.total_width > 0 && x < width()) || x + total_width_ < width();
        if (visible && !entry.requested) {
            entry.requested = true;
            services::NewsHeadlineService::instance().request(entry.article);
        }
        if (!visible)
            entry.requested = false;
        x += entry.total_width;
    }
}

void NewsTickerStrip::set_articles(const QVector<services::NewsArticle>& articles) {
    // Breaking headlines in the order every news view uses — publication time,
    // newest first, ties by id — whatever order (e.g. relevance) the list
    // handed in has.
    QVector<services::NewsArticle> breaking;
    for (const auto& article : articles) {
        if (article.priority == services::Priority::FLASH || article.priority == services::Priority::URGENT ||
            article.priority == services::Priority::BREAKING)
            breaking.append(article);
    }
    services::news_feed::sort_newest_first(breaking);
    if (breaking.size() > kMaxEntries)
        breaking.resize(kMaxEntries);

    // The screen re-pushes this list on every filter pass and every progressive
    // partial. When it hasn't actually changed, keep the scroll position instead
    // of snapping the strip back to the start each time.
    if (!breaking.isEmpty() && breaking.size() == entries_.size()) {
        bool same = true;
        for (int i = 0; i < breaking.size() && same; ++i) {
            const auto& next = breaking.at(i);
            auto& current = entries_[i].article;
            same = current.id == next.id && current.headline == next.headline && current.feed_id == next.feed_id &&
                   current.public_feed == next.public_feed && current.priority == next.priority &&
                   current.source == next.source;
            if (same)
                current = next; // retain the latest link and detail payload for clicks
        }
        if (same)
            return;
    }

    entries_.clear();
    total_width_ = 0;

    for (const auto& article : std::as_const(breaking)) {
        TickerEntry entry;
        entry.article = article;
        entry.tag_text = news_labels::priority(services::priority_string(article.priority));
        entry.source_text = article.source;
        layout_entry(entry);
        entry.tag_color = ui::colors::legible_color(QColor(services::priority_color(article.priority)));

        total_width_ += entry.total_width;
        entries_.append(entry);
    }

    offset_ = 0;
    request_visible();
    // resume() is called from the screen's showEvent, before any articles have
    // arrived — with an empty entries_ it left the timer stopped, so the strip
    // never scrolled for the whole session. Re-evaluate the timer whenever the
    // content changes.
    if (isVisible() && !underMouse() && !paused_ && !entries_.isEmpty())
        scroll_timer_.start();
    else if (entries_.isEmpty())
        scroll_timer_.stop();
    update_accessibility();
    update();
}

void NewsTickerStrip::update_accessibility() {
    setAccessibleName(tr("Breaking news ticker"));
    setAccessibleDescription(
        entries_.isEmpty() ? tr("No breaking headlines")
                           : tr("%n breaking headline(s); click to open one", "", static_cast<int>(entries_.size())));
}

void NewsTickerStrip::pause() {
    paused_ = true;
    scroll_timer_.stop();
}

void NewsTickerStrip::resume() {
    paused_ = false;
    if (isVisible() && !underMouse() && !entries_.isEmpty())
        scroll_timer_.start();
}

void NewsTickerStrip::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    request_visible();
    // Respect an explicit pause() (hover-to-read / edit) — visibility must not
    // silently override a deliberate pause the user is relying on.
    if (isVisible() && !underMouse() && !paused_ && !entries_.isEmpty())
        scroll_timer_.start();
}

void NewsTickerStrip::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    scroll_timer_.stop();
}

void NewsTickerStrip::paintEvent(QPaintEvent*) {
    if (entries_.isEmpty())
        return;

    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setFont(ticker_font_);

    const int text_y = (height() + ticker_fm_.ascent() - ticker_fm_.descent()) / 2;
    const int viewport_w = width();
    double x = -offset_;
    int passes = total_width_ > 0 ? (width() / total_width_) + 2 : 1;
    // Pixel-identical to drawText(QPointF(x, text_y), text) — the runs carry
    // drawText's own shaping with positions relative to the baseline.
    auto draw_runs = [&p](double at_x, int baseline, const QList<QGlyphRun>& runs) {
        for (const auto& run : runs)
            p.drawGlyphRun(QPointF(at_x, baseline), run);
    };

    // Strings, widths, colours and the laid-out text are all prepared outside
    // paintEvent (P9); this runs 20x a second.
    for (int pass = 0; pass < passes; ++pass) {
        for (const auto& entry : entries_) {
            // Skip entries scrolled off either edge — every headline of every
            // pass used to be shaped and drawn each frame.
            if (x + entry.total_width < 0 || x > viewport_w) {
                x += entry.total_width;
                continue;
            }

            // Tag in priority color
            p.setPen(entry.tag_color);
            draw_runs(x, text_y, entry.tag_runs);
            x += entry.tag_width + SEGMENT_GAP;

            // Source in cyan
            p.setPen(source_color_);
            draw_runs(x, text_y, entry.source_runs);
            x += entry.source_width + SEGMENT_GAP;

            // Headline in secondary text
            p.setPen(headline_color_);
            const int gap = entry.second_runs.isEmpty() ? 0 : height() / 4;
            draw_runs(x, text_y - gap, entry.headline_runs);
            draw_runs(x, text_y + gap, entry.second_runs);
            x += entry.headline_width + ITEM_SPACING;
        }
    }
}

const NewsTickerStrip::TickerEntry* NewsTickerStrip::entry_at(double x) const {
    if (total_width_ <= 0)
        return nullptr;
    x = std::fmod(x + offset_, static_cast<double>(total_width_));
    for (const auto& entry : entries_) {
        if (x < entry.total_width)
            return x < entry.total_width - ITEM_SPACING ? &entry : nullptr;
        x -= entry.total_width;
    }
    return nullptr;
}

bool NewsTickerStrip::event(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        update_accessibility();
        for (auto& entry : entries_)
            entry.tag_text = news_labels::priority(services::priority_string(entry.article.priority));
        refresh_font();
        update();
    }
    if (event->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        if (const auto* entry = entry_at(help->pos().x()))
            QToolTip::showText(help->globalPos(), entry->tooltip, this);
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

void NewsTickerStrip::mousePressEvent(QMouseEvent* event) {
    if (const auto* entry = entry_at(event->position().x()))
        emit article_clicked(entry->article);
}

void NewsTickerStrip::enterEvent(QEnterEvent*) {
    scroll_timer_.stop();
}

void NewsTickerStrip::leaveEvent(QEvent*) {
    if (isVisible() && !paused_ && !entries_.isEmpty())
        scroll_timer_.start();
}

} // namespace fincept::screens
