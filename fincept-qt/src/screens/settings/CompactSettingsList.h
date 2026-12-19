#pragma once
// Shared, scrollable settings rows. The toolbar stays visible as the list scrolls.
#include "screens/settings/SettingsStyles.h"
#include "ui/widgets/ThemeIcon.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

namespace fincept::screens {

// Keep the affordance visible even when the application stylesheet hides native arrows.
class SettingsSourceCombo final : public QComboBox {
  protected:
    void paintEvent(QPaintEvent* event) override {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        const auto glyph = count() == 1 ? ui::ThemeGlyph::Lock : ui::ThemeGlyph::ChevronDown;
        ui::theme_icon(glyph).paint(&painter, isRightToLeft() ? 5 : width() - 21, (height() - 15) / 2, 15, 15);
    }
    // Scrolling the list must not silently change a persisted source.
    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};

class CompactSettingsList final : public QWidget {
  public:
    struct Row {
        QWidget* widget;
        QBoxLayout* columns;
        QLabel* description;
        QLabel* badge;
        QHBoxLayout* editor;
        QString search;
        int group;
        int status = -1;
    };

    CompactSettingsList(const QString& placeholder, const QStringList& statuses, QWidget* parent)
        : QWidget(parent) {
        using namespace ui::colors;
        setStyleSheet(QString(
            "QFrame#settingRow{background:%1;border:0;border-bottom:1px solid %2;}"
            "QFrame#settingRow[alternate=true]{background:%11;}"
            "QLabel#marketTag{background:%6;border:1px solid %8;padding:0 5px;}"
            "QComboBox::down-arrow{image:none;}"
            "QFrame#settingRow:hover{background:%3;}"
            "QLabel{background:transparent;border:none;color:%4;}"
            "QLabel#settingName{color:%5;font-weight:600;}"
            "QPushButton#settingGroup{background:%6;color:%7;border:none;text-align:left;"
            "padding:7px 10px;font-weight:700;}"
            "QPushButton#settingGroup:hover{background:%3;}"
            "QLineEdit,QComboBox{background:%1;color:%5;border:1px solid %8;padding:4px 7px;min-height:20px;}"
            "QLineEdit:focus,QComboBox:focus{border-color:%7;}"
            "QPushButton{background:%6;color:%5;border:1px solid %8;padding:4px 9px;min-height:20px;}"
            "QPushButton:hover{border-color:%7;}"
            "QPushButton#credSave:enabled{background:%7;color:%9;border:none;font-weight:600;}"
            "QPushButton:disabled{color:%4;border-color:%2;}"
            "QPushButton#credRemove{padding:4px 5px;border:none;background:transparent;}"
            "QPushButton#credRemove:hover{color:%10;}"
            "QScrollArea{border:0;}")
            .arg(BG_SURFACE(), BORDER_DIM(), BG_HOVER(), TEXT_SECONDARY(), TEXT_PRIMARY(),
                 BG_RAISED(), AMBER(), BORDER_MED(), TEXT_ON_ACCENT(), DANGER(), BG_BASE()));

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(12);
        toolbar_ = new QBoxLayout(QBoxLayout::LeftToRight);
        search_ = new QLineEdit;
        search_->setPlaceholderText(placeholder);
        search_->setAccessibleName(placeholder);
        search_->setClearButtonEnabled(true);
        search_->addAction(ui::theme_icon(ui::ThemeGlyph::Search), QLineEdit::LeadingPosition);
        toolbar_->addWidget(search_, 1);
        auto* filters = new QHBoxLayout;
        category_ = new SettingsSourceCombo;
        category_->addItem(QCoreApplication::translate("CompactSettingsList", "All categories"));
        category_->setAccessibleName(category_->itemText(0));
        category_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        status_ = new SettingsSourceCombo;
        status_->addItem(QCoreApplication::translate("CompactSettingsList", "All statuses"));
        status_->setAccessibleName(status_->itemText(0));
        status_->addItems(statuses);
        toggle_ = new QPushButton;
        filters->addWidget(category_);
        filters->addWidget(status_);
        filters->addWidget(toggle_);
        toolbar_->addLayout(filters);
        root->addLayout(toolbar_);

        scroll_ = new QScrollArea;
        scroll_->setWidgetResizable(true);
        auto* page = new QWidget;
        groups_layout_ = new QVBoxLayout(page);
        groups_layout_->setContentsMargins(0, 0, 0, 0);
        groups_layout_->setSpacing(0);
        empty_ = new QLabel(QCoreApplication::translate("CompactSettingsList", "No matching items."));
        empty_->setAlignment(Qt::AlignCenter);
        empty_->setMargin(18);
        groups_layout_->addWidget(empty_);
        groups_layout_->addStretch();
        scroll_->setWidget(page);
        root->addWidget(scroll_, 1);

        connect(search_, &QLineEdit::textChanged, this, &CompactSettingsList::filter_changed);
        connect(category_, &QComboBox::currentIndexChanged, this, &CompactSettingsList::filter_changed);
        connect(status_, &QComboBox::currentIndexChanged, this, &CompactSettingsList::filter_changed);
        connect(toggle_, &QPushButton::clicked, this, [this] {
            for (auto& group : groups_)
                if (group.count)
                    group.open = !any_open_;
            refresh();
        });
        refresh();
    }

