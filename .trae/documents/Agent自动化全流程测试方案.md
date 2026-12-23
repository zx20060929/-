# Agent 自动化全流程测试方案

> 状态：待实施 · 日期：2026-12-24 · 分支：`yun-feature`
>
> 已与用户确认的边界：
> 1. Agent 通过**游戏内置 JSON 协议 + 外部 Python 脚本**调用测试能力；
> 2. 运行方式采用**隐藏 GL 窗口 + 虚拟时间逐帧步进**；
> 3. 首期交付**完整通关脚本**（标题 → 新游戏 → 风/水/火三线 → 终章 → 摘要 → 返回标题）；
> 4. 高层动作采用**语义动作 + 脚本决策**：`observe / move_to / cast / interact / step / wait` 等由引擎提供，战斗走位与解谜顺序由 Agent 脚本决定，不内置 `fight / solve_puzzle` 自动策略；
> 5. **允许调试捷径**：协议单独提供显式 `debug` 命令组；全流程脚本默认只在长距离赶路/恢复定位时使用 `debug.teleport`，解谜、战斗、交互、场景切换、宝珠与终章均走真实游戏逻辑，每次 debug 调用都写入日志与报告。

## 1. 摘要

为《三塔之村》增加一个内置的 **Playtest Agent 协议层**：游戏以 `--agent --port <port>` 启动后创建隐藏的 OpenGL 窗口，不按真实时钟运行，而是阻塞等待本地 TCP 上的 JSON Lines 指令；每条指令在真实 `GameSession::update` 和真实渲染管线中推进精确帧数，并返回结构化状态快照或截图。外部提供零第三方依赖的 Python 客户端和全流程通关脚本。

目标：Agent 无需开发者手工开游戏、按键、看屏幕，即可自主完成「观察 → 决策 → 动作 → 验证」闭环，并在改动后重复跑通整局游戏。

## 2. 现状与问题

### 2.1 已有测试能力

- `--selftest`：渲染/资产自检，输出 23 张截图、109 项断言（`代码/ThreeTower/src/main.cpp` 的 selftest 分支）。
- `--game-selftest`：无窗口玩法自检，271 项断言（`代码/ThreeTower/src/game/selftest.cpp`）。其中 E1 风线「全流程脚本」只组合了 `PlayerController + CombatRuntime/AiRuntime/BossRuntime/PuzzleRuntime` 组件，**绕过了 `GameSession` 的真实场景切换、交互半径、门触发、渐黑、主菜单、叙事、对话、终章与 HUD**；并大量直接调用 `debugSetActiveScene / debugRunInteraction / debugMarkSolved / debugDefeatCaptain / debugApplyPuzzleEffect` 等捷径。
- 真实完整通关与 UI 问题（如 TT23-01 终章按钮光标、TT23-02 叙事 HUD 重叠、TT23-06 NPC 指路方向等）仍依赖人工试玩；见 `docs/游戏测试问题汇总_2026-12-23.md`。
- 可复用基础：`InputState` 的 15 个语义 Action 与边沿锁存、`Action` 词表、`GameSession` 的固定 60Hz 步进、`--selftest` 已验证隐藏 GL 窗口可行、`captureFrame()` 截图函数、稳定的 `ANCHOR_*` 锚点与 `scenes/puzzles/targets/enemies` 数据。

### 2.2 主要缺口

1. `GameSession::update` 直接调用 `input_.poll(window, ...)` 读取 GLFW 键鼠，并用 GLFW 光标位移更新相机，无法注入虚拟输入或精确控制相机瞄准。
2. `main.cpp` 主循环用 `glfwGetTime()` 真实时间驱动，无法确定性重放、逐帧步进或暂停等待 Agent 思考。
3. 没有结构化的「玩家视角可观测状态」：Agent 无法直接读取交互点是否可用、目标位置、谜题进度、Boss 护盾点/窗口、敌人状态等。
4. 没有从游戏外部驱动真实 `GameSession` 的通道，也没有可复用的全流程脚本。

### 2.3 参考 GameProbe 的取舍

GameProbe 的核心做法：虚拟时间逐帧步进、可读状态与条件等待、由 Agent 编写逐帧控制器、截图取证、失败可复现。本项目不是浏览器游戏，因此不引入 Node/MCP/浏览器注入，而是把同样的能力做进 C++ 引擎，再用 Python 客户端封装成易用 API：

| GameProbe 概念 | 本项目对应实现 |
|---|---|
| 虚拟时间 / `game_step` | `step {frames, dt, actions, move, look_at}`；隐藏窗口 + 固定 dt，不走真实时钟 |
| 可读游戏状态 / `watch` | `observe` 返回完整结构化快照；脚本按需轮询 |
| 高层动作 / `game_control` | `move_to`（真实移动输入闭环）、`cast`（真实切元素/瞄准/蓄力/通道）、`interact`（真实 E 交互） |
| 截图 / 日志 | `screenshot` 与 `step.screenshot` 输出 PNG；stdout/stderr 重定向为日志文件 |
| `game_run reset` | 由 Python 每次启动全新进程 + 临时存档目录实现，天然隔离 |

## 3. 总体架构

