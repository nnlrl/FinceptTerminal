# 依赖 Fincept 后端的面板逐项清单

调研票：NNL-122（地图 NNL-119「去掉登录：免登录直接使用终端」）。信息源是本仓库代码，路径都相对于 `fincept-qt/src/`。

## 前提

- `AppConfig::api_base_url()` 默认是 `https://api.fincept.in`（`core/config/AppConfig.cpp:57-58`）。`HttpClient` 把以 `/` 开头的相对路径拼到这个 base 上，并附带 `X-API-Key` / `X-Session-Token`（`network/http/HttpClient.cpp:387-411`）。所以"依赖 Fincept 后端"等于"用相对路径调 `HttpClient`"。本清单就是按这个特征 grep 出来的，再排除第三方 base（Polymarket、Kalshi、DBnomics、各券商、数据源连接器）。
- 处置分类沿用 NNL-119 的决策：数据面板保持可见、换成带"占位数据"标记的示例数据；Profile、Support、Pricing、Chat Mode 隐藏。
  - **占位**：面板照常显示，service 在开关打开时返回内置示例 JSON，界面上要有明显的"占位数据"标记。
  - **隐藏**：入口全部去掉。
  - **降级**：去掉 Fincept 这一路，其余数据源照常；或者去掉面板里依赖 Fincept 的那个小部件。
- 门槛类型：**登录** = 未登录时本地直接拦截、不发请求；**credits** = 服务端按次扣费，402 表示余额不足；**套餐** = 看 PlanAccess / 付费计划。

## 总表

