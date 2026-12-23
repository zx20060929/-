# 《三塔之村》

旅行魔法师莱娅用风、水、火三种魔法，解开三座被黯蚀污染的建筑的封印：先到三座堡垒通过试炼、击败空甲队长取得元素宝珠，再进入建筑内部解谜、解放守护者。

> 课程设计 · C++20 / OpenGL 4.5 / GLSL 450 / Windows

## 目录结构

```
/
├── README.md                    本文件（项目总入口）
├── AGENTS.md                    AI 协作者必读：项目约定、git 规则、subagent 规则
├── docs/                        文档索引 / 项目现状 / 下一步开发计划 / 交接说明 / 开发日志 / 玩法开发说明
├── 代码/ThreeTower/             OpenGL 场景查看器（C++20 + GLFW / glad / GLM / cgltf / ImGui）
├── 资源/模型/ThreeTowers/       模型资产：export/ 导出 glb、ThreeTowers.blend 主工程、scripts/ 建模脚本、
│                                previews/ 预览图、deliver/ 独立查看副本、terrain/ 高度图、OPENGL_AI接入规范.md
├── 资源/角色/NexoITCH/          主角 Nexo 模型与动画
├── 资源/玩法数据/               玩法数据（scene/parts 等 JSON）
├── 玩法设计/                    玩法设计方案（v0.2）
└── 故事/                        故事稿（v0.2）
```

## 当前状态

- **模型与渲染侧（队友 A）：已完成并冻结**。`export/` 共 30 个 glb（外部 9 个：地形 / 草地 / 河流 / 三座建筑 / 三座堡垒；室内场景 6 个；敌人静态 8 个；敌人蒙皮 7 个共 44 clip）+ 主角 Nexo。引擎已加载全部外部资产、Nexo、7 个敌人动画，`--selftest` 23 张截图全部 PASS。
- **玩法侧（队友 B）：M2–M6、P1–P7、可玩性修复阶段 0–4 与程序化配乐自动化完成，待人工完整走图与实机长时试玩**。已打通风线、水线与火线玩法，包含三元素战斗、敌人 AI / Boss、谜题、交互、存档、HUD、主菜单/叙事/终章、程序化配乐（6 首代码合成曲目，按场景/战斗/Boss/终章自适应）与可玩性修复（引导/手感/奖励时序/数值平衡等）；当前 `--game-selftest` 为 **271 项**实际执行断言（`--selftest` 23 图 / 109 项）。玩法与项目状态以 [`docs/项目现状.md`](docs/项目现状.md)、[`docs/CHANGELOG.md`](docs/CHANGELOG.md) 和 [`docs/可玩性审查与修复方案.md`](docs/可玩性审查与修复方案.md) §11 为准。
- **渲染自检**：`--selftest` 输出 23 张截图、109 项 PASS；包含后处理目标失败回退 / 重试与多实例动画数据共享回归。
- **Agent 自动化全流程测试**：`python 代码/ThreeTower/tools/full_clear.py --out <dir>` 自动完成 标题 → 新游戏 → 风/水/火三线 → 终章 → 摘要 → 返回标题（真实输入/相机/渲染；仅用显式 `debug.teleport` 赶路与站位），输出 `report.json` 与阶段截图；协议与用法见 [`docs/Agent自动化测试说明.md`](docs/Agent自动化测试说明.md)。

## 快速开始

- **构建并运行查看器**：VS 打开 `代码/ThreeTower/ThreeTower.slnx`（平台 x64，工具集 v145），F5。注意 `x64/` 被 `.gitignore` 忽略，clone 后仓库内没有 exe，必须先构建。
- **自检**：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`（109 项 PASS、结尾 `0 failure(s)`，输出 23 张截图）。
- **游戏模式**：`ThreeTower.exe --game`（可选 `--new` / `--save <path>` / `--spawn x y`）；`ThreeTower.exe --game-selftest` 为无窗口玩法自检（271 项实际执行断言）；`--playtrace` 同入口并输出 `[metrics]` 可玩性指标行；`ThreeTower.exe --agent --port <port>` 启动隐藏窗口 Agent 测试协议，配合 `代码/ThreeTower/tools/full_clear.py` 自动全流程通关。
- **看模型**：`资源/模型/ThreeTowers/previews/` 看总览与各资产预览；单资产用 `deliver/` 下独立 `.blend` 副本。
- **重建模型**：`资源/模型/ThreeTowers/scripts/`（Blender 5.3，`build_*.py` / `finalize_*.py`）。

## 文档导航

完整索引见 `docs/README.md`。最常用的几份：

| 文档 | 作用 |
|---|---|
| `docs/项目现状.md` | 当前状态权威摘要、分支、缺口、禁区 |
| `docs/下一步开发计划.md` | 玩法实现里程碑 M0–M7、验收与 DoD |
| `docs/交接说明_队友B.md` | 队友 B 上手顺序、构建步骤、代码地图、常见坑 |
| `docs/玩法开发说明.md` | 玩法接口速查（资产 / 锚点 / 接口 / §9 待办） |
| `资源/模型/ThreeTowers/OPENGL_AI接入规范.md` | 完整技术规范 §1–§26（AI 与程序权威） |
| `代码/ThreeTower/README.md` | 查看器已实现功能、操作、自检、尚未包含 |
| `玩法设计/三塔之村_玩法设计.md` / `故事/三塔之村_故事稿.md` | 玩法设计 / 故事稿（v0.2） |
| `资源/模型/ThreeTowers/scripts/PROGRESS.md` | 模型制作与验收记录 |
| `docs/CHANGELOG.md` | 里程碑与变更日志 |
| `AGENTS.md` | AI 协作者规则：项目约定、git 使用、subagent 使用 |

## 团队分工

| 角色 | 负责 | 状态 |
|---|---|---|
| 队友 A | 模型资产（Blender / glb）、OpenGL 查看器渲染 | 已完成并冻结 |
| 队友 B | 玩法实现（贴地碰撞、魔法、战斗、谜题、敌人 AI、UI、存档、程序化配乐、收尾） | 自动化完成（M2–M6、P1–P7、可玩性阶段 0–4；271 项自检通过），待人工全程走图与实机长时试玩，见 `docs/项目现状.md` |
