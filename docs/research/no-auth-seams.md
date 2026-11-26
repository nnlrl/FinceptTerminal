# 开关打开后要改哪些接缝（NNL-120）

> 调研票：NNL-120，所属地图 NNL-119「去掉登录：免登录直接使用终端」。
> 信息源：本仓库代码，基线提交 `914134de`。路径相对 `fincept-qt/`。
> 前提（NNL-119 已定）：不伪造会话，`FINCEPT_NO_AUTH` 打开时 `AuthManager` 始终报告未登录；PIN 可选、默认关；账户类界面和后台服务全关；`HttpClient` 拒绝 `api.fincept.in`，只放行白名单。

## 结论摘要

1. **开关接法：CMake option 加编译宏。** 仓库已有同类先例 `FINCEPT_UNSAFE_DISABLE_GEOFENCE`（`CMakeLists.txt:382-387`，`option()` + `add_compile_definitions()`）。照抄这 5 行，再新建一个 fork 自有头文件（如 `src/core/config/NoAuth.h`），暴露 `constexpr bool kNoAuth`。调用点写普通 `if (kNoAuth)`，不散落 `#ifdef`。不用运行时配置：决策写的就是编译开关，运行时开关还得防止被设置界面或 MCP 工具改掉。
2. **启动切入点只有一个：`WindowFrame::on_auth_state_changed()` 的未登录分支**（`app/WindowFrame_Auth.cpp:301-311`）。现在这里把窗口送去登录页（stack 0）。开关打开时改成：设了 PIN 就锁屏，否则调 `enter_terminal_after_auth()`（`:364`）进入 page 1。首个窗口在 `app/WindowFrame.cpp:1283-1407` 判断未登录且不在加载时，会落到 `:1406` 的 `on_auth_state_changed()`，所以不用另改初始路由。前提是 `AuthManager::initialize()` 在开关下立即结束加载，见第 3 条。
3. **`AuthManager` 自身改两处，都在 `auth/AuthManager.cpp`。** `initialize()`（`:421-453`）直接 `set_loading(false)`、emit、return，不读旧会话也不校验；否则机器上残留的旧会话会把状态变回已登录，违背“不伪造会话”。`fincept_api_key()`（`:361-372`）在没有会话时会回退读 SecureStorage 里的 `api_key`，旧 key 会漏出来，开关下要返回空。
4. **大部分后台服务已经按 `is_authenticated()` 自动静默，不用改。** 包括 SessionGuard、账户轮询、telemetry、Cloud sync、Enterprise 弹窗、Pricing 插页、credits 头解析，逐条证据见下表。
5. **网络兜底收在一个点上：`http_is_sendable_url()`**（`network/http/HttpClient.cpp:76-78`）。`HttpClient` 的 12 个公开请求方法都先过它（`:698`…`:895`），在这里加“Fincept 主机 + 不在白名单 → 拒绝”就行。**漏洞**：有几个客户端自建 `QNetworkAccessManager`，绕过 HttpClient，其中 `QuantLibClient` 的门控不在任何已有决策里。
6. **PIN 相关的“已登录且有 PIN”判断有 7 处，要换成同一个谓词。** 它们原本表达的是“有一个可锁的终端会话”。建议加一个 `has_terminal_session()`，开关下恒为真，否则等于 `is_authenticated()`，然后逐处替换。每处只改一行，但分散在 3 个上游文件里。
7. **会改坏的地方：** 有 3 条路径用 `logout()` 当“重新认证”，分别是 PIN 输错 5 次和 SecureStorage 损坏页的两个按钮。开关下 `logout()` 没有意义，要按决策换成“清空 SecureStorage 和 PIN，再进入终端”。
8. **隐藏页面没法收在一点。** 路由可以在 `DockScreenRouter::navigate()` 统一拒绝，但菜单、F 键栏、命令搜索的入口分散在 4 个以上文件。
9. **数据面板占位不在本票范围。** 套餐和 credits 辅助函数在未登录时本来就返回默认值（false / -1 / 空），不用改辅助函数本身。真正要改的是读这些值的约 20 个面板，按 NNL-119 的决策换成占位数据，那是另外的实现工作。