| # | 面板 / 功能 | 入口 | service / 接口 | 门槛 | 处置 |
|---|---|---|---|---|---|
| 1 | Economics → Fincept Macro 面板 | 菜单 Markets → Economics（`ui/navigation/ToolBar.cpp:788`），dock id `economics`（`app/WindowFrame_Setup.cpp:261`），数据源选 `fincept`（`screens/economics/EconomicsScreen.cpp:171-172`） | `FinceptMacroService`，`GET /macro/*`（`services/economics/FinceptMacroService.cpp:137-149`） | 登录（`FinceptMacroPanel.cpp:247` 的 `Requirement::signed_in()`）+ credits（每次 0.5–1，`FinceptMacroService.h:7`） | 占位 |
| 2 | Dashboard → Economic Calendar widget | Dashboard 画布 widget `econ_calendar`（`screens/dashboard/canvas/WidgetRegistry.cpp:219`），默认 dashboard 就有 | `MacroCalendarService`，`GET /macro/upcoming-events?limit=200`，DataHub 主题 `econ:fincept:upcoming_events`（`services/economics/MacroCalendarService.cpp:21,27,178`） | 登录（无 api_key 不发请求，`MacroCalendarService.cpp:160-165`）+ credits（402，`:201-213`）；拒绝后用 `RefusalLatch` 退避数小时 | 占位 |
| 3 | Calendars 页面（earnings / ipos / splits / economic 四个日历） | 菜单 Research → Calendars（`ToolBar.cpp:809`），dock id `calendars`（`WindowFrame_Setup.cpp:275`） | `FinceptDataService::fetch_calendar`，`GET /data/calendar/{kind}`（`services/fincept_data/FinceptDataService.cpp:490-502`） | 登录（`screens/calendars/CalendarPanel.cpp:478`，service 内 `FinceptDataService.cpp:70,226`）+ credits | 占位 |
| 4 | Dashboard → Earnings Calendar widget | widget `earnings_calendar`（`WidgetRegistry.cpp:212`） | `DataApiTiles` → `GET /data/calendar/earnings`（`screens/dashboard/widgets/DataApiTiles.cpp:797-813`） | 登录 + credits；只在用户点 LOAD 时请求（`DataApiTiles.cpp:205-224`） | 占位 |
| 5 | Dashboard → Yield Curve widget | widget `yield_curve`（`WidgetRegistry.cpp:115-132` 段） | `GET /data/rates/treasury`、`GET /data/rates/euro-curve`（`DataApiTiles.cpp:372-461`） | 登录 + credits | 占位 |
| 6 | Dashboard → Volatility widget（VIX 期限结构） | widget `volatility`（同上段） | `GET /data/volatility/vix-futures`（`DataApiTiles.cpp:559-587`）；VIX 现货来自 DataHub `^VIX`，不走 Fincept | 登录 + credits | 占位（只换期货曲线） |
| 7 | Dashboard → Crypto Overview widget | widget `crypto_overview`（同上段） | `GET /data/crypto/global`、`GET /data/crypto/trending`（`DataApiTiles.cpp:643-695`） | 登录 + credits | 占位 |
| 8 | Equity Research → Analyst / Options / Ownership 三个 tab | 菜单 Research → Equity Research（`ToolBar.cpp:807`），tab 在 `screens/equity_research/EquityResearchScreen.cpp:339,344,349` | `FinceptDataService`：`/data/analyst/{sym}`、`/data/options/{sym}/chain`、`/data/ownership/{sym}`（`FinceptDataService.cpp:462-488`） | 登录 + credits | 占位 |
| 9 | Pro Analytics 报告对话框（Market Pulse / Options Positioning / Technical Rating / Portfolio Risk） | Dashboard 工具栏（`screens/dashboard/DashboardToolBar.cpp:141`）、Equity Research Options tab（`EquityOptionsTab.cpp:160-164`）、Derivatives 期权链（`screens/derivatives/DerivChainPage.cpp:357-361`）、Equity Research Technicals tab（`EquityTechnicalsTab.cpp:272-276`）、Portfolio 命令栏（`screens/portfolio/PortfolioScreen_Layout.cpp:120-140`） | `GET /data/pro/*`，直接调 `HttpClient`（`ui/widgets/ProAnalytics.cpp:348-458`） | 登录（`ProAnalytics.cpp:421-424`）+ 套餐/credits；按钮只在 PlanAccess 有 `pro_analytics` 价格时出现（`ProAnalytics.cpp:154-156`） | 隐藏（待确认，见下文） |
| 10 | Geopolitics 页面（含 Conflict Monitor 面板） | 菜单 Research → Geopolitics（`ToolBar.cpp:812`），dock id `geopolitics`（`WindowFrame_Setup.cpp:278`） | `GeopoliticsService`，`GET /research/news-events`（`services/geopolitics/GeopoliticsService.cpp:28-30,113-130`）；HDX、贸易分析走 Python，不受影响 | 登录（`GeopoliticsService.cpp:641-652`）+ credits（每次更新 3） | 占位 |
| 11 | Maritime 页面 | 菜单 Research → Maritime（`ToolBar.cpp:813`），dock id `maritime`（`WindowFrame_Setup.cpp:279`） | `MaritimeService`，`/marine/vessel/*`、`/marine/health`（`services/maritime/MaritimeService.cpp:81-83`）；港口目录走 Wikidata / Overpass，不受影响 | 登录（`MaritimeService.cpp:702-711`）+ credits（area 8、position 1、multi 3、history 5） | 占位 |
| 12 | Dashboard → Maritime Vessels widget | widget（`WidgetRegistry.cpp:388`） | 订阅 `maritime:vessel:<imo>`（`screens/dashboard/widgets/MaritimeVesselsWidget.cpp:32,248`） | 同 11 | 占位（跟 11 共用） |
| 13 | QuantLib 页面 | 菜单 / F-key 栏 `QUANTLIB`（`ui/navigation/FKeyBar.cpp:38`），dock id `quantlib`（`WindowFrame_Setup.cpp:260`） | `QuantLibClient`，`POST/GET /quantlib/<endpoint>`，18 个模块、590 条路径（`services/quantlib/QuantLibClient.cpp:72-97`，`screens/quantlib/QuantLibScreen_Data.cpp:19-587`） | 登录（`QuantLibScreen.cpp:1232-1240`）+ 分档：免费 31 条、1 credit 90 条、Pro 469 条（`services/quantlib/QuantLibAccess.cpp:20-23,120-139`） | 隐藏（待确认，见下文） |
| 14 | Derivatives Pricer 的 QuantLib 交叉校验 | Derivatives → Pricer | 同 13，读 `price/npv/value/option_price`（`screens/derivatives/DerivPricerCompute.cpp:1049-1070`） | 同 13 | 降级：去掉交叉校验，本地定价照常 |
| 15 | 符号搜索（`InstrumentResolver`：SymbolSearchBox、QuickCommandBar 等所有符号输入框） | 全局 | `BackendSymbolSearch`：`GET /symbols/search`，404 时退回 `GET /market/search`（`services/instruments/BackendSymbolSearch.cpp:89-101,140-159`） | 匿名可用（NNL-121 实测 200，已列入 `HttpClient` 白名单） | 保持原样：走白名单照常工作；后端失败时本来就有本地 InstrumentIndex + Yahoo 退路（`InstrumentResolver.h:7-21`，`InstrumentResolverSources.cpp:93-115`） |
| 16 | `MarketSearchService` 的调用方：Watchlist 添加、Portfolio 对话框、Dashboard SymbolListDialog、SearchController、News 符号目录 | `WatchlistScreen.cpp:401`、`WatchlistScreen_Actions.cpp:1359`、`PortfolioDialogs.cpp:532`、`SymbolListDialog.cpp:130,197`、`ui/navigation/search/SearchController.cpp:447`、`services/news/NewsSymbolDirectory.cpp:158` | `GET /market/search`（`services/markets/MarketSearchService.cpp:97-127`），**没有 fallback** | 同 15 | 保持原样：靠白名单；注意它没有退路，白名单失效时这六处会直接搜不到 |
| 17 | 符号主表增量同步 | 后台，启动 90 秒后跑，之后每 24 小时（`services/instruments/InstrumentSync.h:50-53`） | `GET /symbols/changes`（`InstrumentSync.cpp:88-93`）；头文件说线上还没有这个端点（`InstrumentSync.h:8`） | 401/403/404 时本会话停掉，不提示 | 降级：开关打开时不启动 |
| 18 | News → ANALYZE 按钮 | News 文章详情面板（`screens/news/NewsDetailPanel.cpp:337-340,409-419`） | `NewsService` `POST /news/analyze`（`services/news/NewsService.cpp:856-899`） | credits（402，`NewsDetailPanel.cpp:905-919`）；UI 层不查登录 | 降级：隐藏 ANALYZE 按钮，News 其余照常（理由见下文） |
| 19 | News 实时推送 `/ws/news` | — | `NewsService_LiveFeed.cpp`，`kNewsLiveFeedAvailable = false`（`:41,75-76`） | — | 无需处理（已默认关闭，RSS 轮询照常） |
| 20 | 连接状态灯 | Dashboard 状态栏 API 灯（`screens/dashboard/DashboardStatusBar.cpp:328-332`）；Connection Health widget 的 "FINCEPT API" 格（`screens/dashboard/widgets/ConnectionHealthWidget.cpp:113,155-160`；注册在 `WidgetRegistry.cpp:411`） | `ConnectivityService`，`GET /health`，只看状态码（`services/connectivity/ConnectivityService.cpp:80-136`），发布到 `system:health` | 无 | 降级：开关打开时不探测，去掉 Fincept API 这一格 / 这盏灯（否则被 HttpClient 拒绝后会一直显示红灯） |
| 21 | Chat Mode | 工具栏 CHAT 按钮（`ui/navigation/ToolBar.cpp:210-215`，接线 `app/WindowFrame.cpp:598`）、F9 / 动作 `frame.toggle_chat_mode`（`core/actions/builtin_actions.cpp:550-556`）、命令面板 `chat_mode`（`core/command/CommandSeed.cpp:142,176-177`）、搜索结果"Opens this run in Chat Mode"（`ui/navigation/search/SearchSources.cpp:242`）、Agent Config 检查器跳转（`screens/agent_config/AgentConfigScreen_Inspector.cpp:121`）；页面在 `app/WindowFrame_Actions.cpp:46` 创建 | `ChatModeService` `/chat/*`、`CloudAgentClient` `POST /chat/agent/stream`（`services/agent_tasks/CloudAgentClient.cpp:92-97`） | 登录（`screens/chat_mode/ChatStartPage.cpp:631`）+ credits | 隐藏（已定） |
| 22 | Profile | F-key 栏 `PROFILE`（`FKeyBar.cpp:38`）、命令面板（`CommandSeed.cpp:53`），dock id `profile`（`WindowFrame_Setup.cpp:247`） | `UserApi`：`/user/profile`、`/user/usage`、`/user/login-history`、`/user/mfa/*`、`/user/regenerate-api-key`（`auth/UserApi.cpp`） | 登录（`screens/profile/ProfileScreen.cpp:428`） | 隐藏（已定） |
| 23 | Support | 菜单 `Support`（`ToolBar.cpp:830`）、"Report a Problem"（`ToolBar.cpp:922`）、命令面板（`CommandSeed.cpp:132`），dock id `support`（`WindowFrame_Setup.cpp:250`） | `/support/categories`、`/support/tickets`（`auth/UserApi.cpp`） | 登录（`screens/support/SupportScreen.cpp:280`） | 隐藏（已定） |
| 24 | Pricing | 工具栏套餐徽章 `plan_btn_`（`ToolBar.cpp:183-187` → `app/WindowFrame.cpp:1153` → `WindowFrame_Auth.cpp:334`）、动作 `billing.plans`（`builtin_actions.cpp:508`）；页面挂在 auth_stack（`WindowFrame_Setup.cpp:100`）；各处 402 文案里的 "VIEW PLANS" 按钮（如 `FinceptMacroPanel.cpp:685-716`、`ProAnalytics.cpp:408-413`） | `/user/generate-checkout-token` 等（`auth/AuthApi.cpp`） | 登录 | 隐藏（已定） |

