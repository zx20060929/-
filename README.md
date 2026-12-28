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
- **玩法侧（队友 B）：G0–G10 与 72h 游玩体验优化已落地**（P0 止血、右键蓄力脱手元素场与双融合、左 Ctrl 闪避、四原型怪与弹体对消/进攻令牌、三队长/三守护者重构与守灯规则、外景骑帚飞行、牵星线、开场 3 镜头/终章 6 镜头与尾声、J/M 旅行手记与地图、设置持久化、四总线音频与 7 首配乐、`--no-debug`、掉落资产 `akari_game.glb / miya.glb / Experience/` 等；正式 `--game` 默认关闭调试热键）。**当前 `--game-selftest` 444 项 PASS / 0 failure(s)，`--selftest` 23 张 / 109 项 PASS**。待人工全程走图、严格零作弊 `strict_clear.py` 与真实窗口 SendInput 三轮验收。状态以 [`docs/项目现状.md`](docs/项目现状.md) 与 [`docs/CHANGELOG.md`](docs/CHANGELOG.md) 为准。
- **渲染自检**：`--selftest` 输出 23 张截图、109 项 PASS；包含后处理目标失败回退 / 重试与多实例动画数据共享回归。
- **Agent 自动化全流程测试**：`python 代码/ThreeTower/tools/full_clear.py --out <dir>` 自动完成 标题 → 新游戏 → 风/水/火三线 → 终章 → 摘要 → 返回标题（真实输入/相机/渲染；仅用显式 `debug.teleport` 赶路与站位），输出 `report.json` 与阶段截图；协议与用法见 [`docs/Agent自动化测试说明.md`](docs/Agent自动化测试说明.md)。

## 快速开始

- **构建并运行游戏**：VS 打开 `代码/ThreeTower/ThreeTower.slnx`（平台 x64，工具集 v145）构建 Release|x64；直接运行 `ThreeTower.exe`（默认进入游戏标题页）或 `ThreeTower.exe --viewer` 进入旧查看器。`x64/` 被 `.gitignore` 忽略，clone 后仓库内没有 exe，必须先构建。
- **自检**：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`（23 张截图 / 109 项 PASS / `0 failure(s)`）；`ThreeTower.exe --game-selftest`（444 项 PASS / 0 failure(s)，含 `EXP/*` 体验优化断言）；`--puzzle-check all` 5/5 PASS。
- **游戏模式**：`ThreeTower.exe` 或 `--game`（可选 `--new` / `--save <path>` / `--spawn x y` / `--debug` / `--no-debug` / `--gamepad` / `--fpslog`）；正式模式默认禁用全部作弊热键，`--agent --no-debug` 下任何 debug 请求返回 `DEBUG_DISABLED`。
- **自动截图 / 谜题检查**：`ThreeTower.exe --shot out.png [--scene <id>] [--pos x,y,z] [--cam x,y,z --cam-target x,y,z] [--frames N]` 渲染完整游戏帧后存图退出；`ThreeTower.exe --puzzle-check <id|all>` 无窗口检查谜题可完成性（支持 `S4_bell_gate / S1_vane / S2_trough / S5_tide_valve / S6_brazier_gate`，退出码 0/1）。
- **看模型**：`资源/模型/ThreeTowers/previews/` 看总览与各资产预览；单资产用 `deliver/` 下独立 `.blend` 副本。
- **重建模型**：`资源/模型/ThreeTowers/scripts/`（Blender 5.3，`build_*.py` / `finalize_*.py`）。


## 操作与调试热键（72h 体验优化最终版）

- **移动 / 动作**：`W A S D` 相对相机移动、`空格` 跳跃、`左 Shift` 按住冲刺（9.0 m/s，无无敌帧）、`左 Ctrl` 短无敌闪避（4.5m / 0.35s / 无敌 0.30s / CD 0.65s；空中每次离地限 1 次）、`E` 交互 / 开宝箱 / 净化光门 / 骑帚落地、`H` 主动谜题提示、`Esc` 分层关闭弹窗或暂停、`F11` 窗口/全屏、`F6` 截图。
- **魔法**：`左键` 基础元素魔法（按住按冷却连发，三系共享一个短 CD，切元素不清零）；`右键` 按住蓄力 **1.0s**，松开在准星落点召唤持续 **5s** 的脱手元素场（风龙卷 / 雨云暴雨 / 火风暴），每元素独立 **4s** 冷却；未满早松无 CD；满蓄再握 1.5s 自动释放；蓄力 >0.4s 显示落点范围预览环。炎旋（风+火）与蒸汽爆（水+火）两个融合。`1 / 2 / 3` 直切元素；`Tab` 开关元素轮盘（轮盘内 1/2/3 选，4/Tab/Esc 取消）；**普通滚轮只缩放镜头 3–12m**（不再切元素）。
- **锁定 / 手记 / 坐骑 / 牵星线**：`Q` 或 `鼠标中键` 循环锁定（相机前方评分；越过末项解锁；鼠标移动不解除）；`J` 旅行手记（旅路/地图/法术与手记/日记 四页签）、`M` 直达地图（只做导航标记，不传送）；外景 `F` 唤出/落地收起骑帚（`Space` 升、`C` 降、`Shift` 加速，骑帚左键可发弹、右键禁用，进门/进 Boss 圈自动收帚）；`G` 牵星线模式（白名单木箱/木桶左键抓放、滚轮推拉 2.5–10m、右键取消、G/Esc 收线；3 处压板奖励生命与补充日记）。
- **调试（仅 `--debug` 生效；正式 `--game` / 双击 exe 默认全部关闭且不采样手柄）**：`F1` 无敌、`F2` 全部宝珠、`F3` 传送菜单（打开时冻结世界并释放鼠标；Esc 关闭）、`F4` 可视化、`F5` 事务重载、`F12` 调试面板（含调试信息开关）；默认双击 exe 进入游戏标题页，`--viewer` 进入旧查看器，`--gamepad` 才轮询手柄。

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
