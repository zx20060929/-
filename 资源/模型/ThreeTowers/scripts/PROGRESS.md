# 《三塔之村》模型制作进度（最终）

> 更新：2026-12-18 · Blender 5.3 · 主工程 `ThreeTowers/ThreeTowers.blend`（唯一源）
> 结论：**模型侧全部完成并冻结**——全部资产 10/10 验收通过，GLB 解析与真实重导入一致。
> 接口细节见 `OPENGL_AI接入规范.md`；玩法对接见 `docs/玩法开发说明.md`；查看副本见 `deliver/`。

## 交付总览

| 类别 | 文件（`export/`） | 规模 |
|---|---|---|
| 三座建筑 | `windmill.glb` · `watermill.glb` · `beacon_tower.glb` | 7,870 / 7,476 / 7,778 三角 |
| 三座堡垒 | `windwatch.glb` · `tidegate.glb` · `emberhold.glb` | 8,608 / 5,956 / 4,970 三角 |
| 地形 / 草地 / 河面 | `terrain_preview.glb` · `terrain_grass.glb` · `river_water.glb` | 98,568 / 231,258 / 9,870 三角 |
| 室内场景 S1–S6 | `scene_{windmill,watermill,beacon,wind_outpost,tide_fort,cinder_ridge}.glb` | 6 个，均独立场景、世界原点加载 |
| 敌人阶段 A（静态） | `Knight` · `CaptainMessenger` · `CaptainWarden` · `CaptainNightwatch` · `Shade` · `Millstone` · `Sludge` · `AshGuard` `.glb` | 8 个 |
| 敌人阶段 B（蒙皮） | `<EnemyID>_anim.glb` ×7（Shade 无） | 44 clip |
| 主角 | `资源/角色/NexoITCH/game/Nexo_game.glb` | 58 关节，Idle/Walk/Run |

## 明细

### 地形 / 草地 / 河面
- 地形 `terrain_preview.glb`（2,581,876 B，98,568 三角，顶点色）；数据 `terrain/terrain_meta.json`、`terrain_height_1025.png`。
- 草地 `terrain_grass.glb`（19,888,528 B，25 分块，9,930 丛，231,258 三角，内嵌 `tex_grass_detail_512`，风摆 shader）。
- 河面 `river_water.glb`（438,672 B，9,870 三角，内嵌 `tex_water_flow_512`，流动 shader）。
- 地标（Blender 坐标，米）：麦溪村 (0,0,10) R30；风车磨坊 (-45,25,12)；水车磨坊 (32,-14,10.5)；烽火塔 (20,115,60)；风语哨垒 (-110,80,32)；潮闸堡 (78,-98,6)；余烬岗 (55,95,36)。

### 三座建筑（正门朝 -Y，原点=地面中心）
- `windmill.glb`：32 节点，7,870 三角；`SEAL_Wind` #2E9C8B；`PART_Blades` / `PART_Cap`；4 层 `OVERLAY_Roots_*`。
- `watermill.glb`：41 节点，7,476 三角；`SEAL_Water` #3B7FC4；`PART_Wheel` / `PART_Sluice`；5 层 `OVERLAY_Sludge_*` / `DarkWater_Plane`。
- `beacon_tower.glb`：29 节点，7,778 三角；`SEAL_Fire` #D9742B；`PART_Fuel` / `PART_Brazier`；4 层 `OVERLAY_Vines_*` / `Crystals_*`。

### 三座堡垒
- `windwatch.glb`：33 节点，8,608 三角；3 风铃 + `PART_Vane` + `Windwatch_InnerGate`。
- `tidegate.glb`：37 节点，5,956 三角；阀门 / 深沟 / `PART_Bridge`（水位 2 浮起 +0.40m）。
- `emberhold.glb`：31 节点，4,970 三角；石门 + 壁画 + 4 火盆锚点。

### 室内场景（均 10/10 验收；`PART_*` / `OVERLAY_*` / `COL_*` / `ANCHOR_*` 见规范 §11–§16）
| 场景 | 大小 (B) | 网格 + 空物体 | 三角面 | 对象数 | 关键内容 |
|---|---:|---|---:|---:|---|
| S1 `scene_windmill.glb` | 1,916,720 | 75 + 24 | 20,514 | 99 | 风轮→升降台→压板→核心门→老磨盘 |
| S2 `scene_watermill.glb` | 1,219,084 | 70 + 36 | 12,798 | 106 | 水槽→升降水井→联动水槽→核心门→泥沼怪 |
| S3 `scene_beacon.glb` | 2,090,144 | 59 + 30 | 22,274 | 89 (+3 灯架) | 螺旋塔逐层点灯→干草带→石桥→塔顶灰烬守卫 |
| S4 `scene_wind_outpost.glb` | 3,058,944 | 55 + 38 | 32,344 | 93 | 外院→风铃之门→队长厅 |
| S5 `scene_tide_fort.glb` | 1,058,632 | 44 + 45 | 11,098 | 89 (+3 灯架) | 外院水池→深沟浮桥（水位 0–4）→水厅 |
| S6 `scene_cinder_ridge.glb` | 1,309,020 | 51 + 44 | 13,688 | 95 (+3 灯架) | 三层台地→内院火盆→岩洞走廊→队长厅 |