## 1. 开关怎么接进代码

| 项 | 做法 | 能否收在一点 | 改上游文件？ |
|---|---|---|---|
| CMake | 仿照 `CMakeLists.txt:382-387` 加 `option(FINCEPT_NO_AUTH ... OFF)` 和 `add_compile_definitions(FINCEPT_NO_AUTH=1)` | 是 | 是，在已有 option 区追加约 5 行，冲突面小 |
| C++ 侧谓词 | 新文件 `src/core/config/NoAuth.h`：`#ifdef FINCEPT_NO_AUTH constexpr bool kNoAuth = true; #else ... false #endif`，另加 `has_terminal_session()` 内联函数 | 是 | 否（新文件）。如果 CMake 用 glob 收集源码要确认能找到；只含头文件的话 include 即可 |

现有 `#ifdef FINCEPT_*` 的用法（`FINCEPT_HAS_QXLSX` 14 处等）说明编译宏是这个仓库的惯例。用 `constexpr bool` 而不是 `#ifdef`，两条分支都会参与编译，关着开关的上游构建也能发现语法错误。

## 2. 接缝清单

图例：“自动”表示开关下 `is_authenticated()==false` 已经让它按目标行为工作，不用改代码。

### 2.1 AuthManager 本体（`auth/AuthManager.cpp`，上游文件）

| 位置 | 开关打开后 | 能否收在一点 | 改上游？ |
|---|---|---|---|
| `initialize()` `:421-453` | 跳过 `load_session()` 和 `validate_saved_session()`，`set_loading(false)` 后 emit `auth_state_changed`。`is_loading_` 初值为 true（`AuthManager.h:264`），必须显式清掉，否则各处的 `is_loading()` 分支会一直等 | 是 | 是，函数开头加 3-4 行 |
| `fincept_api_key()` `:361-372` | 返回空。现在会回退读 SecureStorage 的 `api_key`（`:368-370`） | 是 | 是，1 行 |
| `is_authenticated()` `AuthManager.h:23` | 不改，自然为 false | — | 否 |
| `refresh_user_data()` | 自动：注释写明“No-op when signed out”（`AuthManager.h:90`） | — | 否 |
| `logout()` | 开关下不应被调用。调用方见 2.3 | 在调用方处理 | — |
| login/signup/OTP/MFA/Google 系列 | 自动：入口在登录栈里，开关下不会显示 | — | 否 |

### 2.2 启动与路由（让启动直接进 page 1）

| 位置 | 开关打开后 | 能否收在一点 | 改上游？ |
|---|---|---|---|
| `main.cpp:1845` → `TerminalShell::bootstrap_auth()`（`app/TerminalShell.cpp:272-306`） | 不改。它调 `initialize()`（`:284`），短路后加载立即结束。PinManager 和 InactivityGuard 的初始化照常，PIN 可选时仍然需要 | — | 否 |
| `WindowFrame::on_auth_state_changed()` 未登录分支 `app/WindowFrame_Auth.cpp:301-311` | **主切入点**：`if (kNoAuth)` → 设了 PIN 且门没开就锁屏（复用 `:266-273` 的写法），否则 `enter_terminal_after_auth()` | 是 | 是，约 10 行 |
| 同函数 `:193-199`（锁屏时未登录 → 清 `locked_` 去登录页） | 开关下未登录是常态。这里要改用 `has_terminal_session()`，否则锁屏会被这条分支直接放行 | 用谓词 | 是，1 行 |
| 首个窗口初始路由 `app/WindowFrame.cpp:1283-1313` | 自动：未登录且不在加载时走 `:1405-1407` 的 `on_auth_state_changed()`，进入上面的分支 | — | 否 |
| `enter_terminal_after_auth()` `WindowFrame_Auth.cpp:364-450` | 布局恢复和仪表盘兜底（`:379-403`）、仪表盘预热（`:409-413`）照常。Enterprise 弹窗（`:424-428`）自动静默，因为 `UpgradeDialog::maybe_show` 在 `EnterprisePromo.cpp:682` 未登录就返回。Pricing 插页（`:436`）自动静默。Chat Mode 预建（`:374-377`）要跳过，Chat Mode 本身也要隐藏 | Chat Mode 部分见 2.7 | 是，1 行条件 |
| `leave_pricing()` `:340-344` | 自动：Pricing 不可达 | — | 否 |
| `route_secure_store_problem()` `:104-181` | `saved_session_unreadable()` 不会再触发，因为 `load_session` 被跳过。PIN 记录损坏仍会显示阻塞页，处理见 2.3 | — | 见 2.3 |

