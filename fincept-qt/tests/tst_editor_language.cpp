// Native check in each build, isolated data directory, 1280/760 px and 14/22 px fonts:
// Upload a mixed-script .ipynb and .xlsx in File Manager. Open each from its preview,
// edit and save, then reopen and compare raw outputs and formulas. Rename a copy,
// move that copy out of storage, check the preview warning and retry after restoring.
// Filter DataHub to a nonexistent topic, clear the filter and compare original topic IDs.
#include "core/config/AppPaths.h"
#include "screens/code_editor/NotebookDocument.h"
#include "screens/excel/SpreadsheetWidget.h"
#include "services/file_manager/FileManagerService.h"
#include "ui/theme/ThemeManager.h"
#include "ui/widgets/DataGridEditor.h"

#include <QPushButton>
#include <QTranslator>
#include <QUndoStack>
#include <QtTest>

using namespace fincept::screens;

class EditorLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;
    QTemporaryDir storage_;

  private slots:
    void initTestCase() {
        QVERIFY(storage_.isValid());
        qputenv("FINCEPT_DATA_DIR", storage_.path().toUtf8());
        QCOMPARE(fincept::AppPaths::root(), storage_.path());
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void sheet_edits_and_diagnostics() {
        SpreadsheetWidget sheet("工作表 ABC", 10, 4);
        sheet.set_data({{"2", "=SUM(A1,3)", "Save 原文"}});
        QCOMPARE(sheet.display_value(0, 1), QString("5"));
        sheet.set_cell(0, 1, "=A1/0");
        QCOMPARE(sheet.display_value(0, 1), QString("#DIV/0!"));
        QCOMPARE(sheet.value_at(0, 1).detail, QStringLiteral("除数为零"));
        sheet.undo();
        QCOMPARE(sheet.cell_text(0, 1), QString("=SUM(A1,3)"));
        sheet.insert_rows(0, 2);
        QCOMPARE(sheet.undo_stack()->undoText(), QStringLiteral("插入 2 行"));
        QCOMPARE(sheet.cell_text(2, 1), QString("=SUM(A3,3)"));
        sheet.undo();
        QCOMPARE(sheet.sheet_name(), QStringLiteral("工作表 ABC"));
        QCOMPARE(sheet.cell_text(0, 2), QStringLiteral("Save 原文"));
    }

    void grid_drafts_and_validation() {
        using namespace fincept::ui;
        DataGridEditor grid({DataGridColumn::number("qty", "数量"), DataGridColumn::text("note", "备注")});
        QJsonArray draft{QJsonObject{{"qty", "wrong"}, {"note", "Copy 副本"}}};
        grid.from_json(draft);
        QCOMPARE(grid.raw_json(), draft);
        QVERIFY(grid.to_json().isEmpty());
        QVERIFY(grid.problems_text().contains(QStringLiteral("数量不是数字")));
        grid.paste_text("4\tCopy 副本", true);
        QCOMPARE(grid.to_json().first().toObject().value("qty").toInt(), 4);
        QCOMPARE(grid.to_json().first().toObject().value("note").toString(), QStringLiteral("Copy 副本"));
    }

    void notebook_round_trip() {
        using namespace notebook;
        NotebookDoc doc;
        QString error;
        QVERIFY(!parse_ipynb("{}", &doc, &error));
        QCOMPARE(error, QStringLiteral("缺少“cells”数组"));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("Save 测试.ipynb"));
        QFile file(path);
        const QByteArray source = R"nb({"nbformat":4,"cells":[{"cell_type":"code","source":"print('Copy 你好')",
            "outputs":[{"output_type":"stream","name":"stderr","text":"Error 失败\n"}]}]})nb";
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(source), source.size());
        file.close();
        auto& manager = fincept::services::FileManagerService::instance();
        const QString id = manager.import_file(path, "code_editor");
        QVERIFY(!id.isEmpty());
        const auto entry = manager.find_by_id(id);
        QCOMPARE(entry.original_name, QStringLiteral("Save 测试.ipynb"));
        QCOMPARE(entry.source_screen, QStringLiteral("code_editor"));
        const auto stored = manager.full_path(entry.name);
        QVERIFY(!manager.rename_file(id, "../invalid"));
        QVERIFY(manager.rename_file(id, "Open 副本.ipynb"));
        QCOMPARE(manager.find_by_id(id).original_name, QStringLiteral("Open 副本.ipynb"));
        file.setFileName(stored);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(parse_ipynb(file.readAll(), &doc, &error));
        file.close();
        doc.cells[0].source.append("\n# Save 修改");
        QVERIFY(file.open(QIODevice::WriteOnly));
        const auto bytes = serialize_ipynb(doc);
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        QVERIFY(file.open(QIODevice::ReadOnly));
        NotebookDoc restored;
        QVERIFY(parse_ipynb(file.readAll(), &restored, &error));
        QCOMPARE(restored.cells.first().source, QStringLiteral("print('Copy 你好')\n# Save 修改"));
        QCOMPARE(restored.cells.first().outputs.first().text, QStringLiteral("Error 失败\n"));
        QVERIFY(restored.cells.first().outputs.first().is_stderr);
        QCOMPARE(file.fileName(), manager.full_path(manager.find_by_id(id).name));
    }

    void file_and_topic_messages() {
        constexpr auto files = "fincept::screens::FileManagerScreen";
        QCOMPARE(QCoreApplication::translate(files, "CODE EDITOR"), QStringLiteral("代码编辑器"));
        const auto info =
            QCoreApplication::translate("fincept::screens::devtools::DataHubInspector", "Last error (%1 ago): %2");
        QCOMPARE(info.arg("21 ms", "Failed to open 日志.py"),
                 QStringLiteral("上次错误（21 ms 前）：Failed to open 日志.py"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::NotebookCommandBar", "RUN ALL"),
                 QStringLiteral("全部运行"));
    }

    void localized_controls_at_two_sizes() {
        using namespace fincept::ui;
        for (const int px : {14, 22}) {
            ThemeManager::instance().apply_font("Arial", px);
            const int width = px == 14 ? 1000 : 460;
            SpreadsheetWidget sheet("Sheet1", 4, 3);
            sheet.resize(width, 440);
            sheet.show();
            DataGridEditor grid({DataGridColumn::text("note", "备注")});
            grid.resize(width, 480);
            grid.set_hint("保留 Copy");
            grid.show();
            QCoreApplication::processEvents();
            QVERIFY(!sheet.grab().isNull());
            QVERIFY(!grid.grab().isNull());
            QCOMPARE(grid.width(), width);
            QCOMPARE(sheet.width(), width);
            QPushButton* import_button = nullptr;
            for (auto* button : grid.findChildren<QPushButton*>()) {
                if (button->text() == QStringLiteral("导入 CSV"))
                    import_button = button;
                QVERIFY(button->width() >= button->fontMetrics().horizontalAdvance(button->text()));
                QVERIFY(button->height() >= button->fontMetrics().height());
            }
            QVERIFY(import_button && import_button->isVisible());
            auto* bar = sheet.findChild<QLineEdit*>();
            QVERIFY(bar);
            QCOMPARE(bar->accessibleName(), QStringLiteral("公式栏"));
            QVERIFY(bar->toolTip().contains("SUM"));
            QVERIFY(bar->height() >= bar->fontMetrics().height());
            sheet.set_cell(0, 1, "=");
            QCOMPARE(sheet.value_at(0, 1).detail, QStringLiteral("公式为空"));
            sheet.set_cell(0, 0, "=1/0");
            QCOMPARE(sheet.value_at(0, 0).detail, QStringLiteral("除数为零"));
            QVERIFY(qApp->removeTranslator(&zh_));
            QCoreApplication::processEvents();
            QCOMPARE(sheet.value_at(0, 0).detail, QStringLiteral("Division by zero"));
            QCOMPARE(sheet.value_at(0, 1).detail, QStringLiteral("Empty formula"));
            QCOMPARE(bar->accessibleName(), QStringLiteral("Formula bar"));
            QCOMPARE(import_button->text(), QStringLiteral("IMPORT CSV"));
            QVERIFY(qApp->installTranslator(&zh_));
            QCoreApplication::processEvents();
            QCOMPARE(sheet.cell_text(0, 0), QStringLiteral("=1/0"));
        }
    }
};

QTEST_MAIN(EditorLanguage)
#include "tst_editor_language.moc"
