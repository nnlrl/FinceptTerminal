# NewsLiquid 接入原型（throwaway）

> 这是一个用于比较界面结构和接入边界的临时原型，不属于生产代码，也不会访问 NewsLiquid 账户或提交订单。

## 运行

直接双击 `NewsLiquidPrototype.html`，或者在 macOS 终端执行：

```sh
open fincept-qt/src/screens/news/prototypes/NewsLiquidPrototype.html
```

原型支持三个可分享的查询参数：

- `?variant=wire`：WIRE / 证据流。接近当前 `NewsScreen` 的 feed + detail 结构。
- `?variant=board`：CATALYST BOARD / 催化剂看板。把高影响事件、方向信号、watchlist 和来源健康并排展示。
- `?variant=matrix`：SIGNAL MATRIX / 信号矩阵。默认打开，使用 Fincept 风格的长方形标签页，下面是高密度事件表，右侧是只读接入合同和来源健康。

底部切换条支持鼠标和 `←` / `→` 键。Matrix 作为默认入口，矩形标签页可直接切换 ALL EVENTS、NEWS、MARKET、ONCHAIN、LISTING 和 SOCIAL。页面内的刷新、搜索、筛选、故事选择和订阅开关都只改变内存状态，状态会显示在页面状态条中。

## 当前接入假设

官方 OpenNews 文档给出的只读查询入口是 `POST https://ai.6551.io/open/news_search`，认证通过本地 `OPENNEWS_TOKEN` 环境变量传入。实时订阅使用 `wss://ai.6551.io/open/news_wss?token=...`，客户端发送 `news.subscribe`，服务端推送 `news.update` 或 `news.ai_update`。

原型只验证字段和布局，不实现 token 管理、网络请求、持久化、WSS 重连、费用计量或交易动作。建议后续第一阶段沿用 `NewsService` 的只读边界，把 `text`、`newsType`、`engineType`、`coins[]`、`aiRating`、`link`、`ts` 映射成 `NewsArticle`，再由现有 `NewsScreen` 负责过滤、聚类、详情和分析。