```
Python 脚本 (agent_client.py / full_clear.py)
        │  TCP 127.0.0.1:<port>，JSON Lines（一请求一响应）
        ▼
PlaytestAgent（agent.cpp，随游戏进程运行）
  ├─ 读命令、维护命令/帧计数、写日志
  ├─ observe：从 GameSession 读取状态 → JSON
  ├─ 动作执行器：把语义动作翻译为「虚拟原始输入 + 相机角度」
  ├─ debug 命令组：显式调用已有 debug 钩子并打标记
  └─ 调用 main.cpp 提供的 frameStep(dt, advance, shotPath)
        ▼
main.cpp 游戏帧 lambda（真实渲染）
  ├─ glfwPollEvents、Framebuffer 检查
  ├─ GameSession::update(window, renderer, dt)   ← 真实完整玩法逻辑
  ├─ GameSession::drawHud()、syncCamera()
  ├─ PostFX + drawSceneFrame + ImGui render
  ├─ 可选 captureFrame() 截图（swap 前）
  └─ glfwSwapBuffers()
```

关键原则：**除 `debug` 命令外，所有动作只产生玩家可产生的输入**（`Action` 按下/松开、相机朝向、世界方向移动），必须经过 `GameSession::update` 的真实分支；不直接写玩家坐标、进度、谜题或 Boss 状态。`debug` 命令单独命名、单独日志、响应中带 `"debug": true`。

## 4. 详细设计

### 4.1 运行模式与协议

**命令行参数**（`main.cpp` 解析）：

- `--agent`：进入测试代理模式，隐式等价于 `--game`（加载同一套游戏会话与场景），窗口 `GLFW_VISIBLE = GLFW_FALSE`，`glfwSwapInterval(0)`。
- `--port <n>`：监听端口，缺省 `8765`；`--agent` 时必须能绑定 `127.0.0.1`。
- `--save <path>`：沿用现有参数；`--agent` 未指定时默认使用 `saves/agent_save.json`（不覆盖玩家存档 `saves/save.json`）。
- `--new` / `--spawn x y`：保持现有语义；全流程脚本不传 `--new`，以便测试从标题菜单「新游戏」开始。
- 启动顺序沿用现有游戏模式：`init`（CPU 数据）→ 创建隐藏窗口/GL → 加载资产 → `GameSession::bind` → 启动 `PlaytestAgent` TCP 循环；不进入真实时钟循环。`--selftest` 与 `--game-selftest` 分支完全不变。

**传输格式**：

- 仅监听 `127.0.0.1`；一次连接一个客户端，客户端断开则正常退出。
- 每行一个 UTF-8 JSON 对象，`\n` 分隔（兼容 `\r\n`），单行上限 256 KiB。
- 请求：`{"id": 1, "cmd": "step", "params": {...}}`
- 响应：`{"id": 1, "ok": true, "data": {...}}` 或 `{"id": 1, "ok": false, "error": {"code": "...", "message": "..."}}`
- 所有命令同步执行；`step / wait / move_to / cast / interact / ui` 执行期间内部逐帧推进，完成后一次性返回。
- 日志（GL 信息、游戏内 `printf`）保持 stdout/stderr，由 Python 重定向到文件，不混入协议响应。

**命令总表**：

| 命令 | 关键参数 | 返回 | 说明 |
|---|---|---|---|
| `hello` | 无 | 协议版本、动作名表、命令表、当前模式 | 握手/能力探测 |
| `observe` | 无 | 状态快照 §4.3 | 只读 |
| `step` | `frames`(默认 1，单次上限 600)、`dt`(默认 1/60)、`actions`(按住的动作名数组)、`move`(世界 XY 方向)、`look_at`(目标引用) 或 `look:{yaw,pitch}`、`screenshot`(可选路径) | 快照 | 通用逐帧控制；`actions` 在第 1 帧产生按下边沿，之后保持按住；`move` 自动换算成相机相对轴 |
| `move_to` | `target`(目标引用)、`tolerance`(默认 0.35m)、`timeout`(默认 15s)、`waypoints`(可选引用数组)、`jump`(默认 false) | `{reached, distance, elapsed, stuck, ...}` + 快照 | 闭环移动：每帧朝当前路点注入真实移动输入；目标可为动态敌人/交互点/锚点/坐标 |
| `look_at` | `target`(目标引用) | 快照 | 旋转真实越肩相机使准星对准目标（约 2 帧） |
| `cast` | `target`、`element`(wind/water/fire，缺省当前元素)、`mode`("basic"/"charged")、`wait`(默认 4s) | `{element, mode, finished, ...}` + 快照 | 真实切元素（数字键边沿）→ 持续瞄准 → 按下/松开右键 → 等待弹体/通道结束 |
| `interact` | `id`(可选，缺省选当前最近可用交互)、`approach`(默认 true)、`close_diary`(默认 true) | `{interaction_id, kind, ...}` + 快照 | 距离不够时先 `move_to` 到交互半径内，再发 E 边沿；日记可自动再按 E 关闭；对话留给脚本选择 |
| `ui` | `action`: `new_game` / `continue` / `skip_story` / `skip_cinematic` / `close_diary` / `close_dialogue` / `dialogue_choice_1` / `dialogue_choice_2` / `ending_return` / `pause` / `resume` | 快照 | 菜单按钮用与 HUD 回调相同的 `pendingTitleAction_` 路径；其余尽量走真实按键边沿 |
| `wait` | `seconds`、`screenshot`(可选) | 快照 | 等价于无输入 `step` 到指定虚拟秒数 |
| `screenshot` | `path` | `{path, width, height}` | 不推进模拟，额外渲染一帧并截图（swap 前 `glReadPixels`） |
| `debug` | `op` 与参数，见 §4.5 | 快照（带 `debug:true`） | 显式调试捷径 |
| `quit` | 无 | `{bye:true}` 后退出进程 | 清理并返回 0 |