### 2.3 用 `logout()` 表示“重新认证”的路径（开关下要换行为）

| 位置 | 现在 | 开关打开后 | 改上游？ |
|---|---|---|---|
| PIN 输错 5 次 `app/WindowFrame.cpp:484-490`（`reauth_requested`） | `clear_pin()` + `logout()` → 登录页 | 按决策：清空 SecureStorage 和 PIN，再进入终端 | 是 |
| 阻塞页“重新登录” `WindowFrame_Auth.cpp:138-143` | 清 PIN + `logout()` | 同上，或在开关下隐藏这个按钮 | 是 |
| 阻塞页“重置” `WindowFrame_Auth.cpp:144-163` | `reset_all()` + 清 PIN + `logout()` | 去掉 `logout()`，改成重新路由（`on_auth_state_changed()`） | 是 |
| 工具栏 LOGOUT → `confirm_logout()` `app/WindowFrame_Actions.cpp:56-67`，接线在 `WindowFrame.cpp:1148` | 确认框 + `logout()` | 按决策：设了 PIN 时换成“锁定”（`show_lock_screen()`），没设就隐藏 | 是 |

建议在 fork 自有文件里加一个 `no_auth::reset_and_enter(WindowFrame*)`，上面三处“重新认证”都改成调它。上游文件里每处只改一行调用。

### 2.4 “已登录且有 PIN”判断：换成 `has_terminal_session()`

这些地方用 `is_authenticated()` 表示“有个终端会话需要锁”。开关下没有会话但终端开着，不替换的话 PIN 就永远不生效。

| 位置 | 用途 |
|---|---|
| `app/main.cpp:1949-1953` | 启动时有 PIN 就以锁定状态启动。开关下判断改成 `has_pin()` 即可，因为加载已经结束 |
| `app/main.cpp:387` | 关闭最后一个窗口进 Launchpad 时上锁 |
| `app/WindowFrame.cpp:433-434` | 新窗口初始化 `pin_gate_cleared_` |
| `app/WindowFrame.cpp:1738` | 最小化时锁定 |
| `app/WindowFrame_Auth.cpp:194` | 见 2.2 |
| `app/WindowFrame_Auth.cpp:473-477` `show_lock_screen()` | 未登录就忽略锁屏请求。InactivityGuard 闲置锁和手动“锁定”都走这里 |
| `app/WindowFrame_Auth.cpp:206` 之后的 PIN 闸门 | 由 2.2 的新分支复用，不直接改 |

能否收在一点：谓词收在一个新头文件里，调用点仍要改 6 处，每处一行，涉及 `main.cpp`、`WindowFrame.cpp`、`WindowFrame_Auth.cpp` 三个上游文件。“没设 PIN 时闲置锁屏不生效”已经由 `on_terminal_unlocked()` 保证，那里要求 `autolock_wanted && has_pin()`（`WindowFrame_Auth.cpp:596`），不用改。

### 2.5 `SessionGuard` 和后台账户服务（全部自动）

