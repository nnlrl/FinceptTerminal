#pragma once

#include <QJsonObject>

class QComboBox;

namespace fincept::screens::alt {

// Recognize pasted display names and aliases without changing protocol keys.
QString cash_flow_kind(const QString& raw, bool allow_fee);

// Presentation only. Keep the original response for the raw view and cache.
QString metric_label(const QString& key);
QString analyzer_text(const QString& text);
QJsonObject display_metrics(QJsonObject metrics);

// The translated description may be wider than the form. Keep the selection
// readable without changing the stored CLI option.
void fill_choices(QComboBox* box, const QStringList& options, const QString& selected);

} // namespace fincept::screens::alt
