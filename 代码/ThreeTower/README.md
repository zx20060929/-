# ThreeTower — 《三塔之村》OpenGL 场景查看器 + 玩法底层

C++20 + OpenGL 4.5 Core + GLSL 450 的 Visual Studio 工程，第三方依赖都在 `third_party/`（无需 vcpkg）。
已加载并渲染：`资源/模型/ThreeTowers/export/` 的 9 个外部 glb、主角 Nexo、7 个敌人蒙皮 glb（`*_anim.glb`，44 clip）。
**已实现玩法底层（M1a–M1c）**：16-bit 高度图采样、胶囊角色控制器（室外贴地形 + `COL_*` 墙体；室内网格地面）、第三人称跟随相机（室内射线避墙）、`--game` / `--game-selftest`；6 个室内 `scene_*.glb` 按 `资源/玩法数据/scenes.json` 懒加载，门/闸门/出口 0.35s 渐黑往返、checkpoint 自动存读档（`资源/玩法数据/parts.json` 含 55 个室内 `PART_*` 与动态 `COL_PART_*` 同步）；渲染补齐（透明 pass / 逐节点 `OVERLAY_*` / 锚点点光与室内光照预设 / 灯上限 16 / per-item tint+emissive）。
**M2 / M3 / M4 已完成，M5 火线自动化完成并修复独立审查问题（待人工全程走图与 MSVC Release|x64 复验）**：三系施法 / 强化通道 / 元素反应 / 玩家战斗 / 世界空间 VFX 与音效 / 正式 HUD 与暂停菜单（M2）；敌人 FSM、Knight 盾挡、风铃序列门、E 交互与宝珠日记、演出系统、队长信使长战、S1 谜题链、老磨盘 Boss、风车外景解放与 S1 净化（M3 风线样板）；S5 潮闸堡水位谜题 / 治水官 / 水车外景解放、S2 谜题链（楼板开口浮台 / 攀台石盘）/ 泥沼怪 Boss / S2 净化（M4 水线，含审查修复）；S6 传信火盆序列 / 守夜长火环战 / 火之宝珠、烽火塔外景解放态、S3 逐层烧藤蔓 / 干草风助燃 / 石桥升 3m、AshGuard 四灯破盾 / 二阶段熄灯重燃 / Liberate（M5 火线）。下一步 M6 进度 / 叙事 / 终章。

> 状态同步：2026-12-22。项目整体状态见 `docs/项目现状.md`；已确认决策见 `docs/开工前评审纪要.md`；玩法计划见 `docs/下一步开发计划.md`；试玩问题与修复记录见 `docs/游戏测试问题汇总.md`。

## 快速开始

