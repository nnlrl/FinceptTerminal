# Settings localization check (NNL-197)

Use an isolated, disposable profile. Run the built terminal with a fresh
`FINCEPT_DATA_DIR` and keep that directory between restarts. Use synthetic
values only. Leave provider tests, OAuth sign-in and package installation
untouched.

1. Open Settings in Simplified Chinese. Search for 字号, 密钥 and 刷新页面.
   Open the matching sections. Confirm that the shortcut for 刷新页面 is
   F5 in a fresh profile and that the reset button reads 重置 in full.
2. Under 外观 choose 浅色, 18px and 宽松. Click 保存设置 and look for
   已保存. Under 日志 choose 警告 for the global level. Save and restart.
   Switch to English and confirm Light, 18px, Comfortable and Warn.
   Switch back to 简体中文. The language picker retains native language names.
3. Under 凭据 choose Schwab as the Nautilus data source. Filter by
   FINCEPT_NAUTILUS_SCHWAB_KEY and enter a dummy value in the App Key
   field. Press Enter. Expect 已保存 and a masked placeholder. Search for
   应用标识 to find the same card. Restart and check the source and saved
   state. Leave the field empty, click 保存 and cancel removal.
4. Under 通知 enter a nonnumeric SMTP port and use 保存所有提供商.
   The warning must mention the port and 1–65535 without revealing a
   credential. Under 存储与缓存 run a read-only console example. A query
   targeting a blocked credential table must report the restriction in
   Chinese. Do not clear any data.
5. Check 货币与数字格式. USD and CNH should stay visible next to
   美元 and 离岸人民币. Check signed values, number grouping, and the full
   preview tooltip. Confirm that the SQL shortcuts fill the original SQL.
6. Repeat at 980 × 790, dark, 14px and 770 × 540, light, 18px. Scroll the
   navigation panel to the last entry. In the no-auth build, 安全 shows
   the AI permission and audit log without PIN controls. Cloud sync is hidden.
   In the signed-in build, check the PIN mismatch warning and cloud labels.

## Offscreen widget check, 2026-12-18

A local Qt 6.8.3 no-auth widget harness loaded the compiled Chinese catalog,
opened a temporary migrated database and rendered SettingsScreen. Two process
runs verified the stored source `schwab`, the synthetic credential at
`FINCEPT_NAUTILUS_SCHWAB_KEY`, the saved placeholder and the density value
`Comfortable`. Closing the database produced a localized read failure without
the value. Checks also covered the default F5 binding, the Warn item data,
the notification token hint, currency names, the format preview and the
security section. The smaller viewport uses scrollbars on wide content.
This check did not exercise an authenticated account, actual external
providers, or the terminal's startup language selection.