**不在本清单内、由别的票负责**：

- LLM：`/research/chat`、`/research/llm/async`（`services/llm/LlmService.cpp`、`LlmFinceptAsync.cpp`、`ProviderCatalog.cpp`）、Alpha Arena 的兜底（`services/alpha_arena/ArenaLlmClient.cpp:134`）、AI Quant Lab 传给 Python 的 `llm_base_url`（`services/ai_quant_lab/AIQuantLabService.cpp:223`）。归 LLM 可用性那张票。
- 账户与后台服务（NNL-119 已定全关）：`PlanAccess` 的 `/user/entitlements`（`services/billing/PlanAccess.cpp`）、telemetry `UsageReporter`（`core/telemetry/UsageReporter.cpp`）、Cloud sync 的 Notes / Portfolio / News feed / News monitor 适配器（`services/cloud/*CloudAdapter.cpp`）、登录 / 注册 / session pulse（`auth/AuthApi.cpp`）。

## 需要判断的几处

- **Pro Analytics（#9）归为隐藏**。它是按次计费的报告按钮，不是常驻数据面板；而且 PlanAccess 没有价格表时按钮本来就不出现（`ProAnalytics.cpp:154-156`），开关打开后零改动就是隐藏状态。如果要按"数据面板保持可见"做成占位，结构见下文第 7 节，只需造一个通用 `report` 对象。
- **QuantLib（#13）归为隐藏**。它是计算服务，不是数据面板：给定输入算出价格、曲线、希腊值。用固定示例结果顶替，等于让一个计算器输出假数字，用户很容易当真。Derivatives 自己有本地定价，所以交叉校验降级即可（#14）。这条跟 NNL-119 "数据面板保持可见"的字面不完全一致，建议在汇总 spec 前确认一次。
- **News ANALYZE（#18）归为降级**。分析对象是用户正在看的真实文章，用固定的情绪分数和摘要顶替会误导；News 页面的 RSS 文章本身不依赖 Fincept。
- **符号搜索（#15、#16）保持原样**。NNL-121 实测 `/symbols/search` 和 `/market/search` 匿名返回 200，已进白名单，开关打开后照常工作。`InstrumentResolver` 另有本地 + Yahoo 的退路（后端不可达时 60 秒内跳过，`InstrumentResolver.cpp:1055`）；`MarketSearchService` 没有退路，白名单一旦失效，它的六个调用方会直接搜不到东西。

