# 游戏专用扩展主角 `akari_game.glb` 来源与许可（`资源/角色/Akari/`）

`akari_game.glb` 由离线脚本 `tools/experience/build_akari_game.py` 生成，仅用于游戏模式（查看器继续使用冻结的
`akari.glb`，两者互不影响）。

## 基体

| 组成部分 | 来源 | 作者 | 许可 |
|---|---|---|---|
| 前 14 个 clip + 角色网格 / 贴图 / 骨架 | 本仓库已合并的 `资源/角色/Akari/akari.glb`（14 clip：`Idle / Walk / Run / jump_start / jump_loop / land / hit / death / cast_fire / cast_water / cast_wind / charge_loop / charge_release / idle_fidget`，来源与许可详见同目录 `CREDITS.md`） | 见 `CREDITS.md`（项目原创 + pixiv VRoid CC0 + Poly Haven CC0 + Quaternius CC0 + Moonveil Miko CC0） | 同 `CREDITS.md` |

`akari.glb` 本身未被修改；`akari_game.glb` 保留前 14 个 clip 的**名称与顺序完全不变**，仅在索引 14..19 追加新 clip。

## 新增 6 个 CC0 clip（majo-no-tabitabi 共享动画库，均先经 `verify_majo_manifest.py` 校验）

| majo key | 原始路径（assets/） | 作者 | 来源 | 许可 |
|---|---|---|---|---|
| `anim_ual` | `models/chars/anim_ual.glb` | Quaternius (Universal Animation Library 1 + 2, Standard); retargeted to the VRoid humanoid by Moonveil Miko | https://quaternius.com/packs/universalanimationlibrary.html + https://quaternius.com/packs/universalanimationlibrary2.html (License.txt in each pack: CC0) | CC0 |
| `anim_miko` | `models/chars/anim_miko.glb` | Moonveil Miko (original keyframed animation, anim2 pose synthesiser) | original work; skeleton = VRoid humanoid node names as in anim_ual (no third-party motion data) | CC0 |

### 追加明细（索引 14..19）

| 索引 | 输出 clip | 源 clip | 来源库 | 时长 | 循环 |
|---|---|---|---|---|---|
| 14 | `dodge_roll` | `Roll` | `anim_ual` | 1.467s | 否 |
| 15 | `broom_ride` | `Broom_Ride_Loop` | `anim_miko` | 3.200s | 是 |
| 16 | `broom_boost` | `Broom_Boost_Loop` | `anim_miko` | 1.000s | 是 |
| 17 | `broom_mount` | `Broom_Mount` | `anim_miko` | 0.800s | 否 |
| 18 | `broom_dismount` | `Broom_Dismount` | `anim_miko` | 0.750s | 否 |
| 19 | `summon_broom` | `Summon_Broom` | `anim_miko` | 1.200s | 否 |

## 处理说明（本项目改动）

- 通过 `importlib` 只读复用冻结脚本 `资源/角色/Akari/scripts/merge_akari_anim.py` 的纯 stdlib GLB 读写与 accessor
  追加逻辑（不修改原脚本，也不改 `akari.glb`）。
- 按节点名把来源库通道重映射到 Akari 骨架节点（6 个 clip 全部通道命中，无跳过）；不合并 morph 通道，
  输出不含 morph targets / weights。
- `J_Bip_C_Hips` 平移按 `hipsHeight / 0.887` 缩放（Akari `hipsHeight = 0.887` → 系数 `1.0`）。
- `dodge_roll`（源 `Roll`）：源库 hips 水平位移已锁定 rest（x=[-0.0003, -0.0003]，
  z=[0.0055, 0.0055]），未触发夹紧；源 clip 时长
  1.467s，游戏闪避 0.35s 由运行时代码按速率/进度映射，离线保留原始关键帧。
- 骑帚类 clip（`broom_ride` / `broom_boost` / `broom_mount` / `broom_dismount`）髋高范围约 0.520–0.875 m
  （坐姿约 0.520 m，源库座位高 0.45–0.46 m）；完整数值见 `tools/experience/akari_game_report.json`，
  角色原点对齐由主程序侧处理。
- 复现：`PYTHONUTF8=1 python tools/experience/build_akari_game.py`。

## 许可原文

- CC0 1.0 Universal — https://creativecommons.org/publicdomain/zero/1.0/
- Quaternius Universal Animation Library — https://quaternius.com/packs/universalanimationlibrary.html （包内 License.txt：CC0）
- `anim_miko` 为 majo-no-tabitabi 项目原创关键帧动画（Moonveil Miko，CC0）