| 位置 | 证据 | 开关下 | 改上游？ |
|---|---|---|---|
| `SessionGuard`（`main.cpp:1847` 栈上构造） | 只在 `authenticated && !api_key.isEmpty()` 时 `start()`，否则 `stop()`（`auth/SessionGuard.cpp:24-29`）。构造时只调 `ensure_input_tracking()`（`:21`） | 不会开始心跳。想更干净可以在 `main.cpp` 用 `if (!kNoAuth)` 包住构造，但不必要 | 否（可选 1 行） |
| 3 分钟账户轮询 `WindowFrame.cpp:1416-1425` | `if (!auth.is_authenticated()) return;` | 静默 | 否 |
| 回到前台刷新 `WindowFrame.cpp:1438-1445` | 同上 | 静默 | 否 |
| Telemetry `core/telemetry/UsageReporter.cpp:475-477` | `maybe_send()` 要求已登录 | 不发送。`TerminalShell.cpp:202` 仍会 `start()`，只有本地记账，没有网络请求。要彻底关掉可以在这里加条件 | 否（可选） |
| Cloud sync `services/cloud/CloudSyncEngine.cpp:248-254` | 可用性和凭据都要求 `authenticated && api_key` | 静默。`main.cpp:985-1006` 注册 adapter 不联网。设置里的 Cloud Sync 页（`screens/settings/CloudSyncSection.cpp`）要隐藏，见 2.7 | 否 |
| Enterprise 自动弹窗 `ui/widgets/EnterprisePromo.cpp:682` | 未登录就返回 | 静默 | 否 |
| credits 头 `network/http/HttpClient.cpp:500-518` | `api_key_` 为空就返回（`:511`），而且请求会被 2.6 拦掉 | 静默 | 否 |
| 认证头 `HttpClient.cpp:406-412` | `api_key_` 和 `session_token_` 只在登录流程里设置 | 不会附加 | 否 |

### 2.6 网络：`HttpClient` 拒绝 Fincept 主机

| 位置 | 开关打开后 | 能否收在一点 | 改上游？ |
|---|---|---|---|
| `http_is_sendable_url()` `HttpClient.cpp:76-78` | 加一条：开关下，主机等于 `base_url_` 主机（复用 `is_fincept_url` `:386-389` 的逻辑）而且路径不在白名单 → false。拒绝时走现有的 `http_reject_bad_url`（`:83-88`），异步回调错误，调用方已经会处理。错误文案最好另给一个（“no-auth build: Fincept API disabled”），方便排查 | 是。12 个公开方法都先过它（`:698,711,730,748,767,789,803,833,848,862,875,895`） | 是，约 5 行，外加白名单数组（可以放在 fork 新文件里） |
| 绕过 HttpClient 的客户端：`services/quantlib/QuantLibClient.cpp:326-330`（自建 NAM，访问 `api.fincept.in/quantlib/*`） | **没有被 HttpClient 兜住**。`QuantLibScreen` 用 `is_authenticated()` 门控（`screens/quantlib/QuantLibScreen.cpp:987,1232,1497,1595`），开关下会显示“需要登录”而不是占位 | 否 | 是 |
| `screens/chat_mode/ChatModeService.cpp:199-200`（自建 NAM） | Chat Mode 隐藏后不可达 | 随 Chat Mode 隐藏 | 否 |
| `services/llm/LlmService.cpp:1220`（线程 NAM）走 Fincept LLM | 按 LLM 决策，从 provider 列表去掉 Fincept LLM 后不可达 | 由 LLM 决策票负责 | — |
| `network/cloud/CloudClient`（自建 NAM） | 凭据只在已登录时设置（`CloudSyncEngine.cpp:253-254`），引擎不会启用 | 自动 | 否 |
| `GeocodingService` / `PortsCatalog` / `ImageryTiles` | 只是 User-Agent 里带 fincept.in 字样，访问的是第三方主机 | 不涉及 | 否 |

### 2.7 隐藏账户类页面和 Chat Mode

