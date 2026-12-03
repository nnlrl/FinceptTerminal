# fincept-terminal

FinceptTerminal fork 的二次开发：一个本机单用户使用的桌面金融终端，可以不登录 Fincept 账户直接使用。

## LLM

**LLM 可用**：
至少有一个配齐了的用户 provider（model 加 key，或者本地 endpoint），或者有一个选中的 harness。只看本机配置，不做联网探测。
_Avoid_: LLM 已配置、LLM 已连接

**Harness**：
本机已安装的 agent CLI（如 Claude Code、Codex），终端把它当子进程调用，让它来回答 AI 请求。
_Avoid_: 本地 agent、coding agent

**选中的 harness**：
用户在本地 agent 列表里明确选定的那一个 harness，选定即表示同意数据共享。默认没有；不论 harness 用订阅还是 API key 登录，没选中就不算 LLM 可用。
_Avoid_: 默认 harness、已连接的 harness

## Chat Mode

**运行**：
交给一个引擎（harness、本地 LLM 或云端 agent）执行的一次任务，从发出到结束。Chat Mode 里每发一条消息就是一次运行。
_Avoid_: 任务、job、调用

**会话**：
Chat Mode 里由多次运行组成的一段对话，后一次运行能接着前面的内容追问。只保存在本机。
_Avoid_: 对话、聊天记录、session

## 免登录

**隐藏**：
免登录构建里，一个页面或动作的所有入口都不出现，从程序里也打不开；不留"需要登录"之类的提示。
_Avoid_: 禁用、下线、置灰

**数据面板**：
常驻显示后端数据集的面板或 widget，如日历、宏观、Equity Research 的数据 tab。按用户输入算出结果的计算服务（如 QuantLib）和按次生成的报告（如 Pro Analytics）不算数据面板。
_Avoid_: 数据页、数据服务

**隐藏清单**：
免登录构建里所有被隐藏的页面和动作的唯一名单。要多藏一项，只往这份名单里加。
_Avoid_: 黑名单、屏蔽列表

## 数据

**数据集**：
数据面板里能单独选数据源的最小单位，如财报日历、美债收益率曲线。一个数据面板含一个或多个数据集；一个数据集在每个市场（美股、A 股）各选一个数据源。
_Avoid_: dataset、数据接口、数据表

**数据源**：
给数据集提供真实数据的外部服务，如 FRED、Nasdaq、akshare。每个数据源要么可用，要么缺 key，要么不可用（写明原因，如只有付费、停止注册、接口失效）；选中的数据源不可用时，数据集就显示"不可用"和原因。
_Avoid_: provider、数据提供商、API

**占位数据**：
随程序打包的样例数据，只用于测试，不在界面上冒充真实数据。
_Avoid_: 假数据、mock 数据、样例数据
