// CredentialsSection.cpp — grouped provider credentials backed by SecureStorage.
#include "screens/settings/CredentialsSection.h"

#include "core/logging/Logger.h"
#include "screens/settings/CompactSettingsList.h"
#include "screens/settings/CredentialCatalog.h"
#include "screens/settings/SettingsRowHelpers.h"
#include "services/market_data/SchwabOAuth.h"
#include "storage/repositories/SettingsRepository.h"
#include "storage/secure/SecureStorage.h"

#include <QAction>
#include <QDesktopServices>
#include <QGridLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QPointer>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTimer>

namespace fincept::screens {
namespace {

using credential_catalog::providers;
using credential_catalog::text;
enum CredentialState { Configured, Missing, Partial, ReadError };

QStringList provider_terms(const credential_catalog::Provider& provider) {
    QStringList terms{provider.name, provider.category, provider.description, text(provider.category),
                      text(provider.description)};
    for (const auto& field : provider.fields) {
        terms << field.key << QStringLiteral("%1 %2").arg(provider.name, text(field.label));
        if (field.previous_name)
            terms << field.previous_name << CredentialsSection::tr(field.previous_name);
    }
    return terms;
}

} // namespace

CredentialsSection::CredentialsSection(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 12);
    root->setSpacing(10);
    auto* heading = new QHBoxLayout;
    auto* title = new QLabel(tr("API CREDENTIALS"));
    title->setStyleSheet(settings_styles::section_title_ss());
    title->setWordWrap(true);
    heading->addWidget(title);
    auto* label = new QLabel(tr("Default Nautilus historical data source"));
    label->setWordWrap(true);
    label->setStyleSheet(settings_styles::label_ss());
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    heading->addWidget(label, 1);
    nautilus_source_ = new SettingsSourceCombo;
    label->setBuddy(nautilus_source_);
    nautilus_source_->addItem(tr("Require a source"), QString{});
    nautilus_source_->addItem(tr("Alpaca"), QStringLiteral("alpaca"));
    nautilus_source_->addItem(tr("Schwab"), QStringLiteral("schwab"));
    nautilus_source_->addItem(tr("Yahoo Finance (daily)"), QLatin1String(nautilus_data::kDefaultSource));
    nautilus_source_->setStyleSheet(settings_styles::combo_ss());
    heading->addWidget(nautilus_source_);
    root->addLayout(heading);
    connect(nautilus_source_, &QComboBox::activated, this, [this](int index) {
        const auto saved = SettingsRepository::instance().set(QLatin1String(nautilus_data::kDefaultSourceSetting),
            nautilus_source_->itemData(index).toString(), QStringLiteral("credentials"));
        if (saved.is_err()) {
            reload();
            QMessageBox::warning(this, tr("Settings"), tr("Could not save the default Nautilus data source."));
        }
    });
    auto* info = new QLabel(tr("API keys are encrypted (AES-256-GCM) before they are stored on this machine "
                               "and are never written to disk in plain text."));
    info->setStyleSheet(settings_styles::label_ss());
    info->setWordWrap(true);
    root->addWidget(info);
    list_ = new CompactSettingsList(tr("Search providers, uses or key names…"),
        {tr("Configured"), tr("Not configured"), tr("Incomplete"), tr("Read error")}, this);
    root->addWidget(list_, 1);
    build_more_rows();
}

void CredentialsSection::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    reload();
}

void CredentialsSection::build_more_rows() {
    // Bound work per event-loop turn, even with the generated connector catalog.
    const int end = qMin<int>(editors_.size() + (editors_.isEmpty() ? 14 : 6), providers().size());
    while (editors_.size() < end)
        build_row(editors_.size());
    const bool more = editors_.size() < providers().size();
    list_->set_loading(more);
    if (more)
        QTimer::singleShot(0, this, &CredentialsSection::build_more_rows);
}

