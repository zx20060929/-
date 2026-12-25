# Agent 自动化测试说明（PlaytestAgent 协议 + 全流程脚本）

> 更新：2026-12-24 · 适用：Windows / C++20 / OpenGL 4.5 构建后的 `ThreeTower.exe`
>
> 本文说明游戏内置的 Agent 测试协议、高层动作语义与 `full_clear.py` 全流程脚本。实现与验证记录见 `docs/CHANGELOG.md`。

## 1. 快速开始

前提：已构建 `代码/ThreeTower/x64/Release/ThreeTower.exe`（MSVC 或 MinGW 均可；脚本按仓库根为 cwd 启动，`x64/` 不入库，clone 后需先构建）。

```powershell
# 全流程自动通关（标题 → 新游戏 → 风/水/火三线 → 终章 → 摘要 → 返回标题）
python 代码\ThreeTower\tools\full_clear.py --out C:\temp\threetower_agent_run

# 保留输出目录并输出详细过程
python 代码\ThreeTower\tools\full_clear.py --out C:\temp\tt_run --verbose
```

- 默认输出目录为系统临时目录下的 `threetower_agent_*`，不污染仓库。
- `--exe <path>` 可指定其他构建产物；`--keep-open` 调试用（退出时不发送 `quit`）。
- 脚本退出码 0 表示全部阶段 PASS；失败时保存 `shots/failure.png`、最后快照摘要与完整日志，退出码 1。
- 产物：`report.json`（阶段耗时、debug 调用、截图列表）、`summary.txt`、`commands.jsonl`（逐命令 wall time / 成功）、`game_stdout.log`、`game_stderr.log`、`shots/*.png`。
- 每次运行使用独立临时存档（`<out>/save.json`），不会读写玩家存档 `saves/save.json`。

直接启动协议模式（自行用 TCP 客户端调试）：

```powershell
ThreeTower.exe --agent --port 8765 --save C:\temp\agent_save.json
# stdout 出现 [agent] listening on 127.0.0.1:8765 后连接；一次只接受一个客户端
```

`--agent` 会以隐藏 GLFW 窗口启动完整游戏会话（等价 `--game`），关闭垂直同步，不按真实时钟运行：**只有收到 `step` / 动作命令时才推进虚拟时间**。未指定 `--save` 时使用 `saves/agent_save.json`。

## 2. 协议

- 传输：TCP `127.0.0.1:<port>`，UTF-8 JSON Lines（一行一个 JSON，`\n` 分隔，兼容 `\r\n`，单行上限 256 KiB）。
- 请求：`{"id": 1, "cmd": "step", "params": {...}}`
- 响应：成功 `{"id": 1, "ok": true, "data": {...}}`；失败 `{"id": 1, "ok": false, "error": {"code": "...", "message": "..."}, "data": <当前快照>}`。
- 命令同步执行；游戏日志走 stdout/stderr，不混入协议。
- 所有时间均为虚拟时间（默认 `dt = 1/60`）；`step` 单次 `frames ∈ [1, 600]`、`dt ∈ [1/240, 0.1]`。

### 2.1 命令总表

| 命令 | 参数 | 说明 |
|---|---|---|
| `hello` | 无 | 协议版本、动作名表、命令表、当前 mode/scene |
| `observe` | 无 | 只读：返回完整状态快照（见 §3） |
| `step` | `frames`、`dt`、`actions[]`、`move:[x,y]`、`look_at` 或 `look:{yaw,pitch}`、`screenshot` | 逐帧推进；`actions` 每帧按住（首帧产生按下边沿）；`move` 为世界 XY 方向，自动换算成相机相对轴；`look_at` 每帧重新瞄准；`screenshot` 在最后一帧 swap 前保存 PNG |
| `move_to` | `target`、`tolerance`(默认 0.35)、`timeout`(15)、`waypoints[]`、`jump`(false)、`screenshot` | 闭环移动：每帧朝当前路点/目标注入真实移动输入并转动越肩相机；到达/超时/卡住返回 `result` |
| `look_at` | `target` | 旋转越肩相机使准星对准目标（2 帧），返回快照 |
| `cast` | `target`、`element`(wind/water/fire)、`mode`("basic"/"charged")、`hold_s`(1.2，强化持续喷射秒数)、`wait`(4)、`screenshot` | 真实切元素（数字键边沿）→ 等冷却/Idle → 每帧瞄准 → basic 左键发射并等弹体消散；charged 按住右键满蓄后持续喷射 `hold_s` 秒再松开并进入冷却 |
| `interact` | `id`(可选)、`approach`(true)、`close_diary`(true) | 选可用交互点（或指定 id）；距离不足先 `move_to` 接近；发 E 边沿；日记可自动关闭；对话保持打开 |
| `ui` | `action` | `new_game / continue / skip_story / skip_cinematic / close_diary / close_dialogue / dialogue_choice_1 / dialogue_choice_2 / ending_return / pause / resume` |
| `wait` | `seconds`、`screenshot` | 无输入推进到指定虚拟秒数（≤60s） |
| `screenshot` | `path` | 不推进模拟，额外渲染一帧并截图 |
| `debug` | `op` 与参数 | 显式调试捷径（§4），响应 `result` 带 `debug: true` |
| `quit` | 无 | 返回 `{"bye":true}` 后进程以 0 退出 |