| 位置 | 开关打开后 | 能否收在一点 | 改上游？ |
|---|---|---|---|
| 路由 `app/DockScreenRouter_Navigation.cpp:62-79` `navigate()` | 在锁定检查旁加一条：开关下拒绝 `profile` / `support`。MCP 工具、命令栏、恢复的布局等编程调用都会被挡住 | 路由是一点 | 是，约 4 行 |
| 工厂注册 `app/WindowFrame_Setup.cpp:247,250` | 开关下不注册。`factories_.contains` 一处检查不过，旧布局里的这些面板会被跳过（`DockScreenRouter_Materialize.cpp:227,294`） | 是 | 是 |
| 入口：`ui/navigation/ToolBar.cpp:830,922`（菜单）、`ui/navigation/FKeyBar.cpp:38`（F 键）、`core/command/CommandSeed.cpp:53,132,410-413`（命令搜索）、`core/actions/builtin_actions.cpp:1021`（`billing.plans` 动作）、`ui/navigation/search/SearchSources.cpp:62` | 隐藏或不注册 | **否**，5 个文件 | 是 |
| 工具栏用户名、credits、套餐按钮和 ENTERPRISE `ui/navigation/ToolBar.cpp:179-181,237-243,678-713`，接线在 `WindowFrame.cpp:1148-1159` | 现在未登录显示 `---`（`:687-694`）。开关下隐藏这几个控件，LOGOUT 按 2.3 处理 | 收在 `ToolBar.cpp` 一个文件（`refresh_user_display` + `apply_responsive_layout` `:510`） | 是 |
| Chat Mode：`WindowFrame.cpp:459-462`（4 秒预建）、`WindowFrame_Auth.cpp:374-377`、`WindowFrame_Actions.cpp:69`（`toggle_chat_mode`，F9 和 CHAT 按钮） | 开关下 `toggle_chat_mode()` 直接返回，两个预建计时器也跳过。CHAT 按钮要隐藏 | `toggle_chat_mode` 是一点，预建和按钮另算 | 是 |
| 设置里的 Cloud Sync 页 `screens/settings/CloudSyncSection.cpp` / `SettingsScreen.cpp` | 隐藏 | 是 | 是 |
| `LoginScreen.cpp:208`、`PricingScreen.cpp:393-966` | 不可达，不改 | — | 否 |

### 2.8 Requirement 框架（`ui/widgets/RequirementsLive.cpp`）

| 位置 | 现在（未登录） | 开关打开后 | 能否收在一点 | 改上游？ |
|---|---|---|---|---|
| `signed_in()` `:22` | false → 需要 `Requirement::signed_in()` 的面板显示“SIGN IN”设置页 | 保持 false，不伪造。面板改成占位（见 2.9）。`sign_in_pending()`（`:24-29`）自动为 false | — | 否 |
| `credit_balance()` `:80-86` | 返回 -1 | 不改 | — | 否 |
| `open_setup_link()` `:114-125`，`"plans"` 和 `"login"` | 打开 Pricing / 登录页 | 开关下这两个链接都不做事，作为兜底，防止残留按钮把用户送回登录页 | 是 | 是，2 行 |
| `WindowFrame.cpp:677-684`（导航到 `"login"`） | 未登录就 `show_login()` | 开关下直接返回 | 是 | 是，1 行 |

用到 `Requirement::signed_in()` / `credits()` 的地方：`screens/calendars/CalendarPanel.cpp`、`screens/chat_mode/ChatStartPage.cpp`、`screens/economics/panels/FinceptMacroPanel.cpp`、`screens/profile/ProfileScreen.cpp`（2）、`screens/support/SupportScreen.cpp`（2）、`ui/widgets/AutoLoadPane.cpp`。Profile、Support、ChatStartPage 会随页面隐藏而消失，剩下的 3 个是占位数据要处理的对象。

### 2.9 套餐和 credits 辅助函数（自动返回默认值，调用方转给占位数据票）

辅助函数本身不改：

| 辅助函数 | 开关下的值 |
|---|---|
| `SessionData::has_paid_plan()` / `plan_label()` / `effective_plan()`（`auth/AuthTypes.h:299-327`） | 未登录时 session 为空，返回 free 或空 |
| `billing::PlanAccess::is_paid()`（`services/billing/PlanAccess.cpp:43-46`）、`account_key()`（`:94-97`） | false / 空，`has_table()` 为 false，“Included with Pro”一类标记全部隐藏（`PlanAccess.h:9-11`） |
| `QuantLibAccess`（`services/quantlib/QuantLibAccess.cpp:138`） | false |
| `FinceptDataService::signed_in()`（`services/fincept_data/FinceptDataService.cpp:68-71`） | false → Fincept 数据接口不请求 |

