# 哪些 Fincept 接口不登录也能用

调研票：NNL-121（地图 NNL-119「去掉登录：免登录直接使用终端」）。日期：2026-11-26。

## 结论

`HttpClient` 兜底白名单只放符号搜索两条：`GET /symbols/search` 和 `GET /market/search`。它们匿名返回 200，数据能用，服务端的 OpenAPI 也没有给它们声明鉴权。其余抽查的数据接口（`/data/*`、`/macro/*`、`/research/news-events`、`/news/analyze`、`/marine/vessel/*`）匿名请求一律返回 401 `API key required`，放进白名单也没有意义。

`/health`、`/marine/health` 也是匿名 200，但它们只是探活和接口目录，不返回业务数据。终端里只有 `MaritimeService` 调 `/marine/health`；海运面板本身会改用占位数据，没必要放行。

## 方法

1. 读代码，确认每个接口的请求方法、路径和参数，见下文「请求格式」。
2. 2026-11-26 用 curl 对 `https://api.fincept.in` 发匿名请求：不带 `X-API-Key`、`X-Session-Token`，也不带任何个人信息，User-Agent 用通用值。每个接口请求 1 到 2 次。
3. 读服务端公开的 `GET /openapi.json`（Fincept API 3.0.0），核对每个 operation 的 `security` 字段。

## 实测结果

| 接口 | 调用方 | 匿名状态码 | 返回是否可用 | OpenAPI 鉴权 | 放进白名单 |
|---|---|---|---|---|---|
| `GET /symbols/search?q=&limit=&country=` | `BackendSymbolSearch`（首选） | 200 | 可用，返回符号主表行 | 无 | **放** |
| `GET /market/search?q=&limit=&type=` | `MarketSearchService`、`BackendSymbolSearch`（`/symbols/search` 返回 404 时回落到这里） | 200 | 可用；`price` 等行情字段偏旧（实测 `price_as_of` 为 2026-10-13），只适合当符号检索用 | 无 | **放** |
| `POST /news/analyze` | `NewsService` | 401 | 不可用 | `APIKeyHeader` | 不放 |
| `GET /data/datasets` | `FinceptDataService` | 401 | 不可用 | `APIKeyHeader` | 不放 |
| `GET /data/crypto/global` | `DataApiTiles` | 401 | 不可用 | — | 不放 |
| `GET /data/rates/treasury` | `DataApiTiles` | 401 | 不可用 | — | 不放 |
| `GET /data/analyst/{symbol}` | `FinceptDataService` | 401 | 不可用 | — | 不放 |
| `GET /macro/upcoming-events?limit=` | `MacroCalendarService` | 401 | 不可用 | `APIKeyHeader` | 不放 |
| `GET /macro/ceic/countries` | `FinceptMacroService` | 401 | 不可用 | — | 不放 |
| `GET /research/news-events?…` | `GeopoliticsService` | 401 | 不可用 | `APIKeyHeader` | 不放 |
| `POST /marine/vessel/position` | `MaritimeService` | 401 | 不可用 | — | 不放 |
| `GET /marine/health` | `MaritimeService` | 200（约 45 秒才返回） | 只有服务状态和各接口的 credit 价目，没有业务数据 | 无 | 不放 |
| `GET /health` | 无 | 200 | 只是探活 | 无 | 不放 |

表中「—」表示没有逐条核对 OpenAPI，结论只来自实测。401 的响应体都是：

```json
{"success": false, "message": {"error": "unauthenticated", "message": "API key required", "hint": "Provide your key in the X-API-Key request header."}, "error_code": "HTTP_ERROR"}
```

（`/marine/*` 的 `message` 是字符串 `"API key required"`。）

## 请求格式（来自代码）

