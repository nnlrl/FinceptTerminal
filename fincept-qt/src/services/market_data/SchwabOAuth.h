#pragma once

#include <QObject>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QProcessEnvironment;

namespace fincept::schwab {

struct Authorization {
    QUrl url;
    QUrl redirect;
    QString state;
    QString app_binding;
};

/// Schwab Market Data OAuth owned by the desktop, independent of agent strategies.
class OAuth final : public QObject {
    Q_OBJECT

  public:
    using Callback = std::function<void(QString code, QString message)>;

    static OAuth& instance();
    explicit OAuth(QNetworkAccessManager& network, QObject* parent = nullptr);

    static Authorization begin(const QString& redirect_uri);
    void complete(const Authorization& attempt, const QString& callback_uri, Callback done);
    void refresh(Callback done);

    /// Only the status and a short-lived access token leave the desktop.
    static void add_to_environment(QProcessEnvironment& env, bool include_token);

  private:
    void exchange(const QString& binding, const QString& previous_session, QByteArray form, Callback done);
    QNetworkAccessManager& network_;
    QList<Callback> refresh_waiters_;
    bool pending_ = false;
};

} // namespace fincept::schwab
