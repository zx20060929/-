# Tasks

- [x] Task 1: 室内相机遮挡数据与加速结构
  - [x] SubTask 1.1: 在静态 glb 加载与无 GL 扫描中提取室内「相机遮挡几何」：当前场景静态、不透明、可见结构网格（墙 / 地板 / 屋顶 / 楼梯 / 扶手等；排除 `COL_*`、`OVERLAY_*`、`PROP_*`、`SEAL_*`、动态 `PART_*` 透明 / 半透明件），并提供给会话与自检。
  - [x] SubTask 1.2: 实现只用于相机的遮挡查询（射线 / 球体相交，带 BVH 或等效空间加速结构），与现有 `CollisionWorld`（`COL_*` + 动态 `COL_PART_*`）联合供室内相机使用；室外不启用新增遮挡集合。
  - [x] SubTask 1.3: `GameSession` 在场景切换 / 加载时构建并重置相机遮挡；保持查看器与室外路径复用原有相机查询。

- [x] Task 2: 重构室内相机避障算法（依赖 Task 1）
  - [x] SubTask 2.1: 肩部目标点探测改为球体约束（含 `head` 本身贴墙场景），平滑后的 `camTarget_` 再从头部做球体安全夹紧，目标点不进入几何体。
  - [x] SubTask 2.2: 相机吊臂球体扫掠结果不再被 `kCameraMinDistance` 强行抬高越过安全距离；安全距离过小时隐藏角色并保持视点位于安全空间；修正 origin 已重叠时的回退行为。
  - [x] SubTask 2.3: 室内相机同时查询可见结构遮挡与 `COL_*` / 动态 `COL_PART_*`，修正贴墙 / 墙角 / 楼梯 / 窄道 / 夹层 / 仰俯视时穿墙或穿出屋顶的问题；更新相机辅助函数接口与既有 S3 相机测试。

- [x] Task 3: Shift 冲刺数据与输入映射
  - [x] SubTask 3.1: 修改 `资源/玩法数据/player.json`：删除 `roll` 块，新增 `sprint: { "speed": 9.0 }` 并更新说明；`CombatData` 解析校验 `sprint.speed` 有限、正值且大于 `moveSpeed`，非法配置拒绝加载；更新对应旧数据断言。
  - [x] SubTask 3.2: `Action::Roll` 重命名为 `Action::Sprint`，左 Shift / 手柄 B 映射为按住；Agent `step` 动作 `roll` → `sprint`（同步合法动作列表与错误信息），观测字段 `rolling` → `sprinting`。

- [x] Task 4: 冲刺逻辑替换翻滚（依赖 Task 3）
  - [x] SubTask 4.1: `CombatRuntime` 移除 `rollTime / rollCooldown / rollDir / rollSpeed / rolling / rollInvuln_` 与翻滚触发、冷却、无敌逻辑；新增 `sprinting`（未死亡 + 按住 Sprint + 存在移动输入）；`invulnerable` 仅来自受击无敌。
  - [x] SubTask 4.2: `GameSession` 固定步长移速使用冲刺速度 9.0 m/s 并与场地减速倍率叠加；移除翻滚速度覆盖、翻滚尘土 / 风声音效与相关状态字段。
  - [x] SubTask 4.3: 主角动画选择改为静止 `Idle` / 普通移动 `Walk` / 冲刺 `Run`，播放速率按 6.0 / 9.0 参考速度缩放；`computePlayerPoseDelta` 移除翻滚参数与 360° 旋转，仅保留跳跃 / 落地 / 受击 / 死亡 / 施法姿态。
  - [x] SubTask 4.4: `tickBossRingWaves` 与环波注释移除 `rolling` 免疫，仅保留跳跃离地 ≥ 0.35m、受击无敌、死亡免伤。

- [x] Task 5: UI、文本、Agent 与文档同步
  - [x] SubTask 5.1: 更新 HUD 操作提示与暂停菜单按键说明为「Shift 冲刺」；`texts.json` 情境提示由 `roll_dodge` / `hint.roll_dodge` 改为 `sprint` / `hint.sprint`（按住 Shift 加速奔跑、跳跃躲避地面冲击波）；更新会话触发点与提示 id 列表断言。
  - [x] SubTask 5.2: 更新 `代码/ThreeTower/README.md`、`docs/Agent自动化测试说明.md`、`docs/玩法开发说明.md`、`docs/CHANGELOG.md`（置顶新条目）、`docs/项目现状.md`（状态与键位说明），移除「Shift 翻滚 / 翻滚无敌」描述。

- [x] Task 6: 自检更新与新增回归（依赖 Task 2、Task 4、Task 5）
  - [x] SubTask 6.1: 迁移 `selftest.cpp` / `selftest_full.cpp` 中所有翻滚相关旧断言：玩家数据校验、战斗翻滚无敌与受击无敌、姿态区分、手柄未映射检查、环波免疫说明、提示 id 列表等。
  - [x] SubTask 6.2: 新增断言：冲刺速度 9.0 与场地减速叠加、静止不冲刺、Walk / Run 动画选择与姿态无翻滚旋转、冲刺期间受击正常结算、环波仅跳跃 / 受击无敌 / 死亡免伤、`player.json` 非法 `sprint.speed` 被拒绝。
  - [x] SubTask 6.3: 新增室内相机回归：覆盖 origin 与几何重叠情形、无 `COL_*` 但有可见墙体 / 屋顶的场景、以及 6 个室内场景贴墙 / 墙角 / 楼梯 / 夹层多点位 × 多水平角 / 俯仰角采样，断言相机球体不穿透可见结构且不越过安全距离。
  - [x] SubTask 6.4: 运行验证：MSVC `Release|x64` 与 MinGW 构建通过；`--game-selftest` 结尾 `0 failure(s)`；`cd 代码\ThreeTower\x64\Release` 运行 `ThreeTower.exe --selftest selftest_shots` 23 张截图 `0 failure(s)`；实机（或 `--shot`）冒烟室内贴墙 / 楼梯相机与 Shift 冲刺手感。

- [x] Task 7: 提交前检查与提交（依赖 Task 6）
  - [x] SubTask 7.1: `git status` 确认仅包含本次相关文件，无 `x64/`、临时截图、日志、`saves/` 测试产物。
  - [x] SubTask 7.2: 按 `AGENTS.md` 粒度提交（可拆为相机修复 / 冲刺替换 / 文档同步等提交），提交信息使用 `<类型>: <中文简述>` 并写明验证结果。

# Task Dependencies
- Task 2 依赖 Task 1
- Task 4 依赖 Task 3
- Task 1 与 Task 3 可并行；Task 2 与 Task 4 都涉及 `session.cpp`，需串行或由主 Agent 统一整合以免相互覆盖
- Task 6 依赖 Task 2、Task 4、Task 5
- Task 7 依赖 Task 6
