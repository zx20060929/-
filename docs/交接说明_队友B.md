# 交接说明 · 队友 B（玩法实现）

> 更新：2026-12-18（交接快照；最新进度见 `docs/项目现状.md` 与 `docs/CHANGELOG.md`，截至 2026-12-21 已完成 M1a + M1b + M1c） · 读者：负责**玩法实现**的队友 B（人类 / AI 协作者）
> 一句话：模型与渲染侧（队友 A）已全部交付并冻结，你的任务是在现有 OpenGL 场景查看器上接入完整玩法。先读本文按顺序上手。

## 1. 你的范围

- **做**：地形贴地与碰撞、三元素魔法与反应、玩家控制与战斗、堡垒试炼与队长战、三座建筑的室内谜题与守护者 Boss、敌人 AI 状态机、进度 / 存档 / 叙事 / HUD、调试与流程自检、音效粒子（如做）。
- **不做**：不修改 `资源/模型/ThreeTowers/export/` 下 glb；不修改 / 保存 `ThreeTowers.blend` 与 `scripts/*.py`；不改节点前缀（`OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_`）与关键节点名；不改 `OPENGL_AI接入规范.md` 的 § 编号。
- 待办权威清单：`docs/玩法开发说明.md` §9；拆分后的里程碑见 `docs/下一步开发计划.md`。

## 2. 上手顺序（约 1 小时读完）

1. `docs/项目现状.md` —— 现在到哪一步、分支、缺口、禁区。
2. `docs/玩法开发说明.md` —— 资产位置、节点前缀、建筑 / 堡垒 / 室内锚点、已有引擎接口、§9 待办。
3. `玩法设计/三塔之村_玩法设计.md` —— 规则与数值（魔法 §3、战斗 §4、谜题 §5、Boss §6、界面 §8、范围 §10）。
4. `资源/模型/ThreeTowers/OPENGL_AI接入规范.md` —— 只精读需要的小节：§8（状态机挂钩）、§11–§16（六个室内场景）、§26.4（敌人 clip 名 / 时长 / 三段节奏）、§4.1（地形高度采样）。
5. `代码/ThreeTower/README.md` + 源码 `src/main.cpp` 主循环、`src/scene.h` 的 `Scene` / `SkinnedInstance` / `FrameState`。
6. `AGENTS.md` —— git 与 subagent 协作规则（若由 AI 协作者执行）。

需要故事 / 写作时再看 `故事/三塔之村_故事稿.md`；资产制作细节在 `资源/模型/ThreeTowers/scripts/PROGRESS.md` 与 `export/*_export_report.txt`。

## 3. 环境与运行

1. 构建：VS 打开 `代码/ThreeTower/ThreeTower.slnx`，平台选 **x64**（工具集 v145，C++20），F5 运行（1280×720 + ImGui 面板）。第三方库已在 `third_party/`（GLFW / glad / GLM / cgltf / ImGui / stb），无需 vcpkg。
2. 注意：`x64/` 被 `.gitignore` 忽略，**clone 后仓库里没有 exe**，必须自己构建。
3. 自检：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`，应全部 PASS、结尾 `0 failure(s)`、输出 23 张截图。
4. exe 必须在仓库目录树内运行（程序会向上查找 `资源/模型/ThreeTowers/export`）。
5. 看模型：`资源/模型/ThreeTowers/previews/`；单资产用 `deliver/` 下独立 `.blend`。重建模型：`scripts/`（Blender 5.3，`build_*.py` / `finalize_*.py`）。

## 4. 代码与数据地图

| 位置 | 内容 |
|---|---|
| `代码/ThreeTower/src/main.cpp` | 窗口 / 相机 / 光照阴影参数 / ImGui 面板 / 预设机位 / `--selftest` / 主循环（`FrameState`） |
| `代码/ThreeTower/src/scene.h/.cpp` | glb 加载（cgltf）、顶点缓冲、着色器、`SkinnedInstance` 多蒙皮、`anchors`、绘制 |
| `代码/ThreeTower/src/post.h/.cpp` | HDR + Bloom + ACES 后处理 |
| `代码/ThreeTower/src/stb_impl.cpp` | 实现单元 |
| `资源/模型/ThreeTowers/export/` | 30 个 glb + `*_export_report.txt` + `*_meta.json` |
| `资源/模型/ThreeTowers/terrain/terrain_meta.json` | 高度图 / 道路 / 地标（贴地采样数据） |
| `资源/角色/NexoITCH/game/Nexo_game.glb` | 主角（58 关节，`Idle / Walk / Run`） |

## 5. 关键约定与常见坑

- 坐标：文档中的相对坐标是 **Blender 坐标**（X 东 / Y 北 / Z 上，米）；世界坐标 = 地标 `place` + 相对坐标。室内 6 个 `scene_*.glb` **在世界原点加载，不加 `place`**。
- 建筑正门朝 Blender **-Y**，原点 = 地面中心；`place` 见 `玩法开发说明.md` §1。
- `COL_*` 无材质不渲染；M1b 已建 `CollisionWorld` 三角碰撞并同步动态 `COL_PART_*`（详见 `docs/项目现状.md`）。（交接快照原注：此前只有三角面统计）
- `PART_*` 可动件：外景按枢轴旋转 / 平移；室内 `COL_PART_*` 要与可视件同步；敌人资产的 `PART_*` 已由骨骼驱动，勿再按静态枢轴转。
- 敌人 clip：7 个 `_anim.glb` 共 44 clip；`Idle_loop` / `Move_loop` 循环，其余一次性（播完停末帧并置 `finished`）；所有 clip 原地无水平位移，位移由代码驱动；`ANCHOR_*` 用 `inst.findAnchor("ANCHOR_*")->world` 每帧取。
- `Shade` 无蒙皮，用静态三变体 + shader 摆动。
- 已有渲染开关：`FrameState.clean[3]`（建筑解放）、`corrupt[3]`（堡垒污染层）、`tideLevel`（潮闸堡水位）、`showEnemies`、`enemyOverlay[8]`。
- 封印颜色：烽火塔 `#D9742B`、风车 `#2E9C8B`、水车 `#3B7FC4`。
- 不要破坏现有 `--selftest`（23 张截图 + 断言）；玩法侧新自检另加开关或另写。

## 6. 工作流建议

1. 按 `docs/下一步开发计划.md` 的里程碑推进，**先打通风线样板**（风语哨垒 → S1 风车室内 → 老磨盘），再复制到水线、火线。
2. 每完成一个可验证步骤：构建 → 跑 `--selftest` → 手工验证路径 → 更新 `docs/CHANGELOG.md` 与 `docs/项目现状.md`（及 `docs/玩法开发说明.md` §9 进度）→ 在 `yun-feature` 提交（提交信息约定见 `AGENTS.md`）。
3. 大范围调研、独立子模块（如 UI、敌人 FSM）、改动后审查可用 subagent 并行（规则见 `AGENTS.md`）。
4. 遇到状态 / 接口疑问时，权威顺序：`OPENGL_AI接入规范.md` > `export/*_export_report.txt` > `*_meta.json` > `PROGRESS.md` > 设计文档 > `docs/玩法开发说明.md`。
