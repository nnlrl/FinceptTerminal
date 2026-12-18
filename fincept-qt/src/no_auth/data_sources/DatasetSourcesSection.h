#pragma once

#include <QWidget>

class QShowEvent;
class QVBoxLayout;

namespace fincept::no_auth::data_sources {
struct CatalogState;
}

namespace fincept::screens {

class DatasetSourcesSection final : public QWidget {
    Q_OBJECT

  public:
    explicit DatasetSourcesSection(QWidget* parent = nullptr);

  signals:
    void credentials_requested(const QString& key);

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;

  private:
    void show_catalog(const no_auth::data_sources::CatalogState& state);

    quint64 load_generation_ = 0;
    QVBoxLayout* root_ = nullptr;
    QWidget* content_ = nullptr;
};

} // namespace fincept::screens
