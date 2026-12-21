#include "services/news/LocalHeadlineTranslator.h"

#include "core/logging/Logger.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

namespace fincept::services {

LocalHeadlineTranslator::LocalHeadlineTranslator(const QString& python, const QString& script, const QString& runtime,
                                                 QObject* parent)
    : QObject(parent) {
    worker_.setProgram(python);
    worker_.setArguments({"-I", "-S", "-B", "-u", script, runtime});
    worker_.setWorkingDirectory(runtime);
    QProcessEnvironment env;
    for (auto key : {"HOME", "TMPDIR", "PATH", "SystemRoot"})
        if (qEnvironmentVariableIsSet(key))
            env.insert(key, qEnvironmentVariable(key));
    worker_.setProcessEnvironment(env);
    worker_.setStandardErrorFile(QProcess::nullDevice());
    watchdog_.setSingleShot(true);
    cooldown_.setSingleShot(true);
    connect(&watchdog_, &QTimer::timeout, this, [this] { reset(!pending_.isEmpty()); });
    connect(&worker_, &QProcess::readyReadStandardOutput, this, &LocalHeadlineTranslator::drain);
    connect(&worker_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart || error == QProcess::WriteError)
            reset(true);
    });
    connect(&worker_, &QProcess::finished, this, [this] {
        if (!pending_.isEmpty())
            reset(true);
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        pending_.clear();
        reset(false);
    });
}

LocalHeadlineTranslator::~LocalHeadlineTranslator() {
    worker_.disconnect(this);
    if (worker_.state() != QProcess::NotRunning) {
        worker_.kill();
        worker_.waitForFinished(1000);
    }
}

void LocalHeadlineTranslator::translate(const QString& title, const QString& target,
                                        NewsHeadlineService::Reply reply, bool detail) {
    if (cooldown_.isActive()) {
        reply(false, {}, {});
        return;
    }
    if (worker_.state() == QProcess::NotRunning)
        worker_.start();
    if (pending_.isEmpty())
        watchdog_.start(15000);
    const auto id = ++next_id_;
    pending_.insert(id, std::move(reply));
    const QJsonObject input{{"id", id}, {"title", title}, {"target", target}, {"detail", detail}};
    if (worker_.write(QJsonDocument(input).toJson(QJsonDocument::Compact) + '\n') < 0)
        reset(true);
}

void LocalHeadlineTranslator::drain() {
    while (worker_.canReadLine()) {
        const auto result = QJsonDocument::fromJson(worker_.readLine()).object();
        auto reply = pending_.take(result.value("id").toInteger());
        if (!reply)
            continue;
        const QString text = result.value("text").toString().trimmed();
        // Release the model after the last visible headline has been translated.
        watchdog_.start(pending_.isEmpty() ? 120000 : 15000);
        reply(!text.isEmpty(), text, {});
    }
}

void LocalHeadlineTranslator::reset(bool failed) {
    watchdog_.stop();
    auto requests = std::exchange(pending_, {});
    if (failed) {
        cooldown_.start(60000);
        LOG_WARN("NewsHeadlines", "Offline worker unavailable, keeping original text");
    }
    if (worker_.state() != QProcess::NotRunning)
        worker_.kill();
    for (const auto& reply : std::as_const(requests))
        reply(false, {}, {});
}

} // namespace fincept::services