读这些值、开关下要换成占位数据的调用方（26 个文件减去已隐藏的页面）：`screens/dashboard/widgets/{DataApiTiles,EconomicCalendarWidget,GeopoliticsEventsWidget,MaritimeVesselsWidget}.cpp`、`TileBilling.h`、`screens/calendars/{CalendarPanel,CalendarsScreen}.cpp`、`screens/economics/panels/FinceptMacroPanel.cpp`、`screens/equity_research/EquityDataTab.cpp`、`screens/geopolitics/GeopoliticsScreen.cpp`、`screens/gov_data/GovDataProviderPanel.cpp`、`screens/maritime/MaritimeScreen*.cpp`、`screens/portfolio/PortfolioInsightsPanel.cpp`、`screens/ai_quant_lab/QuantModulePanel_DeepAgent.cpp`、`screens/quantlib/QuantLibScreen*.cpp`，以及 `ui/widgets/{AutoLoadPane,PlanHint,ProAnalytics}.cpp`。服务层 `services/{economics,geopolitics,maritime}/*Service.cpp` 只要请求被 2.6 拒绝，就会返回错误。

**能否收在一点：否。** 按面板逐个处理，这是 NNL-119 里“数据面板改用占位数据”的工作量。`AutoLoadPane` 是多个面板共用的“需要登录”壳，可以优先在这里做一个通用占位态，覆盖面最大。

### 2.10 `fincept_api_key()` 的 6 个调用方（转给 LLM 决策票）

`screens/settings/LlmConfigSection_Providers.cpp:608,658,832`、`services/alpha_arena/ArenaModelRegistry.cpp:259`、`services/llm/LlmService.cpp:202,236`、`services/llm/LlmModelsApi.cpp:140`、`services/ai_quant_lab/AIQuantLabService.cpp:740`。2.1 改完后它们都拿到空 key。按“去掉 Fincept LLM、统一走 `Requirement::llm()`”的决策逐个处理即可，本票不重复。相关的还有 `screens/chat_mode/TerminalToolBridge.cpp:404` 和 `services/report_builder/ReportAiLlmBackend.cpp:95`，它们直接用 `is_authenticated()` 判断 Fincept LLM 能不能用。

### 2.11 其他只读调用（不改）

- `mcp/core/UiHostTerminal.cpp:163`：`signed_in` 报 false，只用于 `UiObserve.cpp:995` 的状态描述文字。可以考虑在开关下改成显示 “no-auth build”，非必须。
- 其余 `#include "auth/AuthManager.h"` 的文件（71 个里除上面列出的以外）主要只连接 `auth_state_changed` 信号做刷新。开关下这个信号只在启动时发一次，不需要改。

## 3. 改动量估计

| 类别 | 文件 | 是否上游文件 |
|---|---|---|
| 开关和谓词 | `CMakeLists.txt`（+5 行）、新 `core/config/NoAuth.h` | 1 个上游 + 1 个新文件 |
| 核心接缝（启动、锁、网络） | `AuthManager.cpp`、`WindowFrame_Auth.cpp`、`WindowFrame.cpp`、`WindowFrame_Actions.cpp`、`main.cpp`、`HttpClient.cpp`、`RequirementsLive.cpp` | 7 个上游文件，每个 1-15 行 |
| 隐藏界面 | `ToolBar.cpp`、`FKeyBar.cpp`、`CommandSeed.cpp`、`builtin_actions.cpp`、`SearchSources.cpp`、`DockScreenRouter_Navigation.cpp`、`WindowFrame_Setup.cpp`、`SettingsScreen.cpp` | 8 个上游文件 |
| 漏网的网络客户端 | `QuantLibClient.cpp` 或 `QuantLibScreen*.cpp` | 1-2 个 |
| 占位数据 | 约 20 个面板文件 | 另外的工作 |

## 4. 建议的实现顺序

1. 开关、`NoAuth.h`、`AuthManager::initialize()` 和 `fincept_api_key()` 短路、`on_auth_state_changed` 未登录分支。做完这一步就能直接进 page 1。
2. `HttpClient` 拒绝 Fincept 主机和白名单。
3. PIN 谓词替换（2.4）和“重新认证”路径（2.3）。
4. 隐藏界面（2.7）。
5. `QuantLibClient` 门控。
6. 占位数据（2.9）和 LLM 调用方（2.10），由各自的决策票驱动。
