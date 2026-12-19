#pragma once

#include <QStringList>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QPushButton;

namespace fincept::screens {

class CompactSettingsList;

class CredentialsSection : public QWidget {
    Q_OBJECT
  public:
    explicit CredentialsSection(QWidget* parent = nullptr);
    void reload();
    void set_filter(const QString& text);
    static QStringList search_terms();

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    struct Editor {
        QList<QLineEdit*> fields;
        QPushButton* save;
        QPushButton* remove;
    };

    void authorize_schwab();
    void build_more_rows();
    void build_row(int index);
    void load_row(int index);
    void update_actions(int index);
    void apply_edits(int index, bool remove);

    QComboBox* nautilus_source_;
    CompactSettingsList* list_;
    QList<Editor> editors_;
};

} // namespace fincept::screens
