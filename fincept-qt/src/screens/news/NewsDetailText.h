#pragma once

#include <QTimer>
#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;

namespace fincept::services {
struct NewsArticle;
}

namespace fincept::screens {

/// Only the displayed publisher text is eligible for manual translation.
/// Headline pairing and its feed permissions are independent.
class NewsDetailText final : public QWidget {
    Q_OBJECT
  public:
    using Reply = std::function<void(bool, QString, QString)>;
    using Translate = std::function<void(const QString&, const QString&, Reply)>;

    NewsDetailText(Translate translate, std::function<QString()> language, QWidget* parent = nullptr,
                   int timeout_ms = 25000);
    void set_article(const services::NewsArticle& article);

  protected:
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    void show_original();
    void translate();
    void translate_part(qsizetype start, const QString& target, QString result);
    void fail();

    Translate translate_;
    std::function<QString()> language_;
    QLabel* text_;
    QPushButton* action_;
    QTimer timeout_;
    quint64 generation_ = 0;
    QString original_;
    bool translated_ = false;
};

} // namespace fincept::screens
