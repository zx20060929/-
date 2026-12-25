# ThreeTower — 《三塔之村》OpenGL 场景查看器 + 玩法底层

C++20 + OpenGL 4.5 Core + GLSL 450 的 Visual Studio 工程，第三方依赖都在 `third_party/`（无需 vcpkg）。
已加载并渲染：`资源/模型/ThreeTowers/export/` 的 9 个外部 glb、主角 Akari（`资源/角色/Akari/akari.glb`，201 骨骼 / 14 clip）、7 个敌人蒙皮 glb（`*_anim.glb`，44 clip）。
**已实现玩法底层（M1a–M1c）**：16-bit 高度图采样、胶囊角色控制器（室外贴地形 + `COL_*` 墙体；室内网格地面）、第三人称跟随相机（室内射线避墙）、`--game` / `--game-selftest`；6 个室内 `scene_*.glb` 按 `资源/玩法数据/scenes.json` 懒加载，门/闸门/出口 0.35s 渐黑往返、checkpoint 自动存读档（`资源/玩法数据/parts.json` 含 55 个室内 `PART_*` 与动态 `COL_PART_*` 同步）；渲染补齐（透明 pass / 逐节点 `OVERLAY_*` / 锚点点光与室内光照预设 / 灯上限 16 / per-item tint+emissive）。
**M2 / M3 / M4 / M5 / M6 已完成（自动化与双向构建通过）；P1–P7 战斗 / 魔法 / 环境点燃 / 视觉升级已实施（2026-12-22）；程序化配乐 6 首已接入（2026-12-24）**：三系施法 / 强化通道 / 元素反应 / 玩家战斗 / 世界空间 VFX 与音效 / 正式 HUD 与暂停菜单（M2）；敌人 FSM、Knight 盾挡、风铃序列门、E 交互与宝珠日记、演出系统、队长信使长战、S1 谜题链、老磨盘 Boss、风车外景解放与 S1 净化（M3 风线样板）；S5 潮闸堡水位谜题 / 治水官 / 水车外景解放、S2 谜题链（楼板开口浮台 / 攀台石盘）/ 泥沼怪 Boss / S2 净化（M4 水线，含审查修复）；S6 传信火盆序列 / 守夜长火环战 / 火之宝珠、烽火塔外景解放态、S3 逐层烧藤蔓 / 干草风助燃 / 石桥升 3m、AshGuard 四灯破盾 / 二阶段熄灯重燃 / Liberate（M5 火线）。M6 主菜单 / 开场与终章字幕 / 村庄 4 NPC 对话 / 目标与 H 提示完成；P1 输入重映射 / 右键轻按蓄力 / 左键三段近战、P2 Tab 元素轮盘与模态时停、P3 环境可燃点+燃烧区、P4 基础弹体追踪、P5 法阵 glyph/Ribbon/施法编排、P6 死亡/状态/破盾碎片与反应 FOV/Bloom 瞬态已完成；`bgm.h/.cpp` 代码合成 6 首循环配乐（标题/外景/室内/战斗/Boss/终章），`audio` 流式交叉淡化并按场景/战况/暂停自适应，无新增外部音频文件。

> 状态同步：2026-12-24。项目整体状态见 `docs/项目现状.md`；已确认决策见 `docs/开工前评审纪要.md`；玩法计划见 `docs/下一步开发计划.md`；试玩问题与修复记录见 `docs/游戏测试问题汇总.md`。项目整体状态见 `docs/项目现状.md`；已确认决策见 `docs/开工前评审纪要.md`；玩法计划见 `docs/下一步开发计划.md`；试玩问题与修复记录见 `docs/游戏测试问题汇总.md`。

## 快速开始