    Row& add_row(const QString& category, const QString& title, const QString& description,
                 const QString& keywords, const QString& market = {}) {
        const bool dataset = !market.isEmpty();
        int index = category_->findText(category) - 1;
        if (index < 0) {
            index = groups_.size();
            category_->addItem(category);
            auto* button = new QPushButton;
            button->setObjectName(QStringLiteral("settingGroup"));
            button->setCursor(Qt::PointingHandCursor);
            auto* body = new QVBoxLayout;
            body->setSpacing(0);
            groups_layout_->insertWidget(index * 2, button);
            groups_layout_->insertLayout(index * 2 + 1, body);
            groups_.append({category, button, body});
            connect(button, &QPushButton::clicked, this, [this, index] {
                groups_[index].open = !groups_[index].open;
                refresh();
            });
        }
        auto* frame = new QFrame;
        frame->setObjectName(QStringLiteral("settingRow"));
        frame->setProperty("alternate", groups_[index].body->count() % 2 != 0);
        auto* columns = new QBoxLayout(direction(), frame);
        columns->setContentsMargins(12, 6, 12, 6);
        columns->setSpacing(10);
        auto* name = new QLabel(title);
        name->setObjectName(QStringLiteral("settingName"));
        name->setWordWrap(true);
        auto* badge = new QLabel;
        auto* identity = new QHBoxLayout;
        identity->addWidget(name);
        if (dataset) {
            auto* tag = new QLabel(market);
            tag->setObjectName(QStringLiteral("marketTag"));
            tag->setWordWrap(true);
            identity->addWidget(tag, 0, Qt::AlignVCenter);
        } else {
            identity->addWidget(badge);
        }
        identity->addStretch();
        auto* note = new QLabel(description);
        note->setWordWrap(true);
        note->setTextFormat(Qt::PlainText);
        auto* editor = new QHBoxLayout;
        editor->setSpacing(6);
        columns->addLayout(identity, dataset ? 26 : 23);
        columns->addWidget(note, dataset ? 31 : 27);
        auto* actions = new QHBoxLayout;
        actions->addLayout(editor, 1);
        if (dataset) {
            int status_width = 0;
            for (int i = 1; i < status_->count(); ++i) {
                const auto label = QStringLiteral("● ") + status_->itemText(i);
                status_width = qMax(status_width, fontMetrics().horizontalAdvance(label));
            }
            badge->setMinimumWidth(status_width + 4);
            actions->addWidget(badge);
        }
        columns->addLayout(actions, dataset ? 43 : 50);
        groups_[index].body->addWidget(frame);
        rows_.append({frame, columns, note, badge, editor,
                      QStringList{category, title, market, description, keywords}.join(' '), index});
        return rows_.last();
    }

    void set_status(int index, int status, const QString& color) {
        auto& row = rows_[index];
        row.status = status;
        row.badge->setText(QStringLiteral("● ") + status_->itemText(status + 1));
        row.badge->setStyleSheet(QStringLiteral("color:%1;").arg(color));
    }

    void set_filter(const QString& text) {
        category_->setCurrentIndex(0);
        status_->setCurrentIndex(0);
        search_->setText(text);
        filter_changed();
    }

    void refresh() {
        const auto query = search_->text().trimmed();
        for (auto& group : groups_)
            group.count = 0;
        for (const auto& row : rows_) {
            auto& group = groups_[row.group];
            const bool matches = (!category_->currentIndex() || category_->currentIndex() == row.group + 1) &&
                                 (!status_->currentIndex() || status_->currentIndex() == row.status + 1) &&
                                 row.search.contains(query, Qt::CaseInsensitive);
            group.count += matches;
            row.widget->setVisible(matches && group.open);
        }
        any_open_ = false;
        int count = 0;
        for (auto& group : groups_) {
            group.header->setVisible(group.count > 0);
            const auto arrow = group.open ? ui::ThemeGlyph::ChevronDown : ui::ThemeGlyph::ChevronRight;
            group.header->setIcon(ui::theme_icon(arrow));
            group.header->setText(QStringLiteral("%1    %2").arg(group.name).arg(group.count));
            count += group.count;
            any_open_ |= group.count && group.open;
        }
        empty_->setVisible(!count && !loading_);
        toggle_->setEnabled(count > 0);
        toggle_->setText(any_open_ ? QCoreApplication::translate("CompactSettingsList", "Collapse all")
                                    : QCoreApplication::translate("CompactSettingsList", "Expand all"));
    }

    void set_loading(bool loading) {
        loading_ = loading;
        refresh();
    }

  protected:
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        const auto layout_direction = direction();
        toolbar_->setDirection(layout_direction);
        for (const auto& row : rows_)
            row.columns->setDirection(layout_direction);
    }

  private:
    struct Group {
        QString name;
        QPushButton* header;
        QVBoxLayout* body;
        bool open = true;
        int count = 0;
    };

    QBoxLayout::Direction direction() const {
        return width() < 54 * fontMetrics().height() ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    }

    void filter_changed() {
        for (auto& group : groups_)
            group.open = true;
        refresh();
        scroll_->verticalScrollBar()->setValue(0);
    }

    QBoxLayout* toolbar_;
    QLineEdit* search_;
    QComboBox* category_;
    QComboBox* status_;
    QPushButton* toggle_;
    QScrollArea* scroll_;
    QVBoxLayout* groups_layout_;
    QLabel* empty_;
    QList<Row> rows_;
    QList<Group> groups_;
    bool any_open_ = false;
    bool loading_ = false;
};

} // namespace fincept::screens