1. VS 打开 `ThreeTower.slnx`，平台选 **x64**（工具集 v145），F5 运行（1280×720 + ImGui 面板）。注意 `x64/` 被 `.gitignore` 忽略，clone 后需先构建，仓库里没有现成 exe。
2. 自检：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`，应全部 PASS，结尾 `0 failure(s)`，109 项断言并输出 23 张截图到 `selftest_shots/`。exe 需在仓库目录树内运行（程序会向上查找 `资源/模型/ThreeTowers/export`）。
3. 游戏模式（M1c）：`ThreeTower.exe --game`（默认出生麦溪村；若存在 `saves/save.json` 则恢复存档）；`--new` 忽略存档开始新游戏；`--save <path>` 指定存档路径；`--spawn -45 20` 指定外景出生点 X Y（坐标夹取到 ±149m 安全边界，Z 自动采样）。走向三座建筑正门 / 三座堡垒入口触发 0.35s 渐黑进入室内；室内按原路出口返回。Esc 暂停并打开正式菜单（继续 / 回到最近检查点 / 鼠标灵敏度 / 音效音量 / 退出）；F3 切换调试信息面板（默认隐藏）。
4. 玩法自检（无窗口）：`ThreeTower.exe --game-selftest`，184 项实际执行断言（含 PT-01..PT-06 回归与 VfxSystem / 弹体终结事件 / 资源完整性），结尾应为 `0 failure(s)`。

## 已实现

- **光照**：太阳方向光 + 半球环境光（白昼↔黄昏滑块）、4096² PCF 太阳阴影、Blinn-Phong 高光、渐变天空 + 太阳光晕、HDR + Bloom + ACES + 暗角、最多 **16** 盏点光（`ANCHOR_flame` / 余烬岗火盆 / 室内 7 盏 `ANCHOR_light_*`）；每场景 `lighting` preset（室内降太阳/环境/雾并可关太阳阴影）；`uTint` / `uEmissive` / `uFogDensity` uniform。
- **透明与覆盖层（M1c）**：读 glTF `alphaMode`（OPAQUE/MASK/BLEND）与顶点 alpha；静态透明 primitive 按局部 AABB 中心距相机由远到近排序（蒙皮项沿用根原点近似）、不写深度、`GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`；顶点半透明或覆盖层淡化的 BLEND 项不投不透明阴影；仅顶点 alpha < 0.999 或覆盖层 alpha 被调低的 BLEND 进透明 pass（alpha=1 的 BLEND 仍走不透明 pass，保持旧图）；`OverlayState` 可逐节点/逐前缀隐藏与调 alpha，每帧写入 `FrameState.overlayAlpha`（室内 53 个 `OVERLAY_*`，含 `OVERLAY_Haze_Floor`）。
- **场景状态**：三座建筑污染 / 解放（`OVERLAY_*` 显隐、`SEAL_*` 发光、`PART_Blades/Wheel` 转动、`PART_Fuel`）；三座堡垒污染层；潮闸堡水位 0–4 浮桥（水位 2 上浮 +0.40m）；草风摆 / 河流流动 shader。
- **玩法底层（M1a–M1c，`src/game/`）**：
  - `json`：轻量 JSON DOM 解析（地形元数据、玩法数据与存档共用）。
  - `terrain`：读取 `terrain/terrain_meta.json` + `terrain_height_1025.png`（`stbi_load_16_from_memory` 16-bit，双线性采样）；`heightAt` / `normalAt` / `slopeDegAt` / 地标列表；区域 −150..150m、z −4..76m。
  - `collision`：`ColMesh` / `CollisionWorld`；`COL_*` 三角网格按 XY 投影做地面查询（楼梯/坡道非节点 AABB）、3 球近似胶囊推离、动态 `COL_PART_<name>` 随 `PART_<name>` 位姿同步；室内相机 `raycast` 防穿墙。
  - `player`：胶囊 r0.4×h1.7（原点=脚底）；移速 6 m/s；跳跃 1.0m（离散补偿，实测顶点 1.001m）；重力 20 m/s²；坡度上限 42°；土狼时间 0.10s、跳跃缓冲 0.12s；室外贴地形 + `COL_*` 墙体，室内网格地面（台阶/跌落/墙/天花板）。
  - `world`：`资源/玩法数据/scenes.json`（1 外景 + 6 室内、6 门/闸门映射、入口/出口/检查点/日记/Actor/巡逻锚点、每场景 `lighting` preset）、`parts.json`（55 个室内 `PART_*` + `COL_PART_*` 对应）；启动校验锚点引用；Actor 列表按稳定 id 管理覆盖层开关；`FadeController` 0.35s×2；`OverlayState`（精确节点优先于最长前缀）。
  - `magic`：加载并校验 `spells.json` / `reactions.json`（三元素施法数值、强化宝珠 / 时序、状态、动作词表、两元素组合与状态引用）；当前是数据层，不执行实际施法。
  - `save`：版本化 JSON 存档（`saves/save.json`，`--save` 可覆盖；临时文件 + 原子替换；坏档/版本不符回退新游戏；Windows 覆盖旧档时失败不删旧文件）。
  - `glbscan`：无 GL 的 glb 元数据/锚点 extras/`COL_*` 扫描（`--game-selftest` 校验真实的 6 室内 + 6 外景入口与碰撞）。
  - `vfx`：世界空间 VFX 运行时（纯逻辑，可 headless 自检）——带纹理粒子、贴地冲击环、带状光束、伤害飘字、屏幕震动 / 命中停顿 / 全屏闪光；三系施法预设（枪口闪光、弹体拖尾、命中冲击、蓄力汇聚、强化通道流、受击 / 翻滚尘土 / 落地 / 拾取 / 蒸汽 / 水花）。
  - `audio`：轻量音效（WinMM `waveOut` 声部池 + 22kHz 单声道 WAV 自解码；22 个音效，未初始化 / 无音频设备时安全 no-op；CC0 + 1 个 CC BY 4.0，见 `资源/音效/CREDITS.md`）。
  - `hud`：正式 HUD——生命心 / 元素宝珠 + 冷却环 / 蓄力通道条 / Boss 顶部血条与阶段提示 / 敌人头顶血条与状态点 / 伤害与状态飘字 / 全屏闪光 / 受击红边 / 操作提示（约 30s 后淡出）/ 暂停菜单（可交互，含设置）；F3 调试信息面板默认隐藏。
  - `session`：60Hz 固定步长；懒加载室内场景与 0.35s 渐黑往返；checkpoint 自动存读档、坠落回最近 checkpoint；室内 7 锚点点光与光照预设、`OverlayState`/`nodeTints` 写入 `FrameState`、按场景更新 Actor（`Idle_loop`）；越肩第三人称跟随相机（目标=头顶 1.35m 向右肩偏移，室外 1.15m / 室内 0.65m，距离 4.6m 可滚轮 3–12m，室外高度图避障 / 室内 `raycast` 避墙）；施法从角色右手前方发出并收敛到屏幕准星世界瞄准点；`GLFW_CURSOR_DISABLED` 捕获鼠标；切场景 / 重生后移动锁直到松开方向键；门 / 出口触发锁存；切场景与重获焦点时解绑窗口 IME（中文输入法不再吞键）；元素连携（水火蒸发 +0.5 心清状态 / 风助火势把灼烧蔓延到 4m 内干燥敌人）与普通敌人近战前摇收缩红环预警；Esc 暂停菜单；复用 Nexo 蒙皮（`Idle`/`Walk`/`Run` 均为循环 clip，会话中按移动切换 `Run` 或 `Idle`）。
  - `selftest`：`--game-selftest` 无窗口自检（184 项，含 M5 火线序列 / 动态 COL / AshGuard / PT-01..PT-06 回归）。
- **主角 Nexo**：GPU 蒙皮 `Idle / Walk / Run`（加载时统一标记为循环，避免移动超过 clip 时长后停在末帧）；查看器模式下 WASD 在固定 z=10 平面移动；`--game` 模式由 `PlayerController` 驱动贴地 / 跳跃 / 相机。
- **敌人（阶段 B 多蒙皮）**：`SkinnedInstance` 每实例独立骨架 / TBO / 播放状态；`loadSkinned()` 加载全部蒙皮网格与顶点色；`play()` 按名切 clip；`updateSkinned()` 循环 `*_loop`、一次性 clip 停末帧置 `finished`；`ANCHOR_*` 每帧随骨骼重算。
- **ImGui 面板**：机位、显隐、建筑 / 堡垒状态、水位、光照、角色、敌人动画与覆盖层开关。

## 操作

| 操作 | 作用 |
|---|---|
| 左键拖动 / 右键拖动 / 滚轮 | 旋转视角 / 平移 / 缩放（查看器模式） |
| 数字键 1–9 | 预设机位（查看器模式） |
| 左侧面板 | 切换状态、播放敌人 clip、调光照等（查看器模式） |
| `--game`：W A S D / 空格 | 相对相机方向移动 / 跳跃 |
| `--game`：Shift | 翻滚（0.4s 无敌帧） |
| `--game`：鼠标左键 / 按住右键 / 1 2 3 | 基础魔法 / 蓄力→强化通道 / 切换风 水 火 |
| `--game`：E / 鼠标滚轮 | 交互（拾取宝珠 / 日记 / 谜题） / 缩放距离 |
| `--game`：Esc | 暂停并打开菜单（继续 / 回到最近检查点 / 设置 / 退出） |
| `--game`：F3（调试） | 切换左上角调试信息面板（默认隐藏） |

## 自检内容（`--selftest`）

- 9 个外部资产：节点 / 分类数 / 三角面 / 锚点坐标校验
- 角色与 7 个敌人：关节数、网格数、clip 名与时长、采样无 NaN、`Idle/Walk/Run` 循环标志与超过两个周期仍持续播放、`Idle_loop` 首尾一致、一次性 clip 停末帧、锚点随骨骼位移
- 无 GL 错误；输出 23 张 1280×720 截图（共 109 项 PASS）

## 玩法自检（`--game-selftest`，无窗口）

- M1a（23 项）：`terrain_meta.json` + 16-bit 高度图加载、尺寸 1025×1025、z 范围 −4..76、7 个地标、9 个已知点高程；出生贴地、1 秒行走 ≈ 6m 且贴地、跳跃顶点 1.001m 并落回地面、>42° 上坡被阻挡、越界 `reset` / `resetAt` 出生与行走被夹紧
- M1b（31 项）：`scenes.json` / `parts.json` 加载与引用完整性（6 室内锚点、55 `PART_*`、6 门/闸门、Actor 容量/稳定 id）、真实 6 室内 + 6 外景 glb 扫描（锚点 extras、门/闸门位置）、合成平地/斜坡/墙/动态 `COL_PART_*`、真实 S1/S4 `COL_*`（S4 楼梯坡面 0.75m、闸门关闭阻挡→抬升 4.5m 通行）、6 个外景入口可达与返回点安全、`FadeController` 0.35s×2、存档原子写/往返/坏档与版本回退
- M1c（7 项）：53 室内 `OVERLAY_*` 均 `alphaMode=BLEND`、6 场景×7 灯锚点（42）extras 有效、每场景光照 preset、`OverlayState` 精确/前缀隐藏与 alpha 覆盖 + `apply`、灯上限 16、室内相机 `raycast` 命中墙 / 抬升后穿透
- 复查回归（1 项）：近墙射线命中 t=0.4m 时，相机安全距离低于 0.8m 默认下限且仍在命中点之前
- M2 数据基线（5 项）：加载 spells/reactions；数值、状态与动作映射；拒绝基础伤害 null 和跨元素状态引用（强化伤害 null 正向通过）
- 存档覆盖（2 项）：覆盖后读回新状态；Windows 锁住旧档时替换失败且旧档仍可读

> 计数按 Windows `Release|x64` 目标记录；第二项由 `_WIN32` 条件编译，非 Windows 移植构建会少 1 项。

## 目录结构

```
ThreeTower/
├── ThreeTower.slnx / ThreeTower.vcxproj(.filters)
├── src/
│   ├── main.cpp        窗口 / 相机 / 光照与阴影参数 / ImGui 面板 / 预设机位 / --selftest / --game 入口
│   ├── scene.h/.cpp    glb 加载、顶点缓冲、着色器、绘制
│   ├── post.h/.cpp     HDR + Bloom + ACES 后处理
│   ├── stb_impl.cpp    cgltf / stb_image / stb_image_write 实现单元
│   └── game/
│       ├── json.h/.cpp     轻量 JSON DOM 解析（元数据 / 玩法数据 / 存档）
│       ├── terrain.h/.cpp  terrain_meta.json + 16-bit 高度图采样、法线、坡度、地标
│       ├── collision.h/.cpp ColMesh / CollisionWorld（地面查询 / 胶囊推离 / 动态 COL）
│       ├── player.h/.cpp   胶囊角色控制器（室外地形+COL 墙体 / 室内网格地面）
│       ├── world.h/.cpp    scenes.json/parts.json、Actor 列表、PartStates、FadeController、OverlayState
│       ├── magic.h/.cpp    spells.json/reactions.json 数据加载与校验（M2 参数基线）
│       ├── save.h/.cpp     版本化 JSON 存档（原子写 / 坏档回退）
│       ├── glbscan.h/.cpp  无 GL glb 元数据/锚点 extras/COL/alphaMode 扫描（自检）
│       ├── vfx.h/.cpp      世界空间 VFX 运行时（粒子 / 冲击环 / 光束 / 飘字 / 震屏 / 顿帧 / 闪光）
│       ├── audio.h/.cpp    轻量音效（waveOut + WAV）
│       ├── hud.h/.cpp      正式 HUD（血条 / 飘字 / 冷却环 / 暂停菜单 / F3 调试面板）
│       ├── session.h/.cpp  游戏会话：输入、固定步长、场景切换、存档、OverlayState/tint、光照预设、越肩跟随相机、VFX/音效、Nexo 动画、HUD
│       └── selftest.h/.cpp --game-selftest 无窗口自检（184 项）
├── 资源/玩法数据/     scenes.json、parts.json（55 个室内 PART_*）、spells.json、reactions.json
├── 资源/特效/         20 张 CC0 VFX 贴图（256×256 PNG）+ CREDITS.md
├── 资源/音效/         22 个 WAV 音效 + CREDITS.md（含 CC BY 4.0 署名）
├── third_party/        GLFW 3.4、glad(GL 4.5)、GLM 1.0.1、ImGui 1.91.8、cgltf、stb
└── x64/Release/        ThreeTower.exe + glfw3.dll + selftest_shots/
```

## 尚未包含（下一步）

- 查看器模式角色仍固定在 z=10 平面（仅 `--game` 使用新控制器）
- M6 进度 / 叙事 / 终章、M7 调试与收尾（见 `docs/下一步开发计划.md`；M5 火线自动化完成，待人工验收与 MSVC 复验）
- 音频仅覆盖短音效（无 BGM / 环境音循环；D3 其余暂缓）

## 模型更新兼容约定

- 节点前缀 `OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_` 与关键节点名不要改；污染层保持独立节点
- 原点=地面中心、正门朝 Blender **-Y**、`place` 不变；材质名保留（`M_Stone / M_Wood / M_Roof / M_Accent / M_Seal / M_Corrupt`）；顶点色 `COLOR_0` 线性
- 只细化网格或加 `PROP_*` 装饰时零改动；室内新增可动件需在 `资源/玩法数据/parts.json` 登记（外景可动件仍需在 `resolveItem()` 加分支）
