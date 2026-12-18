// Manual check in an isolated profile, zh_CN and en, at 1280/900 px, light/dark, 12/18 px:
// create a note from Trade idea, edit it in Split, export Markdown, import and open again.
// Add it to a Meeting Notes report, preview and export. Compare title, URL, ticker and
// signed values with the fixtures below. Check all title tooltips, empty selection,
// unresolved variables and export to a read-only directory, then retry in a writable one.
#include "core/report/ReportMarkdownWriter.h"
#include "screens/notes/NotesLogic.h"
#include "services/report_builder/ReportBuilderTemplates.h"

#include <QTranslator>
#include <QtTest>

class TestNotesReportsLanguage : public QObject {
    Q_OBJECT
  private slots:
    void note_template_and_markdown() {
        using namespace fincept::screens::notes;
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        const auto tpl = builtin_templates().first();
        QCOMPARE(tpl.name, QStringLiteral("交易构想"));
        QCOMPARE(tpl.id, QStringLiteral("trade_idea"));
        MarkdownDoc note;
        note.title = fill_template(tpl.title, QDate(2026, 10, 5), "AAPL");
        note.body = fill_template(tpl.body, QDate(2026, 10, 5), "AAPL");
        QVERIFY(note.title.contains("AAPL"));
        QVERIFY(note.body.contains("$AAPL"));
        note.title = "Trade idea · 测试";
        note.body += "\n[原文](https://example.org/N?ref=abc) $AAPL -2.3100%";
        note.category = tpl.category;
        auto reopened = from_markdown(to_markdown(note), {});
        QCOMPARE(reopened.title, note.title);
        QCOMPARE(reopened.body, note.body);
        QCOMPARE(reopened.category, QStringLiteral("TRADE_IDEA"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::NotesScreen", "%n could not be written.", nullptr, 2),
                 QStringLiteral("有 2 篇笔记写入失败。"));
        QVERIFY(qApp->removeTranslator(&zh));
        QCOMPARE(builtin_templates().first().name, QStringLiteral("Trade idea"));
    }

    void report_template_and_export() {
        using namespace fincept;
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        namespace templates = services::report_templates;
        const auto tpl = templates::catalogue().first();
        QCOMPARE(tpl.name, QStringLiteral("Equity Research Note"));
        QCOMPARE(tpl.category, QStringLiteral("实时数据"));
        QVERIFY(tpl.description.contains("现金流量表"));
        auto doc = templates::build(tpl.name, report::themes::light_professional(), {{"symbol", "AAPL"}});
        QVERIFY(!doc.components.isEmpty());
        doc.metadata.title = "Meeting Notes 中英对照";
        report::ReportComponent text;
        text.type = "text";
        text.id = doc.allocate_id();
        text.content = "[Source 原文](https://example.org/TEST) $AAPL +0.0120%";
        doc.components.append(text);
        const auto reopened = report::ReportDocument::from_json(doc.to_json());
        QVERIFY(reopened.is_ok());
        QCOMPARE(reopened.value().metadata.title, doc.metadata.title);
        const auto output = report::md::write(reopened.value(), {}, {}, {});
        QVERIFY(output.markdown.contains(doc.metadata.title));
        QVERIFY(output.markdown.contains(text.content));
        QVERIFY(qApp->removeTranslator(&zh));
    }
};

QTEST_GUILESS_MAIN(TestNotesReportsLanguage)
#include "tst_notes_reports_language.moc"