1. VS 打开 `ThreeTower.slnx`，平台选 **x64**（工具集 v145），F5 运行（1280×720 + ImGui 面板）；或 MSBuild `ThreeTower.slnx /p:Configuration=Release /p:Platform=x64`。MinGW 可用 `powershell -ExecutionPolicy Bypass -File 代码\ThreeTower\x64\build_gcc.ps1`（glob 收集新增 `src/game/*.cpp`）。注意 `x64/` 被 `.gitignore` 忽略，clone 后需先构建，仓库里没有现成 exe。
2. 自检：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`，应全部 PASS，结尾 `0 failure(s)`，109 项断言并输出 23 张截图到 `selftest_shots/`。exe 需在仓库目录树内运行（程序会向上查找 `资源/模型/ThreeTowers/export`）。
3. 游戏模式（M1c）：`ThreeTower.exe --game`（显示标题主菜单：新游戏 / 继续；若存在 `saves/save.json` 可继续恢复存档；`--new` 跳过主菜单从开场叙事开始新游戏、`--spawn` 直接出生）；`--save <path>` 指定存档路径；`--spawn -45 20` 指定外景出生点 X Y（坐标夹取到 ±149m 安全边界，Z 自动采样）。走向三座建筑正门 / 三座堡垒入口触发 0.35s 渐黑进入室内；室内按原路出口返回。Esc 暂停并打开正式菜单（继续 / 回到最近检查点 / 鼠标灵敏度 / 主音量（音效 + 配乐） / 退出）；H 开关底部操作提示；F3 切换调试信息面板（默认隐藏）。
4. 玩法自检（无窗口）：`ThreeTower.exe --game-selftest`，315 项实际执行断言（含 PT-01/03/04/05/06 回归与 VfxSystem / 弹体终结事件 / 资源完整性 / 程序化配乐合成与选择；2026-12-25 新增 B/C/D 组 18 项：主角分层动画与次级摆动、施法前摇、三系特效），结尾应为 `0 failure(s)`。PT-02（输入法）与 PT-07（HUD / 暂停菜单）属系统与 UI 层，无 headless 断言，靠真实运行验证（见 `docs/游戏测试问题汇总.md` §10）。
5. 试听配乐（无窗口）：`ThreeTower.exe --bgm-export bgm_preview`，生成 6 首 WAV（`01_title.wav` … `06_ending.wav`，16-bit 单声道 22050Hz PCM）到 `bgm_preview/`，可直接用系统播放器打开；也可带目录参数指定输出位置。
6. Agent 自动化测试（隐藏窗口 + 虚拟时间 + 本地 JSON 协议）：`ThreeTower.exe --agent --port 8765 --save <path>` 启动（默认 `saves/agent_save.json`，不覆盖玩家存档），通过 `127.0.0.1:<port>` 的 JSON Lines 发送 `observe / step / move_to / cast / interact / ui / wait / screenshot / debug / quit`。协议细节与快照字段见 `docs/Agent自动化测试说明.md`。
7. 全流程自动通关：`python 代码\ThreeTower\tools\full_clear.py --out <dir>`（仅 Python 标准库；自动启动全新进程与临时存档，从标题一路打到终章/摘要/返回标题，输出 `report.json`、截图与日志；`--verbose` 查看逐动作过程）。客户端库为 `代码/ThreeTower/tools/agent_client.py`。

## 已实现

- **光照**：太阳方向光 + 半球环境光（白昼↔黄昏滑块）、4096² PCF 太阳阴影、Blinn-Phong 高光、渐变天空 + 太阳光晕、HDR + Bloom + ACES + 暗角、最多 **16** 盏点光（`ANCHOR_flame` / 余烬岗火盆 / 室内 7 盏 `ANCHOR_light_*`）；每场景 `lighting` preset（室内降太阳/环境/雾并可关太阳阴影）；`uTint` / `uEmissive` / `uFogDensity` uniform。
- **透明与覆盖层（M1c）**：读 glTF `alphaMode`（OPAQUE/MASK/BLEND）与顶点 alpha；静态透明 primitive 按局部 AABB 中心距相机由远到近排序（蒙皮项沿用根原点近似）、不写深度、`GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`；顶点半透明或覆盖层淡化的 BLEND 项不投不透明阴影；仅顶点 alpha < 0.999 或覆盖层 alpha 被调低的 BLEND 进透明 pass（alpha=1 的 BLEND 仍走不透明 pass，保持旧图）；`OverlayState` 可逐节点/逐前缀隐藏与调 alpha，每帧写入 `FrameState.overlayAlpha`（室内 53 个 `OVERLAY_*`，含 `OVERLAY_Haze_Floor`）。
- **场景状态**：三座建筑污染 / 解放（`OVERLAY_*` 显隐、`SEAL_*` 发光、`PART_Blades/Wheel` 转动、`PART_Fuel`）；三座堡垒污染层；潮闸堡水位 0–4 浮桥（水位 2 上浮 +0.40m）；草风摆 / 河流流动 shader。
- **玩法底层（M1a–M1c，`src/game/`）**：
  - `json`：轻量 JSON DOM 解析（地形元数据、玩法数据与存档共用）。
  - `terrain`：读取 `terrain/terrain_meta.json` + `terrain_height_1025.png`（`stbi_load_16_from_memory` 16-bit，双线性采样）；`heightAt` / `normalAt` / `slopeDegAt` / 地标列表；区域 −150..150m、z −4..76m。
  - `collision`：`ColMesh` / `CollisionWorld`；`COL_*` 三角网格按 XY 投影做地面查询（楼梯/坡道非节点 AABB）、3 球近似胶囊推离、动态 `COL_PART_<name>` 随 `PART_<name>` 位姿同步；室内相机 `raycast` 防穿墙。
  - `player`：胶囊 r0.4×h1.7（原点=脚底）；移速 7.5 m/s（C6，旧基线测试显式 pin 6 m/s）；跳跃 1.0m（离散补偿，实测顶点 1.001m）；重力 20 m/s²；坡度上限 42°；土狼时间 0.10s、跳跃缓冲 0.12s；室外贴地形 + `COL_*` 墙体，室内网格地面（台阶/跌落/墙/天花板）。
  - `world`：`资源/玩法数据/scenes.json`（1 外景 + 6 室内、6 门/闸门映射、入口/出口/检查点/日记/Actor/巡逻锚点、每场景 `lighting` preset）、`parts.json`（55 个室内 `PART_*` + `COL_PART_*` 对应）；启动校验锚点引用；Actor 列表按稳定 id 管理覆盖层开关；`FadeController` 0.35s×2；`OverlayState`（精确节点优先于最长前缀）。
  - `magic`：加载并校验 `spells.json` / `reactions.json`（三元素施法数值、强化宝珠 / 时序、状态、动作词表、两元素组合与状态引用、连携 `bonusDamage` / `spreadRadius`）；本身是数据层，实际施法由 `combat` 执行。
  - `save`：版本化 JSON 存档（`saves/save.json`，`--save` 可覆盖；临时文件 + 原子替换；坏档/版本不符回退新游戏；Windows 覆盖旧档时失败不删旧文件）。
  - `glbscan`：无 GL 的 glb 元数据/锚点 extras/`COL_*` 扫描（`--game-selftest` 校验真实的 6 室内 + 6 外景入口与碰撞）。
  - `vfx`：世界空间 VFX 运行时（纯逻辑，可 headless 自检）——带纹理粒子、贴地冲击环、带状光束、伤害飘字、屏幕震动 / 命中停顿 / 全屏闪光；三系施法预设（枪口闪光、弹体拖尾、命中冲击、蓄力汇聚、强化通道流、受击 / 落地 / 拾取 / 蒸汽 / 水花）。
  - `wheel`：P2 元素轮盘纯逻辑（Tab 门控 / 1–3 提交 / 4·Esc·松开取消）。
  - `ignitable`：P3 环境可燃点规则与纯逻辑状态机（`Unlit→Burning→Ember→Scorched→Unlit`、水熄、风单跳扩散、燃烧区敌人 burn 刷新、瞬时状态不入档）。
  - `vfx`（P6 扩展）：死亡爆散/焦痕贴花（20s）、状态环境粒子、破盾碎片；会话反应 FOV/Bloom 瞬态通道。
  - `vfx_textures`：P5 CPU 程序化 4 层 512×512 法阵 glyph 生成（纯几何符文，无字体/GLB）。
  - `audio`：轻量音效（WinMM `waveOut` 声部池 + 22kHz 单声道 WAV 自解码；22 个音效，未初始化 / 无音频设备时安全 no-op；CC0 + 1 个 CC BY 4.0，见 `资源/音效/CREDITS.md`）与程序化配乐流式播放（独立 waveOut 设备、8×1536 缓冲轮转、1.2s 交叉淡化、分级压低）。
  - `bgm`：C++ 代码合成 6 首 22050Hz 单声道循环曲目（Title 雾中三塔 / Overworld 麦溪晨风 / Ruins 尘封回廊 / Combat 蚀影来袭 / Boss 塔心守卫 / Ending 三塔重明，15.2–26.7s），多音色/鼓组合成、尾音回绕无缝循环、峰值归一；`selectBgmTrack` 纯逻辑按标题/叙事/场景/Boss/战斗/解放进度选曲。
  - `hud`：正式 HUD——生命心 / 元素宝珠 + 冷却环 / 蓄力通道条 / Boss 顶部血条与阶段提示 / 敌人头顶血条与状态点 / 伤害与状态飘字 / 全屏闪光 / 受击红边 / 操作提示（约 30s 后淡出）/ 暂停菜单（可交互，含设置）；F3 调试信息面板默认隐藏。
  - `session`：60Hz 固定步长；懒加载室内场景与 0.35s 渐黑往返；checkpoint 自动存读档、坠落回最近 checkpoint；室内 7 锚点点光与光照预设、`OverlayState`/`nodeTints` 写入 `FrameState`、按场景更新 Actor（`Idle_loop`）；越肩第三人称跟随相机（目标=头顶 1.35m 向右肩偏移，室外 1.15m / 室内 0.65m，距离 4.6m 可滚轮 3–12m，室外高度图避障；室内用 `CameraCollision` BVH 可见结构遮挡（墙 / 地板 / 屋顶 / 楼梯）+ `COL_*` / 动态 `COL_PART_*` 联合球体扫掠，肩部偏移与吊臂均球体夹紧，不再被最小距离顶进墙体或穿出屋顶）；施法从角色右手前方发出并收敛到屏幕准星世界瞄准点；`GLFW_CURSOR_DISABLED` 捕获鼠标；切场景 / 重生后移动锁直到松开方向键；门 / 出口触发锁存；切场景与重获焦点时解绑窗口 IME（中文输入法不再吞键）；元素连携（水火蒸发 +0.5 心清状态 / 风助火势把灼烧蔓延到 4m 内干燥敌人）与普通敌人近战前摇收缩红环预警；Esc 暂停菜单；复用 Nexo 蒙皮（`Idle`/`Walk`/`Run` 均为循环 clip；静止 `Idle`、普通移动 `Walk`、按住 Shift 冲刺 `Run` 并加速到 9.0 m/s）。
  - `selftest`：`--game-selftest` 无窗口自检（315 项，含 M5 火线序列 / 动态 COL / AshGuard / 元素连携 / M6 菜单叙事对话 / P1 手势与近战 / P2 轮盘 / P3 环境点燃 / P4 追踪 / P5/P6 视觉与 FOV-Bloom / 程序化配乐 / PT-01/03/04/05/06 回归 / B 主角分层动画与次级摆动 / C 施法前摇 / D 龙卷·雨云·大火球特效）。
  - `agent`（2026-12-24）：`PlaytestAgent` 内置测试协议——`--agent --port <port>` 以隐藏 GL 窗口启动完整 `GameSession`，虚拟时间逐帧步进；`InputState::update(raw, moveAxis)` + 会话虚拟相机角替代 GLFW 轮询；支持 `observe` 完整快照、`step / look_at / move_to / cast / interact / ui / wait / screenshot` 语义动作与显式 `debug` 捷径（teleport/grant_orbs/set_flag/solve_puzzle/set_hp），全部走真实玩法与渲染管线。
- **主角 Akari**（`资源/角色/Akari/akari.glb`，majo CC0 旅行魔女装；`scripts/merge_akari_anim.py` 从 `char_akari_miko.glb` + `anim_ual` / `anim_miko` 合并并移植 majo 女主姿态修正）：14 clip，前三个固定 `Idle / Walk / Run`（加载时统一标记为循环，供查看器与旧测试）；`game/player_anim.h/.cpp` 的 `PlayerAnimator` 按 `资源/玩法数据/player_anim.json` 驱动基础层（Idle/Walk/Run + jump_start→jump_loop→land + death，交叉淡入）与上半身叠加层（cast_*/charge_loop/charge_release/hit/idle_fidget，优先级 死亡 > 受击 > 施法 > 小动作）；`scene.cpp` 支持 `upperMask`（`J_Bip_C_Spine` 子树）叠加与 `J_Sec_*` 轻量弹簧次级摆动（`advanceSecondarySway` / `resetSecondary`）。`--game` 中普通移动播放 `Walk`、按住 Shift 冲刺（9.0 m/s）播放 `Run`；施法在释放帧产生弹体 / 通道（见下条）。
- **施法前摇**（`CombatRuntime::setCastWindupConfig`，默认关闭，仅 `GameSession` 从 `player_anim.json` 派生开启）：左键基础施法前摇约 0.096s（第 6 tick 出弹并开始冷却，松开不取消）；右键满蓄后保持蓄力条满值并等待强化前摇（火 0.33s / 风 0.45s / 水 0.50s）才进入 `Channeling`，期间松手取消且无冷却；`debugCastBasic / debugBeginCharge / debugReleaseCharge` 绕过前摇。
- **三系形态特效**（`game/spell_fx.h/.cpp` + `vfx.cpp`，28 张贴图）：左键 = 小型龙卷风弹 / 小雨云弹 / 大火球；右键蓄力 = 风眼 / 水汽云种 / 1.2→2.6m 巨型火球；强化通道 = 落点大龙卷（6 条螺旋 Ribbon + 气流 + 叶片）/ 雨云暴雨（云团 + 32 条雨线 + 涟漪）/ 炎爆火风暴（24 火焰 + 火环 + 黑烟）；`channelErupt` 登场、`channelRelease` 松开收束；视觉焦点 `channelFocusPoint` 仅用于绘制，弹体与锥形通道判定不变。
- **敌人（阶段 B 多蒙皮）**：`SkinnedInstance` 每实例独立骨架 / TBO / 播放状态；`loadSkinned()` 加载全部蒙皮网格与顶点色；`play()` 按名切 clip；`updateSkinned()` 循环 `*_loop`、一次性 clip 停末帧置 `finished`；`ANCHOR_*` 每帧随骨骼重算。
- **ImGui 面板**：机位、显隐、建筑 / 堡垒状态、水位、光照、角色、敌人动画与覆盖层开关。

## 操作

| 操作 | 作用 |
|---|---|
| 左键拖动 / 右键拖动 / 滚轮 | 旋转视角 / 平移 / 缩放（查看器模式） |
| 数字键 1–9 | 预设机位（查看器模式） |
| 左侧面板 | 切换状态、播放敌人 clip、调光照等（查看器模式） |
| `--game`：W A S D / 空格 | 相对相机方向移动 / 跳跃 |
| `--game`：Shift（按住） | 冲刺：移动速度提升到 9.0 m/s 并播放 Run 动画（无无敌帧；跳跃躲避冲击波） |
| `--game`：鼠标左键 | 三段无元素近战普攻（单击一次；连续点击 1→2→3，第三段增伤与强击退） |
| `--game`：鼠标右键 | 元素魔法：轻按释放基础弹体；按住达到蓄力时间且有对应宝珠 → 松开进入强化通道（无宝珠长按只发基础） |
| `--game`：按住 Tab（轮盘） | 冻结世界；1/2/3 选择风/水/火并立即切换、关闭；4 / Esc / 松开 Tab 取消（保持当前元素）；轮盘内不派发其他 gameplay 输入 |
| `--game`：E / 鼠标滚轮 | 交互（宝珠 / 日记 / 谜题 / 村庄 NPC 对话；对话中 1/2 选择选项、E/Esc 关闭） / 缩放距离 |
| `--game`：H | 开关底部操作提示 |
| `--game`：开场 / 终章字幕 | E / 空格 / Esc 跳过 |
| `--game`：Esc | 暂停并打开菜单（继续 / 回到最近检查点 / 设置 / 退出）；对话中先关闭对话 |
| `--game`：F3（调试） | 切换左上角调试信息面板（默认隐藏） |
| `--game`：Tab + 1/2/3（轮盘内） | 选择风 / 水 / 火元素（4 或 Esc 或松开 Tab 取消） |

## 自检内容（`--selftest`）

- 9 个外部资产：节点 / 分类数 / 三角面 / 锚点坐标校验
- 角色与 7 个敌人：关节数、网格数、clip 名与时长、采样无 NaN、`Idle/Walk/Run` 循环标志与超过两个周期仍持续播放、`Idle_loop` 首尾一致、一次性 clip 停末帧、锚点随骨骼位移
- 无 GL 错误；输出 23 张 1280×720 截图（共 109 项 PASS）

## 玩法自检（`--game-selftest`，无窗口，315 项）

覆盖 M1a 地形与角色控制、M1b 碰撞/场景/存档、M1c 渲染补齐、M2–M6 战斗与三线谜题/Boss/叙事对话、P1–P6 轮盘/近战/环境点燃/追踪/扩展 VFX，以及 PT-01/03/04/05/06 试玩问题回归：

- **地形与角色**：高度图尺寸 / z 范围 / 地标 / 已知点高程、出生贴地、1 秒行走 ≈ 6m、跳跃顶点 1.001m、>42° 上坡阻挡、越界夹紧
- **碰撞与场景**：合成平地/斜坡/墙、真实 S1/S4/S5/S6 `COL_*`、动态 `COL_PART_*`、`openings` 楼板开口、`colPatches` 台地支撑、`hazards` 落水、6 室内 + 6 外景锚点与入口可达、0.35s 渐黑
- **数据校验**：`scenes` / `parts` / `spells` / `reactions` / `enemies` / `player` / `targets` / `puzzles` / `texts` 的 schema、数值、引用与动作词表
- **战斗**：弹体扫掠三态命中（世界 / 地形 / 敌人）、蓄力通道、元素状态与灼烧 DoT、蒸发与扩散连携、冲刺（9.0 m/s、无无敌帧） / 受击无敌 / 死亡重生
- **Boss 与谜题**：敌人 FSM、Knight 盾挡、队长战、守护者破盾→输出窗口→二轮→Liberate、S1–S6 谜题链与动态 COL 对齐
- **存档**：v1→v2 迁移、原子写、坏档 / 版本不匹配回退、Windows 锁档不丢旧档
- **P6**：`enemyDeath`（元素爆散+外扩/内收环+20s 焦痕上限16）、`statusAmbient`（燃烧火苗/红脉冲、水湿水滴/高光）、`shieldFragments`；反应 FOV +3°/Bloom ×1.5 瞬态平滑回落精确回用户基准（main/hud 同 FOV）、暂停不推进 `simTime_`、重生清零
- **P5**：CPU 4 层 512×512 程序化法阵 glyph（确定性/覆盖/互异）与独立纹理数组（`--selftest` 不加载）；`VfxGlyph`/`VfxRibbon`、glyph 上限 16、Ribbon 24 点/活跃 32/顶点预算 8832；近战弧改用 Ribbon；弹体方向 Ribbon、glint、命中双环+爆点 glyph；clear 重置
- **P4**：`spells.json` basic `homing/homingTurnRadPerSec/homingConeDeg` 校验与坏值拒绝；自动追踪候选评分 `c-d/(4*range)`/tie-break/锥/射程/LOS/无敌休眠；可燃点按元素动作筛选；手瞄 ReactionTarget 优先；转向角速度上限/速度射程不变/失效直飞不重选；homing=false 直线
- **P3**：`ignitables.json` 规则校验（坏值/未知 burnStatus 拒绝）；场景可燃点（户外 5 点含 spreadTo 链、S4 2 点靠近巡逻且避开目标/日记）与非法引用/ID/type/radius/越界拒绝；状态机生命周期/水熄/风单跳/重燃/环安全；弹体最近命中（世界/地形/敌人/可燃点）；通道多目标逐目标 LOS；燃烧区敌伤/玩家免疫/伤害门/离场到期/重生清空；存档无点燃字段
- **P2**：`WheelRuntime` 打开门控（存活/非暂停/渐黑/演出/日记/对话/标题/叙事/Idle/无手势）、1/2/3 提交、4/Esc/松开 Tab 取消、选择优先；会话级开场/对话禁开、切换元素、取消保持；P1 审查回归（暂停取消 pending/Charging 手势、按住恢复/松开均不补发）；`spells.json` 触发词 RMB_tap_release/RMB_hold_release 校验与旧 LMB 拒绝；轮盘 HUD 与最终操作提示
- **P1**：输入 15 个 Action（LMB=普攻 / RMB=元素魔法 / Tab 与 1–4 轮盘模态键）；`player.json.melee` 校验与负向拒绝；RMB tap/hold 阈值边界/无宝珠回落/取消不补发；LMB 单发/按住不连打/连段与重置/弧与 LOS/自动转向/Knight 盾挡/Shade other 计数/无敌与伤害门/第三段伤害与击退/通道不被打断
- **M6**：对话框 / 叙事句 / 4 个户外 NPC 交互 / 11 条日记覆盖与校验；无存档主菜单禁继续 + 新游戏写档与开场 3 句；存档检测与继续；对话 1/2 选项、reply 与关闭；H 提示开关；目标提示进度；三塔解放只触发一次终章并写 `m6:finale`
- **PT 回归**：S6 台地支撑与侧向阻挡、S5 落水与浮桥通行、`MoveGate` 移动锁与重生锁、`VfxSystem` 生命周期与确定性、`ProjectileImpactEvent` 三态、28 贴图（20 CC0 + 8 张 majo 风格生成）+ 22 音效资源完整性、音频未初始化 no-op
- **BGM**：6 首代码合成配乐确定性 / 非静音 / 峰值归一 / 循环接缝 / 校验和互异；场景选择优先级（标题 > 终章 > 开场 > Boss > 战斗 > 全解放外景 > 外景 > 室内）；未初始化 BGM API 安全 no-op；会话开场/外景/室内/返回标题映射
- **冲刺与室内相机**：冲刺 9.0 m/s 与泥 / 水减速叠加、Idle / Walk / Run 动画选择与速率、`player.json` 移除 `roll` 并校验 `sprint.speed > moveSpeed`、冲刺无无敌帧；室内可见结构遮挡（仅渲染墙 / 屋顶也能挡住相机）+ 6 室内场景检查点 / 出入口点位 × 12 水平角 × 4 俯仰角球体扫掠采样（1440 次）视点不穿墙；`--game-selftest` 现共 315 项 PASS（含 2026-12-25 主角分层动画 / 施法前摇 / 三系特效 B/C/D 组 18 项）

> 断言清单以 `--game-selftest` 实际输出为准；模块职责与各项状态见 `docs/项目现状.md`。

## 目录结构

```
ThreeTower/
├── ThreeTower.slnx / ThreeTower.vcxproj(.filters)
├── src/
│   ├── main.cpp        窗口 / 相机 / 光照与阴影参数 / ImGui 面板 / 预设机位 / --selftest / --game / --agent 入口
│   ├── scene.h/.cpp    glb 加载、顶点缓冲、着色器、绘制
│   ├── post.h/.cpp     HDR + Bloom + ACES 后处理
│   ├── stb_impl.cpp    cgltf / stb_image / stb_image_write 实现单元
│   └── game/
│       ├── json.h/.cpp     轻量 JSON DOM 解析（元数据 / 玩法数据 / 存档）
│       ├── terrain.h/.cpp  terrain_meta.json + 16-bit 高度图采样、法线、坡度、地标
│       ├── collision.h/.cpp ColMesh / CollisionWorld（地面查询 / 胶囊推离 / 动态 COL）
│       ├── player.h/.cpp   胶囊角色控制器（室外地形+COL 墙体 / 室内网格地面）
│       ├── world.h/.cpp    scenes.json/parts.json、Actor 列表、PartStates、FadeController、OverlayState
│       ├── camera_collision.h/.cpp 室内相机可见结构遮挡 BVH（墙 / 屋顶 / 楼梯，与 COL 联合球体扫掠）
│       ├── magic.h/.cpp    spells.json/reactions.json 数据加载与校验（M2 参数基线）
│       ├── save.h/.cpp     版本化 JSON 存档（原子写 / 坏档回退）
│       ├── glbscan.h/.cpp  无 GL glb 元数据/锚点 extras/COL/alphaMode 扫描（自检）
│       ├── vfx.h/.cpp      世界空间 VFX 运行时（粒子 / 冲击环 / 光束 / 飘字 / 震屏 / 顿帧 / 闪光）
│       ├── audio.h/.cpp    轻量音效（waveOut + WAV）+ 配乐流式播放（交叉淡化 / 压低）
│       ├── bgm.h/.cpp      程序化配乐（6 首代码合成循环曲目 + 场景选曲）
│       ├── hud.h/.cpp      正式 HUD（血条 / 飘字 / 冷却环 / 暂停菜单 / F3 调试面板）
│       ├── session.h/.cpp  游戏会话：输入、固定步长、场景切换、存档、OverlayState/tint、光照预设、越肩跟随相机、VFX/音效、Akari 分层动画、HUD
│       ├── agent.h/.cpp  --agent 测试协议：JSONL 服务 / 虚拟输入 / 快照 / 高层动作 / debug 捷径
│       └── selftest.h/.cpp --game-selftest 无窗口自检（315 项）
├── tools/
│   ├── agent_client.py  AgentClient 客户端与启动/等待/日志封装（仅标准库）
│   └── full_clear.py    全流程通关脚本（风/水/火三线 + 终章，report.json + 截图）
├── 资源/玩法数据/     scenes.json、parts.json（55 个室内 PART_*）、spells.json、reactions.json、
│                      enemies.json、player.json、targets.json、puzzles.json、texts.json
├── 资源/特效/         28 张 VFX 贴图（256×256 PNG：20 张 CC0 + 8 张本项目生成）+ CREDITS.md + scripts/make_majo_fx_sprites.py
├── 资源/音效/         22 个 WAV 音效 + CREDITS.md（含 CC BY 4.0 署名）
├── third_party/        GLFW 3.4、glad(GL 4.5)、GLM 1.0.1、ImGui 1.91.8、cgltf、stb
└── x64/Release/        ThreeTower.exe + glfw3.dll + selftest_shots/
```

## 尚未包含（下一步）

- 查看器模式角色仍固定在 z=10 平面（仅 `--game` 使用新控制器）
- M7 调试与收尾（F1/F4/F5/F6/F12 调试键与全流程自检等，见 `docs/下一步开发计划.md`）
- 人工完整实机通关走图与长时试玩验收（自动化自检、MSVC/MinGW 双向构建已通过）
- 音频已覆盖 22 个短音效 + 6 首代码合成程序化配乐（无外部配乐文件）；尚未做人工听感验收，环境音循环仍暂缓（D3 其余部分）
- 未完成人工全流程实机通关与 S4 barrel 实机燃烧区输入验证（headless 与局部真实窗口覆盖）

## 模型更新兼容约定

- 节点前缀 `OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_` 与关键节点名不要改；污染层保持独立节点
- 原点=地面中心、正门朝 Blender **-Y**、`place` 不变；材质名保留（`M_Stone / M_Wood / M_Roof / M_Accent / M_Seal / M_Corrupt`）；顶点色 `COLOR_0` 线性
- 只细化网格或加 `PROP_*` 装饰时零改动；室内新增可动件需在 `资源/玩法数据/parts.json` 登记（外景可动件仍需在 `resolveItem()` 加分支）