**目标引用（`target` / `waypoints`）**统一支持：

- 字符串前缀：`anchor:ANCHOR_xxx`、`interact:S1_lift_interact`、`target:S4_bell_01`、`actor:S4_knight_01`、`actor:boss`、`ignitable:S4_barrel_01`、`player`、`point:x,y,z`
- 对象：`{"kind":"anchor","id":"ANCHOR_xxx"}`、`{"kind":"point","pos":[x,y,z]}`、`{"kind":"point","anchor":"ANCHOR_xxx","offset":[dx,dy,dz]}`（便于锚点偏移定位）
- 解析失败返回 `NOT_FOUND` 错误，不静默落到原点。

**错误码**：`BAD_REQUEST`、`NOT_FOUND`、`WRONG_MODE`（如模态/死亡时不能移动施法）、`OUT_OF_RANGE`、`ORB_REQUIRED`、`TIMEOUT`、`STUCK`、`DISCONNECTED`、`INTERNAL`。错误响应尽量附带当前快照或位置/模式摘要，便于脚本诊断。

### 4.2 游戏内虚拟输入与帧驱动

**`input.h/.cpp`**：

- 新增 `void InputState::update(const std::array<bool, kActionCount>& raw, glm::vec2 moveAxis)`；原 `update(raw)` 委托为保持 `move_` 不变，`poll()` 内改用带 move 的重载（保持原行为）。

**`session.h/.cpp`**：

- `GameSession` 增加 `friend class PlaytestAgent;` 和私有虚拟输入状态：
  - `bool agentInputActive_`、`std::array<bool, kActionCount> agentRaw_`、`glm::vec2 agentMove_`、`bool agentLook_`、`float agentYaw_`、`agentPitch_`。
- `GameSession::update`（`session.cpp:2390`）：
  - 输入采样处：`agentInputActive_` 为真时调用 `input_.update(agentRaw_, agentMove_)`，否则维持 `input_.poll(window, true)`。
  - 鼠标视角块（`session.cpp:2618-2639`）：虚拟模式下跳过 GLFW 光标读取/回中，直接用 `agentYaw_/agentPitch_` 写入 `camYaw_/camPitch_`（俯仰仍夹取 `[-0.75, 1.15]`）；`recenterCursor`、`setCursorCaptured` 在虚拟模式下只维护状态字段，不调用 GLFW 光标模式/位置 API。
  - 其余固定步长、模态、交互、门触发、渐黑、HUD、死亡、终章逻辑全部原样复用，不加分支。
- 轻量记录最近 toast：`showToast()` 写入 `lastToastText_ / lastToastTime_`（只读字段，供快照观测；不影响任何逻辑）。

**`main.cpp`**：

- 从现有 game 模式主循环抽出 `auto stepGameFrame = [&](float gameDt, bool advance, const std::string& shotPath) -> bool`：执行 `glfwPollEvents → Framebuffer 检查 → （advance 时）gameSession.update → drawHud → syncCamera → PostFX/FrameState/applyFrameState → drawSceneFrame → ImGui Render → 可选 captureFrame → glfwSwapBuffers`。
- 正常 `--game` 循环改用该 lambda（dt 仍取真实时间）；`--agent` 把该 lambda 传给 `PlaytestAgent`，由命令循环按虚拟 dt 调用。注意截图在 `glfwSwapBuffers` 之前读取后缓冲。
- `--agent` 分支：隐藏窗口；`--selftest` 与查看器模式行为不变；`ensurePostTargets` 等沿用。
- 如果帧缓冲不可用（`fbW/fbH<=0`），返回 false，由 Agent 返回 `INTERNAL`。

**`combat.h`**：

- 仅新增只读访问器 `const std::vector<ReactionTarget>& targets() const { return targets_; }`，供快照读取已解析的目标中心/半尺寸。

**`agent.h/.cpp`（新增，核心）**：

- `class PlaytestAgent`：
  - 构造时持有 `GameSession&`、帧驱动 `std::function<bool(float, bool, const std::string&)>`、端口、日志函数。
  - 实现 Winsock2 TCP 服务（`WSAStartup`、`socket/bind/listen/accept`、按行缓冲收发），析构清理；链接 `ws2_32.lib`。
  - JSON 写入：在 `agent.cpp` 内实现小型 serializer（对象/数组/字符串转义/定点小数；非有限浮点输出 0），UTF-8 直通；路径使用 UTF-8 → `std::filesystem::u8path`，截图传给 `captureFrame` 前转本机窄编码。
  - 动作执行器维护每帧虚拟输入并在调用帧驱动前写入 `GameSession` 私有字段；动作结束清空按键与移动，避免残留输入。
  - 所有动作先检查当前模式（标题/叙事/对话/日记/演出/摘要/死亡/渐黑/暂停/轮盘）；不适用的动作返回 `WRONG_MODE`，脚本负责先 `ui skip_*` 或等待。
  - 超时按**虚拟时间**统计（累加 dt），与真实 CPU 速度无关；内部循环带安全帧上限（如 60*120 帧）。

