# Simplified Chinese visual walk on macOS

This is an optional local check for NNL-233. It uses the configured Ninja build
tree and a fresh temporary data root. There is no production build target or
runtime switch. Build both variants from the **same revision** before starting.
Use a clean local environment without credentials. Do not sign in, approve any
tools, or interact with the temporary windows during the walk.

The script runs the existing executable with `--smoke-test` and records its
hash and timestamps. It then compiles one extra test object and links a scratch
copy against the existing objects using Ninja's command. It preserves the
production entry point, authentication and router. The copy exercises the
actual Qt widgets via a startup callback. Use a matching Qt and compiler,
CMake Unity builds with `compile_commands.json`, Ninja on PATH, Python 3.11+,
macOS `sandbox-exec` and a desktop session. Each process gets fresh HOME,
CFFIXED_USER_HOME and FINCEPT_DATA_DIR under a private scratch directory.
Only the restart sequence shares its own profile. IP networking is denied
including loopback. Local Unix socket IPC still works. Native message boxes
are replaced with Qt's widget version to confirm Skip for now. The driver
does not install Python or submit any populated forms.

From the repository root, set `TMPDIR` to a writable directory with a short
physical path. Substitute the actual build directories as needed.

```sh
export TMPDIR="$(mktemp -d /private/tmp/zh.XXXXXX)"
qa=fincept-qt/tests/manual/zh
python3 "$qa/test_coverage.py"
python3 .github/scripts/i18n/audit_zh.py > "$TMPDIR/inventory.json"
python3 "$qa/walk_macos.py" fincept-qt/build/nnl192-noauth
WALK_SMOKE_SHOTS=1 python3 "$qa/walk_macos.py" fincept-qt/build/nnl192-auth
python3 "$qa/walk_macos.py" fincept-qt/build/nnl192-noauth --news
# Optional. Point to an existing local runtime, no installation or download.
for variant in noauth auth; do
  python3 "$qa/walk_macos.py" "fincept-qt/build/nnl192-$variant" --local-news "$FINCEPT_RUNTIME_ROOT"
done
```

Each invocation prints its own scratch path first. Set `walk` to the first
one for the no-auth page comparison. Keep the output JSON outside the input
directory. Compare new route IDs with ScreenAliases.h before counting pages.

```sh
for stage in restored narrow; do
  python3 "$qa/coverage_report.py" noauth "$TMPDIR/inventory.json" \
    "$walk/$stage/dock" > "$walk/$stage.json"
done
```

For targeted retests set `WALK_ONLY=help,contact` before invoking the walk.
A partial run is expected to leave the rest of the inventory unobserved.
An exit of 0 means that the script completed. The coverage report rejects
missing, obscured, blank, duplicate and suspect captures, but never declares
a page translated or readable. Review the PNGs at their recorded dimensions.
The text list samples labels, buttons, noneditable combos, placeholders, tabs
and headers. It does not read input values. Custom painting, menus, focus,
tooltips, tables and partially clipped text still need visual review.
Capture is from the application's window only. Keep raw logs and databases
local. Inspect screenshots for sensitive data before sharing. Remove only the
generated scratch copies after preserving evidence.

## Checks and limitations

* In the en_US system locale check `first`, `english`, `restored` for startup
  in Simplified Chinese, English and Simplified Chinese respectively. Check
  the before and after images. The no-auth variant uses Settings and the
  regular variant uses the sign-in language menu. Inspect the sign-in,
  registration and password reset blank-form messages. A signed-out regular
  build cannot establish post-login content, even when the smoke test passes.
* Review `restored` at 1440×960, dark, 14px and `narrow` at 1024×768, light,
  18px. The initial setup screen retains its native size and base font.
  Inspect both the dock and section captures. Test data, live providers,
  keyboard shortcuts, downloads and full transaction journeys are separate.
* The independent `--news` runs supply four synthetic articles through
  NewsService's refresh signal. A controlled NewsHeadlineService populates
  the isolated cache via its public translation callback. The production
  translator remains paused. Verify the visible wire list, details including
  original French text, link identity, unchanged summary and clusters. After
  the two actual layouts, the driver widens the frame to expose every filter.
  Compare the expected IDs for market, region, priority, source search, empty
  and reset in both UI languages. Inspect the local RSS manager. The visible
  UI uses cached synthetic answers. Revocation, timeouts, races and restart
  behavior have separate Qt tests.
* With `WALK_SMOKE_SHOTS=1`, the regular smoke pass also records each window
  after the timing interval. An obscured page is still unverified.
* `--local-news` runs the production service with empty caches in two profiles.
  The first has no runtime. The second links only the existing news-translation
  directory and Python executable. Check the English, Chinese and French public
  samples in the LOCAL log lines, including numbers, direction and attribution.
  The no-auth build also checks the wire and opens details. The regular build
  stays signed out and tests the detail widget separately. Confirm the original
  summary, local translation on click, return to original and missing-model
  failure with retry. Neither build sends translation requests to Google.

### Geopolitics and maritime regression (NNL-203)

Run `python3 fincept-qt/tests/manual/zh/walk_macos.py <regular-build> --geo-maritime`.
This mode skips smoke and the window walk, forces Qt offscreen, and denies IP
traffic. It creates the production widgets separately in a temporary QA process.
It exercises category restoration before and after reference data arrives, HDX
topics outside the presets, and language changes during failed searches.
A nonzero exit or missing `GEO203 PASS` fails the run. These checks do not
establish authenticated navigation, live AIS/event results or native layout.

Set `QT_QPA_PLATFORM=offscreen` to keep other walk modes off the desktop as well.
Report these runs as offscreen checks.
