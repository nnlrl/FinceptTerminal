#pragma once

#include <QWidget>

class QComboBox;
class QEvent;

namespace fincept::no_auth {

class HarnessPicker : public QWidget {
    Q_OBJECT

  public:
    explicit HarnessPicker(QWidget* parent = nullptr);
    static void open_dialog(QWidget* parent);

  protected:
    void changeEvent(QEvent* event) override;

  private:
    void refresh();
    void select(const QString& id);

    QComboBox* choice_;
    bool consent_pending_ = false;
};

} // namespace fincept::no_auth