void CredentialsSection::build_row(int index) {
    const auto& provider = providers().at(index);
    const auto name = QString::fromUtf8(provider.name);
    auto& row = list_->add_row(text(provider.category), name, text(provider.description),
                               provider_terms(provider).join(' '));
    auto* inputs = new QGridLayout;
    inputs->setSpacing(5);
    row.editor->addLayout(inputs, 1);
    auto* save_btn = new QPushButton(tr("Save"));
    save_btn->setObjectName(QStringLiteral("credSave"));
    save_btn->setProperty("fincept_agent_risk", "account");
    save_btn->setAccessibleName(tr("Save %1 API key").arg(name));
    auto* remove_btn = new QPushButton;
    remove_btn->setObjectName(QStringLiteral("credRemove"));
    remove_btn->setProperty("fincept_agent_risk", "account");
    remove_btn->setIcon(ui::theme_icon(ui::ThemeGlyph::Trash));
    remove_btn->setToolTip(tr("Remove all saved fields for %1").arg(name));
    remove_btn->setAccessibleName(remove_btn->toolTip());
    auto policy = remove_btn->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    remove_btn->setSizePolicy(policy);
    editors_.append(Editor{{}, save_btn, remove_btn});
    for (const auto& spec : provider.fields) {
        auto* field = new QLineEdit;
        field->setObjectName(QStringLiteral("credField"));
        field->setProperty("fincept_secret", true);
        field->setEchoMode(QLineEdit::Password);
        field->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
        field->setDragEnabled(false);
        field->setAcceptDrops(false);
        field->setAccessibleName(name + ' ' + text(spec.label));
        const int slot = editors_.last().fields.size();
        inputs->addWidget(field, slot / 2, slot % 2);
        editors_.last().fields.append(field);
        // Only a pending edit can be revealed. Stored values never enter the widget.
        auto* reveal = field->addAction(ui::theme_icon(ui::ThemeGlyph::Eye), QLineEdit::TrailingPosition);
        reveal->setCheckable(true);
        reveal->setEnabled(false);
        reveal->setToolTip(tr("Show or hide pending input"));
        connect(reveal, &QAction::toggled, field, [field](bool show) {
            field->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        });
        connect(field, &QLineEdit::textChanged, this, [this, index, reveal](const QString& value) {
            reveal->setEnabled(!value.isEmpty());
            if (value.isEmpty())
                reveal->setChecked(false);
            update_actions(index);
        });
        connect(field, &QLineEdit::editingFinished, reveal, [reveal] { reveal->setChecked(false); });
        connect(field, &QLineEdit::returnPressed, save_btn, &QPushButton::click);
    }
    if (provider.fields.last().key == QLatin1String(nautilus_data::kSchwabSecret)) {
        auto* authorize_btn = new QPushButton(tr("Sign in to Schwab"));
        authorize_btn->setProperty("fincept_agent_risk", "account");
        row.editor->addWidget(authorize_btn);
        connect(authorize_btn, &QPushButton::clicked, this, &CredentialsSection::authorize_schwab);
    }
    row.editor->addWidget(save_btn);
    row.editor->addWidget(remove_btn);
    connect(save_btn, &QPushButton::clicked, this, [this, index] { apply_edits(index, false); });
    connect(remove_btn, &QPushButton::clicked, this, [this, index] { apply_edits(index, true); });
    load_row(index);
}

void CredentialsSection::update_actions(int index) {
    const auto& editor = editors_.at(index);
    bool changed = false;
    for (auto* field : editor.fields)
        changed |= !field->text().trimmed().isEmpty();
    editor.save->setEnabled(changed);
}

void CredentialsSection::load_row(int index) {
    const auto& editor = editors_.at(index);
    const auto& specs = providers().at(index).fields;
    int configured = 0;
    QStringList errors;
    for (int i = 0; i < specs.size(); ++i) {
        const auto& spec = specs.at(i);
        auto* field = editor.fields.at(i);
        const auto result = SecureStorage::instance().read(spec.key);
        field->clear();
        const bool stored = result.found() && !result.value.trimmed().isEmpty();
        configured += stored;
        const auto label = text(spec.label);
        field->setPlaceholderText(stored ? QStringLiteral("••••••  ") + label : label);
        field->setEnabled(!result.failed());
        if (result.failed())
            errors << label + QStringLiteral(" — ") + settings_helpers::secret_reason(result);
        field->setToolTip(result.failed() ? errors.last() : field->accessibleName() + '\n' + spec.key);
    }
    editor.remove->setVisible(configured || !errors.isEmpty());
    editor.remove->setEnabled(errors.isEmpty());
    editor.remove->setToolTip(errors.isEmpty() ? editor.remove->accessibleName() : errors.join('\n'));
    if (!errors.isEmpty())
        list_->set_status(index, ReadError, ui::colors::WARNING());
    else if (configured == specs.size())
        list_->set_status(index, Configured, ui::colors::SUCCESS());
    else if (configured)
        list_->set_status(index, Partial, ui::colors::WARNING());
    else
        list_->set_status(index, Missing, ui::colors::TEXT_SECONDARY());
    editor.save->setToolTip(errors.isEmpty() ? tr("Blank fields keep their saved values.") : errors.join('\n'));
    update_actions(index);
}

