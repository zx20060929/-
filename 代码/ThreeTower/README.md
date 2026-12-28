# ThreeTower — 《三塔之村》OpenGL 游戏 + 场景查看器

C++20 + OpenGL 4.5 Core + GLSL 450 的 Visual Studio 工程，第三方依赖都在 `third_party/`（无需 vcpkg）。同一可执行文件包含：

- **正式游戏**（默认模式 / `--game`）：完整玩法、叙事、HUD、音频。
- **旧场景查看器**（`--viewer`）：模型 / 动作 / 场景状态与机位调整，保留 `--selftest` 23 张截图回归基线。

已加载并渲染：`资源/模型/ThreeTowers/export/` 的 9 个外部 glb、7 个敌人蒙皮 glb（`*_anim.glb`，44 clip）；主角查看器用 `资源/角色/Akari/akari.glb`（201 骨骼 / 14 clip）、正式游戏用 `akari_game.glb`（20 clip），叙事角色 `资源/角色/Miya/miya.glb`（5 clip），村庄与补充道具来自 `资源/模型/Gameplay/`。

> 状态同步：2026-12-28。项目整体状态见 `docs/项目现状.md`，玩法接口速查见 `docs/玩法开发说明.md`，Agent 协议见 `docs/Agent自动化测试说明.md`。

## 快速开始

