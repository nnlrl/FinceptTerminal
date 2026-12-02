#include "no_auth/placeholder/PlaceholderBadge.h"

#include "no_auth/placeholder/PlaceholderData.h"
#include "ui/theme/Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>

namespace fincept::placeholder {

PlaceholderBadge::PlaceholderBadge(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    auto* badge = new QLabel(tr("PLACEHOLDER"), this);
    auto* hint = new QLabel(tr("Example data for display only."), this);
    hint->setWordWrap(true);
    layout->addWidget(badge);
    layout->addWidget(hint, 1);

    const auto refresh_style = [this, layout, badge, hint]() {
        const int horizontal = qMax(0, style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing, nullptr, this));
        const int vertical = qMax(0, style()->pixelMetric(QStyle::PM_LayoutVerticalSpacing, nullptr, this));
        layout->setContentsMargins(horizontal, vertical / 2, horizontal, vertical / 2);
        badge->setFont(ui::fonts::font(-1, QFont::Bold));
        badge->setStyleSheet(QStringLiteral("QLabel { color: %1; border: 1px solid %1; padding: %2px %3px;"
                                            "background: transparent; }")
                                 .arg(ui::colors::WARNING())
                                 .arg(vertical / 4)
                                 .arg(horizontal / 2));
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