- 默认 base URL：`AppConfig::api_base_url()` 返回 `https://api.fincept.in`（`fincept-qt/src/core/config/AppConfig.cpp:57-58`）。
- 带鉴权头的逻辑：`HttpClient::build_request()` 对相对路径和同 host 的 URL，在有值时附加 `X-API-Key` / `X-Session-Token`，并调用 `telemetry::ClientInfo::apply_headers`（`fincept-qt/src/network/http/HttpClient.cpp:391-412`）。没登录时这两个头不会出现，所以终端里的匿名请求和上面的 curl 是等价的。不过 telemetry 头仍然会带上，白名单实现时要考虑要不要一起去掉（见下文「建议」）。
- `/symbols/search`：`q`（截到 64 字符）、`limit`（1–50）、可选 `country`（两位代码）（`fincept-qt/src/services/instruments/BackendSymbolSearch.cpp:89-97`）。
- `/market/search`：`q`（截到 50 字符）、`limit`（1–50）、可选 `type`（`BackendSymbolSearch.cpp:99-101`、`fincept-qt/src/services/markets/MarketSearchService.cpp:107-110`）。
- `BackendSymbolSearch` 先请求 `/symbols/search`，404 后记住改走 `/market/search`（`BackendSymbolSearch.cpp:135-152`）。
- `/news/analyze`：POST JSON `{url, headline?, text?}`（`fincept-qt/src/services/news/NewsService.h:232`、`NewsService.cpp:865-866`）。
- `/macro/upcoming-events?limit=200`（`fincept-qt/src/services/economics/MacroCalendarService.cpp:27`）；`/macro/<endpoint>`（`FinceptMacroService.cpp:137`）。
- `/research/news-events`：查询参数 `country`、`city`、`event_category`、`source`、`date_from`、`date_to`、`limit`、`page`（`fincept-qt/src/services/geopolitics/GeopoliticsService.cpp:29,116-129`）。
- `/marine/vessel/{area-search,position,multi,history}` 用 POST，`/marine/health` 用 GET（`fincept-qt/src/services/maritime/MaritimeService.cpp:82,303,418,487,593,673`）。

## 限流和 ToS

- 匿名请求 `/market/search` 的响应头里没有 `X-RateLimit-*` 或 `Retry-After`；`/symbols/search` 带 `cache-control: public, max-age=300`。前面有 Cloudflare。客户端代码注释提到服务端对 IP 有约 30 分钟的封禁（`MacroCalendarService.cpp` 的 `kMacroCalIpBlockRetry`），说明存在按 IP 的限流，但匿名额度没有公开。
- `openapi.json` 的 `info.termsOfService` 为空，`/terms` 返回 404。没有找到约束匿名使用的公开 ToS。白名单接口应保持终端现有的调用频率（按键搜索，不做批量轮询）。

## OpenAPI 里其余免鉴权接口

806 个 operation 中有 33 个没有声明鉴权。除去上面两条符号搜索，其余是探活（`/`、`/health`、`/research/health`）、符号元数据（`/symbols/changes`、`/symbols/sources`、`/symbols/{instrument_id}`）、登录与支付流程（`/auth/status`、`/user/auth/google/*`、`/cashfree/plans`）、客服（`/support/categories` 等）和 webhook。终端里没有代码调 `/symbols/changes`、`/symbols/sources`、`/symbols/{instrument_id}`，所以白名单不需要它们。

## 建议

- 白名单：`GET /symbols/search`、`GET /market/search`，按「方法 + 路径前缀」精确匹配，别的一律拒绝。
- 白名单请求不附带 `ClientInfo` 的 install / run id 头，和「telemetry 全关」的决策保持一致。
- `/market/search` 返回的价格字段偏旧，界面不要把它当实时行情展示。

## 来源

- 源代码：上文各处 `fincept-qt/src/...` 引用。
- 实测：2026-11-26 对 `https://api.fincept.in` 的匿名 curl 请求。
- 服务端规范：`https://api.fincept.in/openapi.json`（Fincept API 3.0.0），`https://api.fincept.in/docs`。
