# AGENTS.md — 《三塔之村》AI 协作者规则

> 本文件写给在本仓库工作的 AI Agent（含队友 B 的 AI 协作者与后续接手的 AI）。
> 开始任何工作前先读本文件，再读 `docs/项目现状.md` 与 `docs/下一步开发计划.md`。

## 1. 项目速览

- 课程设计《三塔之村》：C++20 + OpenGL 4.5 Core + GLSL 450 + Windows；引擎在 `代码/ThreeTower/`，资产在 `资源/模型/ThreeTowers/`。
- 模型与渲染侧已完成并**冻结**；当前工作重点是**玩法实现**（见 `docs/下一步开发计划.md`）。
- 工作分支 `yun-feature`（跟踪 `origin/yun-feature`）；基础提交 `d4e3ebc 交接`。

## 2. 必读文档与权威顺序

1. `AGENTS.md`（本文）
2. `docs/项目现状.md` —— 状态 / 分支 / 缺口 / 禁区
3. `docs/下一步开发计划.md` —— 里程碑与验收
4. `docs/玩法开发说明.md` —— 资产 / 锚点 / 接口 / §9 待办
5. `资源/模型/ThreeTowers/OPENGL_AI接入规范.md` —— 按需精读 §4.1 / §8 / §11–§16 / §26.4

状态或接口冲突时的权威顺序：`OPENGL_AI接入规范.md` > `export/*_export_report.txt` > `*_meta.json` > `scripts/PROGRESS.md` > 设计文档 > `docs/玩法开发说明.md`。

## 3. 硬性禁区

- 不修改、不重新导出 `资源/模型/ThreeTowers/export/` 下的任何 glb。
- 不修改、不保存 `资源/模型/ThreeTowers/ThreeTowers.blend` 与 `scripts/*.py` 建模脚本。
- 不改节点前缀约定（`OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_`）与关键节点名；不改材质名与 `place` 坐标。
- 不改 `OPENGL_AI接入规范.md` 的 § 编号结构；如需补注，在对应 § 内追加说明，不动既有编号。
- 不破坏现有 `--selftest` 的 23 张截图与断言（玩法侧新自检另加开关或另写，不删旧断言）。
- 不把 `x64/`、`.vs/`、`*.blend1`、临时截图、日志、大体积导出物提交进 git。

## 4. 开发约定

- 代码：C++20；新增玩法逻辑建议放 `代码/ThreeTower/src/game/`，`main.cpp` 只保留窗口 / 输入 / 循环编排 / 调试开关。注释可用中文。
- 数据外置：元素反应表、敌人参数、谜题配置、对话文本放数据文件（如 `资源/玩法数据/*.json` 或 `代码/ThreeTower/data/`），避免魔数散落。
- 改了渲染 / 加载 / 资产引用后必须构建并运行 `--selftest`（`cd 代码\ThreeTower\x64\Release`，`ThreeTower.exe --selftest selftest_shots`，结尾 `0 failure(s)`）。
- 手册与文档：中文、相对仓库根写路径、代码块标注语言；新增文档放 `docs/` 并在 `docs/README.md` 登记。
- 每完成一个可验证步骤：更新 `docs/CHANGELOG.md`（新条目置顶）、更新 `docs/项目现状.md` 状态表、必要时勾选 `docs/玩法开发说明.md` §9，并在同一提交中带上。

## 5. Git 使用规则

### 5.1 自主权（Agent 可自行执行，无需逐步询问）

- 只读操作：`git status` / `diff` / `log` / `show` / `blame` / `branch`（查看）/ `stash list`。
- 常规操作：`git add`（按路径精确添加）、`git commit`、`git stash push/pop`、`git fetch`、`git branch`（创建/切换本地分支）。
- 完成一个完整可验证的小步骤后，Agent 应**主动提交**，不必等人工提醒。
- 需要时可在当前分支基础上新建特性分支继续工作（命名见 5.2）。

### 5.2 分支约定

- 默认在 `yun-feature` 上开发并提交。
- 较大改动或并行实验时，从当前分支切 `feat/<简述>`、`fix/<简述>`、`docs/<简述>`（英文短横线小写），完成后合回 `yun-feature`。
- 不直接向 `origin/main` 提交或推送；不修改 `代码优化` 分支。

### 5.3 提交粒度与信息

- 一提交只做一件事：完成一个可验证的小步骤即提交；不要把「重构 + 新功能 + 文档」混在一起。
- 提交信息：`<类型>: <中文简述>`，类型 `feat | fix | refactor | docs | test | chore | asset`。
- 正文可选，写明动机与验证方式（例如「验证：x64 构建通过；`--selftest` 0 failure(s)」）。
- 示例：`feat: 地形高度采样与角色贴地`、`docs: 补充交接说明`、`fix: 修正室内场景加载路径`。

