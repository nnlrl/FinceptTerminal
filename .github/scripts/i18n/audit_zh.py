#!/usr/bin/env python3
"""Read-only Simplified Chinese audit. Paths are relative to fincept-qt/src."""

import argparse
import json
import os
import re
import subprocess
import tempfile
from collections import Counter
from pathlib import Path
from xml.etree import ElementTree as ET

SUSPECT = re.compile(r"�|Â[· °±]|Ã[\x80-\xbf]|â€|â\x80|ï¿½")
FORMAT = re.compile(r"%L?(?:n|[1-9][0-9]?)")


# Only exact, reviewed literals. Never waive arbitrary uppercase words or tickers.
ORIGINALS = {
    "AAPL",
    "SPY",
    "BTC",
    "USD",
    "CNY",
    "MACD",
    "RSI",
    "ETF",
    "API",
    "IV",
    "ATM",
    "OTM",
    "ITM",
    "DBnomics",
    "QuantLib",
    "Excel",
    "EXCEL",
    "AkShare",
    "Qt",
    "QCoreApplication",
    "Fincept",
    "Fincept Terminal",
    "Alpaca",
    "Schwab",
}
TOKEN = re.compile(r'"(?:[^"\\\n]|\\.)*"|//[^\n]*|/\*[\s\S]*?\*/')
LATIN1 = re.compile(
    r'\b(QLatin1String(?:View)?|QString::fromLatin1)\s*\(\s*"((?:[^"\\\n]|\\.)*)"'
)
ARGUMENT = (
    r"\s*(?:(?:QStringLiteral|QString|QLatin1String|QString::fromUtf8)\s*\(\s*)?"
    r'(?:u8|u)?"(?P<literal>(?:[^"\\\n]|\\.)*)"'
)
UI_LITERAL = re.compile(
    r"\b(?P<call>set(?:Text|ToolTip|PlaceholderText|WindowTitle|StatusTip|WhatsThis|Title|"
    r"AccessibleName|AccessibleDescription|LabelText|InformativeText|ButtonText|Suffix|Prefix)|"
    r"add(?:Action|Menu|Item|Section)|showMessage|Q(?:Label|PushButton|RadioButton|CheckBox|"
    r"GroupBox|Menu|Action|TableWidgetItem|StandardItem|CommandLinkButton))"
    r"\s*\(" + ARGUMENT
)
# Only literal arguments in known display positions. Never scan all strings
# inside a call (e.g. addItem's second argument is usually machine data).
UI_GROUP = re.compile(
    r"\b(?P<call>setHorizontalHeaderLabels|setVerticalHeaderLabels|setHeaderLabels|addItems|"
    r"addTab|setTabText|setTabToolTip|setItemText|QMessageBox::(?:information|warning|critical|question))"
    r"\s*\((?P<body>[^;]{1,2048}?)\)\s*;"
)
GROUP_LITERAL = re.compile(r"(?:\{|,)" + ARGUMENT)


def display_literals(code):
    for match in UI_LITERAL.finditer(code):
        yield match["call"], match["literal"], match.start("literal")
    for group in UI_GROUP.finditer(code):
        body = group["body"]
        # Commas inside translate(context, source), tr(...).arg(...) or a
        # nested constructor are not argument separators of the UI call.
        masked = TOKEN.sub(lambda token: " " * len(token[0]), body)
        for match in GROUP_LITERAL.finditer(body):
            prefix = masked[: match.start()]
            if prefix.count("(") != prefix.count(")"):
                continue
            yield (
                group["call"],
                match["literal"],
                group.start("body") + match.start("literal"),
            )


# Qt's extractor misses simple file-local translation functions, such as
# alt_core_tr(). Resolve literal contexts and constexpr aliases at the call site.
HELPER = re.compile(
    r"\bQString\s+(\w+)\s*\(\s*const\s+char\s*\*\s*(\w+)\s*\)\s*\{\s*"
    r'return\s+QCoreApplication::translate\(\s*("[^"]+"|\w+)\s*,\s*\2\s*\)'
)


def helper_calls(code, filename, known):
    for name, _, context in HELPER.findall(code):
        if name == "tr":
            continue
        if not context.startswith('"'):
            constant = re.search(r"\b" + re.escape(context) + r'\s*=\s*("[^"]+")', code)
            if not constant:
                continue
            context = constant[1]
        context = context.strip('"')
        calls = re.compile(
            r"\b" + re.escape(name) + r'\s*\(\s*("(?:[^"\\\n]|\\.)*")\s*\)'
        )
        for call in calls.finditer(code):
            try:
                source = json.loads(call[1])
            except ValueError:
                continue  # Qt/C++-specific escapes need manual review.
            for kind, target in defects(source, known.get((context, source, ""))):
                issue = {
                    "kind": kind,
                    "context": context,
                    "source": source,
                    "file": filename,
                    "comment": "",
                    "line": code.count("\n", 0, call.start()) + 1,
                }
                if target:
                    issue["translation"] = target
                yield issue