## 实现时要绕过的门槛

占位数据要能显示，除了 service 返回示例 JSON，下面这些本地拦截也得按开关放行：

- `Requirement::signed_in()`：`FinceptMacroPanel.cpp:247`、`CalendarPanel.cpp:478`。
- service 内的登录检查：`FinceptDataService.cpp:70,226`、`MacroCalendarService.cpp:160-165`、`GeopoliticsService.cpp:641-652`、`MaritimeService.cpp:702-711`、`ProAnalytics.cpp:421-424`。
- `FinceptDataService` 的目录检查：只要 `/data/datasets` 有返回，每个 dataset id 都必须在目录里且 `available: true`，否则本地报 `DatasetUnavailable`（`FinceptDataService.cpp:240-246`）。占位时要连目录一起造。
- DataApiTiles 默认不自动请求，只有套餐包含 `market_data` 时才自动加载（`DataApiTiles.cpp:205-224`）。占位数据不花钱，应当直接自动显示。
- `RefusalLatch`（`auth/AuthTypes.h:421-454`）只被 MacroCalendar、Geopolitics、Maritime 三个 service 使用；返回占位数据时不会进入拒绝分支，不需要单独改。

建议的接缝是"每个 service 一个占位分支"，而不是在 `HttpClient` 层伪造响应：`HttpClient` 按 NNL-119 的决策要拒绝发往 `api.fincept.in` 的请求，再让它返回假 JSON 会把两件事搅在一起。`FinceptDataService` 一处就能覆盖 #3–#8 的全部 `/data/*`。

---

## 各面板的数据结构

占位数据要照下面的形状造。凡是标"推断"的，客户端没有校验，是从字段用法推出来的。

### 通用错误约定

- `HttpClient` 把失败报告成 `"HTTP_<status>: <message>"`，`status_from_error` / `message_from_error` 解析（`network/http/HttpClient.cpp:337-356`）；status 0 表示没有响应。
- 2xx 但 `success:false` 时，错误文字按 `message` → `error` → `detail` 取（`HttpClient.cpp:296-335`）。

### 1. Fincept Macro（`/macro/*`）

信封 `{success:bool, message:str, data:{...}}`。`success===false` 判失败（`FinceptMacroService.cpp:201`），否则取 `data`。`rows` 是 `data` 里**按键名字母序第一个数组**（`:106-113`），所以 `data` 里只能放一个数组；另读 `total_count:int` 做"只显示 N/M 条"（`FinceptMacroPanel.cpp:863,881,942`）。

交付：信号 `result_ready(FinceptMacroResult)`（`FinceptMacroService.h:72`），不走 DataHub。`FinceptMacroResult`（`.h:29-41`）：`status{Ok,Unauthorized,NoCredits,Offline,Error}`、`request_id`、`endpoint`、`rows:QJsonArray`、`payload:QJsonObject`、`error`、`fetched_at`、`from_cache`、`stale`、`http_status`。

各视图（端点 `FinceptMacroPanel.cpp:57-92`，参数 `:520-585`，字段 `:742-949`）：