### 5.4 提交前检查

1. `git status` 确认只包含本次相关文件；无 `x64/`、截图、临时日志、`*.blend1`。
2. 若改动涉及代码 / 资产加载：先构建，再跑 `--selftest`，确认 `0 failure(s)`。
3. 若新增二进制资产：先看体积（现有仓库 `.git` 已约 499MB，其中 `previews/` 与 `deliver/` 占大头；避免误提交大文件）。
4. 同步 `docs/CHANGELOG.md` 与 `docs/项目现状.md`（同提交带上）。

### 5.5 高风险操作（执行前必须先征得人工确认）

- `git push`、`git push --force` / `--force-with-lease`。
- `git reset --hard`、`git rebase`、`git commit --amend` 已推送的提交、重写提交历史。
- 删除 / 重命名远端分支、修改 tag。
- 丢弃工作区改动：`git checkout -- <file>`、`git restore <file>`、`git clean -f`、`git stash drop`。
- 合并冲突无法确认取舍、或发现工作区里存在非自己产生的改动（不要贸然 revert，先报告）。

### 5.6 冲突与失败处理

- 提交被拒（hook / 冲突）：读错误信息，修复后 `git add` 重试；不要绕过校验（如 `--no-verify`）。
- 操作后状态异常：先用只读命令（`status` / `log` / `reflog`）诊断，再决定；不确定时停下询问。

## 6. Subagent 使用规则

### 6.1 何时主动创建（积极自行创建，不必先问）

以下情形应自行使用 `subagent` 并行处理，提升速度与质量：

- **只读调研 / 清点**：同时查多个独立问题（如「列出所有室内锚点」「确认 44 个 clip 名与时长」「盘点 export 报告中的碰撞信息」）。
- **大范围搜索**：跨目录 grep、清点资产、核对文档与代码接口是否一致。
- **独立子模块实现**：任务可拆成互不改同一文件的模块时（如「敌人 FSM」与「HUD 面板」与「存档 JSON」分别由不同 subagent 实现，主 Agent 负责接口整合）。
- **辅助产出**：写自检 / 测试脚本、写数据文件、写文档草稿。
- **改动后独立审查**：完成一段改动后，派一个只读 subagent 对照文档与需求做代码审查，列出问题清单；主 Agent 自行修正。
- **多方案对比 / 交叉验证**：如数值取值、坐标换算核对。

### 6.2 何时不要创建

- 单文件小改动、需要强上下文连贯的连续推理、几分钟能完成的小任务（创建成本高于收益）。
- 前后强依赖的步骤不要并行（等 A 的结果才能决定 B 时，串行或等结果后再派）。
- 多个 subagent 不可同时写同一文件（避免相互覆盖）。

### 6.3 任务书写与边界

- 每个 subagent 任务自包含：**目标、输入文件路径、验收标准、输出物**；写清「只读」还是「可写文件范围」。
- **一写多读**：并行 worker 各自负责不同文件 / 目录；主 Agent 持有共享文件（如 `main.cpp`、`scene.h`）的写权限。
- 调研类任务要求返回：结论 + 文件路径 + 行号 / 章节号；不允许只说「已找到」。
- 审查类任务要求返回问题清单：位置、严重度（blocker / warning / 建议）、修复建议；不直接改文件，除非任务明确允许。
- 实现类任务要求：列出改动文件、自测方式（`--selftest` 或人工验证步骤）、遗留问题。
- 只把确认的事实当作结论：合并 subagent 结果前，主 Agent 对关键事实自己读文件核对一遍，不盲信。
- 规模控制：一次并行 2–4 个子任务为宜；子任务无法继续或输出异常时，主 Agent 接手完成并在总结里说明。

### 6.4 在 pi 环境中的调用方式

- 单个子任务：`subagent({ agent, task, cwd })`；多个独立任务：`workflow: "parallel"` 扇出；有依赖的多步工作：单次 workflow 编排并 `async`。
- 给 subagent 的任务里带上本文与对应权威文档路径，避免重复调研。
- 主 Agent 对最终提交与结果负责：subagent 的输出仍需经主 Agent 验证、整合后，再由主 Agent 执行 git 提交。

## 7. 本次接手（队友 B）的起点

- 先按 `docs/下一步开发计划.md` 从 M0 开始；建议优先打通 M3 风线样板。
- 遇到状态不明：先看 `docs/项目现状.md` 与 `docs/CHANGELOG.md`，再读源码 / 文档确认。
- 完成一个里程碑：更新 `docs/CHANGELOG.md`、`docs/项目现状.md`，并在提交信息中写明验证结果。