`step.actions` 可用动作名（小写）：`jump, sprint, interact, basic_magic, charged_magic, magic`（`magic` 为 `charged_magic` 别名）、`wheel, wheel_slot_1..4, pause, debug_hud, help, lock_on`。冲刺 `sprint` 为按住语义（配合 `move` 轴加速奔跑，无无敌帧）；玩家近战已按玩法设计移除，`melee` 不再是合法动作；原 `roll` 已随翻滚移除。`debug_orbs` 不开放给普通 `step`，仅通过 `debug` 命令组使用。

### 2.2 目标引用（`target` / `waypoints`）

- 字符串：`anchor:ANCHOR_xxx`、`interact:<交互id>`、`target:<反应目标id>`、`actor:<敌人id>`（`actor:boss` 指当前 Boss）、`ignitable:<可燃点id>`、`player`、`point:x,y,z`。
- 对象：
  - `{"kind":"point","pos":[x,y,z]}`
  - `{"anchor":"ANCHOR_xxx","offset":[dx,dy,dz]}`（解析为锚点世界坐标加偏移）
  - `{"kind":"anchor|interactable|target|actor|ignitable","id":"..."}`（可带 `offset`）

解析范围默认限当前场景；找不到返回 `NOT_FOUND`。瞄准时 `actor` 加 1.0m 躯干高度、`ignitable` 加 0.4m、`interactable` 加 0.8m；`target` 直接使用数据解析的中心。

### 2.3 错误码

`BAD_REQUEST`、`NOT_FOUND`、`WRONG_MODE`（模态/死亡/渐黑等）、`NOT_AVAILABLE`（交互未满足前置）、`OUT_OF_RANGE`（接近交互失败）、`ORB_REQUIRED`（无宝珠强化施法）、`TIMEOUT`、`STUCK`、`DEAD`、`INTERNAL`、`DISCONNECTED`。失败响应附带当前快照，便于定位。

## 3. 观察快照 `observe`

顶层字段（数值保留 3–4 位小数，不输出 NaN/Inf）：

