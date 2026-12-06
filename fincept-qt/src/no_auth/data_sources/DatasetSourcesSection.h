#pragma once

#include <QWidget>

class QShowEvent;
class QVBoxLayout;

namespace fincept::screens {

class DatasetSourcesSection final : public QWidget {
    Q_OBJECT

  public:
    explicit DatasetSourcesSection(QWidget* parent = nullptr);

  signals:
    void credentials_requested(const QString& key);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    QVBoxLayout* root_ = nullptr;
    QWidget* content_ = nullptr;
};

} // namespace fincept::screens