**瞄准实现要点**：

- 越肩相机的准星射线始终经过 `camTarget_`：求 `dir = normalize(camTarget_ - T)`（相机方向向量），令 `camYaw_ = atan2(dir.y, dir.x)`、`camPitch_ = asin(clamp(dir.z,-1,1))`，则相机位于目标反侧、射线穿过 `camTarget_` 后指向目标；按 `T` 的类别加高度偏移（敌人/Boss 躯干中心约 +1.0m）。
- 每次瞄准后先推进 1 帧让 `updateCamera` 稳定，再开始施法；引导/通道期间每帧更新角度跟踪移动目标，不直接写 `castDir`。
- 若目标被墙体遮挡（`channelEndPoint` 先命中世界），`cast` 不会报错，而由脚本通过快照/结果判断未生效并改用 `move_to` 或 `debug.teleport` 换位。

### 4.3 观察快照 `observe`

返回单对象，字段覆盖 Agent 做决策所需的「玩家可见信息 + 少量测试元数据」：

- **会话/模式**：`frame`、`sim_time`、`play_time`、`mode`（title/story/dialogue/diary/cinematic/ending_summary/playing/paused/fade/death/wheel 等，按优先级计算）、`paused`、`fade_active/alpha`、`death_sequence_active`、`wheel_open`、`last_toast`、`save_notice`。
- **场景**：`scene {id, name, kind, group}`；`anchors`（当前场景组全部 `ANCHOR_*` 名称与世界坐标）；`exit {anchor, pos, radius}`。
- **玩家**：`pos[x,y,z]`、`yaw`、`camera {yaw, pitch, dist}`、`grounded`、`hp_half / max_hp_half`、`dead`、`move_locked`、`element`、`orbs {wind,water,fire}`、`cooldowns {wind,water,fire}`、`cast {phase, charge_time, channel_time}`、`rolling`、`invulnerable`、`death_count`。
- **进度**：`flags[]`、`solved_puzzles[]`、`defeated_captains[]`、`diaries[]`、`tide_level`、`clean[3]`、`seal_broken[3]`、`corrupt[3]`、`checkpoint`。
- **提示**：`objective`、`prompt`、`hint_queue_len`。
- **模态详情**：`story {name, line, line_count, skippable}`、`dialogue {id, reply_option, option_count}`、`diary {key}`、`cinematic {id, active, skippable}`、`ending_summary {active, play_time, death_count, diary_count, diary_total, time}`。
- **交互点**（来自 `sceneInteractions_`，含不可用项）：`id`、`prompt`、`pos`、`radius`、`distance`、`available`、`requires_puzzle`、`requires_flag`、`grant_orb`、`diary_key`、`dialogue_key`、`solve_puzzle`、`teleport_anchor`、`kind`（orb/diary/dialogue/puzzle/teleport/read）。
- **反应目标**（来自 `combat_.targets()` + `reaction` 定义）：`id`、`reaction`、`part`、`center`、`half_extents`、`continuous`、`actions {wind:{basic,charged}, water:{...}, fire:{...}}`、关联谜题 `{puzzle_id, step_action, seq_index, seq_len, progress, counter, solved}`。
- **谜题状态**（当前场景）：`id`、`type`、`step_action`、`solved`、`seq_index/seq_len`、`progress`、`counter/min/max/goal`、`requires[]`、`locked_targets[]`。
- **门**（外景）：`id`、`anchor`、`pos`、`radius`、`to_scene`、`requires_orb`、`gate_open`、`disarmed`；室内场景给 `exit` 与 `disarmed`。
- **敌人**：`index`、`id`、`kind`、`role`、`pos`、`distance`、`alive/dormant`、`is_boss`、`hp/max_hp`（hitsMode 敌人同时给 `hits_taken` 与需求次数）、`staggered/wet/burning`、`ai_state`。
- **Boss**：`configured`、`actor_id`、`kind`、`template`、`phase`、`phase2`、`defeated`、`hp_fraction`、`shield_count`、`next_shield_index`、`shield_exposure`、`exposure_needed`、`shield_washing`、`window_open`、`window_remaining`、`enraged`、`damage_gate_remaining`、`shield_points[] {index, target_id, pos, hidden, action_element, action_tier, action}`（AshGuard 的 `hidden=true` 表示灯座已点亮）。
- **环境可燃点**：`id`、`pos`、`state`(unlit/burning/ember/scorched)、`timer`。

字段来源均为只读访问；数值统一保留 3–4 位小数并避免输出 `NaN/Inf`。

### 4.4 高层动作行为规范

- **`move_to`**：
  - 逐帧计算到当前目标（或路点）的水平方向 → 设相机 yaw 朝向移动方向 → 把世界方向换算成 `InputState` 相机相对轴 → 通过真实输入推进。
  - 每一步检查 `mode == playing`、`fade`、玩家 `dead`、场景是否变化；死亡/切场景/进入模态立即结束并返回对应状态。
  - 到达判定：水平距离 ≤ `tolerance`（动态目标每帧重算）。卡住判定：1.0s 内距离无改善则尝试片刻侧移；仍无改善返回 `STUCK` 与位置。
  - `jump=true` 时在起始与每次判定卡住时注入 Jump 边沿。复杂多房间寻路不在引擎内做，脚本用 `waypoints` / 分段移动 / `debug.teleport`。
