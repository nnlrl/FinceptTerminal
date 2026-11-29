# PROTOTYPE — NNL-125 占位数据机制

一次性原型，只为回答 NNL-125 的四个问题，不合并。**没有编译过**：本机没有 Qt（`~/Qt`、Homebrew qt 都不存在），C++ 部分是能读懂意图的代码草图。

## 文件

| 文件 | 作用 |
|---|---|
| `src/core/config/NoAuth.h` | fork 自有，`config::kNoAuth`，接缝里用 `if constexpr` |
| `src/services/placeholder/PlaceholderData.{h,cpp}` | fork 自有。按 dataset id 应答：有注册的真实源就走真实源，否则读 `:/placeholder/<id>.json` 样例，统一盖上 `meta.source = "placeholder"` |
| `src/services/fincept_data/FinceptDataService.cpp` | **唯一的上游改动**：`dispatch()` 开头 12 行 `if constexpr` 分支，覆盖全部 `/data/*`（Calendars、Equity Research 三个 tab、Dashboard 4 个 tile） |
| `resources/placeholder/*.json` + `placeholder.qrc` | 样例数据。`@D+3` 这类记号在读取时换成相对今天的日期 |
| `prototypes/nnl-125-placeholder/marker-variants.html` | 界面标记的 4 种方案，双击打开，底栏切换 |

## 原型给出的答案（待老大拍板）

1. **放在哪一层**：service 层。`FinceptDataService::dispatch()` 一处覆盖 `/data/*`；`MacroCalendarService`、`FinceptMacroService`、`GeopoliticsService`、`MaritimeService` 各加一个同样形状的分支，都调 `placeholder::answer(dataset_id, key, ctx, reply)`。返回的是后端原样信封，解析器和面板不动。占位分支直接跳过登录检查、`/data/datasets` 目录发现和计费缓存，所以 NNL-122 列的"service 内登录检查 / 目录检查"不用逐个放行。
2. **界面标记**：标记跟着数据走，写在 `meta.source / source_name`。所有 `/data/*` 面板已经在状态行显示 `freshness_text()`，里面就带 `source_name`，所以方案 A 零面板改动。B/C/D 见 HTML。
3. **样例存在哪**：JSON 资源（qrc），不写在代码里。好处是改样例不用碰 C++，数据形状和 `docs/research/fincept-backend-panels.md` 一一对照；`placeholder.qrc` 只在开关打开时编进去。
4. **以后真实源从哪接**：`placeholder::register_live(dataset_id, fn)`。真实源返回同样的信封、带自己的 `meta.source`，这个 dataset 的占位标记自动消失，面板不改。NNL-127 一次换一个 dataset。

## 原型没覆盖、实现时要处理的

- `Requirement::signed_in()`（`CalendarPanel.cpp:478`、`FinceptMacroPanel.cpp:247`）：建议在 `Requirements.cpp` 里一处按开关放行，而不是改两个面板。
- `DataApiTiles` 默认不自动加载（`tile_billing::plan_includes("market_data")`）：开关下应当返回 true。
- `MacroCalendarService` 走 DataHub，`/macro/*` 和 Dashboard 日历的数值必须是字符串（样例 `econ.upcoming_events.json` 已按此写）。
- 方案 B/C 需要面板读 `is_placeholder(meta.source)`：`AutoLoadPane` 面板可用 `set_notice()`，`DataApiTiles` 要在 tile 头加 chip。