| 字段 | 内容 |
|---|---|
| 会话 | `frame`、`sim_time`、`play_time`、`mode`、`paused`、`fade_active/alpha`、`death_sequence_active`、`wheel_open`、`world_frozen`、`last_toast`、`toast_remaining`、`save_notice` |
| `scene` | `id / name / kind / group` |
| `player` | `pos / yaw / speed / grounded / hp_half / max_hp_half / dead / move_locked / element / cooldown / cooldown_total / sprinting / invulnerable / death_count`；`cast {phase, charge_time, channel_time}`、`orbs {wind,water,fire}`、`camera {yaw,pitch,dist,effective_dist}` |
| `progress` | `flags[] / solved_puzzles[] / orbs[] / defeated_captains[] / diaries[] / tide_level / checkpoint / clean[3] / seal_broken[3] / corrupt[3]` |
| 提示 | `objective`、`prompt`、`hint_queue_len` |
| 模态 | `story {active,name,line,line_count,skippable}`、`dialogue {open,id,reply_option,option_count}`、`diary {open,key}`、`cinematic {active,id,skippable}`、`ending_summary {active,time,play_time,death_count,diary_count,diary_total}` |
| `anchors[]` | 当前场景组所有 `ANCHOR_*`：`name / pos` |
| `exit` | `found / anchor / pos / radius / disarmed` |
| `doors[]`（外景） | `id / anchor / found / pos / to_scene / requires_orb / gate_open / disarmed / radius` |
| `interactables[]` | `id / kind(orb/diary/dialogue/puzzle/teleport/read) / prompt / pos / radius / distance / available / requires_puzzle / requires_flag / solve_puzzle / grant_orb / diary_key / dialogue_key / teleport_anchor / return_to_entry` |
| `puzzles[]`（当前场景） | `id / scene / type / step_action / solved / seq_index / seq_len / progress / counter / counter_min / counter_max / counter_goal / drives_tide / steps[] / requires[] / locked_targets[]` |
| `targets[]` | `id / reaction / part / center / half_extents / continuous`、`actions {wind/water/fire → {basic,charged}}`、`puzzle {id,step_action,solved,seq_index,seq_len,progress,counter}` |
| `enemies[]` | `index / id / kind / element / pos / distance / alive / dormant / dead / is_boss / invulnerable / hp / max_hp / hits_mode / same_hits_taken / other_hits_taken / same_element_hits / other_element_hits / staggered / wet / burning / ai_state` |
| `boss` | `configured / actor_id / kind / template / phase / phase2 / defeated / hp_fraction / shield_count / next_shield_index / shield_exposure / exposure_needed / shield_washing / window_open / window_remaining / enraged / damage_gate_remaining / shield_points[]`；每个护盾点为 `{index,target_id,pos,hidden,exposure,action,action_element,action_tier}`（AshGuard 中 `hidden=true` 表示灯座已点亮） |
| `ignitables[]` | `id / pos / state(unlit/burning/ember/scorched) / timer` |

`mode` 取值：`title / story / dialogue / diary / cinematic / ending_summary / paused / death / fade / wheel / playing`（按游戏真实优先级判定）。

## 4. 调试捷径 `debug`

按约定，普通动作只产生玩家可产生的输入；以下捷径单独走 `debug` 命令，响应与报告都会记录（`full_clear.py` 仅使用 `teleport`）：

| `op` | 参数 | 行为 |
|---|---|---|
| `teleport` | `target`、`offset`(可选 `[x,y,z]`) | 调用 `debugSetPosition`：外景贴地形、室内按 `groundAt` 吸附当前楼层；随后推进 1 帧（可能触发门/检查点/战斗） |
| `grant_orbs` | `orb`(可选，缺省全部) | `grantOrb` / `debugGrantAllOrbs` |
| `set_flag` | `flag` | `debugSetFlag` |
| `solve_puzzle` | `id` | `debugMarkSolved(id)` + `debugRestoreActiveScene()` |
| `set_hp` | `half` | `debugSetHpHalf` |

`debug` 命令仅在 `mode == playing` 时可执行；不能与 `--selftest` / `--game-selftest` / `--bgm-export` 组合。

## 5. 高层动作细节与边界

- **瞄准**：不直接写施法方向，而是把越肩相机转到「相机方向向量 = normalize(camTarget - aimPoint)」；相机位于目标反侧，准星射线穿过 `camTarget_` 后指向目标，与真实鼠标瞄准路径一致。引导/通道期间每帧更新瞄准。
- **`cast` 时序**：遵循玩法设计文档的真实操作——`basic` 按左键当帧发射基础弹；`charged` 按住右键蓄力满（各系 1.2s，需对应宝珠）后保持按住持续喷射强化元素流，持续 `hold_s`（默认 1.2s）后松开右键结束并进入 3s 冷却。提前松开（<1.2s）不会发射；无宝珠返回 `ORB_REQUIRED`。
- **`move_to`**：直接转向 + 可选路点 + 卡住检测（约 0.8s 无进展开始侧移/可选跳跃，2.6s 仍无进展返回 `STUCK`）；不包含完整室内 navmesh，复杂跨房间/平台路径由脚本使用锚点、路点或 `debug.teleport`。进入门触发渐黑且已到终点范围时视为到达。
- **`interact`**：指定/最近可用交互点；`approach=true` 时会真实走向交互点；不满足 `requiresPuzzle/requiresFlag` 返回 `NOT_AVAILABLE`；日记自动再按 E 关闭，NPC 对话保持打开由脚本选择/关闭。
- **`ui new_game/continue`**：标题菜单按钮只支持鼠标，这里使用与 HUD 按钮回调相同的 `pendingTitleAction_` 入口；其余 `ui` 动作尽量注入真实按键边沿（E / 1 / 2 / Pause 等）。
- **截图**：`step.screenshot` 在最后一帧 `glfwSwapBuffers` 前读取后缓冲；独立 `screenshot` 命令额外渲染一帧（不推进模拟）。

