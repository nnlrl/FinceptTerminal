#pragma once

#include <QJsonDocument>
#include <QString>

#include <functional>

class QObject;

namespace fincept::placeholder {

using Reply = std::function<void(const QJsonDocument& envelope)>;

/// A live provider receives the caller's request key unchanged (for /data,
/// canonical path and query). Invoke reply once, on the application thread,
/// with the same success/error envelope and the provider's own meta.source.
using LiveFn = std::function<void(const QString& request_key, const QObject* context, Reply reply)>;

/// Call on the application thread. Replies are always queued, including
/// synchronous live completions. A destroyed context suppresses delivery;
/// nullptr means the callback has no context lifetime constraint. An
/// unregistered dataset returns an unavailable envelope.
/// Dataset IDs are unique across the data, macro and geo packs.
/// Successful replies carry object-valued data and meta. meta.source is the
/// machine identifier; meta.source_name is display text. Pack adapters keep
/// the source at meta.source in AutoLoadPane payloads and remembered results.
/// Failures carry success:false and a message in the same envelope.
void answer(const QString& dataset_id, const QString& request_key, const QObject* context, Reply reply);

/// Register or replace a dataset's live provider on the application thread.
/// An empty provider removes the registration. Live failures are passed through.
void register_live(const QString& dataset_id, LiveFn fn);

/// Source selection failures are distinct from retryable request errors.
QJsonDocument unavailable(const QString& reason, const QString& source = {});
QJsonDocument request_error(const QString& message);

bool is_placeholder(const QString& source);
QString marker_text();

} // namespace fincept::placeholder
