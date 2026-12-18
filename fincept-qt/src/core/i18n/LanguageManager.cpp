#include "core/i18n/LanguageManager.h"

#include "core/logging/Logger.h"
#include "storage/repositories/SettingsRepository.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

namespace fincept::i18n {

namespace {
constexpr const char* kSettingsKey = "general.language";
constexpr const char* kDefaultCode = "zh_CN";
} // namespace

LanguageManager& LanguageManager::instance() {
    static LanguageManager mgr;
    return mgr;
}

QStringList LanguageManager::supported_languages() {
    return {QStringLiteral("en"),    QStringLiteral("zh_CN"), QStringLiteral("zh_HK"), QStringLiteral("zh_TW"),
            QStringLiteral("id_ID"), QStringLiteral("vi_VN"), QStringLiteral("tr_TR"), QStringLiteral("de_DE"),
            QStringLiteral("pt_BR"), QStringLiteral("es_ES"), QStringLiteral("fr_FR"), QStringLiteral("it_IT")};
}

QString LanguageManager::native_name(const QString& code) {
    if (code == QLatin1String("en"))
        return QStringLiteral("English");
    if (code == QLatin1String("zh_CN"))
        return QString::fromUtf8("\xe7\xae\x80\xe4\xbd\x93\xe4\xb8\xad\xe6\x96\x87"); // 简体中文
    if (code == QLatin1String("zh_HK"))
        return QString::fromUtf8(
            "\xe7\xb9\x81\xe9\xab\x94\xe4\xb8\xad\xe6\x96\x87 (\xe9\xa6\x99\xe6\xb8\xaf)"); // 繁體中文 (香港)
    if (code == QLatin1String("zh_TW"))
        return QString::fromUtf8(
            "\xe7\xb9\x81\xe9\xab\x94\xe4\xb8\xad\xe6\x96\x87 (\xe5\x8f\xb0\xe7\x81\xa3)"); // 繁體中文 (台灣)
    if (code == QLatin1String("id_ID"))
        return QStringLiteral("Bahasa Indonesia");
    if (code == QLatin1String("vi_VN"))
        return QString::fromUtf8("Ti\xe1\xba\xbfng Vi\xe1\xbb\x87t"); // Tiếng Việt
    if (code == QLatin1String("tr_TR"))
        return QString::fromUtf8("T\xc3\xbcrk\xc3\xa7"
                                 "e"); // Türkçe
    if (code == QLatin1String("de_DE"))
        return QStringLiteral("Deutsch");
    if (code == QLatin1String("pt_BR"))
        return QString::fromUtf8("Portugu\xc3\xaas (Brasil)"); // Português (Brasil)
    if (code == QLatin1String("es_ES"))
        return QString::fromUtf8("Espa\xc3\xb1ol"); // Español
    if (code == QLatin1String("fr_FR"))
        return QString::fromUtf8("Fran\xc3\xa7"
                                 "ais"); // Français
    if (code == QLatin1String("it_IT"))
        return QStringLiteral("Italiano");
    return code;
}

void LanguageManager::use_startup_language() {
    apply_language(QString::fromLatin1(kDefaultCode));
}

void LanguageManager::initialize() {
    // Read the persisted preference. If it's set (even to "en"), respect it
    // — the user has made an explicit choice we should not override.
    const auto r = SettingsRepository::instance().get(QString::fromLatin1(kSettingsKey), QString());
    // A read error is not "no preference" — the stored language is unknown, so
    // whatever we fall back to must stay session-local.
    const bool read_failed = r.is_err();
    if (read_failed) {
        LOG_ERROR("i18n", QString("settings read failed for '%1' — applying the default language for this session "
                                  "only, leaving the stored value untouched: %2")
                              .arg(QString::fromLatin1(kSettingsKey), QString::fromStdString(r.error())));
    }
    apply_language(read_failed || r.value().isEmpty() ? QString::fromLatin1(kDefaultCode) : r.value());
}

void LanguageManager::set_language(const QString& code) {
    // Only explicit changes create a preference. A failed startup read must never
    // replace the user's choice, even if the database is writable again.
    SettingsRepository::instance().set(QString::fromLatin1(kSettingsKey), code, QStringLiteral("general"));
    apply_language(code);
}

void LanguageManager::apply_language(const QString& code) {
    // No-op if already active. We still flow through the rest of the function
    // on a "different translator load" path (e.g. retry after a missing .qm).
    if (code == current_code_ && translator_) {
        return;
    }

    if (translator_) {
        QCoreApplication::removeTranslator(translator_);
        delete translator_;
        translator_ = nullptr;
    }

    if (qt_base_) {
        QCoreApplication::removeTranslator(qt_base_);
        delete qt_base_;
        qt_base_ = nullptr;
    }

    // English is the source language — no .qm shipped. Removing the previous
    // translator is enough to fall back to the in-source strings.
    if (code != QLatin1String("en")) {
        // Standard dialogs, buttons and edit menus have their own Qt catalog.
        auto* base = new QTranslator(qApp);
        const QString name = QStringLiteral("qtbase_%1.qm").arg(code);
        if (base->load(QStringLiteral(":/i18n/") + name) ||
            base->load(name, QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
            QCoreApplication::installTranslator(base);
            qt_base_ = base;
        } else {
            delete base;
        }
        auto* t = new QTranslator(qApp);
        const QString resource_path = QStringLiteral(":/i18n/fincept_%1.qm").arg(code);
        if (t->load(resource_path)) {
            QCoreApplication::installTranslator(t);
            translator_ = t;
            LOG_DEBUG("i18n", QStringLiteral("Installed translator: %1").arg(code));
        } else {
            LOG_WARN("i18n", QStringLiteral("Failed to load translator %1 from %2 — falling back to English")
                                 .arg(code, resource_path));
            delete t;
        }
    }

    current_code_ = code;
    QLocale::setDefault(QLocale(code));

    emit language_changed(code);
}

} // namespace fincept::i18n