- **`cast`**：
  - 校验当前模式与宝珠：`mode=="charged"` 且无对应宝珠 → `ORB_REQUIRED`。
  - 切换到目标元素：在当前 `castPhase==Idle` 时发一次 `WheelSlot1/2/3` 边沿，等 `element` 生效；施法中按下时等待其结束。
  - 等冷却与 `castPhase==Idle`（超时报 `TIMEOUT`）。
  - 每帧瞄准并推进：
    - `basic`：按下 Magic 1 帧 → 松开 → 等待弹体清空或 `wait` 超时；返回快照。
    - `charged`：按下 Magic 并保持；读取 `cast.phase==Charging` 且 `charge_time >= spells[id].charged.chargeTime` 后松开；继续每帧瞄准直到 `castPhase==Idle`（整段通道结束）或超时。注意游戏现有手势：按下瞬间会先发一颗基础弹，这是真实行为，脚本按此计算资源/节奏。
  - 返回结果带 `finished`、实际元素/模式、是否超时，以及完整快照。
- **`interact`**：
  - 解析 `id` 或按快照选择当前可用交互点中最接近者；若 `approach` 且水平距离 > `radius - 0.1`，先内部调用 `move_to` 到交互点；失败则 `OUT_OF_RANGE`。
  - 发 Interact 边沿 1 帧；判定结果（宝珠/日记/对话/谜题/传送/提示）。
  - 若打开日记且 `close_diary`，等 2 帧后再发 Interact 边沿并等日记关闭。若打开对话则保持打开，由脚本 `ui dialogue_choice_*` 与 `ui close_dialogue` 处理。
- **`ui`**：
  - `new_game` / `continue`：仅在标题菜单有效，写 `pendingTitleAction_ = 1/2` 后推进 1 帧走与 HUD 按钮完全相同的回调。
  - `skip_story` / `close_diary` / `close_dialogue` / `ending_return`：在对应模态下注入 Interact 边沿；`skip_cinematic` 在 `cinematic.skippable` 时注入 Interact 边沿，否则推进等待至结束或超时；`dialogue_choice_1/2` 注入 `WheelSlot1/2` 边沿；`pause/resume` 注入 Pause 边沿。
  - 每次操作后推进若干帧让边沿被固定 tick / 模态分支消费，返回快照。
- **`step`**：`actions` 支持小写动作名：`jump, roll, interact, melee, magic, wheel, wheel_slot_1..4, pause, debug_hud, help`（不含 `debug_orbs`，该键归入 debug 命令组）。`look_at` 与 `move` 可同时存在：先按目标更新相机，再换算移动轴。
- **`wait`**：按 `dt=1/60` 循环 `step`，不注入输入；支持可选截图路径。

### 4.5 调试捷径 `debug` 命名空间

仅暴露已有、语义明确的会话钩子，不新增作弊逻辑；每次响应与日志标注 `debug: true` 及参数：

| `op` | 参数 | 调用 | 用途 |
|---|---|---|---|
| `teleport` | `target`、`offset`(可选) | `debugSetPosition` | 长距离赶路/失败后回到锚点附近（先传送到触发圈外 2–3m，再用真实 `move_to` 走进门） |
| `grant_orbs` | `orb`(可选，缺省全部) | `grantOrb` / `debugGrantAllOrbs` | 调试隔离（全流程脚本默认不用） |
| `set_flag` | `flag` | `debugSetFlag` | 调试进度 |
| `solve_puzzle` | `id` | `debugMarkSolved(id)` + `debugRestoreActiveScene()` | 调试分段 |
| `set_hp` | `half` | `debugSetHpHalf` | 恢复/调试 |

`debug` 命令与普通动作在协议层分开；普通动作执行路径中不出现任何 `debug*` 调用（`ui new_game/continue` 例外：复用菜单按钮回调字段，与鼠标点击一致）。

### 4.6 Python 客户端与全流程脚本

新增 `代码/ThreeTower/tools/`（仅标准库，无 pip 依赖；Python 3.11+）：

**`agent_client.py`**：

- `class AgentClient`：
  - `launch(exe=None, save_path=None, extra_args=[], log_dir=...)`：默认 exe 为 `代码/ThreeTower/x64/Release/ThreeTower.exe`（可用参数覆盖）；自动选空闲端口、创建临时存档与日志目录、以仓库根为 cwd 启动 `ThreeTower.exe --agent --port <p> --save <tmp>/save.json`；轮询 TCP 连接（超时终止进程并附日志尾部）。
  - 命令封装：`hello() / observe() / step(...) / move_to(...) / look_at(...) / cast(...) / interact(...) / ui(...) / wait(...) / screenshot(...) / debug(...) / quit()`；按 `id` 校验响应，错误抛出带 code/message/快照摘要的异常。
  - 辅助：`wait_for(predicate, timeout, poll=0.05, on_poll=...)` 反复 `step` 少量帧 + `observe`；`set_verbose`/日志记录每个命令（时间、参数摘要、结果、debug 标记）；上下文管理器确保退出时发送 `quit` 并回收进程。
- 产物目录：`--out <dir>`（默认系统临时目录，避免污染仓库）；保存 `game_stdout.log`、`game_stderr.log`、`commands.jsonl`、截图、`summary.txt`。

**`full_clear.py`**（全流程通关脚本）：