### 敌人阶段 A（静态网格，10/10 验收）
| 资产 | 大小 (B) | 节点 | 三角面 | 高 (m) | 说明 |
|---|---:|---:|---:|---:|---|
| `Knight.glb` | 423,548 | 11 | 4,182 | 1.85 | 杂兵；`PART_Sword` / `PART_Shield` |
| `CaptainMessenger.glb` | 483,644 | 13 | 4,740 | 2.09 | 风队长；长剑 + 残破披风 |
| `CaptainWarden.glb` | 570,160 | 13 | 5,538 | 2.09 | 水队长；权杖 + 水纹后摆 |
| `CaptainNightwatch.glb` | 519,392 | 13 | 5,052 | 2.16 | 火队长；长枪 + 焦黑披风 |
| `Shade.glb` | 131,936 | 5 | 1,308 | 1.73–1.86 | 杂兵；风/水/火三变体，半透明 |
| `Millstone.glb` | 525,056 | 13 | 5,008 | 2.63 | 风 Boss；木傀儡 + 三团根须护盾 |
| `Sludge.glb` | 400,016 | 8 | 3,872 | 2.20 | 水 Boss；淤泥壳 + 3 水蓝发光点 |
| `AshGuard.glb` | 395,548 | 9 | 3,876 | 2.33 | 火 Boss；半悬浮灯灵 + 黑烟暗幕 |

### 敌人阶段 B（蒙皮动画，44 clip，全部 PASS）
| 蒙皮 glb | 骨 | 蒙皮网格 | clip | 说明 |
|---|---:|---:|---:|---|
| `Knight_anim.glb` | 18 | 7 | 5 | Idle_loop / Move_loop / Attack_Slash / Hurt / Death |
| `CaptainMessenger_anim.glb` | 19 | 9 | 7 | + Skill_Charge / Skill_Summon |
| `CaptainWarden_anim.glb` | 19 | 9 | 7 | + Skill_WaterRing / Skill_Summon |
| `CaptainNightwatch_anim.glb` | 19 | 9 | 7 | + Skill_FireRing / Skill_Summon |
| `Millstone_anim.glb` | 6 | 8 | 6 | Attack_Roll / Attack_Slam / Liberate |
| `Sludge_anim.glb` | 6 | 3 | 6 | Attack_Fling / Attack_Leap / Liberate |
| `AshGuard_anim.glb` | 6 | 6 | 6 | Attack_Swipe / Attack_Extinguish / Liberate |

- 30fps 采样 LINEAR、原地无水平位移、`ANCHOR_*` 挂关节随骨骼、`OVERLAY_*` 独立可隐藏；主工程保持阶段 A 状态未改。

## 脚本（`scripts/`）

- 外部资产：`build_<asset>.py` + `finalize_<asset>.py`（`beacon_tower` / `windmill` / `watermill` / `windwatch` / `tidegate` / `emberhold`）
- 室内场景：`scene_lib.py`（共用库）+ `build_scene_<id>.py` + `finalize_scene_<id>.py`（`windmill` / `watermill` / `beacon` / `windwatch` / `tidefort` / `cinderridge`）
- 敌人阶段 A：`build_enemy_<id>.py` + `finalize_enemy_<id>.py`（8 个）
- 敌人阶段 B：`anim_rig_lib.py` + `anim_enemy_defs.py` + `build_enemy_anim.py`（`blender -b ThreeTowers.blend -P scripts/build_enemy_anim.py -- <EnemyID>`）
- 地形 / 草 / 河：`build_terrain.py`、`build_grass.py`、`build_water.py`、`render_river_animation.py`
- 预览：`lighting_preset.py`（黄昏预设）、`rerender_scene_previews.py`
- 常用：`blender -b ThreeTowers.blend -P scripts/build_<name>.py`；`... -P scripts/finalize_<name>.py`（验收 + 导出 + GLB 校验 + 重导入）

## 约定

- 格式：glTF 2.0 二进制，Y-up，米，三角化；原点=地面中心、正面朝 Blender **-Y**、缩放 1。
- 着色：全靠线性顶点色 `COLOR_0` + 现有材质（`M_Stone / M_Wood / M_Roof / M_Accent / M_Seal / M_Corrupt`）；不新增材质、无贴图（草/河除外）。
- 命名：`<Asset>_*` / `PART_*` / `SEAL_*` / `PROP_*` / `OVERLAY_*` / `COL_*` / `ANCHOR_*`，全局唯一、无 `.001`。
- 脚本幂等：clean → 构建 → 顶点色 → 覆盖层 / 锚点 / 碰撞 → 预览 → 保存；`finalize` 做 10 项验收 + 临时归零导出 + GLB 解析 + 重导入校验 + 报告 `export/*_export_report.txt`。
- 预览：黄昏灯光（AgX High Contrast + Bloom + 暗角），`previews/`；独立查看副本 `deliver/`。
