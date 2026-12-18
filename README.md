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
├── 玩法设计/                    玩法设计方案（v0.2）
└── 故事/                        故事稿（v0.2）
```

## 当前状态

- **模型与渲染侧（队友 A）：已完成并冻结**。`export/` 共 30 个 glb（外部 9 个：地形 / 草地 / 河流 / 三座建筑 / 三座堡垒；室内场景 6 个；敌人静态 8 个；敌人蒙皮 7 个共 44 clip）+ 主角 Nexo。引擎已加载全部外部资产、Nexo、7 个敌人动画，`--selftest` 23 张截图全部 PASS。
- **玩法侧（队友 B）：待做**。6 个室内 `scene_*.glb` 尚未加载，玩法逻辑未接入；待办清单见 `docs/玩法开发说明.md` §9，里程碑计划见 `docs/下一步开发计划.md`。
- 状态权威摘要：`docs/项目现状.md`。

## 快速开始

- **构建并运行查看器**：VS 打开 `代码/ThreeTower/ThreeTower.slnx`（平台 x64，工具集 v145），F5。注意 `x64/` 被 `.gitignore` 忽略，clone 后仓库内没有 exe，必须先构建。
- **自检**：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`（应全部 PASS、结尾 `0 failure(s)`，输出 23 张截图）。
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
| 队友 B | 玩法实现（贴地碰撞、魔法、战斗、谜题、敌人 AI、UI、存档、收尾） | 进行中，见 `docs/下一步开发计划.md` |
