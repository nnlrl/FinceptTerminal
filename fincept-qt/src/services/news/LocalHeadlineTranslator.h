#pragma once

#include "services/news/NewsHeadlineService.h"

#include <QProcess>
#include <QTimer>

namespace fincept::services {

/// A single lazy, serial MLX worker. The headline queue owns concurrency, consent and cache policy.
class LocalHeadlineTranslator final : public QObject {
  public:
    LocalHeadlineTranslator(const QString& python, const QString& script, const QString& runtime, QObject* parent);
    ~LocalHeadlineTranslator() override;
    void translate(const QString& title, const QString& target, NewsHeadlineService::Reply reply,
                   bool detail = false);

  private:
    void drain();
    void reset(bool failed);

    QProcess worker_;
    QTimer watchdog_;
    QTimer cooldown_;
    QHash<qint64, NewsHeadlineService::Reply> pending_;
    qint64 next_id_ = 0;
};

} // namespace fincept::services
