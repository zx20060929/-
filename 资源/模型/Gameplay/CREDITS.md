# 独立玩法资产包 CREDITS（资源/模型/Gameplay/）

## 来源与生成方式

- 本目录全部 `.glb`（`village_outdoor.glb`、`extra_s1_props.glb`、`extra_s4_wind.glb`、`extra_s5_water.glb`）均由本项目原创脚本 `scripts/build_gameplay_assets.py` 在 **Blender 5.1** 中程序化构建生成。
- 所有模型、配色材质、碰撞盒（`COL_`）与锚点（`ANCHOR_`）均为本项目代码原创几何体，未使用任何第三方模型、贴图或受限制资产，无外部版权许可负担（CC0 / 项目自有原创资产，可自由用于课程设计与展示）。
- 构建命令：

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" -b --factory-startup `
  --python "资源/模型/Gameplay/scripts/build_gameplay_assets.py"
```

## 资产清单与落位

1. `village_outdoor.glb`（`assetId = "GP:village_outdoor"`，sceneGroup 0）：
   - 7 栋卡通木筋房 `GP_House_01..07` 与碰撞；4 位主要 NPC（`Chief` 村长、`Miller` 磨坊主、`Wheelwright` 水车匠、`Keeper` 守塔人）及解放后出现的 `Shepherd` 牧人、`Merchant1` 商人，每人 `PART_GP_NPC_*_{Body,Head,Hat,ArmL,ArmR}` 五可动件、关节锚点与笑脸 `GP_Smile_*`。
   - 羊 `GP_Sheep_01..03` 与货车 `GP_Caravan_Cart`（烽火塔解放后可见）；序章练习场三件套（含 `PART_GP_PracticeMill_Blades` 与 `PART_GP_PracticeWater_Surface`）。
   - 4 个宝箱（`GP_Chest_01..04_Base`、`PART_GP_Chest_0*_Lid` 铰链盖、`GP_Chest_0*_Shard` 心之碎片、铰链锚点）；路牌 `GP_RoadSign_*`、旗帜 `GP_Flag_*`；面粉面包 `GP_FlourBread_Group`；梯田 `GP_Terrace_Base_*`、水位 `PART_GP_Terrace_Water_*`、干/绿秧苗组；5 个室外可燃木桶/货车/草垛。
2. `extra_s1_props.glb`（`GP:extra_s1_props`，sceneGroup 1）：S1 二层西侧厚藤帘 `PART_GP_ThickVine_S1` + `COL_PART_GP_ThickVine_S1` + `ANCHOR_GP_ThickVine_S1`。
3. `extra_s4_wind.glb`（`GP:extra_s4_wind`，sceneGroup 4）：绕开风铃石柱的导风铜管 `GP_S4_WindDuct`、入口/出口锚点 `ANCHOR_GP_S4_DuctInlet` / `ANCHOR_GP_S4_DuctOutlet` 与 2 只木桶。
4. `extra_s5_water.glb`（`GP:extra_s5_water`，sceneGroup 5）：副水道阀 B 填/排阀盘与锚点 `ANCHOR_S5_ValveB_Fill` / `ANCHOR_S5_ValveB_Drain`、水位 B 柱 `PART_GP_S5_LevelB_Column`、吊桥式副桥 `PART_GP_S5_SideBridge`（配 `COL_PART_GP_S5_SideBridge`）与封闭奖励台围栏。

所有内部网格顶点与锚点均为**引擎世界坐标（Z-up，米）**，加载时 `place=(0,0,0)`、`scale=(0,0,0)`。详细锚点坐标与枢轴参数见 `manifest.json`。