- CLI：`python 代码/ThreeTower/tools/full_clear.py [--exe <path>] [--out <dir>] [--keep-open] [--verbose]`。
- 流程总表（按 `资源/玩法数据` 数据执行，所有进度断言通过快照验证）：

| 阶段 | 场景 | 关键步骤 | 验收断言 |
|---|---|---|---|
| 0 启动 | 标题 | `ui observe → ui new_game → step`；`ui skip_story`（或等叙事结束） | `mode=playing`，`scene=outdoor`，玩家在村庄，`play_time` 从 0 开始 |
| 1 风线堡垒 | `gate_windwatch` → S4 | 走到门进入；击杀 4 杂兵（Shade/Knight）；按顺序用风击中 `S4_bell_01/02/03`；进入队长区，击杀 `CaptainMessenger`；`interact S4_orb_wind` | `S4_bell_gate` 已解、`boss:S4_captain`、`orbs.wind`、`diary.WindOutpost_02` |
| 2 风车磨坊 | `door_windmill` → S1 | `S1_vane`(风) → `S1_lift_interact` → `S1_crate`(风) → `S1_door_interact`；Boss `S1_millstone`：强化风破 `S1_root_01..03` → 窗口输出 → 二轮 → Liberate | `S1_vane/lift/crate/door`、`S1:core_open`、`boss:S1_millstone`、`clean[0]`、`seal_broken[0]` |
| 3 水线堡垒 | `gate_tidegate` → S5 | 击杀 4 杂兵；`S5_valve_fill` 水命中 2 次（水位=2，浮桥/内门开）；击杀 `CaptainWarden`；`interact S5_orb_water` | `S5_tide_valve` 解、`boss:S5_captain`、`orbs.water`、`tide_level=2` |
| 4 水车磨坊 | `door_watermill` → S2 | `S2_trough`(水强化) → `S2_well_interact` → `S2_lift_up` → `S2_tank_l`(水强化) → `S2_climb_up`/`S2_switch_interact`；Boss `S2_sludge`：强化水冲 `S2_glow_01..03` → 窗口 → 二轮 → Liberate | `S2_trough/well/tank/switch`、`S2:core_open`、`boss:S2_sludge`、`clean[1]` |
| 5 火线堡垒 | `gate_emberhold` → S6 | 击杀 4 杂兵；按顺序用火点亮 `S6_brazier_01..04`；击杀 `CaptainNightwatch`；`interact S6_orb_fire` | `S6_brazier_gate` 解、`boss:S6_captain`、`orbs.fire` |
| 6 烽火塔 | `door_beacon` → S3 | `S3_brazier_01..03` 依次火；`S3_hay` 火 → 风（两段 progressed）；`S3_ash_guard`：强化火点灯座 `S3_lamp_01..04`（二阶段被吹灭后补点）→ 窗口 → 二轮 → Liberate | `S3_*` 全解、`S3:bridge_open`、`boss:S3_ashguard`、`clean[2]`、`m6:finale` |
| 7 终章 | 自动触发 | 等终章叙事，`ui skip_story` 或走完；等 `ending_summary`；`ui ending_return` | 曾进入 `ending_summary`；`ui ending_return` 后 `mode=title`，标题菜单可继续 |
| 8 收尾 | — | 断言全部里程碑、输出耗时/死亡次数/debug 使用次数/截图列表；`quit` | 进程退出码 0，`summary.txt` 全 PASS |

- 场景移动策略：长距离外景/回程用**显式记录的 `debug.teleport` 到门/锚点外 2–3m**，再真实 `move_to` 走进触发圈与渐黑；室内使用 `move_to` 靠近交互点/目标/战斗站位；若卡住或死亡，回到最近安全点重试（记录重试次数），不通过 `debug.solve_puzzle/set_flag/grant_orbs` 跳过玩法验收。
- 战斗策略（Python 脚本内，非引擎内置）：
  - 通用循环：`observe` → 处理过场/死亡/渐黑 → 选择目标 → 保持中距离（约 7–9m）绕行/后撤 → `cast` → 根据 HP/位置/预警调整。
  - 杂兵：优先击杀近身目标；Knight 正面挡水/火时改用风或绕到侧背；目标死亡或 `alive=false` 后切换。
  - 队长：保持约 8–9m 风筝；Boss 冲刺/环爆前摇时侧移或 `roll`；死亡后等待重生并继续；超时判失败。
  - 守护者：根据 `boss` 快照状态机分支——`shield_washing` 时用对应强化元素打当前 `shield_points`（AshGuard 二阶段若灯被吹灭则补点）；`window_open` 时集火 Boss（Sludge/Millstone 注意躲避 slam）；`enraged/phase2` 重复；`Outro/Defeated` 时跳过演出并等 `Done`。
  - 每次重试/切换阶段都抓取截图便于失败定位；连续失败超过阈值输出当前快照摘要与最后截图路径后以非 0 退出。
- 覆盖增强：可在全流程开始时与村长做一次对话（`interact M6_npc_chief` → `dialogue_choice_1` → `close_dialogue`），顺带覆盖对话模态；日记交互按需顺带读取。
- 输出：控制台简洁进度 + `--out` 下 `report.json`（阶段结果、耗时、死亡数、debug 调用列表、截图清单）与 `summary.txt`。

### 4.7 构建工程改动