| 视图 | 端点 | 参数 | `data` 形状 |
|---|---|---|---|
| cb_rates | `wgb/central-bank-rates` | `country` | `{central_bank_rates:[{country:str, rate_pct:num, change_bp:num, period:str, scraped_at:str}]}` |
| cds | `wgb/sovereign-cds` | `country` | `{sovereign_cds:[{country_name:str, country_code:str, cds_value:num, scraped_at:str}]}` |
| spreads | `wgb/bond-spreads` | `country` | `{bond_spreads:[{country:str, yield_10y_pct:num, spread_vs_ger:num, spread_vs_us:num, spread_vs_cn:num, spread_vs_jp:num, scraped_at:str}]}` |
| ratings | `wgb/credit-ratings` | `country` | `{credit_ratings:[{country:str, sp_rating:str, moodys_rating:str, fitch_rating:str, dbrs_rating:str, scraped_at:str}]}` |
| inverted | `wgb/inverted-yields` | 无 | `{inverted_yields:[{country:str, details:str, scraped_at:str}]}` |
| forecast | `wgb/yield-forecast` | `country`、`maturity` | `{yield_forecast:[{country:str, maturity:str, current_yield:num, forecast_yield:num, scraped_at:str}]}` |
| country | `wgb/country-detail` | `country`（slug） | `{country_detail:[{country_slug:str, bond_10y_yield:num, cb_rate:num, cb_rate_date:str, credit_rating:str, cds_spread:num, default_probability:num, main_spread_value:num, scraped_at:str}]}` |
| events | `upcoming-events` | `country`、`importance`、`start_date`、`end_date`、`limit=500` | `{events:[{date, time, country, event, reference_period, actual, consensus, forecast, previous, revised_from, category:str, importance:int 1..3}], total_count:int}` |
| ceic_catalog | `ceic/indicators` | `country`、`limit`、`category` | `{indicators:[{name, unit, frequency, category, date_range, slug, series_id:str}], total_count:int}` |
| ceic 单指标 / 全部 | `ceic/series` | `country`、`limit`、`indicator`、`year_from`、`year_to` 或 `latest_only=true` | `{series:[{series_id:str, year:num\|str, period:str\|num, value:num}], total_count:int}`；`series_id` 形如 `ipc_<cc>_<slug>`（`:895-901`），`period` 可为 "Q1"/"3"/"Mar"/完整日期（`:132-151`） |
| CEIC 国家下拉 | `ceic/series/countries` | 无 | `{countries:[{country:slug, row_count:num}]}`（`:625-628`） |
| CEIC 指标下拉 | `ceic/series/indicators` | `country` | `{indicators:[{indicator:str, data_points:num}]}`（`:652-657`） |

`scraped_at` 取最大值显示为"最后更新"（`:154-163`）。

### 2. Dashboard Economic Calendar（`/macro/upcoming-events`）

解析顺序：根就是数组 → `data.events` → `data` 是数组 → `events`（`MacroCalendarService.cpp:48-68`）。DataHub 主题 `econ:fincept:upcoming_events`，payload 是原样的 `QJsonArray`（`:21,248`），TTL 15 分钟。

每个事件（`EconomicCalendarWidget.cpp:240,448-498`）：

```jsonc
{ "date": "YYYY-MM-DD…", "time": "HH:mm…",       // time 视为 UTC
  "country": "US", "importance": 0..3, "event": "str", "category": "str",
  "reference_period": "str", "actual": "str", "forecast": "str", "consensus": "str",
  "previous": "str", "revised_from": "str", "sentiment": "str", "symbol": "str" }
```

**数值字段必须是字符串**：widget 用 `toString()` 读（`:473-480`），给数字会显示空白。Fincept Macro 的 events 视图两种都能显示，所以共用一份样例时一律写字符串。

### 3. FinceptDataService（`/data/*`，#3–#8 共用）

信封（`FinceptDataParse.cpp:150-184`），`data` 和 `meta` 都必须是对象：

```jsonc
{ "success": true, "data": { ... },
  "meta": { "dataset": "options.chain", "source": "str", "source_name": "str",
            "as_of": "ISO（无时区按 UTC）", "cached": false, "age_seconds": 0, "max_age_seconds": 60,
            "stale": false, "stale_reason": "str", "delayed_minutes": 15,
            "source_time": "str", "source_timezone": "str",
            "pagination": { "page": 1, "page_size": 100, "total": 240, "total_pages": 3, "has_more": true } } }
```

`meta` 映射到 `DataMeta` / `Pagination`（`FinceptDataModels.h:71-95`）。**数字字段只认 JSON number**，字符串或 null 都变 NaN 显示 "—"（`FinceptDataParse.cpp:22-24`）。交付方式是带 `context` 的 callback（`FinceptDataService.h:67,82`），不走 DataHub。

**目录** `GET /data/datasets`（`FinceptDataParse.cpp:317-342`，`DatasetInfo` 在 `FinceptDataModels.h:118-130`）：

```jsonc
"data": { "datasets": [ { "id": "options.chain", "path": "/data/options/{symbol}/chain", "group": "options",
  "summary": "str", "source": {"id": "str", "name": "str"},
  "freshness": {"description": "str", "ttl_seconds": 60},
  "available": true, "paginated": true, "credits_per_call": 1.0 } ] }
```

占位目录要包含：`options.chain`、`analyst.overview`、`ownership.overview`、`calendar.earnings`、`calendar.ipos`、`calendar.splits`、`calendar.economic`、`rates.treasury`、`rates.euro_curve`、`volatility.vix_futures`、`crypto.global`、`crypto.trending`。

#### 3a. 期权链 `GET /data/options/{symbol}/chain`

