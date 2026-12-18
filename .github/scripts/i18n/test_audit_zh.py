"""Exercise the public audit report using real Qt Linguist extraction."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

AUDIT = Path(__file__).with_name("audit_zh.py")


class AuditTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.screen = self.root / "src/markets/Orders.h"
        self.screen.parent.mkdir(parents=True)
        self.catalog = self.root / "translations/fincept_zh_CN.ts"
        self.catalog.parent.mkdir()
        self.write_catalog("Orders", "")

    def write_catalog(self, context, messages):
        self.catalog.write_text(
            f'<TS language="zh_CN"><context><name>{context}</name>'
            f"{messages}</context></TS>",
            encoding="utf-8",
        )

    def audit(self, *args, status=0, env=None):
        result = subprocess.run(
            [sys.executable, str(AUDIT), "--root", str(self.root), *args],
            env=env,
            check=False,
            text=True,
            capture_output=True,
            encoding="utf-8",
        )
        self.assertEqual(result.returncode, status, result.stderr)
        return json.loads(result.stdout)

    @unittest.skipIf(os.name == "nt", "symlink creation may require privileges")
    def test_symlinked_temp_directory_preserves_source_locations(self):
        self.screen.write_text('auto text = QObject::tr("Buy");')
        real = self.root / "private" / "tmp"
        real.mkdir(parents=True)
        alias = self.root / "tmp"
        alias.symlink_to(real, target_is_directory=True)
        report = self.audit("markets", env={**os.environ, "TMPDIR": str(alias)})
        self.assertEqual(
            [(i["file"], i["line"], i["source"]) for i in report["issues"]],
            [("markets/Orders.h", 1, "Buy")],
        )

    def test_scoped_report_requires_qualified_context(self):
        self.screen.write_text(
            "namespace market { class Orders : public QWidget { Q_OBJECT\n"
            'void show() { setText(tr("Buy")); } }; }',
            encoding="utf-8",
        )
        (self.root / "src/Other.cpp").write_text('auto s = QObject::tr("Other");')
        message = (
            "<message><source>Buy</source><translation>买入</translation></message>"
        )
        self.write_catalog("Orders", message)
        issues = self.audit("markets")["issues"]
        self.assertEqual(len(issues), 1)
        self.assertEqual(
            issues[0],
            {
                "kind": "missing",
                "context": "market::Orders",
                "source": "Buy",
                "file": "markets/Orders.h",
                "line": 2,
                "comment": "",
            },
        )
        self.write_catalog("market::Orders", message)
        self.assertEqual(self.audit("markets")["issues"], [])

    def test_translation_integrity_including_plural_forms(self):
        self.screen.write_text(
            'QObject::tr("Cancel"); QObject::tr("Retry"); QObject::tr("Status");\n'
            'QObject::tr("%n order %L1 / %L1", nullptr, n); QObject::tr("More %1");\n'
            'QObject::tr("Trade"); QObject::tr("Replace");',
            encoding="utf-8",
        )
        self.write_catalog(
            "QObject",
            """<message><source>Cancel</source><translation>Cancel</translation></message>
            <message><source>Retry</source><translation type="unfinished">重试</translation></message>
            <message><source>Status</source><translation/></message>
            <message numerus="yes"><source>%n order %L1 / %L1</source>
              <translation><numerusform>%n 笔订单 %L1</numerusform></translation></message>
            <message><source>More %1</source><translation>更多 %1 %2</translation></message>
            <message><source>Trade</source><translation>交易Â·</translation></message>
            <message><source>Replace</source><translation>�</translation></message>""",
        )
        self.assertCountEqual(
            [(i["source"], i["kind"]) for i in self.audit()["issues"]],
            [
                ("Cancel", "untranslated"),
                ("Retry", "unfinished"),
                ("Status", "unfinished"),
                ("%n order %L1 / %L1", "placeholder"),
                ("More %1", "placeholder"),
                ("Trade", "mojibake"),
                ("Replace", "mojibake"),
            ],
        )

    def test_ui_literals_and_originals(self):
        self.screen.write_text(
            r"""// setText("old")
            /* new QLabel("example"); */
            a->setToolTip(
                QStringLiteral("Refresh"));
            new QPushButton("Cancel", parent);
            b->setText("AAPL"); c->setText("Fincept"); d->setText("QCoreApplication");
            status->setText("Â·");
            e->setText(title); LOG_ERROR("trade", "Network failure");
            setText("Publisher headline"); QObject::tr("MACD");
            setPlaceholderText("Search AAPL");""",
            encoding="utf-8",
        )
        approved = self.root / "originals.json"
        approved.write_text('{"markets/Orders.h": ["Publisher headline"]}')
        report = self.audit("--originals", str(approved))
        self.assertCountEqual(
            [(i["line"], i["source"], i["kind"]) for i in report["issues"]],
            [
                (4, "Refresh", "hardcoded"),
                (5, "Cancel", "hardcoded"),
                (7, "Â·", "mojibake"),
                (10, "Search AAPL", "hardcoded"),
            ],
        )

    def test_diff_ignores_line_shifts_but_detects_replacement_and_repair(self):
        baseline = self.root / "old.json"
        self.screen.write_text('setText("Old");\nsetText("Removed");')
        baseline.write_text(json.dumps(self.audit()))
        self.screen.write_text('\nsetText("Old");\nsetText("New");')
        bad = self.audit("--baseline", str(baseline), status=1)
        self.assertEqual([i["source"] for i in bad["new_issues"]], ["New"])
        self.assertEqual([i["source"] for i in bad["resolved"]], ["Removed"])
        self.screen.write_text('\nsetText("Old");\nsetText(QObject::tr("New"));')
        self.write_catalog(
            "QObject",
            "<message><source>New</source><translation>新增</translation></message>",
        )
        self.assertEqual(self.audit("--baseline", str(baseline))["new_issues"], [])

    def test_inventory_includes_new_pages_and_build_visibility(self):
        setup = self.root / "src/app/WindowFrame_Setup.cpp"
        setup.parent.mkdir()
        setup.write_text(
            "auto *login = new screens::LoginScreen(auth_stack_);\n"
            'dock_router_->register_factory("profile", foo);\n'
            'dock_router_->register_factory("markets", bar);\n'
            '// dock_router_->register_factory("old", gone);'
        )
        hidden = self.root / "src/no_auth/Hidden.cpp"
        hidden.parent.mkdir()
        hidden.write_text(
            'constexpr QStringView hidden[] = { u"profile", u"toolbar.account" };'
        )
        baseline = self.root / "base.json"
        report = self.audit()
        baseline.write_text(json.dumps(report))
        self.assertEqual(report["entries"]["shared"], ["dock:markets"])
        self.assertEqual(report["entries"]["auth_only"], ["auth:LoginScreen"])
        self.assertEqual(
            report["entries"]["hidden_in_no_auth"],
            ["dock:profile", "policy:toolbar.account"],
        )
        setup.write_text(
            setup.read_text() + '\ndock_router_->register_factory("derivatives", baz);'
        )
        self.assertEqual(
            self.audit("--baseline", str(baseline), status=1)["new_entries"],
            {"shared": ["dock:derivatives"]},
        )

    def test_wrong_encoding_before_text_reaches_a_widget(self):
        self.screen.write_text(
            r"""auto s = status + QLatin1String(" · ");
            auto good = QString::fromUtf8(" · ");
            auto bad = QString::fromLatin1("↑");
            setText(QObject::tr("Price \xB7 %1"));""",
            encoding="utf-8",
        )
        self.assertCountEqual(
            [
                (i["line"], i["kind"])
                for i in self.audit()["issues"]
                if i["kind"] == "mojibake"
            ],
            [(1, "mojibake"), (3, "mojibake"), (4, "mojibake")],
        )

    def test_local_translation_helper_uses_its_explicit_runtime_context(self):
        self.screen.write_text("""static QString order_tr(const char* s) {
                return QCoreApplication::translate("Orders", s);
            }
            auto text = order_tr("New order");""")
        message = "<message><source>New order</source><translation>新建订单</translation></message>"
        self.write_catalog("markets::Orders", message)
        self.assertEqual(
            [(i["kind"], i["context"], i["source"]) for i in self.audit()["issues"]],
            [("missing", "Orders", "New order")],
        )
        self.write_catalog("Orders", message)
        self.assertEqual(self.audit()["issues"], [])

    def test_generated_action_family_is_in_the_inventory(self):
        actions = self.root / "src/core/actions/builtin_actions.cpp"
        actions.parent.mkdir(parents=True)
        actions.write_text("""for (int i = 0; i < 2; ++i) {
                register_one(ActionDef{QString("window.focus_%1").arg(i + 1), ...});
            }""")
        self.assertEqual(
            self.audit()["entries"]["shared"],
            ["action:window.focus_1", "action:window.focus_2"],
        )

    def test_tables_tabs_and_dialogs_scan_display_arguments(self):
        self.screen.write_text("""rows->setHorizontalHeaderLabels({"Quantity", tr("Price"), "Status"});
            panel->addTab(view, "Transactions");
            QMessageBox::warning(this, QCoreApplication::translate("Orders", "Translated title"),
                                 QCoreApplication::translate("Orders", "Translated message"));
            QMessageBox::warning(this, "Order", "Missing limit price");
            combo->addItem(tr("Symbol"), "machine_key");""")
        self.assertCountEqual(
            [i["source"] for i in self.audit()["issues"] if i["kind"] == "hardcoded"],
            ["Quantity", "Status", "Transactions", "Order", "Missing limit price"],
        )


if __name__ == "__main__":
    unittest.main()
