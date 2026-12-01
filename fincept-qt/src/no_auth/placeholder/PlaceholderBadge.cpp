#include "no_auth/placeholder/PlaceholderBadge.h"

#include "no_auth/placeholder/PlaceholderData.h"
#include "ui/theme/Theme.h"

#include <QHBoxLayout>
#include <QLabel>

namespace fincept::placeholder {

PlaceholderBadge::PlaceholderBadge(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    auto* badge = new QLabel(tr("PLACEHOLDER"), this);
    auto* hint = new QLabel(tr("Example data for display only."), this);
    hint->setWordWrap(true);
    layout->addWidget(badge);
    layout->addWidget(hint, 1);

    const auto refresh_style = [badge, hint]() {
        badge->setStyleSheet(QStringLiteral("QLabel { color: %1; border: 1px solid %1; padding: 1px 5px;"
                                            "font-weight: 700; background: transparent; }")
                                 .arg(ui::colors::WARNING()));
        hint->setStyleSheet(QStringLiteral("QLabel { color: %1; background: transparent; }")
                                .arg(ui::colors::TEXT_SECONDARY()));
    };
    refresh_style();
    connect(&ui::ThemeManager::instance(), &ui::ThemeManager::appearance_settled, this, refresh_style);
    hide();
}

void PlaceholderBadge::set_source(const QString& source) {
    setVisible(is_placeholder(source));
}

} // namespace fincept::placeholder