## 6. 全流程脚本 `full_clear.py`

阶段与断言：

| 阶段 | 内容 | 关键断言 |
|---|---|---|
| S0 | 标题 → 新游戏 → 跳过开场字幕 → 村庄 NPC 对话（1/2 选择 + E 关闭） | 初始标题、无宝珠、开场叙事存在、回到 `playing/outdoor` |
| S1 | `gate_windwatch` → S4：4 杂兵 → 风铃 01/02/03 → 队长信使长 → 取风之宝珠 | 风铃门解、`boss:S4_captain`、`orbs.wind`、`diary.WindOutpost_02` |
| S2 | `door_windmill` → S1：风轮 → 升降台 → 木箱 → 核心门 → 老磨盘 | `S1_*`/`S1:core_open`、`boss:S1_millstone`、`clean[0]`、`seal_broken[0]` |
| S3 | `gate_tidegate` → S5：4 杂兵 → 注水阀×2（水位 2）→ 治水官 → 取水之宝珠 | `S5_tide_valve`、`tide_level=2`、`boss:S5_captain`、`orbs.water` |
| S4 | `door_watermill` → S2：水槽 → 水井/升降 → 联动水槽 → 攀台/石盘 → 泥沼怪 | `S2_*`/`S2:core_open`、`boss:S2_sludge`、`clean[1]`、`seal_broken[1]` |
| S5 | `gate_emberhold` → S6：4 杂兵 → 传信火盆 01..04 → 守夜长 → 取火之宝珠 | `S6_brazier_gate`、`boss:S6_captain`、`orbs.fire`、`diary.CinderRidge_02` |
| S6 | `door_beacon` → S3：三层火盆 → 干草带（火→风）→ 灰烬守卫四灯/二阶段熄灯重燃 → 终章 | `S3_*`/`S3:bridge_open`、`boss:S3_ashguard`、`clean[2]`、`m6:finale`、终章叙事 → 摘要 → 返回标题 |

- **真实操作**：解谜/战斗/交互/取宝珠/门触发/渐黑/过场/终章/摘要全部通过真实输入、真实 `GameSession::update` 与真实渲染完成；没有使用 `debug.grant_orbs / solve_puzzle / set_flag / set_hp`。
- **仅传送**：`debug.teleport` 用于长距离赶路、进入触发圈、战斗站位/回检查点治疗；报告 `debug_count` 与列表可审计。
- **战斗策略**（脚本内实现，非引擎内置）：
  - 杂兵：Shade 用堡垒对应元素（1 击），Knight 统一用风（绕过正面水火盾）；自动尝试目标周围 8 方向/3 半径的传送位并验证不落入无地面/水域。
  - 队长：传送触发后保持约 8m 南侧，基础魔法连续命中，阶段自动衔接；死亡后自动等重生并重新触发。
  - 守护者：每次施法前传送到最高层检查点触发**真实检查点回血**；破盾阶段对 `shield_points[next_shield_index]` 施放对应强化元素（磨盘风/泥沼怪水/灰烬守卫火），窗口阶段集火 Boss；AshGuard 二阶段按当前 `next_shield_index` 反复补灯直至窗口 2。
- **确定性**：同一构建、同一脚本下虚拟时间与结果一致（实测 MinGW 与 MSVC 两次运行 `ending_summary.play_time=270.9113s`、`deaths=2` 完全一致；仅渲染/音频非逐位确定）。

## 7. 已知限制 / 未覆盖

- 仅支持 Windows（Winsock2）与单客户端；未提供 MCP/HTTP 包装层。
- `move_to` 不含全局寻路；不模拟跳跃平台的长距离连续操作（`jump` 仅辅助卡住时起跳）。
- 不验证音频听感、手柄/全屏/分辨率/按键重绑定、IME 与系统级窗口行为；截图可用于人工视觉抽检但不做像素断言。
- 渲染、ImGui 动画与真实帧率不参与确定性断言；全部玩法断言基于虚拟时间快照。
- `full_clear.py` 的站位/战斗策略针对当前版本数据与地图；若关卡/数值大改，应更新脚本策略而非修改测试协议。