参数 `page`、`page_size`（Options tab 用 100）、`strikes_around_atm`（默认 10）、`expiration`（`FinceptDataService.cpp:462-474`）。第 2 页起锁定第一页的 `expiration`，按 `contract` 去重（`EquityOptionsTab.cpp:250-279`）。模型 `OptionChain` / `OptionUnderlying` / `OptionContract`（`FinceptDataModels.h:139-187`），解析 `FinceptDataParse.cpp:346-407`。

```jsonc
"data": { "symbol": "str", "resolved_symbol": "str", "exchange": "str",
  "expiration": "YYYY-MM-DD|all", "expirations": ["YYYY-MM-DD"], "greeks_available": true,
  "underlying": { "symbol": "str", "security_type": "str", "price": 0, "bid": 0, "ask": 0, "prev_close": 0,
                  "change": 0, "change_pct": 0 /*百分比*/, "volume": 0, "iv30": 0 /*百分比*/, "last_trade_time": "str" },
  "contracts": [ { "contract": "AAPL261116C00275000", "expiration": "YYYY-MM-DD", "type": "call|put",
                   "strike": 0, "bid": 0, "ask": 0, "mid": 0, "last": 0, "change": 0, "change_pct": 0,
                   "volume": 0, "open_interest": 0, "iv": 0.0 /*小数*/, "delta": 0, "gamma": 0, "theta": 0,
                   "vega": 0, "rho": 0, "theo": 0, "dte": 0, "in_the_money": false, "last_trade_time": "str" } ] }
```

`type` 不是 call/put 的合约整条丢弃。

#### 3b. 分析师 `GET /data/analyst/{symbol}?upgrades_limit=25`

模型 `AnalystOverview` 等（`FinceptDataModels.h:198-276`），解析 `FinceptDataParse.cpp:445-524`。

```jsonc
"data": { "symbol": "str", "resolved_symbol": "str", "name": "str", "currency": "str",
  "price_targets": { "current_price": 0, "low": 0, "mean": 0, "median": 0, "high": 0, "analysts": 0,
                     "recommendation_mean": 0 /*1..5*/, "recommendation_key": "buy|strong_buy|hold|…" },
  "recommendation_trend": [ { "period": "0m|-1m|…", "strong_buy": 0, "buy": 0, "hold": 0, "sell": 0, "strong_sell": 0 } ],
  "estimates": [ { "period": "0q|+1q|0y|+1y", "end_date": "YYYY-MM-DD", "growth": 0,
                   "eps": { "avg": 0, "low": 0, "high": 0, "year_ago": 0, "analysts": 0, "growth": 0, "currency": "str" },
                   "revenue": { /*同 eps*/ },
                   "eps_trend": { "current": 0, "7_days_ago": 0, "30_days_ago": 0, "60_days_ago": 0, "90_days_ago": 0 },
                   "eps_revisions": { "up_last_7_days": 0, "up_last_30_days": 0, "down_last_7_days": 0, "down_last_30_days": 0 } } ],
  "earnings_history": [ { "quarter": "YYYY-MM-DD", "period": "-1q", "eps_actual": 0, "eps_estimate": 0,
                          "eps_difference": 0, "surprise_pct": 0 } ],
  "upgrades_downgrades": [ { "date": "ISO", "firm": "str", "to_grade": "str", "from_grade": "str",
                             "action": "up|down|main|init|reit", "price_target_action": "Raises|Lowers|Maintains|Announces",
                             "price_target": 0, "prior_price_target": 0 } ],   // 新的在前
  "upgrades_downgrades_total": 0 }
```

#### 3c. 持股 `GET /data/ownership/{symbol}?transactions_limit=50`

模型 `OwnershipOverview` 等（`FinceptDataModels.h:280-335`），解析 `FinceptDataParse.cpp:528-583`。

```jsonc
"data": { "symbol": "str", "resolved_symbol": "str",
  "breakdown": { "insiders_pct": 0, "institutions_pct": 0, "institutions_float_pct": 0, "institutions_count": 0 },
  "institutional_holders": [ Holder ], "fund_holders": [ Holder ],
  // Holder = { "holder": "str", "report_date": "YYYY-MM-DD", "pct_held": 0, "shares": 0, "value": 0, "pct_change": 0 }
  "insider_transactions": [ { "date": "YYYY-MM-DD", "insider": "str", "relation": "str", "transaction": "str",
                              "ownership": "direct|indirect", "shares": 0, "value": 0 } ],
  "insider_transactions_total": 0,
  "insider_roster": [ { "name": "str", "relation": "str", "latest_transaction": "str",
                        "latest_transaction_date": "YYYY-MM-DD", "shares_direct": 0, "shares_indirect": 0 } ],
  "insider_activity": { "period": "6m", "buy_count": 0, "buy_shares": 0, "sell_count": 0, "sell_shares": 0,
                        "net_count": 0, "net_shares": 0, "net_pct_insider_shares": 0,
                        "total_insider_shares": 0, "net_institutional_shares_buying": 0 } }   // 可选
```

#### 3d. 日历 `GET /data/calendar/{earnings|ipos|splits|economic}`

