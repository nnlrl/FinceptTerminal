#pragma once

#include "no_auth/data_sources/DataSources.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace fincept::screens {

class CompactSettingsList;

class DatasetSourcesSection final : public QWidget {
    Q_OBJECT

  public:
    explicit DatasetSourcesSection(QWidget* parent = nullptr);

  signals:
    void credentials_requested(const QString& key);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    struct Editor {
        QComboBox* source;
        QLabel* note;
        QPushButton* credentials;
    };

    void add_dataset(int index);
    void display_selection(int index);
    void update_summary();

    quint64 load_generation_ = 0;
    CompactSettingsList* list_;
    QLabel* summary_;
    QList<Editor> editors_;
    no_auth::data_sources::CatalogState state_{};
};

} // namespace fincept::screens
