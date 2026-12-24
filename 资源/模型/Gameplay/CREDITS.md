# 独立玩法资产包 CREDITS（资源/模型/Gameplay/）

## 来源与生成方式

- 本目录全部 `.glb`（`village_outdoor.glb`、`extra_s1_props.glb`、`extra_s4_wind.glb`、`extra_s5_water.glb`）由本项目脚本 `scripts/build_gameplay_assets.py` 在 **Blender 5.1** 中构建生成；碰撞盒（`COL_`）、锚点（`ANCHOR_`）、练习场 / 宝箱 / 路牌 / 旗帜 / 梯田台面等几何为本项目原创。
- 村庄房屋、水井、摊位、栅栏、可燃道具、商队货车、梯田作物、外围环境点缀使用 `third_party/majo/` 下的第三方 **CC0** 模型（来自 majo-no-tabitabi 仓库 `assets/models`，经 `scripts/sync_majo_assets.py` 复制、`scripts/majo_lib.py` 导入并重着色）；逐项作者 / 许可证 / 原始来源 URL 见 `third_party/majo/SOURCES.json`。
- 构建命令：

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" -b --factory-startup `
  --python "资源/模型/Gameplay/scripts/build_gameplay_assets.py"
```

## 第三方 CC0 模型（经 majo-no-tabitabi 取得）

| 作者 | 模型 |
|---|---|
| Quaternius（poly.pizza / quaternius.com） | `bld_house_fantasy`、`bld_mill_house`、`bld_well_roofed`、`bld_market_stand`、`bld_fence_picket`、`prop_cart`、`prop_hay_sheaf`、`plant_wheat_1`、`plant_wheat_2`、`plant_rice_1`、`rock_moss_1`、`ani_sheep` |
| Kay Lousberg（KayKit，kaylousberg.itch.io） | `prop_barrel_large`、`prop_crate_large`、`tree_broadleaf_1`、`tree_broadleaf_3`、`tree_pine_1`、`plant_bush_1`、`plant_bush_3`、`rock_boulder_1`、`rock_boulder_3` |
| pixiv Inc.（VRoid Project），服装几何与贴图：Moonveil Miko | 6 位蒙皮村民 `char_town_a_v2` / `char_town_b_v2` / `char_villager_a_v2` / `char_villager_b_v2` / `char_villager_c_v2` / `char_granny_v2`（合并输出到 `villagers/*.glb`） |
| Quaternius（Universal Animation Library 1 + 2） | 村民待机 / 行走 / 对话 clip（`idle_loop`、`idle_fold_loop`、`idle_lantern_loop`、`walk_loop`、`talk_loop`） |
| Moonveil Miko（原创关键帧） | 村民对话挥手 clip `wave` |

以上全部为 **CC0 1.0**（无署名要求，此处列出来源以备查）。村民 glb 由 `scripts/merge_vroid_anim.py` 离线合并：删除 morph targets、按节点名重映射动画通道、仅把 `J_Bip_C_Hips.position` 按 `hipsHeight / 0.887` 等比缩放（与 majo-no-tabitabi 的 rig.js 重定向规则一致）。

## 资产清单与落位

1. `village_outdoor.glb`（`assetId = "GP:village_outdoor"`，sceneGroup 0）：
   - 7 栋卡通木筋房 `GP_House_01..07` 与碰撞（`bld_house_fantasy` ×5、`bld_mill_house` ×2，屋顶按原设计改色）；水井 `GP_Well`、集市摊位 `GP_MarketStand`、木栅栏 `GP_Fence_01..08` 与碰撞；外围环境点缀 `GP_Tree_*` / `GP_Bush_*` / `GP_Rock_*`（无碰撞）。
   - 4 位主要 NPC（`Chief` 村长、`Miller` 磨坊主、`Wheelwright` 水车匠、`Keeper` 守塔人）及解放后出现的 `Shepherd` 牧人、`Merchant1` 商人：蒙皮 VRoid 模型在 `villagers/<id>.glb`（见 `merge_vroid_anim.py`），本包保留脚底锚点 `ANCHOR_GP_NPC_*` 与头顶笑脸标记 `GP_Smile_NPC_*`。
   - 商队货车 `GP_Caravan_Cart`（`prop_cart` + `prop_crate_large`）与 3 只蒙皮羊（`beaconReliefSheep`，`third_party/majo/ani_sheep.glb`），烽火塔解放后可见；序章练习场三件套（含 `PART_GP_PracticeMill_Blades` 与 `PART_GP_PracticeWater_Surface`）。
   - 4 个宝箱（`GP_Chest_01..04_Base`、`PART_GP_Chest_0*_Lid` 铰链盖、`GP_Chest_0*_Shard` 心之碎片、铰链锚点）；路牌 `GP_RoadSign_*`、旗帜 `GP_Flag_*`；面粉面包 `GP_FlourBread_Group`；梯田 `GP_Terrace_Base_*`、水位 `PART_GP_Terrace_Water_*`、干/绿秧苗组（`plant_wheat_1` 染麦黄 / `plant_rice_1`）；5 个室外可燃木桶/货车/草垛（`prop_barrel_large` / `prop_cart` / `prop_hay_sheaf`）。
2. `extra_s1_props.glb`（`GP:extra_s1_props`，sceneGroup 1）：S1 二层西侧厚藤帘 `PART_GP_ThickVine_S1` + `COL_PART_GP_ThickVine_S1` + `ANCHOR_GP_ThickVine_S1`。
3. `extra_s4_wind.glb`（`GP:extra_s4_wind`，sceneGroup 4）：绕开风铃石柱的导风铜管 `GP_S4_WindDuct`、入口/出口锚点 `ANCHOR_GP_S4_DuctInlet` / `ANCHOR_GP_S4_DuctOutlet` 与 2 只木桶。
4. `extra_s5_water.glb`（`GP:extra_s5_water`，sceneGroup 5）：副水道阀 B 填/排阀盘与锚点 `ANCHOR_S5_ValveB_Fill` / `ANCHOR_S5_ValveB_Drain`、水位 B 柱 `PART_GP_S5_LevelB_Column`、吊桥式副桥 `PART_GP_S5_SideBridge`（配 `COL_PART_GP_S5_SideBridge`）与封闭奖励台围栏。

所有内部网格顶点与锚点均为**引擎世界坐标（Z-up，米）**，加载时 `place=(0,0,0)`、`scale=(0,0,0)`。详细锚点坐标与枢轴参数见 `manifest.json`。
