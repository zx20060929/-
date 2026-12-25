# 室内相机防穿墙 + Shift 冲刺替换翻滚 Spec

## Why
1. 玩家在建筑室内贴墙 / 墙角转动视角，或在楼梯、窄道、夹层附近移动镜头时，相机视点会钻进墙体或穿出建筑（屋顶 / 墙外），破坏可读性与操作。
2. 主角 Shift 触发的 360° 翻滚动作观感滑稽；用户希望改为按住 Shift 加速奔跑（9.0 m/s）并播放跑步动画，普通移动改为 Walk、冲刺使用 Run。

## What Changes
- **BREAKING**：Shift 从「翻滚 / 短暂无敌」改为「按住冲刺」；移除翻滚动作、翻滚位移、翻滚冷却、翻滚无敌帧及相关 VFX / 音效 / 提示 / Agent 动作。
- **BREAKING**：普通移动动画改为 `Walk`，按住 Shift 冲刺改为 `Run`；主角不再播放程序化 360° 翻滚旋转。
- 室内相机构建独立的相机遮挡碰撞（静态不透明可见结构网格：墙 / 地板 / 屋顶 / 楼梯 + 现有 `COL_*` 与动态 `COL_PART_*`），带空间加速结构；避免仅依赖 `COL_*` 代理导致相机穿过屋顶 / 可见墙面 / 缺失碰撞体。
- 重构相机避障：肩部目标点由单射线改为球体约束；平滑后的目标点再次做球体安全夹紧；相机吊臂球体扫掠结果不再被最小距离硬性抬高越过安全距离；空间不足时隐藏角色。
- `player.json` 删除 `roll` 块，新增 `sprint.speed = 9.0`（校验有限、正值且大于基础 `moveSpeed = 6.0`）；Session 中冲刺速度与泥 / 水减速倍率叠加。
- Boss 扩散环波判定移除翻滚免疫，保留跳跃（离地 ≥ 0.35m）、受击无敌与死亡状态免伤。
- 同步 HUD、暂停菜单、`texts.json` 情境提示、Agent 协议（动作 `roll` → `sprint`，观测 `rolling` → `sprinting`）、README 与 docs。
- 更新受影响的 `--game-selftest` 旧断言，并新增室内相机回归与冲刺 / 动画 / 环波断言。

## Impact
- Affected specs: 玩家移动与姿态表现；输入映射；玩家无敌 / 闪避；Boss 环波判定；室内越肩相机；HUD / 文本提示；Agent 自动化协议；玩法数据 `player.json` / `texts.json`。
- Affected code:
  - `代码/ThreeTower/src/game/input.h/.cpp`（`Action::Roll` → `Action::Sprint`，左 Shift / 手柄 B 按住）
  - `代码/ThreeTower/src/game/combat.h/.cpp`（移除翻滚状态 / `rollInvuln_`，新增 `sprinting`）
  - `代码/ThreeTower/src/game/combat_data.h/.cpp`（`PlayerDef` roll → sprint 解析与校验）
  - `代码/ThreeTower/src/game/player.h/.cpp`（`computePlayerPoseDelta` 移除翻滚参数与旋转）
  - `代码/ThreeTower/src/game/session.h/.cpp`（冲刺移速、动画选择、环波判定、相机避障与新相机遮挡）
  - `代码/ThreeTower/src/game/collision.h/.cpp` + 新增相机遮挡 / 加速结构模块（如 `camera_collision.h/.cpp`）
  - `代码/ThreeTower/src/scene.h/.cpp`、`代码/ThreeTower/src/game/glbscan.h/.cpp`（室内静态结构相机遮挡三角形提取）
  - `代码/ThreeTower/src/game/hud.cpp`、`agent.cpp`、`selftest.cpp`、`selftest_full.cpp`
  - `资源/玩法数据/player.json`、`资源/玩法数据/texts.json`
  - `代码/ThreeTower/README.md`、`docs/Agent自动化测试说明.md`、`docs/玩法开发说明.md`、`docs/CHANGELOG.md`、`docs/项目现状.md`

## ADDED Requirements

### Requirement: 室内相机不穿透可见建筑结构
系统 SHALL 在室内场景中使用只服务于相机的遮挡碰撞集合，覆盖当前室内场景的静态不透明可见结构（墙、地板、天花板 / 屋顶、楼梯、扶手等）以及游戏碰撞 `COL_*` / 动态 `COL_PART_*`，并具备空间加速结构以避免每帧线性扫描全部三角形；室外相机与查看器路径保持原有行为不变。

#### Scenario: 贴墙 / 墙角转动视角
- **WHEN** 玩家站在室内墙体或墙角附近并围绕角色旋转相机
- **THEN** 相机肩部目标点、相机吊臂与最终视点都不会进入可见墙面或穿到墙外；必要时收窄肩部偏移或缩短相机距离，距离过近时隐藏角色

#### Scenario: 楼梯 / 窄道 / 夹层 / 抬头低头
- **WHEN** 玩家位于螺旋梯、二层夹层、楼梯井或窄道附近，并将相机俯仰指向天花板 / 屋顶或地面
- **THEN** 相机球体扫掠命中可见结构后立即缩短吊臂，视点不穿透楼板、楼梯踏步、天花板或屋顶，不跑到建筑外