def literals(src, paths, known):
    files = {
        p
        for path in paths
        for p in ([path] if path.is_file() else path.rglob("*"))
        if p.suffix in (".h", ".cpp", ".cc", ".hpp")
    }
    for path in sorted(files):
        code = path.read_text(encoding="utf-8", errors="replace")
        if '"' not in code:
            continue
        code = TOKEN.sub(
            lambda m: m[0] if m[0].startswith('"') else "\n" * m[0].count("\n") + " ",
            code,
        )
        if "QCoreApplication::translate" in code:
            yield from helper_calls(code, path.relative_to(src).as_posix(), known)
        for match in LATIN1.finditer(code):
            if not match[2].isascii():
                yield {
                    "kind": "mojibake",
                    "context": match[1],
                    "file": path.relative_to(src).as_posix(),
                    "source": match[2],
                    "line": code.count("\n", 0, match.start(2)) + 1,
                }
        for call, source, pos in display_literals(code):
            if SUSPECT.search(source):
                kind = "mojibake"
            elif has_words(source):
                kind = "hardcoded"
            else:
                continue
            yield {
                "kind": kind,
                "context": call,
                "file": path.relative_to(src).as_posix(),
                "source": source,
                "line": code.count("\n", 0, pos) + 1,
            }


def has_words(text):
    return re.search(r"[A-Za-z]", FORMAT.sub("", text))


def defects(source, message):
    if SUSPECT.search(source):
        yield "mojibake", ""
    translation = message.find("translation") if message is not None else None
    if translation is None or translation.get("type") in ("obsolete", "vanished"):
        if has_words(source):
            yield "missing", ""
        return
    for form in translation.findall("numerusform") or [translation]:
        target = form.text or ""
        if translation.get("type") == "unfinished" or not target.strip():
            if has_words(source):
                yield "unfinished", target
            continue
        if has_words(source) and source.strip() == target.strip():
            yield "untranslated", target
        if SUSPECT.search(target):
            yield "mojibake", target
        if sorted(FORMAT.findall(source)) != sorted(FORMAT.findall(target)):
            yield "placeholder", target


def messages(path):
    for context in ET.parse(path).iter("context"):
        for msg in context.findall("message"):
            key = (
                context.findtext("name"),
                msg.findtext("source"),
                msg.findtext("comment", ""),
            )
            yield key, msg


def audit(src, paths, known):
    with tempfile.TemporaryDirectory() as tmp:
        # lupdate computes relative filenames from the spelling of the TS path.
        # Resolve symlinks first so ".." traverses the same parents on readback.
        extracted = Path(tmp).resolve() / "source.ts"
        subprocess.run(
            [
                os.environ.get("LUPDATE", "lupdate"),
                *paths,
                "-I",
                src,
                "-silent",
                "-no-obsolete",
                "-locations",
                "absolute",
                "-ts",
                extracted,
            ],
            stdout=subprocess.DEVNULL,
            check=True,
            timeout=90,
        )
        for (context, source, comment), msg in messages(extracted):
            errors = list(defects(source, known.get((context, source, comment))))
            if not errors:
                continue
            for loc in msg.findall("location"):
                path = (extracted.parent / loc.get("filename")).resolve()
                if any(path.is_relative_to(scope) for scope in paths):
                    for kind, target in errors:
                        issue = {
                            "kind": kind,
                            "context": context,
                            "source": source,
                            "comment": comment,
                            "file": path.relative_to(src).as_posix(),
                            "line": int(loc.get("line")),
                        }
                        if target:
                            issue["translation"] = target
                        yield issue


