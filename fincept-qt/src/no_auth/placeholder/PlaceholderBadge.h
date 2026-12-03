#pragma once

#include <QWidget>

namespace fincept::placeholder {

/// Add to a panel or tile header, then pass the source of the result it is
/// displaying (meta.source). An empty or live source hides the entire strip.
class PlaceholderBadge final : public QWidget {
    Q_OBJECT

  public:
    explicit PlaceholderBadge(QWidget* parent = nullptr);
    void set_source(const QString& source);
};

} // namespace fincept::placeholder