void CredentialsSection::apply_edits(int index, bool remove) {
    const auto& provider = providers().at(index);
    if (remove && QMessageBox::question(this, tr("Remove Credential"),
            tr("Remove all saved fields for %1? You will need to enter them again.").arg(provider.name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QMap<QString, QString> writes;
    QStringList removals;
    for (int i = 0; i < provider.fields.size(); ++i) {
        const auto& key = provider.fields.at(i).key;
        if (remove) {
            removals.append(key);
        } else {
            const auto value = editors_.at(index).fields.at(i)->text().trimmed();
            if (!value.isEmpty())
                writes.insert(key, value);
        }
    }
    const auto result = SecureStorage::instance().update_group(writes, removals);
    if (result.is_err()) {
        QMessageBox::warning(this, tr("API CREDENTIALS"), remove ? tr("Clear failed") : tr("Save failed"));
        return;
    }
    for (const auto& key : removals)
        LOG_AUDIT("Credentials", "Credential removed", {{"name", key}});
    for (const auto& key : writes.keys())
        LOG_AUDIT("Credentials", "Credential saved", {{"name", key}});
    load_row(index);
    list_->refresh();
}

void CredentialsSection::reload() {
    const auto source = SettingsRepository::instance().get(
        QLatin1String(nautilus_data::kDefaultSourceSetting), QLatin1String(nautilus_data::kDefaultSource),
        SettingsRepository::EmptyValue::Preserve);
    const QSignalBlocker block(nautilus_source_);
    nautilus_source_->setEnabled(source.is_ok());
    nautilus_source_->setCurrentIndex(source.is_ok() ? nautilus_source_->findData(source.value()) : -1);
    for (int i = 0; i < editors_.size(); ++i)
        load_row(i);
    list_->refresh();
}

void CredentialsSection::set_filter(const QString& query) {
    list_->set_filter(query);
}

QStringList CredentialsSection::search_terms() {
    QStringList terms;
    for (const auto& provider : providers())
        terms.append(provider_terms(provider));
    return terms;
}

void CredentialsSection::authorize_schwab() {
    bool accepted = false;
    const auto redirect = QInputDialog::getText(this, tr("Sign in to Schwab"),
        tr("Enter the HTTPS loopback callback URL registered in the Schwab developer portal."),
        QLineEdit::Normal, QStringLiteral("https://127.0.0.1"), &accepted);
    if (!accepted)
        return;
    const auto authorization = schwab::OAuth::begin(redirect.trimmed());
    if (authorization.url.isEmpty()) {
        QMessageBox::warning(this, tr("Schwab Authorization"),
            tr("Save the Schwab app key and secret and enter a valid HTTPS loopback callback URL."));
        return;
    }
    if (!QDesktopServices::openUrl(authorization.url)) {
        QMessageBox::warning(this, tr("Schwab Authorization"), tr("Could not open the Schwab sign-in page."));
        return;
    }
    const auto callback = QInputDialog::getText(this, tr("Complete Schwab Sign-In"),
        tr("After sign-in and consent, copy the full callback URL from your browser address bar. "
           "The loopback page can show a connection error. Paste the URL here."),
        QLineEdit::Password, {}, &accepted);
    if (!accepted)
        return;
    schwab::OAuth::instance().complete(authorization, callback.trimmed(),
        [self = QPointer(this)](const QString& code, const QString& message) {
            if (!self)
                return;
            if (code.isEmpty()) {
                QMessageBox::information(self, tr("Schwab Authorization"),
                    tr("Schwab Market Data authorization saved."));
            } else {
                // OAuth::complete supplies local diagnostics, not the callback URL or provider response.
                QMessageBox::warning(self, tr("Schwab Authorization"), tr(message.toUtf8().constData()));
            }
        });
}

} // namespace fincept::screens
