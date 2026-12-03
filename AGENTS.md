# fincept-terminal

基于 fork 的 FinceptTerminal 做二次开发。FinceptTerminal 是一个桌面金融终端：C++20 + Qt 6 主程序，内嵌 Python 3.11+ 做数据和分析。

## 目标

- 在 fork 上做二次开发，同时能持续同步上游。
- 待补充：具体要改什么、做到什么算完成。

## 仓库与上游

- `origin`：我的 fork，`https://github.com/nnlrl/FinceptTerminal`
- `upstream`：原仓库，`https://github.com/Fincept-Corporation/FinceptTerminal`
- 同步上游：`git fetch upstream && git merge upstream/main`（或在功能分支上 rebase）。改动尽量放在功能分支，`main` 跟上游保持易合并。
- 许可证是 AGPL-3.0：分发或对外提供网络服务时，修改后的源码也要按 AGPL 公开。

## 结构

- `fincept-qt/`：主程序，CMake 工程。
  - `src/`：`app/` 启动，`core/` 基础设施，`ui/` 通用组件，`screens/` 各功能页面，`network/`、`storage/`、`auth/`、`datahub/`、`mcp/`、`trading/`、`algo_engine/`、`services/`，`python/` 是 C++ 调 Python 的桥。
  - `scripts/`：Python 数据源与分析脚本（大量 `*_data.py`、akshare 等）。
  - `tests/`：Qt Test，默认不编译。
  - `CMakePresets.json`：`linux-release`、`macos-release`、`win-release`、`win-dev`。
- `docs/`：`ARCHITECTURE.md`（架构和子系统）、`GETTING_STARTED.md`、`CPP_CONTRIBUTOR_GUIDE.md`、`PYTHON_CONTRIBUTOR_GUIDE.md`、`adr/`。改代码前先读对应部分。
- `setup.sh`：一键装依赖（Qt 6.8.3、CMake 3.27+、Python 3.11+）并构建。

## 命令

首次安装可在仓库根目录运行 `./setup.sh`。使用仓库内 `.qt/` 的 Qt 6.8.3、CMake 和 Ninja 时，在 macOS 的 `fincept-qt/` 下运行以下命令。若当前 worktree 复用原 checkout 的依赖，把 `FINCEPT_QT_ROOT` 的赋值改为原 checkout 下 `.qt/` 的绝对路径。

```sh
FINCEPT_QT_ROOT="$(cd .. && pwd)/.qt"
export PATH="$FINCEPT_QT_ROOT/tooling/bin:$PATH"
CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake --preset macos-release \
  -DCMAKE_PREFIX_PATH="$FINCEPT_QT_ROOT/6.8.3/macos" \
  -DOPENSSL_ROOT_DIR=/opt/homebrew/opt/openssl@3
cmake --build --preset macos-release --parallel 4
./build/macos-release/FinceptTerminal.app/Contents/MacOS/FinceptTerminal
```

- 快速迭代可在配置时加 `-DFINCEPT_DEV_BUILD=ON`。
- 测试可在配置时加 `-DFINCEPT_BUILD_TESTS=ON`，构建后运行 `ctest --test-dir build/macos-release`（待本机验证）。

已在 `main` 的 `008b6e45` 上完成本机构建，并用临时 `FINCEPT_DATA_DIR` 运行原生 Cocoa `--smoke-test`，成功创建全部 53 个界面并以状态码 0 退出。

## 约定

- 沿用上游代码风格，见 `docs/CPP_CONTRIBUTOR_GUIDE.md` 和 `docs/PYTHON_CONTRIBUTOR_GUIDE.md`。
- 上游 `.gitignore` 有 `*.md`，本文件和 `CLAUDE.md` 是强制加入的；新增 Markdown 文件要 `git add -f`。
- 待补充：提交信息格式、分支命名。

## Agent skills

### Issue tracker

Issue 在 Linear：team `NNL`，project `fincept-terminal`（P-NNL-4），用 Linear MCP 工具读写。See `docs/agents/issue-tracker.md`.

### Triage labels

用默认五个标签：`needs-triage`、`needs-info`、`ready-for-agent`、`ready-for-human`、`wontfix`。See `docs/agents/triage-labels.md`.

### Domain docs

Single-context：根目录 `GLOSSARY.md` + `docs/adr/`。See `docs/agents/domain.md`.

## 知识库

个人知识库在 home repo 的 `knowledge/`，本机路径见全局指令里的 "Agent Home" 块。查资料或沉淀知识时，先读 `<home>/knowledge/AGENTS.md`，再按 `<home>/skills/llm-wiki/SKILL.md` 操作。只跟本项目有关的内容留在本项目。