#### Scenario: 目标点与相机距离安全约束
- **WHEN** 肩部偏移探测或平滑跟随使目标点靠近 / 进入几何体，或球体扫掠安全距离小于最小相机距离
- **THEN** 目标点被球体安全约束拉回安全位置（必要时退回头部），相机距离不得被强行抬高到超过球体安全距离，视点保持在不与遮挡几何相交的位置

#### Scenario: 性能与兼容
- **WHEN** 室内相机每帧执行肩部探测、目标夹紧与吊臂扫掠
- **THEN** 查询通过空间加速结构完成，不显著增加室内帧耗时；室外相机、`--selftest` 23 张截图与渲染路径不受影响

### Requirement: Shift 冲刺替换翻滚
系统 SHALL 将 Shift 改为按住冲刺：按住左 Shift（或手柄 B）且存在移动输入时，玩家以 `sprint.speed = 9.0 m/s` 移动，播放 `Run` 动画；未按 Shift 移动时以 `moveSpeed = 6.0 m/s` 移动并播放 `Walk` 动画；静止播放 `Idle`。冲刺不提供无敌帧，受击无敌 1s 保留。

#### Scenario: 按住 Shift 移动
- **WHEN** 玩家未死亡、存在移动方向输入并按住 Shift
- **THEN** 玩家水平移动速度为 9.0 m/s（泥池 / 水洼减速倍率按乘法叠加）；松开 Shift 或停止输入后回到基础移动速度 / 停止

#### Scenario: 移动动画选择
- **WHEN** 玩家静止、普通移动、Shift 冲刺
- **THEN** 分别播放 `Idle`、`Walk`、`Run` 动画；播放速率按各自参考速度缩放，且不再出现 360° 翻滚旋转动作、翻滚扬尘或翻滚风声

#### Scenario: 冲刺无无敌帧
- **WHEN** 玩家按住 Shift 冲刺期间受到敌人伤害
- **THEN** 伤害正常结算，不因冲刺获得无敌；受击后的 1s 受击无敌仍然生效

#### Scenario: Boss 扩散环波躲避
- **WHEN** Boss 扩散环波扫过玩家
- **THEN** 仅当玩家跳跃离地 ≥ 0.35m、处于受击无敌或死亡状态时免伤；按住 Shift 冲刺不再提供免疫

#### Scenario: 数据配置与校验
- **WHEN** 读取 `资源/玩法数据/player.json`
- **THEN** 使用 `sprint.speed` 配置冲刺速度，删除 `roll` 配置；`sprint.speed` 缺失、非有限、非正或不大于 `moveSpeed` 时加载失败并给出错误

#### Scenario: UI / 提示 / Agent / 文档同步
- **WHEN** 玩家查看 HUD、暂停菜单、情境提示或使用 Agent 自动化
- **THEN** 文案显示「Shift 冲刺」（不再出现 Shift 翻滚）；情境提示改为冲刺说明；Agent `step` 支持 `sprint` 动作且不再有 `roll`，观测字段使用 `sprinting`；README 与 docs 同步更新

### Requirement: 自动化回归验证
系统 SHALL 在 `--game-selftest` 中保留并更新既有断言，同时新增相机防穿墙与冲刺行为的回归断言。

#### Scenario: 室内相机采样回归
- **WHEN** 在 6 个室内场景的贴墙 / 墙角 / 楼梯 / 夹层等位置以多个水平角与俯仰角采样相机算法
- **THEN** 相机视点与吊臂不穿透可见结构（相机球体不与遮挡几何相交、不穿过墙 / 屋顶），且不因最小距离钳制进入墙体

#### Scenario: 旧断言迁移
- **WHEN** 运行 `--game-selftest`
- **THEN** 原翻滚相关的数据 / 战斗 / 姿态 / 手柄 / 文本断言迁移为冲刺语义并全部通过；新增冲刺速度、动画选择、无无敌帧、环波仅跳跃躲避断言通过

#### Scenario: 双自检与构建
- **WHEN** 完成改动后构建并运行自检
- **THEN** MSVC `Release|x64` 与 MinGW 构建通过；`--game-selftest` 结尾 `0 failure(s)`；`--selftest selftest_shots` 23 张截图 `0 failure(s)`

## MODIFIED Requirements

### Requirement: 玩家移动与姿态表现
玩家移动速度由基础 `moveSpeed` 与按住 Shift 的 `sprint.speed` 决定；主角动画按 `Idle / Walk / Run` 三态切换；程序化姿态仅保留跳跃拉伸、落地压缩、受击后仰、死亡倒地、施法倾斜，不再包含翻滚旋转。

### Requirement: 玩家无敌与闪避
玩家无敌时间仅来自受击无敌（1s）；翻滚位移、翻滚冷却与翻滚无敌帧全部移除。

### Requirement: Boss 扩散环波判定
环波扫过玩家时，免疫条件为跳跃离地 ≥ 0.35m、受击无敌或死亡；不再检查翻滚状态。

### Requirement: 输入映射与 Agent 动作
`Action::Roll` 重命名为 `Action::Sprint`（左 Shift / 手柄 B 按住）；Agent 动作列表由 `roll` 改为 `sprint`，观测字段由 `rolling` 改为 `sprinting`。

## REMOVED Requirements

### Requirement: Shift 翻滚闪避
**Reason**: 用户明确要求把滑稽的翻滚动作换成按住 Shift 的加速奔跑。
**Migration**: Shift 改为按住冲刺；需要躲避 Boss 环波时使用跳跃或跑出范围；受击无敌 1s 保留；相关翻滚文本、提示、Agent 动作与自检断言同步移除 / 迁移。
