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
- **玩法侧（队友 B）：G0–G10 上全部落地（键位/数值还原、通用元素反应与环境、网格火蔓延、三条建筑谜题去 E 自动化、堡垒试炼与双水位、三队长/三守护者全量机制、独立卡通道具包与村庄三终态、宝箱心碎片收集、Q 锁定与手柄、三层提示与 HUD、昼夜/晴雨雾天气、污染色阶与热扭曲后处理、F1–F6/F12 调试工具、`--shot`、`--puzzle-check`），待人工完整走图与实机长时试玩**。当前 `--game-selftest` 为 **292 项**实际执行断言（`--selftest` 23 图 / 109 项）。里程碑与验收见 [`docs/全量玩法实施计划.md`](docs/全量玩法实施计划.md)，状态以 [`docs/项目现状.md`](docs/项目现状.md) 与 [`docs/CHANGELOG.md`](docs/CHANGELOG.md) 为准。
- **渲染自检**：`--selftest` 输出 23 张截图、109 项 PASS；包含后处理目标失败回退 / 重试与多实例动画数据共享回归。
- **Agent 自动化全流程测试**：`python 代码/ThreeTower/tools/full_clear.py --out <dir>` 自动完成 标题 → 新游戏 → 风/水/火三线 → 终章 → 摘要 → 返回标题（真实输入/相机/渲染；仅用显式 `debug.teleport` 赶路与站位），输出 `report.json` 与阶段截图；协议与用法见 [`docs/Agent自动化测试说明.md`](docs/Agent自动化测试说明.md)。

## 快速开始

- **构建并运行查看器**：VS 打开 `代码/ThreeTower/ThreeTower.slnx`（平台 x64，工具集 v145），F5。注意 `x64/` 被 `.gitignore` 忽略，clone 后仓库内没有 exe，必须先构建。
- **自检**：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`（109 项 PASS、结尾 `0 failure(s)`，输出 23 张截图）。
- **游戏模式**：`ThreeTower.exe --game`（可选 `--new` / `--save <path>` / `--spawn x y`）；`ThreeTower.exe --game-selftest` 为无窗口玩法自检（292 项实际执行断言）；`--playtrace` 同入口并输出 `[metrics]` 可玩性指标行；`--agent --port <port>` 启动隐藏窗口 Agent 测试协议，配合 `代码/ThreeTower/tools/full_clear.py` 自动全流程通关。
- **自动截图 / 谜题检查**：`ThreeTower.exe --shot out.png [--scene <id>] [--pos x,y,z] [--cam x,y,z --cam-target x,y,z] [--frames N]` 渲染完整游戏帧后存图退出；`ThreeTower.exe --puzzle-check <id|all>` 无窗口检查谜题可完成性（支持 `S4_bell_gate / S1_vane / S2_trough / S5_tide_valve / S6_brazier_gate`，退出码 0/1）。
- **看模型**：`资源/模型/ThreeTowers/previews/` 看总览与各资产预览；单资产用 `deliver/` 下独立 `.blend` 副本。
- **重建模型**：`资源/模型/ThreeTowers/scripts/`（Blender 5.3，`build_*.py` / `finalize_*.py`）。


## 操作与调试热键

- **移动 / 动作**：`W A S D` 移动、`空格` 跳跃、`Shift` 翻滚（带无敌帧）、`E` 交互 / 开宝箱、`Esc` 暂停菜单。
- **魔法**：鼠标左键 基础元素魔法（按住连发受冷却限制）；鼠标右键按住 蓄力 1.2s 后持续喷射强化魔法（松手结束并进 3s 冷却，未满早松取消）；`1 / 2 / 3` 或 滚轮 切换元素；`Tab` 元素轮盘；`Ctrl + 滚轮` 调镜头距离；`Q` 锁定目标（相机跟随 + 施法自动朝向）；`H` 一句话谜题提示。
- **调试（`--game`，物理键盘）**：`F1` 无敌（HUD「无敌 ON」）、`F2` 全部宝珠、`F3` 传送菜单（点击或数字 1–9，Esc 关闭）、`F4` 碰撞/触发/感知可视化、`F5` 重载数据与着色器、`F6` 截图到 `screenshots/`、`F12` ImGui 调试面板（时刻/天气/无敌/移速/生命实时调整）。
- **手柄**：左摇杆移动、右摇杆视角、RT 基础 / LT 强化、A 跳、B 翻滚、X 交互、LB 轮盘、R3 锁定、Start 暂停、Y 提示（标准 GLFW gamepad 映射，暂停菜单显示连接状态）。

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
| 队友 B | 玩法实现（贴地碰撞、魔法、战斗、谜题、敌人 AI、UI、存档、程序化配乐、收尾） | 自动化完成（G0–G10 上；292 项自检通过），待人工全程走图与实机长时试玩，见 `docs/项目现状.md` |
