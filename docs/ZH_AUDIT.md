# Simplified Chinese coverage and build inventory

Run from the repository root with Python 3.11+ and the project's Qt 6.8.3
`lupdate` on PATH (or set `LUPDATE` to its absolute path). The audit uses the
same Linguist extraction as the CMake `update_translations` target, writing
only a temporary TS with locations. It leaves all shipped catalogs untouched.
Use `update_translations` separately when you actually want to rewrite catalogs.

```sh
python3 .github/scripts/i18n/test_audit_zh.py -v
python3 .github/scripts/arch_ratchet.py
audit=.github/scripts/i18n/audit_zh.py
python3 "$audit" > /tmp/before.json
# Sync upstream or edit the source and catalog here.
python3 "$audit" --baseline /tmp/before.json > /tmp/after.json
# To focus on a feature, use the same paths on both runs.
python3 "$audit" screens/derivatives screens/alt_investments > /tmp/pricing.json
```

The JSON contains `entries`, counts by issue type, and individual occurrences
with UTF-8 text, context, source-relative file and line. Diff mode reports
`new_issues`, `resolved`, `new_entries` and `removed_entries`. It ignores line
shifts but counts duplicate occurrences. A valid diff returns 1 for
additions, 0 otherwise. A failed extraction or invalid input is an error,
never a clean report. Architecture Ratchets uploads the JSON and warns on
additions. The first PR introducing the audit and manual runs have no base
report. Entry inventory always covers the full tree.

Check `missing` against the exact Qt context, source and disambiguation.
For example, a widget's namespaced `tr()` key can differ from a helper's
explicit `QCoreApplication::translate()` context. Check `unfinished` and
`untranslated` for empty, provisional and unchanged English. Check
`placeholder` for missing, added or changed Qt arguments in each form.
`mojibake` includes suspicious text and UTF-8 literals decoded as Latin-1.
Inspect `hardcoded` at the UI call before deciding whether to translate.
To preserve an approved original, pass a JSON file to `--originals` on
both runs, e.g. `{"screens/example/Feed.cpp":["Example publisher"]}`.
Only exact values are exempt. Placeholder and encoding findings remain.

This is a static review queue. It does not prove runtime reachability,
translation quality, font coverage or layout. Check Linguist warnings on
stderr, especially classes without Q_OBJECT. The supplemental C++ checks
recognize common literal UI arguments and simple file-local translation
helpers. Dynamic keys, custom wrappers, concatenation, runtime formatting,
nested expressions and conditional compilation still need inspection.
Recheck the inventory if registration moves or a new route bypasses it.

## Build checklist at d404f8f9

Use `entries` from a fresh run for newer revisions. The regular build has
52 dock factories. The no-auth build admits 47 of them. Chat Mode is a
separate frame view. Check shared screens under both configurations and
include empty, loading, failure and populated states. This is a checklist
for manual testing, not a record of passed UI checks.

### Both builds

**action (48)**

`cmdbar.toggle`, `debug.overlay`, `debug.stress`, `frame.browse_components`,
`frame.component_browser`, `frame.screenshot`, `frame.toggle_always_on_top`,
`frame.toggle_focus_mode`, `frame.toggle_fullscreen`, `help.replay_tour`,
`layout.export`, `layout.import`, `layout.new`, `layout.save`, `layout.save_as`,
`layout.switch`, `layout.tile_2x2`, `link.clear_group`, `link.publish_to_group`,
`link.set_group`, `palette.open`, `panel.cycle_back`, `panel.cycle_forward`,
`panel.fullscreen_toggle`, `panel.move_to_frame`, `panel.refresh`, `panel.tear_off`,
`window.cycle_back`, `window.cycle_forward`, `window.focus_1`, `window.focus_2`,
`window.focus_3`, `window.focus_4`, `window.focus_5`, `window.focus_6`,
`window.focus_7`, `window.focus_8`, `window.focus_9`, `window.move_to_monitor_1`,
`window.move_to_monitor_2`, `window.move_to_monitor_3`, `window.move_to_monitor_4`,
`window.move_to_monitor_5`, `window.move_to_monitor_6`, `window.move_to_monitor_7`,
`window.move_to_monitor_8`, `window.move_to_monitor_9`, `window.new_on_next_monitor`

**dock (47)**

`about`, `agent_config`, `ai_chat`, `ai_quant_lab`, `akshare`, `algo_trading`,
`alpha_arena`, `alt_investments`, `asia_markets`, `backtesting`, `calendars`,
`code_editor`, `contact`, `crypto_center`, `crypto_trading`, `dashboard`,
`data_mapping`, `data_sources`, `dbnomics`, `derivatives`, `docs`, `economics`,
`equity_research`, `equity_trading`, `excel`, `file_manager`, `fno`, `gov_data`,
`help`, `ma_analytics`, `markets`, `mcp_servers`, `news`, `node_editor`, `notes`,
`polymarket`, `portfolio`, `privacy`, `relationship_map`, `report_builder`,
`screener`, `settings`, `surface_analytics`, `terms`, `trade_viz`, `trademarks`,
`watchlist`

**startup (1)**

`SetupScreen`

### Regular sign-in flow only

**auth (5)**

`ForgotPasswordScreen`, `LockScreen`, `LoginScreen`, `PricingScreen`,
`RegisterScreen`

### No-auth controls only

**ai_chat (1)**

`HarnessPicker`

**settings (2)**

`DatasetSourcesSection`, `HarnessPicker`

### Excluded by the no-auth hidden list

**action (4)**

`billing.plans`, `frame.toggle_chat_mode`, `help.enterprise`, `terminal.lock_now`

**dock (5)**

`geopolitics`, `maritime`, `profile`, `quantlib`, `support`

**policy (12)**

`chat_mode`, `geopolitics_events`, `macro.wgb.bond-spreads`,
`macro.wgb.credit-ratings`, `macro.wgb.sovereign-cds`, `macro.wgb.yield-forecast`,
`maritime_vessels`, `news.analyze`, `quantlib_suite`, `settings.cloud_sync`,
`settings.security`, `toolbar.account`

Policy IDs include legacy aliases, widgets, commands, dataset filters and
controls, not just pages. Check the Security & PIN search row separately
from the shared Security page. Test email verification through Register,
PIN setup and unlocking through Lock, and Chat Mode through the frame.
Check the five information pages from the sign-in stack as well as their
shared dock routes. The no-auth dataset catalog is separate from the
shared data connections section. Use the actual account, platform and
monitor prerequisites for conditional commands.