- `代码/ThreeTower/ThreeTower.vcxproj`：`ClCompile` 加 `src\game\agent.cpp`，`ClInclude` 加 `src\game\agent.h`；`AdditionalDependencies`（Win32 与 x64）追加 `ws2_32.lib`。
- `代码/ThreeTower/ThreeTower.vcxproj.filters`：登记 `agent.h/.cpp` 到 game 过滤器。
- MinGW：`代码/ThreeTower/x64/build_gcc.ps1` 已被 `.gitignore` 忽略；本地验证时手动给 `$linkArgs` 加 `-lws2_32`（不入库）。`src/game/*.cpp` 会自动被脚本收集。
- 确认 `agent.cpp` 在 `#include <winsock2.h>` 前定义 `WIN32_LEAN_AND_MEAN`/避免 `windows.h` 冲突；不引入第三方库。

### 4.8 文档更新

- 新增 `docs/Agent自动化测试说明.md`：运行方式、协议命令表、快照字段说明、目标引用语法、debug 命令边界、`full_clear.py` 用法、失败排查、已知限制（移动为直接转向+路点，不含全局寻路；GDI/音频不验证听感等）；在 `docs/README.md` 登记。
- 更新 `代码/ThreeTower/README.md` 的「快速开始/自检」与目录结构，补充 `--agent`、工具脚本。
- 更新 `docs/项目现状.md`（测试能力/已知缺口/命令入口）与 `docs/CHANGELOG.md`（置顶条目），如状态计数变化同步校准。
- 根 `README.md` 当前状态行补充「Agent 全流程测试脚本」入口（简短）。

## 5. 文件改动清单

| 文件 | 类型 | 内容 |
|---|---|---|
| `代码/ThreeTower/src/game/agent.h` | 新增 | `PlaytestAgent` 类声明、命令/快照接口 |
| `代码/ThreeTower/src/game/agent.cpp` | 新增 | Winsock JSONL 服务、快照序列化、目标解析、动作执行器、debug 命令 |
| `代码/ThreeTower/src/game/input.h/.cpp` | 修改 | `InputState::update(raw, moveAxis)` 重载；`poll` 复用 |
| `代码/ThreeTower/src/game/session.h/.cpp` | 修改 | `friend class PlaytestAgent`、虚拟输入/相机字段、update 分支、光标函数守卫、`lastToast` 记录 |
| `代码/ThreeTower/src/game/combat.h` | 修改 | 只读 `targets()` 访问器 |
| `代码/ThreeTower/src/main.cpp` | 修改 | `--agent/--port` 参数、隐藏窗口、game 帧 lambda 抽取、Agent 循环入口 |
| `代码/ThreeTower/ThreeTower.vcxproj` | 修改 | 加入 `agent.cpp/.h`、`ws2_32.lib` |
| `代码/ThreeTower/ThreeTower.vcxproj.filters` | 修改 | 登记新文件 |
| `代码/ThreeTower/tools/agent_client.py` | 新增 | 启动/连接/命令封装/等待/日志与报告 |
| `代码/ThreeTower/tools/full_clear.py` | 新增 | 三线完整通关脚本、战斗策略、断言、截图 |
| `docs/Agent自动化测试说明.md` | 新增 | 协议与脚本使用说明 |
| `docs/README.md` | 修改 | 登记新文档 |
| `代码/ThreeTower/README.md`、`docs/项目现状.md`、`docs/CHANGELOG.md`、`README.md` | 修改 | 入口、状态与变更记录 |

不修改：`资源/模型/ThreeTowers/export/*.glb`、`ThreeTowers.blend`、`scripts/*.py`、`OPENGL_AI接入规范.md` §编号、现有 `--selftest` 断言与玩法数据文件。

## 6. 假设与决策

1. **虚拟输入只替换输入源**：`Action` 边沿语义、相机相对移动换算、固定 60Hz tick、所有玩法/UI/存档逻辑保持原样，避免测试代偿真实缺陷。
2. **单客户端同步协议**：不考虑并发连接/远程主机；不引入认证。Agent 并发场景用多个进程端口。
3. **确定性边界**：玩法逻辑按固定 dt 推进；渲染、音频、ImGui 动画非逐位确定，不纳入断言；截图用于人工/视觉排查。
4. **调试捷径可用但显式化**：按用户确认保留 `debug` 命令组；全流程脚本不借 `grant_orbs / solve_puzzle / set_flag` 跳过核心玩法，只把 `teleport` 用于长距离赶路与恢复，且所有调用可统计、可审计。
5. **不做内置战斗/解谜策略**：`fight/guardian` 策略留在 Python 脚本，便于 Agent 修改策略、扩大测试覆盖面；引擎只提供稳定、可组合的语义动作。
6. **场景寻路范围**：`move_to` 为直接转向 + 路点 + 卡住检测，不实现完整室内 navmesh；多房间/平台路径由脚本结合快照锚点、路点或 `debug.teleport` 处理。后续如需可再扩展网格寻路。
7. **默认存档隔离**：`--agent` 默认写 `saves/agent_save.json`，Python 脚本总是显式传临时路径，绝不碰 `saves/save.json`。
8. **`ui new_game/continue` 的例外**：标题菜单按钮当前只支持鼠标且依赖 ImGui 后置绘制；采用与按钮回调相同的 `pendingTitleAction_` 入口，其余菜单动作尽量用真实按键边沿。
9. **首期不实现**：MCP 包装层、HTTP 服务、完整 navmesh、听感/手柄/全屏/IME 系统级验证、跨进程录像；这些留作后续。