参数 `start_date`、`end_date`、`page`、`page_size`（CalendarPanel 用 50）、`symbol`（economic 不支持）、`sort`（仅 earnings：`date|market_cap`）（`FinceptDataService.cpp:490-502`）。最大跨度 earnings 90 天、ipos/splits 180 天、economic 31 天（`FinceptDataParse.cpp:674-692`）。模型 `CalendarEvent` / `CalendarPage`（`FinceptDataModels.h:342-382`），解析 `FinceptDataParse.cpp:587-646`。

```jsonc
"data": { "start_date": "YYYY-MM-DD", "end_date": "YYYY-MM-DD", "resolved_symbol": "str",
          "events": [ { "symbol": "str", "company": "str", /* 下表按类型的字段 */ } ] }
```

| 类型 | 时间字段 | 其他字段 |
|---|---|---|
| earnings | `datetime` | `event`、`timing`（BMO/AMC/TAS/TNS）、`market_cap`、`eps_estimate`、`eps_actual`、`eps_surprise_pct` |
| ipos | `date` | `exchange`、`currency`、`deal_type`、`filing_date`、`amended_date`、`price_from`、`price_to`、`offer_price`、`shares` |
| splits | `payable_date` | `optionable:bool`、`old_shares`、`new_shares` |
| economic | `datetime`（ISO UTC） | `event`、`region`、`period`、`actual`、`consensus`、`prior`、`revised_from`（数字或 null） |

注意 economic 的字段名（`region`、`prior`）和 `/macro/upcoming-events`（`country`、`previous`）不同，两份样例不能共用。Dashboard 的 Earnings widget 按 `venue_for_symbol(symbol, exchange)` 过滤区域（`DataApiTiles.cpp:829`），earnings 解析不读 `exchange`，所以样例 symbol 要用美股代码或带交易所后缀（推断）。

#### 3e. Dashboard tiles（`DataApiTiles.cpp`，直接读 `r.data`，没有 struct）

```jsonc
// GET /data/rates/treasury?start_date=<今天-380天>   （:404-461）
"data": { "rows": [ { "date": "YYYY-MM-DD", "month_1": 0, "month_3": 0, "month_6": 0, "year_1": 0, "year_2": 0,
                      "year_3": 0, "year_5": 0, "year_7": 0, "year_10": 0, "year_20": 0, "year_30": 0 } ] }
// 百分比（如 4.25，推断）；按日期升序；要约 1 年的行才能画出 1Y 前那条线

// GET /data/rates/euro-curve   （:372-402）
"data": { "date": "YYYY-MM-DD", "points": [ { "years": 0.25, "rate": 0 } ] }   // 需含 years=0.25/2/10

// GET /data/volatility/vix-futures   （:559-587）
"data": { "contracts": [ { "days_to_expiration": 0, "settlement": 0, "weekly": false } ],
          "structure": "contango|backwardation", "front_to_second_month_pct": 0, "settlement_date": "YYYY-MM-DD" }

// GET /data/crypto/global   （:643-695）
"data": { "total_market_cap_usd": 0, "market_cap_change_percentage_24h_usd": 0, "total_volume_usd": 0,
          "market_cap_percentage": { "btc": 0, "eth": 0 } }
// GET /data/crypto/trending
"data": { "coins": [ { "name": "str", "symbol": "str", "market_cap_rank": 0 } ] }
```

### 4. Geopolitics（`/research/news-events`）

解析 `GeopoliticsService.cpp:166-215`，有 `data` 取 `data`，否则取根。结构体在 `services/geopolitics/GeopoliticsTypes.h`：`NewsEvent`（`:12-23`）、`EventsPage`（`:121-136`）、`UniqueCountry`（`:105-108`）、`UniqueCategory`（`:110-113`）。

```jsonc
// 事件分页：?country&city&event_category&source&date_from&date_to&limit=100[&page]
{ "success": true, "message": "str",
  "data": { "events": [ { "url": "str", "source": "str", "event_category": "armed_conflict", "title": "str",
                          "city": "str", "country": "str", "latitude": 0.0, "longitude": 0.0,   // 都是数字才算有坐标
                          "extracted_date": "YYYY-MM-DD HH:MM:SS", "created_at": "str" } ],
            "pagination": { "total_events": 0, "current_page": 1, "total_pages": 1, "events_per_page": 100,
                            "has_next": false, "has_prev": false },
            "filters_applied": {}, "credits_used": 0, "remaining_credits": 0 } }
// ?get_unique_countries=true&limit=100 → {data:{unique_countries:[{country:str, event_count:int}]}}
// ?get_unique_categories=true          → {data:{unique_categories:[{event_category:str, event_count:int}]}}
// ?get_unique_cities=true              → {data:{unique_cities:[{city:str, country:str}]}}
```