## 8. 排查

- 启动失败：`report.json` 同目录 `game_stdout.log` / `game_stderr.log`；确认 exe 已构建且从仓库目录树运行能向上找到 `资源/模型/ThreeTowers/export`。
- 某个动作失败：`commands.jsonl` 最后一条的 `error` 与 wall time；失败快照打印在控制台 `[failure snapshot]`，`shots/failure.png` 为画面证据。
- 协议调参：可直接用 `AgentClient` 的 `observe/step/cast/...` 方法在 Python 中编写新场景，所有方法返回最新快照（含 `result`）。

## 9. G1–G10 增量（2026-12-24）

> 本节只追加说明；前 8 节的协议结构不变。

- **动作名**：`step.actions` 现支持 `jump / sprint / interact / basic_magic / charged_magic / wheel / wheel_slot_1..4 / pause / debug_hud / help / lock_on`（`magic` 作为 `charged_magic` 别名保留；`roll` 已随翻滚移除，`melee` 不再存在）。`basic_magic`＝左键基础魔法，`charged_magic`＝右键按住满 1.2s 后持续喷射（松手结束进 3s 冷却）；`sprint`＝按住 Shift 冲刺（9.0 m/s，无无敌帧，观测字段 `player.sprinting`）。
- **`observe` 新增字段**：
  - `player.lock_active / lock_target / lock_distance / gamepad`（Q 锁定状态、锁定目标 id 与距离、手柄是否连接）。
  - `progress.chests / heart_shards`（已开宝箱集合与心之碎片累计）、`progress.causal_links`（当前因果光线：`{puzzle, from[3], to[3]}` 世界坐标）。
  - `progress.hours / weather / night / pollution / heat_points`（G9：时刻 0..24、天气「晴/雨/雾」、夜晚系数 0..1、污染色阶 0..1、本帧热扭曲热源数）。
- **`debug` 新增 op**：`set_hours {hours}`（立即设定时刻并刷新调色板）、`set_weather {weather: clear|rain|fog, lock}`（手动锁定/解除天气）。原有 `teleport / grant_orbs / set_flag / solve_puzzle / set_hp` 不变。
- **`interact`（无 id）**：玩家贴近宝箱时优先走宝箱路径（靠近 + 真实按 E），回报 `kind:"chest"` 与 `opened / shard_gained / max_hp_up`。
- **非 Agent 入口**：
  - `--shot <out.png> [--scene <id>] [--pos x,y,z] [--cam x,y,z --cam-target x,y,z] [--frames N]`：渲染完整游戏帧后存图退出（独立 `saves/shot_save.json`、跳过开场叙事；非法参数非 0 退出）。
  - `--puzzle-check <id|all>`：无窗口用真实反应事件序列检查 `S4_bell_gate / S1_vane / S2_trough / S5_tide_valve / S6_brazier_gate`，逐条 PASS/FAIL，未知 id 退出码 1。
- **调试热键（`--game`，物理键盘）**：F1 无敌、F2 全宝珠、F3 传送菜单（ImGui，32 条场景入口/保存点，点击或数字 1–9，Esc 关闭）、F4 碰撞/触发/感知可视化、F5 事务式重载数据与着色器、F6 截图到 `screenshots/`、F12 ImGui 调试面板（状态摘要 + 时刻/天气/无敌/移速/生命实时调整）。
- **`full_clear.py` 现状**：仍使用 `debug.teleport` 赶路/站位（真实施法/战斗/交互/门触发/终章），报告 `debug_count` 可审计。**尚未提供**完全禁用 `debug.teleport / grant_orbs / solve_puzzle / set_flag` 的严格通关脚本；如需严格模式，应基于 `full_clear.py` 的站位表改写为 `move_to` 航点路线，并在新增地图元素后同步维护航点。
- **场景数据**：`scenes.json` 外景补 6 个保存点（三堡垒门口 + 三建筑门）；`puzzles.json` 新增 `G7_npc_shepherd / G7_npc_merchant1` 等；`texts.json` 新增 `puzzleHint.*` / `hint.npc.*` / `toast.chest` 等提示文本。
