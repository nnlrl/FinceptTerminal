#pragma once

#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <utility>

namespace fincept::services {

/// A single reader's explicit translation request. Deliver either the entire
/// body or an error. Cancellation also prevents sending subsequent chunks.
class NewsDetailTranslation final {
  public:
    using Reply = std::function<void(bool, QString, QString)>;
    using Translate = std::function<void(const QString&, const QString&, Reply)>;
    using Done = std::function<void(bool, const QString&)>;

    NewsDetailTranslation(Translate translate, int timeout_ms) : translate_(std::move(translate)) {
        timer_.setSingleShot(true);
        timer_.setInterval(timeout_ms);
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] { complete(false, {}); });
    }

    void start(const QString& original, const QString& target, Done done) {
        original_ = original;
        done_ = std::move(done);
        translate_part(0, target, {});
    }

    void cancel() {
        ++generation_;
        timer_.stop();
        original_.clear();
        done_ = {};
    }

  private:
    void complete(bool ok, const QString& result) {
        auto done = std::move(done_);
        cancel();
        if (done)
            done(ok, result);
    }

    void translate_part(qsizetype start, const QString& target, QString result) {
        constexpr qsizetype limit = 4000;
        qsizetype end = std::min(start + limit, original_.size());
        if (end < original_.size()) {
            const auto space = QStringView(original_).sliced(start, limit).lastIndexOf(QLatin1Char(' '));
            if (space > limit / 2)
                end = start + space + 1;
            else if (original_.at(end).isLowSurrogate())
                --end;
        }
        timer_.start();
        auto reply = [this, guard = QPointer(&timer_), request = ++generation_, target, end,
                      result = std::move(result)](bool ok, QString text, QString) mutable {
            if (!guard || generation_ != request)
                return;
            if (!ok || text.trimmed().isEmpty()) {
                complete(false, {});
                return;
            }
            result += text;
            if (end == original_.size()) {
                complete(true, result);
                return;
            }
            if (original_.at(end - 1).isSpace() && !result.back().isSpace())
                result += QLatin1Char(' ');
            translate_part(end, target, std::move(result));
        };
        translate_(original_.mid(start, end - start), target, std::move(reply));
    }

    Translate translate_;
    Done done_;
    QString original_;
    quint64 generation_ = 0;
    QTimer timer_;
};

} // namespace fincept::services