已知分类（着色用，`GeopoliticsTypes.h:55-79`）：`armed_conflict`、`terrorism`、`protests`、`civilian_violence`、`riots`、`political_violence`、`crisis`、`explosions`、`strategic`、`diplomacy`、`maritime`、`elections`、`sanctions`。交付：信号 `events_loaded` / `countries_loaded` / `categories_loaded` / `cities_loaded`（`GeopoliticsService.h:71-80`）；DataHub 主题 `geopolitics:events`（只发不带过滤的第 1 页）、`geopolitics:countries`、`geopolitics:categories`、`geopolitics:cities`。消费方 `GeopoliticsScreen.cpp:306-312,937-1012`、`ConflictMonitorPanel.cpp:650-669`。

### 5. Maritime（`/marine/*`）

`data` 是对象取 `data`，否则取根；**不检查 `success`**（`MaritimeService.cpp:184-188`）。船只记录（`parse_vessel`，`:163-181`；`VesselData` 在 `MaritimeTypes.h:14-30`），坐标类字段字符串或数字都接受：

```jsonc
Vessel = { "id": 0, "imo": "str", "name": "str", "last_pos_latitude": "51.92", "last_pos_longitude": "4.48",
           "last_pos_speed": "12.3", "last_pos_angle": "270", "route_from_port_name": "str", "route_to_port_name": "str",
           "route_from_date": "str", "route_to_date": "str", "route_progress": "45", "current_draught": "10.2",
           "last_pos_updated_at": "ISO", "fetched_at": "str" }
```

| 端点 | 请求体 | `data` | 信号 / 主题 |
|---|---|---|---|
| `POST /marine/vessel/area-search` | `{min_lat, max_lat, min_lng, max_lng, days_ago?, limit?}` | `{search_area:{}, vessels:[Vessel], vessel_count, returned_count, credits_used, remaining_credits}` | `vessels_loaded`；`maritime:vessels:area` |
| `POST /marine/vessel/position` | `{imo}` | `{vessel: Vessel}` | `vessel_found`；`maritime:vessel:<imo>` |
| `POST /marine/vessel/multi` | `{imos:[str]}` | `{vessels:[Vessel], found_count, not_found:[str], credits_used, remaining_credits}` | `vessels_loaded`；UI 没有调用方 |
| `POST /marine/vessel/history` | `{imo}` | `{imo, history:[Vessel], total_records, credits_used, remaining_credits}` | `vessel_history_loaded`；`maritime:history:<imo>` |
| `GET /marine/health` | — | 整个根对象原样发出；屏幕读 `{data:{module, status, database:{status:"connected"\|"not_configured", total_records}, mode, endpoints:{}}}`（`MaritimeScreen_Handlers.cpp:821-831`） | `health_loaded`；`maritime:health` |

`VesselsPage` / `VesselHistoryPage` 在 `MaritimeTypes.h:64-88`，`remaining_credits = -1` 表示未报告。

### 6. QuantLib（`/quantlib/*`，若改为占位才需要）

信封 `{success:true, message:str, data:<任意 JSON>}`；没有信封时整个对象当 payload（`QuantLibClient.cpp:336-376`）。`data` 不映射成 struct，`QuantLibResultView` 自动生成 KPI / 图表 / 表格（`screens/quantlib/QuantLibResultView.h:4-13`），所以任意合理对象都能显示。唯一读具体字段的是 Derivatives 交叉校验：`price` / `npv` / `value` / `option_price`（`DerivPricerCompute.cpp:1049-1070`）。

### 7. Pro Analytics（`/data/pro/*`，若改为占位才需要）

四种报告共用一个渲染器（`ProAnalytics.cpp:449-580`），只要求 `data.report` 是对象，不查 `success`：

```jsonc
{ "data": { "report": { "title": "str", "headline": "str", "tone": "positive|negative|neutral",
    "stats":  [ { "label": "str", "value": "已格式化的字符串", "tone": "str", "hint": "str" } ],
    "tables": [ { "title": "str", "columns": ["str"], "rows": [["字符串单元格"]] } ],
    "notes":  ["str"] } },
  "meta": { "as_of": "ISO", "delayed_minutes": 0, "stale": false } }
```

`stats[].value` 和表格单元格用 `toString()` 读（`:508,559`），必须是字符串。

### 8. 降级项涉及的结构（备查）

- `/symbols/search`（白名单，照常调用）→ `{results:[Instrument]}`（`services/instruments/BackendSymbolSearch.cpp:51-71`，`core/instrument/Instrument.h:254-292`）；`/market/search` → `{results:[{symbol, exchange, country, type, subtype, name, currency, yf_symbol}]}`（`services/instruments/InstrumentResolver.cpp:418-492`）。走白名单，不需要造。
- `/news/analyze` → `{success, data:{analysis:{sentiment, market_impact, summary, keywords, topics, key_points, risk_signals, entities}, content, analysis_basis, published_at, credits_used, credits_remaining}}`，解析成 `NewsAnalysis`（`services/news/NewsService.h:122-150`，`NewsService.cpp:780-839`）。
- `/health` 只看 2xx，`system:health` payload 为 `{ok, latency_ms, http_status, error, checked_at_ms, endpoint}`（`services/connectivity/ConnectivityService.h:4-12`）。