## 7. 验证步骤

1. **构建**
   - MSVC：`MSBuild 代码\ThreeTower\ThreeTower.vcxproj /p:Configuration=Release /p:Platform=x64` 0 error。
   - MinGW：本地给 `代码\ThreeTower\x64\build_gcc.ps1` 临时补 `-lws2_32` 后 `powershell -ExecutionPolicy Bypass -File 代码\ThreeTower\x64\build_gcc.ps1` 通过。
2. **既有测试回归**（必须全部通过且数字不变）
   - `cd 代码\ThreeTower\x64\Release` → `ThreeTower.exe --selftest selftest_shots`：23 张截图 / 109 项 PASS / `0 failure(s)`。
   - `ThreeTower.exe --game-selftest`：271 项 PASS / `0 failure(s)`。
3. **协议冒烟**
   - 启动 `ThreeTower.exe --agent --port 8765 --save <temp>/save.json`，用 `agent_client.py` 执行 `hello → observe → ui new_game → step → observe → screenshot → quit`；验证标题态/开局叙事/进入户外、UTF-8 中文与截图正常。
4. **全流程通关**
   - `python 代码\ThreeTower\tools\full_clear.py --out <temp_dir>`：退出码 0；`report.json` 全阶段 PASS；日志中所有 debug 调用仅 `teleport` 且次数在报告中列出；输出关键截图（标题/风线/水线/火线/终章摘要），人工抽检截图无黑屏。
   - 连续运行 2 次结果一致（同一路线断言一致，无残留存档/场景状态影响）。
5. **正常模式不受影响**
   - `ThreeTower.exe --game --save <temp2>/save.json --new` 可正常进入游戏；确认未改变正常键鼠行为与存档路径；`--selftest` 截图与基线一致。
6. **Git 检查与提交**
   - `git status` 仅包含本任务文件；无 `x64/`、`selftest_shots/`、临时截图/日志/存档；按步骤拆 commit（实现协议 / 全流程脚本 / 文档与状态），提交信息符合 `AGENTS.md`；不执行 `git push`。

## 8. 风险与应对

| 风险 | 影响 | 应对 |
|---|---|---|
| 瞄准与真实越肩相机耦合导致命中偏差 | `cast` 打不中目标/被墙挡 | 用相机轨道几何 `dir = normalize(camTarget - T)`，推进 1–2 帧稳定；引导期间逐帧跟踪；脚本通过快照/结果判断命中，必要时调整站位或路点 |
| 隐藏窗口下 GL/截图/ImGui 行为差异 | 截图黑屏、菜单/渐黑异常 | 沿用 `--selftest` 隐藏窗口经验；`stepGameFrame` 与正常模式共用；截图在 swap 前读取；先做协议冒烟再跑全流程 |
| 帧内按键边沿时序 | 单帧按键未被固定 tick 消费 | 统一默认 `dt=1/60` 且每帧至少一个固定 tick；`ui` / `interact` 发边沿后多推进 1–2 帧；固定 dt 单帧验证 |
| 战斗脚本稳定性（AI、Boss 动作时机） | 全流程偶发失败 | 战术保留安全距离与绕行、允许死亡后从检查点重试并截图；单阶段超时/重试上限；必要时用 `debug.teleport` 回到安全站位，但不跳过 Boss 击败 |
| 长距离/多层场景移动卡住 | 脚本耗时或失败 | 协议暴露锚点/门/交互点；`move_to` 带路点与卡住检测；允许 `debug.teleport` 到触发圈外再真实走入；记录卡住位置 |
| 协议行过长/中文/路径编码 | JSON 解析失败或截图失败 | 单行上限 256KiB；UTF-8 序列化与转义；路径经 `u8path` 转本机编码；脚本产物目录使用 ASCII 临时路径；错误带 code |
| 修改 `GameSession::update` 影响正常游戏 | 现有操作/自检回归 | 虚拟分支只在 `agentInputActive_` 时启用；正常模式走原 `poll` 路径；必须通过两套现有自检与一次手动/自动 `--game` 冒烟 |
| 调试捷径掩盖真实问题 | 全流程“假通过” | debug 命令命名空间隔离并在响应/报告计数；核心玩法（解谜/战斗/交互/宝珠/终章）不用捷径；文档明确测试边界 |

## 9. 实施顺序与提交建议

1. **协议与虚拟输入核心**：`input` 重载、`session` 虚拟输入分支、`combat` 只读访问器、`agent.h/.cpp`、`main.cpp` 帧 lambda 与 `--agent` 入口、工程文件 → 构建 + 握手冒烟 + 既有自检回归 → 提交 `feat: 增加 Agent 测试模式与虚拟输入协议`。
2. **Python 客户端与全流程脚本**：`agent_client.py`、`full_clear.py`，逐步跑通风线 → 水线 → 火线 → 终章；修复真实流程问题或脚本策略 → 构建 + 两套自检 + 全流程通过 → 提交 `test: 增加三线全流程自动通关脚本`。
3. **文档与状态**：新文档、README/现状/CHANGELOG 校准 → 提交 `docs: 补充 Agent 自动化测试说明与状态`。