def inventory(src):
    """Static entry points, independent of the requested translation scope."""

    def read(name):
        path = src / name
        if not path.exists():
            return ""
        return TOKEN.sub(
            lambda m: m[0] if m[0].startswith('"') else " ",
            path.read_text(encoding="utf-8"),
        )

    rules = read("no_auth/Hidden.cpp")
    block = re.search(r"\bhidden\s*\[\s*\]\s*=\s*\{([^}]*)}", rules)
    if rules and not block:
        raise ValueError("cannot locate the no-auth policy array in Hidden.cpp")
    hidden = set(re.findall(r'u"([^"]+)"', block[1])) if block else set()
    setup = read("app/WindowFrame_Setup.cpp")
    docks = re.findall(r'\bregister_(?:factory|screen)\s*\(\s*"([^"]+)"', setup)
    auth = re.findall(r"new\s+screens::(\w+Screen)\s*\(\s*auth_stack_", setup)
    builtin = read("core/actions/builtin_actions.cpp")
    actions = re.findall(r'\bActionDef\s*\{\s*"([^"]+)"', builtin)
    family = re.compile(
        r"for\s*\(int i = 0;\s*i < (\d+);\s*\+\+i\)\s*\{\s*"
        r'register_one\(ActionDef\s*\{\s*QString\("([^"]+)"\)\.arg\(i \+ 1\)'
    )
    for count, pattern in family.findall(builtin):
        actions.extend(pattern.replace("%1", str(i + 1)) for i in range(int(count)))
    entries = {
        name: []
        for name in ("shared", "auth_only", "no_auth_only", "hidden_in_no_auth")
    }
    entries["auth_only"] = ["auth:" + name for name in auth]
    for prefix, ids in (
        ("dock", docks),
        ("action", actions),
        ("policy", hidden.difference(docks, actions)),
    ):
        for key in ids:
            group = (
                "hidden_in_no_auth"
                if key in hidden or key.split(".")[0] in hidden
                else "shared"
            )
            entries[group].append(f"{prefix}:{key}")

    # Outside the dock and action registries. The Security settings page is
    # shared. The hidden settings.security ID refers to its PIN search row.
    for group, key, file, token in (
        (
            "auth_only",
            "auth:LockScreen",
            "auth/lock/LockOverlayController.cpp",
            "screens::LockScreen(",
        ),
        ("shared", "startup:SetupScreen", "app/main.cpp", "screens::SetupScreen;"),
        (
            "no_auth_only",
            "settings:DatasetSourcesSection",
            "screens/settings/SettingsScreen.cpp",
            "new DatasetSourcesSection",
        ),
        (
            "no_auth_only",
            "settings:HarnessPicker",
            "screens/settings/LlmConfigSection_Harness.cpp",
            "new no_auth::HarnessPicker",
        ),
        (
            "no_auth_only",
            "ai_chat:HarnessPicker",
            "screens/ai_chat/AiChatStartPage.cpp",
            "no_auth::HarnessPicker::open_dialog",
        ),
    ):
        if token in read(file):
            entries[group].append(key)
    return {group: sorted(keys) for group, keys in entries.items()}


def changed_entries(current, previous):
    return {
        name: sorted(set(keys) - set(previous[name]))
        for name, keys in current.items()
        if set(keys) - set(previous[name])
    }


def difference(current, previous):
    # Keep multiplicity: introducing a second copy still needs review.
    def identity(issue):
        return tuple(sorted((k, v) for k, v in issue.items() if k != "line"))

    remaining = Counter(map(identity, previous))
    for item in current:
        key = identity(item)
        if remaining[key]:
            remaining[key] -= 1
        else:
            yield item


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("fincept-qt"))
    parser.add_argument(
        "--originals",
        type=Path,
        help="JSON mapping src-relative files to exact originals",
    )
    parser.add_argument(
        "--baseline", type=Path, help="prior JSON report, exit 1 on regressions"
    )
    parser.add_argument("paths", nargs="*", default=["."])
    args = parser.parse_args()
    src = (args.root / "src").resolve()
    paths = [(src / path).resolve() for path in args.paths]
    if any(not path.exists() or not path.is_relative_to(src) for path in paths):
        parser.error("select existing paths under src")
    known = dict(messages(args.root / "translations/fincept_zh_CN.ts"))
    issues = list(audit(src, paths, known))
    issues.extend(literals(src, paths, known))
    originals = (
        json.loads(args.originals.read_text(encoding="utf-8")) if args.originals else {}
    )
    issues = [
        i
        for i in issues
        if i["kind"] in {"mojibake", "placeholder"}
        or (
            i["source"] not in ORIGINALS
            and i["source"] not in originals.get(i["file"], [])
        )
    ]
    scopes = sorted(path.relative_to(src).as_posix() for path in paths)
    issues.sort(
        key=lambda item: (item["file"], item["line"], item["kind"], item["source"])
    )
    report = {
        "scopes": scopes,
        "entries": inventory(src),
        "counts": Counter(i["kind"] for i in issues),
        "issues": issues,
    }
    if args.baseline:
        old = json.loads(args.baseline.read_text(encoding="utf-8"))
        if old["scopes"] != scopes:
            parser.error("baseline must cover the same paths")
        report["new_entries"] = changed_entries(report["entries"], old["entries"])
        report["removed_entries"] = changed_entries(old["entries"], report["entries"])
        report["new_issues"] = list(difference(issues, old["issues"]))
        report["resolved"] = list(difference(old["issues"], issues))
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return int(bool(report.get("new_issues") or report.get("new_entries")))


if __name__ == "__main__":
    raise SystemExit(main())
