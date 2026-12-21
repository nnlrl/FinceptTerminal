#pragma once

#include "services/maritime/GeocodingTypes.h"
#include "services/maritime/MaritimePortTypes.h"

#include <QCompleter>
#include <QHash>
#include <QStandardItemModel>

namespace fincept::screens::maritime_completion {

inline QString name(const services::maritime::GeoPlace& place) { return place.display_name; }
inline QString name(const services::maritime::PortRecord& port) { return port.name; }

inline QString location(const services::maritime::GeoPlace& p) {
    return QStringLiteral("%1,%2 → %3,%4").arg(p.min_lat).arg(p.min_lng).arg(p.max_lat).arg(p.max_lng);
}

inline QString location(const services::maritime::PortRecord& p) {
    return QStringLiteral("%1 %2,%3").arg(p.locode.isEmpty() ? p.country : p.locode).arg(p.latitude).arg(p.longitude);
}

// A name is a search string, never a key. Keep the full record on the popup
// index, independently of the filtered popup order and the sorted results table.
inline constexpr int kNameRole = Qt::UserRole + 1;

template <typename Record>
void populate(QStandardItemModel& model, const QVector<Record>& records) {
    model.clear();
    QHash<QString, int> counts;
    for (const auto& record : records)
        ++counts[name(record)];
    for (const auto& record : records) {
        const auto title = name(record);
        const auto label = counts.value(title) > 1 ? title + QStringLiteral(" · ") + location(record) : title;
        auto* item = new QStandardItem(label);
        item->setToolTip(label);
        item->setData(title, kNameRole);
        item->setData(QVariant::fromValue(record), Qt::UserRole);
        model.appendRow(item);
    }
}

template <typename Record, typename Pick>
void on_pick(QCompleter* completer, QObject* context, Pick pick) {
    completer->setCompletionRole(kNameRole);
    QObject::connect(completer, qOverload<const QModelIndex&>(&QCompleter::activated), context,
                     [pick](const QModelIndex& index) {
                         const auto data = index.data(Qt::UserRole);
                         if (data.canConvert<Record>())
                             pick(data.value<Record>());
                     });
}

} // namespace fincept::screens::maritime_completion
