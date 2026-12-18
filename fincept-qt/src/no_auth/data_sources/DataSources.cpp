#include "no_auth/data_sources/DataSources.h"

#include "storage/repositories/SettingsRepository.h"
#include "storage/secure/SecureStorage.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QUrlQuery>

#include <algorithm>

namespace fincept::no_auth::data_sources {
namespace {

const auto kSelectionCategory = QStringLiteral("public_data");

QString setting_key(const Dataset& dataset) {
    return QStringLiteral("public_data.source.%1.%2").arg(dataset.id, dataset.market);
}

const Source* find_source(const Dataset& dataset, const QString& source_id) {
    const auto it = std::find_if(dataset.sources.cbegin(), dataset.sources.cend(),
                                 [&](const Source& source) { return source.id == source_id; });
    return it == dataset.sources.cend() ? nullptr : &*it;
}

SourceStatus credential_status(const QString& credential) {
    const auto secret = SecureStorage::instance().read(credential);
    if (secret.failed())
        return {Status::CredentialReadError,
                QCoreApplication::translate("DataSources", "Could not read secure storage: %1.").arg(secret.reason())};
    if (!secret.found() || secret.value.trimmed().isEmpty())
        return {Status::MissingKey,
                QCoreApplication::translate("DataSources", "Add %1 in Settings › Credentials.").arg(credential)};
    return {Status::Available, {}};
}

SourceStatus resolve_status(const Source& source, QHash<QString, SourceStatus>* credentials) {
    if (!source.unavailable_reason.isEmpty())
        return {Status::Unavailable,
                QCoreApplication::translate("DatasetCatalog", source.unavailable_reason.toUtf8().constData())};
    if (!source.fetch && !source.stream)
        return {Status::Unavailable, QCoreApplication::translate("DataSources", "This source is not connected.")};
    for (const auto& key : {source.credential, source.additional_credential}) {
        if (key.isEmpty())
            continue;
        const auto status = credentials && credentials->contains(key) ? credentials->value(key)
                                                                      : credential_status(key);
        if (credentials)
            credentials->insert(key, status);
        if (status.status != Status::Available)
            return status;
    }
    return {Status::Available, {}};
}

void route(const QList<Dataset>& markets, const QString& key, const QObject* context, placeholder::Reply reply) {
    const QUrlQuery query{QUrl(key)};
    const QString market = query.queryItemValue(QStringLiteral("market")).trimmed().toLower();
    const auto chosen = market.isEmpty()
                            ? markets.cbegin()
                            : std::find_if(markets.cbegin(), markets.cend(),
                                           [&](const Dataset& row) { return row.market == market; });
    if (chosen == markets.cend()) {
        reply(placeholder::unavailable(QCoreApplication::translate("DataSources", "This market is not supported.")));
        return;
    }
    const auto selection = selected_source(*chosen);
    if (selection.is_err()) {
        reply(placeholder::request_error(
            QCoreApplication::translate("DataSources", "Could not read the saved data source. Try again.")));
        return;
    }
    const auto* source = find_source(*chosen, selection.value());
    if (!source) {
        reply(placeholder::unavailable(
            QCoreApplication::translate("DataSources", "No public source is configured for this dataset.")));
        return;
    }
    const auto status = source_status(*source);
    if (status.status != Status::Available) {
        if (status.status == Status::CredentialReadError)
            reply(placeholder::request_error(status.reason));
        else
            reply(placeholder::unavailable(status.reason, source->id));
        return;
    }
    if (!source->fetch) {
        reply(placeholder::unavailable(
            QCoreApplication::translate("DataSources", "This dataset is delivered over the live market stream."),
            source->id));
        return;
    }
    source->fetch(key, context, [reply = std::move(reply), id = chosen->id, source_id = source->id,
                                 name = source->name](const QJsonDocument& envelope) {
        auto object = envelope.object();
        if (!object.value(QStringLiteral("success")).toBool()) {
            reply(envelope);
            return;
        }
        auto meta = object.value(QStringLiteral("meta")).toObject();
        meta.insert(QStringLiteral("dataset"), id);
        meta.insert(QStringLiteral("source"), source_id);
        if (!meta.contains(QStringLiteral("source_name")))
            meta.insert(QStringLiteral("source_name"), name);
        object.insert(QStringLiteral("meta"), meta);
        reply(QJsonDocument(object));
    });
}

} // namespace

SourceSelections& SourceSelections::instance() {
    static SourceSelections selections;
    return selections;
}

CatalogState read_catalog_state(const QList<Dataset>& datasets) {
    const auto stored = SettingsRepository::instance().get_by_category(kSelectionCategory);
    QHash<QString, QString> selections;
    if (stored.is_ok())
        for (const auto& row : stored.value())
            selections.insert(row.key, row.value);

    CatalogState state{stored.is_ok(), {}};
    state.datasets.reserve(datasets.size());
    QHash<QString, SourceStatus> credentials;
    for (const auto& dataset : datasets) {
        const auto saved = selections.value(setting_key(dataset));
        DatasetState item{find_source(dataset, saved) ? saved : dataset.default_source, {}};
        item.statuses.reserve(dataset.sources.size());
        for (const auto& source : dataset.sources)
            item.statuses.append(resolve_status(source, &credentials));
        state.datasets.append(std::move(item));
    }
    return state;
}

Result<QString> selected_source(const Dataset& dataset) {
    auto value = SettingsRepository::instance().get(setting_key(dataset), dataset.default_source);
    if (value.is_ok() && !find_source(dataset, value.value()))
        return Result<QString>::ok(dataset.default_source);
    return value;
}

Result<void> select_source(const Dataset& dataset, const QString& source_id) {
    if (!find_source(dataset, source_id))
        return Result<void>::err("Unknown data source");
    const auto result = SettingsRepository::instance().set(setting_key(dataset), source_id, kSelectionCategory);
    if (result.is_ok())
        emit SourceSelections::instance().changed(dataset.id, dataset.market);
    return result;
}

SourceStatus source_status(const Source& source) {
    return resolve_status(source, nullptr);
}

void install_catalog(const QList<Dataset>& datasets) {
    QSet<QString> registered;
    for (const auto& dataset : datasets) {
        if (registered.contains(dataset.id))
            continue;
        registered.insert(dataset.id);
        QList<Dataset> markets;
        for (const auto& candidate : datasets)
            if (candidate.id == dataset.id)
                markets.append(candidate);
        placeholder::register_live(dataset.id, [markets = std::move(markets)](const QString& key, const QObject* context,
                                                                              placeholder::Reply reply) {
            route(markets, key, context, std::move(reply));
        });
    }
}

} // namespace fincept::no_auth::data_sources
