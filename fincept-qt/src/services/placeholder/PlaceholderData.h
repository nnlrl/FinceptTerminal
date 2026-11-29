#pragma once
// PlaceholderData — fork-owned (not upstream). PROTOTYPE for NNL-125, not built.
//
// While FINCEPT_NO_AUTH is on, every panel that used the Fincept backend is answered
// from here instead of api.fincept.in. One answer per dataset id ("calendar.earnings",
// "rates.treasury", "econ.upcoming_events", ...), in the SAME envelope the backend
// sends, so parsers and panels stay untouched:
//
//   { success, data:{...}, meta:{ source:"placeholder", source_name:"PLACEHOLDER DATA …" } }
//
// Two kinds of answer, chosen per dataset:
//   * Sample — a JSON resource :/placeholder/<dataset_id>.json (fincept-qt/resources/
//     placeholder/), with "@D+3" style tokens turned into dates relative to today so a
//     calendar asked for "next 14 days" is never empty.
//   * Live   — a real public source registered with register_live() (NNL-127). It
//     answers with its own meta.source, so the placeholder marker disappears for that
//     dataset only; nothing in the panel changes.
//
// The marker rides in meta.source / meta.source_name: every /data/* panel already
// prints FinceptDataService::freshness_text(), which includes source_name.

#include <QJsonDocument>
#include <QObject>
#include <QString>

#include <functional>

namespace fincept::placeholder {

inline constexpr const char* kSourceId = "placeholder";

using Reply = std::function<void(const QJsonDocument& envelope)>;
/// A live source: answer `request_key` (path + sorted query) later, on the GUI thread.
using LiveFn = std::function<void(const QString& request_key, const QObject* context, Reply reply)>;

/// Answer `dataset_id` / `request_key` — live source if registered, else the sample.
/// Always asynchronous (callers set "loading" after asking).
void answer(const QString& dataset_id, const QString& request_key, const QObject* context, Reply reply);

/// NNL-127 entry point: swap one dataset from sample to a real source.
void register_live(const QString& dataset_id, LiveFn fn);

bool is_placeholder(const QString& meta_source);
QString marker_text(); ///< "PLACEHOLDER DATA — sample, not real"

} // namespace fincept::placeholder
