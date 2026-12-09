#pragma once

#include "core/result/Result.h"
#include "no_auth/placeholder/PlaceholderData.h"

#include <QList>
#include <QObject>

namespace fincept::no_auth::data_sources {

struct Source {
    QString id;
    QString name;
    QString credential;
    QString unavailable_reason;
    placeholder::LiveFn fetch;
    QString additional_credential = {};
    bool stream = false;
};

struct Dataset {
    QString id;
    QString group;
    QString name;
    QString market;
    QString market_name;
    QString default_source;
    QList<Source> sources;
};

enum class Status { Available, MissingKey, Unavailable, CredentialReadError };

struct SourceStatus {
    Status status;
    QString reason;
};

struct DatasetState {
    QString selection;
    QList<SourceStatus> statuses;
};

struct CatalogState {
    bool selections_read;
    QList<DatasetState> datasets;
};

class SourceSelections : public QObject {
    Q_OBJECT

  public:
    static SourceSelections& instance();

  signals:
    void changed(const QString& dataset, const QString& market);

  private:
    SourceSelections() = default;
};

const QList<Dataset>& catalog();
CatalogState read_catalog_state(const QList<Dataset>& datasets);
Result<QString> selected_source(const Dataset& dataset);
Result<void> select_source(const Dataset& dataset, const QString& source_id);
SourceStatus source_status(const Source& source);

/// Install the dataset routes before any no-auth producer starts. Each request
/// resolves the current stored choice and credential state.
void install_catalog(const QList<Dataset>& datasets);

} // namespace fincept::no_auth::data_sources