1. VS 打开 `ThreeTower.slnx`，平台选 **x64**（工具集 v145）；或 MSBuild `ThreeTower.slnx /p:Configuration=Release /p:Platform=x64`。MinGW 用 `powershell -ExecutionPolicy Bypass -File 代码\ThreeTower\x64\build_gcc.ps1`（glob 收集 `src/game/*.cpp`）。`x64/` 被 `.gitignore` 忽略，仓库内没有现成 exe。
2. 查看器自检：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`，应 109 项 PASS、输出 23 张截图到 `selftest_shots/`，结尾 `0 failure(s)`。exe 需在仓库目录树内运行（程序向上查找 `资源/模型/ThreeTowers/export`）。
3. 玩法自检（无窗口）：`ThreeTower.exe --game-selftest`，**444 项 PASS / `0 failure(s)`**；`ThreeTower.exe --puzzle-check all` 5/5 PASS。
4. 进入游戏：直接运行 `ThreeTower.exe` 或 `--game`（可选 `--new` / `--save <path>` / `--spawn x y` / `--debug` / `--no-debug` / `--gamepad` / `--fpslog`）；`--viewer` 进入旧查看器；`--debug` 才启用调试热键与手柄轮询，`--no-debug` 强制关闭（`--agent --no-debug` 的 debug 请求返回 `DEBUG_DISABLED`）。
5. 导出配乐：`ThreeTower.exe --bgm-export bgm_preview`，生成 7 首 WAV（标题 / 外景 / 室内 / 战斗 / Boss / 终章 / 骑帚，16-bit 单声道 22050Hz）到 `bgm_preview/`。
6. Agent 自动化：`ThreeTower.exe --agent --port 8765 --save <path>` 启动隐藏窗口 + 虚拟时间 JSON Lines 协议（`observe / step / move_to / look_at / cast / interact / ui / wait / screenshot / debug / quit`）；脚本客户端 `tools/agent_client.py`，全流程 `tools/full_clear.py`。协议与已知限制见 `docs/Agent自动化测试说明.md`。

## 操作（正式游戏）

| 操作 | 作用 |
|---|---|
| `W A S D` / 鼠标 | 相对相机移动 / 视角 |
| `空格` | 跳跃 |
| `左 Shift`（按住） | 冲刺 9.0 m/s（无无敌帧） |
| `左 Ctrl` | 闪避 4.5m / 0.35s（无敌 0.30s / CD 0.65s，空中每次离地限 1 次） |
| 鼠标左键 | 基础元素魔法（按住按短 CD 连发；三系共享冷却） |
| 鼠标右键（按住 1.0s 松开） | 在准星落点召唤持续 5s 的脱手元素场（风龙卷 / 雨云暴雨 / 火风暴，每元素独立 4s CD） |
| `1 / 2 / 3` | 直接切换风 / 水 / 火元素 |
| `Tab` | 开关元素轮盘（轮盘内 1/2/3 选择，4 / Tab / Esc 取消） |
| 滚轮 | 缩放镜头 3–12m（不再切元素） |
| `E` | 交互 / 开宝箱 / 净化光门 / 对话 / 骑帚落地 |
| `H` | 主动谜题提示（机关高亮） |
| `Q` / 鼠标中键 | 循环锁定（相机前方评分，越过末项解锁） |
| `J` / `M` | 旅行手记四页签 / 直达地图（纯导航，不传送） |
| `F`（外景） | 唤出 / 收起骑帚；骑帚中 `Space` 升、`C` 降、`Shift` 加速，左键可发弹、右键禁用 |
| `G` | 牵星线模式（白名单木箱 / 木桶；左键抓放、滚轮 2.5–10m 推拉、右键取消） |
| `Esc` | 分层关闭弹窗或暂停菜单（继续 / 设置 / 返回标题 / 退出） |
| `F11` / `F6` | 窗口 / 全屏切换 / 截图 |
| 开场 / 终章字幕 | `E` / `空格` / `Esc` 跳过 |

**调试热键（仅 `--debug`）**：`F1` 无敌、`F2` 全部宝珠、`F3` 传送菜单（冻结世界并释放鼠标，Esc 关闭）、`F4` 可视化、`F5` 事务重载、`F12` 调试面板。正式模式默认全部关闭且不轮询手柄。

查看器模式：左键拖动 / 右键拖动 / 滚轮旋转 / 平移 / 缩放；数字键 1–9 预设机位；ImGui 面板切换建筑 / 堡垒状态、水位、光照、角色与敌人动画覆盖层。

## 已实现

- **渲染**：太阳方向光 + 半球环境光、4096² PCF 太阳阴影、Blinn-Phong、渐变天空 + 光晕、HDR + Bloom + ACES + 暗角、最多 16 盏暖色点光；每场景 `lighting` preset；透明 pass（`alphaMode` BLEND / MASK + 顶点 alpha，逐节点 `OVERLAY_*`）；三建筑 / 三堡垒污染与解放、潮闸堡水位、草风摆 / 河流 shader；独立道具包材质 `baseColorFactor`、贴图 alpha 与多贴图图集；三系施法 28 张贴图与 `spell_fx`（龙卷 / 雨云 / 大火球及蓄力 / 释放形态）。
- **角色与相机**：16-bit 高度图采样、胶囊 r0.4×h1.7 角色控制器（室外贴地形 + `COL_*` / 动态 `COL_PART_*`，室内网格地面：楼梯 / 坡道 / 台阶 / 跳跃 1.0m / 土狼 0.10s / 跳跃缓冲 0.12s / 坡度上限 42°）；越肩第三人称相机（室外 1.15m / 室内 0.65m，距离 3–12m，室内 `CameraCollision` 可见结构 BVH + COL 联合球体扫掠，室外高度图避障）；Akari 分层动画（基础层交叉淡入 + 上半身叠加 + `J_Sec_*` 次级摆动）与施法前摇对齐释放帧；Miya 蒙皮角色演出。
- **魔法与战斗**：`field_magic`（右键 1.0s 蓄力 / 2.5s 自动释放 / 早松取消 / 闪避取消 / 落点预览环 / 三系脱手场 5s、独立 CD 4s、总数上限 2 / 炎旋与蒸汽爆融合 / 离散目标防误扫）；`combat`（左键基础弹、闪避 i-frame、玩家 5 心、受击无敌 1s、击退、死亡演出、水洼 / 燃烧区互动）与 `player_anim`、`spell_fx`；`ai` + `enemy_projectile`（骑士锁向重劈 / 举盾冲锋、风蚀影扑袭、水蚀影三连水泡、火蚀影自爆；敌弹 32 上限扫掠与对消；进攻令牌 ≤2、Boss 战 1）；`boss`（三队长差异化 + 三守护者破盾 / 输出窗口 / 狂怒兜底；灰烬守卫点灯—守灯）；`lock_on`（相机前方评分循环锁定）；`gamepad_map`（`--gamepad` 时并入输入）。
- **世界与谜题**：外景 + 6 个室内场景懒加载与 0.35s 渐黑往返；S1–S6 谜题链（`puzzle` / `puzzle_data`、`fire_grid` 火蔓延、`environment` 地表区 / 天气、`corrupt_fog`、`ignitable`、`reaction_world`、`wind_duct`、`prop_anim`、`village_props`）；S5 双水位与副桥、S2 浮台 / 攀台、`ShaftLiftController` 升降台；村庄 7 房屋 / 6 村民 / 4 宝箱 / 4 心之碎片（4 枚换 1 心）/ 3 梯田 / 5 可燃点与终态；练习场三件套；20 篇日记与 NPC 分阶段对话；三层提示（因果光线 / NPC 字幕 / H 主动提示）；`broom` 外景骑帚（巡航 14 / 加速 24 m/s，地形预测与碰撞，进门 / Boss 圈自动收帚）；`telekinesis` 牵星线（白名单 5 件 + 3 处压板奖励）；昼夜 / 晴雨雾 / 污染色阶 / 热扭曲 / 雨丝水花。
- **叙事与界面**：标题页、开场 3 镜头 21s、终章 6 镜头 56s + 尾声两按钮与围巾续游（`narrative_data` + `narrative.json`）；`handbook` 四页签与 1024² 地图（`资源/界面/map_outdoor.png`，纯导航）；HUD（生命 / 元素 / 三系右键 CD 细柱 / 闪避徽记 / 蓄力与落点预览 / Boss 血条与守灯条 / 敌人血条 / 飘字 / 受击红边 / 情境提示 / FPS 小字）；暂停菜单与设置（四总线音量、FOV、灵敏度、反转 Y、画质、全屏、关闭震动 / 闪屏 / 动态、三提示开关）；`settings.json` 全局持久化；OFL 子集字体（霞鹜文楷 / 马善政，不污染查看器默认字体）。
- **音频**：`audio` 轻量 `waveOut` 多声部音效（55 个 WAV，`audio.json` 外置映射、优先级抢占、冷却、四总线音量）+ 7 轨等功率环境音循环（6 环境床 + 骑帚风声，按昼夜 / 雨 / 雾 / 室内 / 近火 / 近水 / 骑帚速率导演混音）；`bgm` C++ 代码合成 7 首循环曲目（Title / Overworld / Ruins / Combat / Boss / Ending / Flight，40–50s 多乐句，查表缓存合成），`audio` 流式交叉淡化与暂停 / 死亡 / 模态压低；无外部配乐文件。
- **存档与数据**：`save` v4（v1–v3 自动迁移、临时文件 + 原子替换、坏档 / 版本不符回退新游戏；半心 `hpHalf`、宝箱 / 心之碎片、`tideLevelB`、`diaryOrder`、`keepsake:scarf` 等）；`资源/玩法数据/` 15 个 JSON：`scenes / parts / spells / reactions / enemies / player / player_anim / targets / puzzles / texts / environment / ignitables / narrative / telekinesis / audio`，启动与自检校验 schema、数值、锚点与引用。
- **自动化与调试**：`--selftest`（23 图 / 109 项）、`--game-selftest`（444 项）、`--puzzle-check`、`--shot`、`--agent`、`--bgm-export`、`--fpslog`；`agent` 提供 `observe` 完整快照、语义动作（`step / move_to / look_at / cast / interact / ui / wait / screenshot`）与显式 `debug` 捷径（`--no-debug` 硬禁）；`main.cpp` 负责窗口 / 输入 / 命令行 / ImGui / 入口，`game/session` 与 `session_experience` 负责会话编排。

## 自检内容

### 查看器 `--selftest`（23 图 / 109 项）

- 9 个外部资产：节点 / 分类数 / 三角面 / 锚点坐标校验。
- 角色与 7 个敌人：关节数、网格数、clip 名与时长、采样无 NaN、`Idle/Walk/Run` 循环标志、`Idle_loop` 首尾一致、一次性 clip 停末帧、锚点随骨骼位移、重复实例共享 clip 数据但独立播放状态。
- 无 GL 错误；输出 23 张 1280×720 截图（`selftest_shots/`）。

### 玩法 `--game-selftest`（444 项）

覆盖 M1a–M1c 地形 / 碰撞 / 场景 / 存档 / 渲染数据、M2–M6 战斗 / 三线谜题 / 队长与守护者 / 叙事对话、G1–G10 与 2026-12-28 体验优化新增断言（`EXP/*`）：

- 地形与控制、真实 `COL_*` / `COL_PART_*` / `openings` / `colPatches` / `hazards`、BFS 可达性与步行验证、6 室内 + 6 外景锚点；
- 数据校验（15 个 JSON schema / 数值 / 引用 / 动作词表）、存档 v1–v4 迁移与原子写；
- 战斗与敌人（弹体三态、脱手场 AoE 隔离 / 融合 / CD、闪避 i-frame、四原型 AI、敌弹对消、进攻令牌、Boss 护盾 / 窗口 / 狂怒 / 守灯、S1–S6 谜题链）；
- 世界交互（火蔓延、地表区互动、雾、可燃点、村庄终态 / 宝箱 / 心之碎片、骑帚运动学与碰撞、牵星线白名单与回收、昼夜 / 天气 / 污染）；
- 叙事与界面（开场 3 镜头 21s、终章 6 镜头 56s、手记模型与日记、设置持久化、字体 / 地图 / 音频数据、`--no-debug`）；
- 表现（VFX 生命周期与确定性、28 贴图、三系特效、BGM 7 首合成与选曲、环境音混音、室内相机 6 场景 1440 次采样不穿墙、主角色分层动画 / 施法前摇）；
- 回归（`PT-01..PT-07` 可 headless 部分、共享蒙皮、后处理失败回退等）。

> 断言清单以 `--game-selftest` 实际输出为准；模块职责与各系统现状见 `docs/项目现状.md`。

## 目录结构

```text
ThreeTower/
├── ThreeTower.slnx / ThreeTower.vcxproj(.filters)
├── src/
│   ├── main.cpp        窗口 / 相机 / 光照与阴影参数 / ImGui / 预设机位 / --selftest / --game / --agent 入口
│   ├── scene.h/.cpp    glb 加载、蒙皮与动画、着色器、透明 / 覆盖层、绘制
│   ├── post.h/.cpp     HDR + Bloom + ACES 后处理
│   ├── stb_impl.cpp    cgltf / stb_image / stb_image_write 实现单元
│   └── game/
│       ├── json / terrain / collision / camera_collision / player / player_anim / world
│       ├── magic / combat_data / combat / field_magic / actor / ai / boss / enemy_projectile / ring_wave / lock_on / gamepad_map / spell_fx
│       ├── environment / fire_grid / corrupt_fog / ignitable / reaction_world / wind_duct
│       ├── broom / telekinesis / puzzle_data / puzzle / village_data / village_props / prop_anim
│       ├── save / input / hud / texts / cinematic / handbook / settings / narrative_data
│       ├── vfx / vfx_textures / audio / bgm / glbscan
│       ├── session / session_experience / agent
│       └── selftest / selftest_full / selftest_experience
├── tools/
│   ├── agent_client.py  AgentClient 客户端与启动 / 等待 / 日志封装（仅标准库）
│   └── full_clear.py    全流程通关脚本（风 / 水 / 火三线 + 终章，report.json + 截图；体验优化后尚未回归）
├── 资源/玩法数据/       15 个玩法 JSON（见上）
├── 资源/特效/           28 张 VFX 贴图（256×256 PNG：20 张 CC0 + 8 张本项目生成）+ CREDITS.md + scripts/
├── 资源/音效/           55 个 WAV 音效 + ambience/ 7 轨环境循环 + CREDITS.md
├── 资源/字体/           2 个 OFL 子集 TTF + OFL/
├── 资源/界面/           map_outdoor.png（1024²）
├── third_party/         GLFW 3.4、glad(GL 4.5)、GLM 1.0.1、ImGui 1.91.8、cgltf、stb
└── x64/Release/         ThreeTower.exe + glfw3.dll（构建产物，不入库）
```

相关资产位于仓库根 `资源/`：`资源/模型/ThreeTowers/`（冻结模型）、`资源/模型/Gameplay/`、`资源/模型/Experience/`、`资源/角色/{Akari,Miya,NexoITCH}/`；离线生成 / 许可校验脚本在仓库根 `tools/experience/`。

## 尚未包含 / 待验收

- 查看器模式角色仍固定在 z=10 平面（仅 `--game` 使用贴地控制器）。
- `strict_clear.py`（零作弊两逆序 + 骑帚专项）、真实窗口 `realwindow_clear.py` 三轮、用户 30 分钟盲玩、`full_clear.py` 体验优化后全流程回归尚未完成；Agent `cast(mode=charged)` 尚未适配脱手元素场（见 `docs/Agent自动化测试说明.md`）。
- 音频听感、`--bgm-export` 7 首人工试听、全屏 / 画质档压测与免安装 zip 未完成。
- 完整缺口与证据见 `docs/项目现状.md` §5。

## 模型更新兼容约定

- 节点前缀 `OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_` 与关键节点名不要改；污染层保持独立节点。
- 原点 = 地面中心、正门朝 Blender **-Y**、`place` 不变；材质名保留（`M_Stone / M_Wood / M_Roof / M_Accent / M_Seal / M_Corrupt`）；顶点色 `COLOR_0` 线性。
- 只细化网格或加 `PROP_*` 装饰时零改动；室内新增可动件需在 `资源/玩法数据/parts.json` 登记（外景可动件仍需在 `resolveItem()` 加分支）。
