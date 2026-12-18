# 开发日志（CHANGELOG）

> 记录项目里程碑与重要变更；每条一句话说明「做了什么 / 改了哪些路径 / 如何验证」。
> 新条目追加在最上方。功能开发请同时更新 `docs/项目现状.md` 对应状态。

## 2026-12-19 · M1a：地形贴地与角色控制

- 新增 `代码/ThreeTower/src/game/`：`json`（轻量 JSON DOM，无第三方下载）、`terrain`（`terrain_meta.json` + 16-bit 高度图 `stbi_load_16_from_memory` + 双线性 / 法线 / 坡度 / 地标）、`player`（胶囊 r0.4×h1.7、6 m/s、跳跃 1.0m、重力 20、坡度上限 42°、土狼 0.10s、跳跃缓冲 0.12s、边界夹紧）、`session`（60Hz 固定步长、第三人称跟随相机、鼠标视角、滚轮 3–12m、高度图相机避障、`GLFW_CURSOR_DISABLED` 捕获、Esc 暂停、HUD、Nexo `Idle/Run` 手动循环）、`selftest`（`--game-selftest`）。
- `main.cpp`：新增 `--game`、`--game-selftest`、`--spawn x y`；游戏模式分支不改动默认查看器与 `--selftest` 行为；修复 C4305（`4.2` → `4.2f`）。`ThreeTower.vcxproj(.filters)` 纳入新增源文件；`.gitignore` 新增 `saves/`、`selftest_shots/`。
- 验证：MSBuild `Release|x64` 通过、无警告；`--game-selftest` 22 PASS / `0 failure(s)`（已知点高程 delta ≤0.001m、行走 6.00m/1s 贴地、跳跃顶点 1.001m、坡度阻挡、边界夹紧）；`--selftest selftest_shots` 23 张截图 / 103 PASS / `0 failure(s)`；`--game --spawn -45 20` 冒烟运行 5s 无崩溃、stderr 为空。
- 同步：`代码/ThreeTower/README.md`、`docs/项目现状.md`。

## 2026-12-19 · 开工前评审与决策落地

- 新增 `docs/开工前评审纪要.md`：基线与资产实测（`--selftest` 23 图 / 103 PASS / 0 FAIL；地形高度 11 点对齐）、渲染/架构/玩法/美术/工程缺口清单、外部参考，以及已确认决策 D1–D6。
- 重写 `docs/下一步开发计划.md`：按 D1（堡垒试炼/队长/宝珠全部在 S4–S6 室内，外景只作入口）重排 M1a/M1b/M1c/M2–M7；VFX 最小系统提前到 M2；补充 `--game` / `--game-selftest` 验收与存档规格。
- 同步 `docs/README.md`（登记评审纪要）、`docs/项目现状.md`（新增评审状态行）、`docs/玩法开发说明.md`（§4 注记外景试炼锚点为遗留）、`AGENTS.md`（仓库体积说明改为实际约 499MB 并提示不再提交大体积文件）。
- 验证：仅文档变更，未改源码与资产；构建与 `--selftest` 行为不变。

## 2026-12-18 · 文档整理与交接准备

- 建立 `docs/` 目录：新增 `docs/README.md`（文档索引）、`docs/项目现状.md`、`docs/下一步开发计划.md`、`docs/交接说明_队友B.md`、`docs/CHANGELOG.md`。
- 移动 `玩法开发说明（给人看的）.md` → `docs/玩法开发说明.md`（正文未改）；归档 `scripts/TASK_S3_stair_planA.md`、`scripts/TASK_enemy_stageB_multiskin.md` → `docs/archive/`。
- 删除根目录 `阅读文件夹.miora`、`第二回话（人物）.miora`（AI 画布元数据）与 `资源/模型/未命名.blend`（孤立草稿）；`.gitignore` 增加 `*.miora`。
- 新增根 `AGENTS.md`（项目约定 + git 使用规则 + subagent 使用规则）。
- 重写根 `README.md` 为项目总入口；修正 `PROGRESS.md`、`OPENGL_AI接入规范.md`（仅 2 处路径引用）、`敌人与Boss建模需求.md`（路径引用）、`代码/ThreeTower/README.md`（状态同步）中的失效引用。
- 验证：仅文档 / 忽略规则变更，未改源码与资产；构建与 `--selftest` 行为不变。

## 2026-12-18 · 引擎多蒙皮接入完成

- `代码/ThreeTower` 支持每实例独立骨架 / TBO 的多蒙皮：加载 7 个敌人 `_anim.glb`（44 clip），`play()` / `updateSkinned()` / `poseSkinned()`，`ANCHOR_*` 随骨骼更新；`--selftest` 23 张截图全部 PASS（新增敌人攻击姿势截图）。
- 记录：`代码/ThreeTower/README.md`、`OPENGL_AI接入规范.md` §26 顶部接入状态。

## 2026-12-18 · 敌人阶段 A + B 资产交付

- 阶段 A：8 个静态 glb 全部完成（`Knight`、`Shade`、三队长 `CaptainMessenger/Warden/Nightwatch`、三 Boss `Millstone/Sludge/AshGuard`），见规范 §17–§24。
- 阶段 B：7 个蒙皮 glb `export/<EnemyID>_anim.glb` 交付（44 clip，30fps LINEAR、原地无位移），见规范 §25–§26；`Shade` 无蒙皮。
- 记录：`scripts/PROGRESS.md`、`export/<ID>_export_report.txt`、`deliver/*/README.md`。

## 2026-12-17 · 室内场景 S1–S6 全部完成

- S3 烽火塔、S5 潮闸堡、S6 余烬岗室内完成并验收（10/10），至此 S1–S6 六个 `scene_*.glb` 全部交付；S3 按方案 A 修正塔顶楼梯口，S2/S4/S6 完成人形尺度修正。
- 记录：`OPENGL_AI接入规范.md` §11–§16、`scripts/PROGRESS.md`。

## 2026-12-15 · 外部资产与引擎查看器完成

- 外部 9 个 glb（地形 / 草地 / 河面 / 三座建筑 / 三座堡垒）+ 主角 Nexo 完成；`代码/ThreeTower` 查看器实现光照 / 阴影 / HDR Bloom / 风摆 / 河流 / 状态切换 / `--selftest`。
- 提交 `8f8d835 修改`。

## 2026-12-13 · 项目启动

- 初始提交 `c29598e`、`393bdb9 初步修改`；故事稿 v0.2、玩法设计 v0.2 定稿。

## 2026-12-18 · 交接提交

- `d4e3ebc 交接`：打包全部模型、脚本、规范、引擎代码与文档，交给队友 B 做玩法实现。
