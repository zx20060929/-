# -*- coding: utf-8 -*-
# 《三塔之村》内部场景 S2：水车磨坊内部 (Watermill Interior)
# 集合 Scene_Watermill / 导出 scene_watermill.glb
# 命名: 对象名在 ThreeTowers.blend 内全局唯一 -> 主体 WI_*, PART_/OVERLAY_/COL_/ANCHOR_ 带 Watermill 段
import bpy, bmesh, os, math, time, random, sys
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

_SD = os.path.dirname(os.path.abspath(__file__))
if _SD not in sys.path:
    sys.path.insert(0, _SD)
import scene_lib as lib
from scene_lib import Geo, make_obj, make_empty, boolean_cut, aim_rot, ROOT, PREVIEW_DIR, SEED, hex2lin, sinnoise

SCENE_NAME = "Scene_Watermill"
COL_BODY = "Scene_Watermill"
COL_PART = "Scene_Watermill_Interactive"
COL_PROP = "Scene_Watermill_Props"
COL_OV = "Scene_Watermill_Overlay_Corrupt"
COL_COL = "Scene_Watermill_Collision"
COL_ANC = "Scene_Watermill_Anchors"
COLS = (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC)
PREFIX = "WI_"
TAG = "S2 水车磨坊内部"
RIG_NAME = "ScenePreview_Rig_Watermill"
BUDGET_VISIBLE = 20000
AO_STRENGTH = 0.65
AO_SAMPLES = 128
AO_DISTANCE = 2.5
PLAN_ALL = "1,2,3"

BODY_NAMES = [
    "WI_Floor_L1", "WI_Floor_L2", "WI_Wall_L1", "WI_Wall_L2", "WI_Chamber_Walls", "WI_Chamber_Roof",
    "WI_Ceiling_L2", "WI_Chamber_Pool", "WI_Well_Shaft", "WI_Well_Scales", "WI_Wheel_Guides",
    "WI_Trough", "WI_Trough_Basin", "WI_Trough_Supports", "WI_Flume", "WI_Flume_Rods",
    "WI_Tank_L", "WI_Tank_R", "WI_Pipe", "WI_HighPlatform", "WI_SwitchBase", "WI_DoorFrame_Core",
    "WI_Stairs", "WI_Stair_Annex", "WI_Core_Floor", "WI_Core_PoolBottom", "WI_Core_Rim", "WI_Core_Walls",
    "WI_Core_Ceiling", "WI_Core_Ribs", "WI_Core_Reliefs", "WI_Core_MudPits", "WI_Entry_Frame",
    "WI_Win_Panes", "WI_Win_Frames",
]
PART_WHEEL = "PART_WatermillInt_Wheel"
PART_FLOAT = "PART_WatermillInt_FloatPlatform"
PART_PUMP = "PART_WatermillInt_PumpWheel"
PART_CRATE = "PART_WatermillInt_FloatCrate"
PART_SWITCH = "PART_WatermillInt_Switch"
PART_DOOR = "PART_WatermillInt_Door_Core"
PART_NAMES = [PART_WHEEL, PART_FLOAT, PART_PUMP, PART_CRATE, PART_SWITCH, PART_DOOR]
PROP_NAMES = ["PROP_WatermillInt_Sack_01", "PROP_WatermillInt_Sack_02", "PROP_WatermillInt_Sack_03",
              "PROP_WatermillInt_Barrel_01", "PROP_WatermillInt_Barrel_02", "PROP_WatermillInt_Barrel_03",
              "PROP_WatermillInt_Boat", "PROP_WatermillInt_Ladder"]
OV_SLUDGE_T1 = "OVERLAY_WatermillInt_Sludge_Trough_01"
OV_SLUDGE_T2 = "OVERLAY_WatermillInt_Sludge_Trough_02"
OV_SLUDGE_T3 = "OVERLAY_WatermillInt_Sludge_Trough_03"
OV_SLUDGE_WHEEL = "OVERLAY_WatermillInt_Sludge_Wheel"
OV_SLUDGE_WELL = "OVERLAY_WatermillInt_Sludge_Well"
OV_SLUDGE_PIPE = "OVERLAY_WatermillInt_Sludge_Pipe"
OV_ROOTS_DOOR = "OVERLAY_WatermillInt_Roots_Door"
OV_SLUDGE_BOSS = "OVERLAY_WatermillInt_Sludge_Boss_Pool"
OV_HAZE = "OVERLAY_WatermillInt_Haze_Floor"
OV_NAMES = [OV_SLUDGE_T1, OV_SLUDGE_T2, OV_SLUDGE_T3, OV_SLUDGE_WHEEL, OV_SLUDGE_WELL, OV_SLUDGE_PIPE,
            OV_ROOTS_DOOR, OV_SLUDGE_BOSS, OV_HAZE]
COL_F1 = "COL_WatermillInt_Floor_1"
COL_F2 = "COL_WatermillInt_Floor_2"
COL_FC = "COL_WatermillInt_Floor_Core"
COL_WALL = "COL_WatermillInt_Wall_Outer"
COL_STAIRS = "COL_WatermillInt_Stairs"
COL_TANK_L = "COL_WatermillInt_Tank_L"
COL_TANK_R = "COL_WatermillInt_Tank_R"
COL_HIGH = "COL_WatermillInt_HighPlatform"
COL_WELL = "COL_WatermillInt_Well_Rim"
COL_P_FLOAT = "COL_PART_WatermillInt_FloatPlatform"
COL_P_CRATE = "COL_PART_WatermillInt_FloatCrate"
COL_P_DOOR = "COL_PART_WatermillInt_Door_Core"
COL_NAMES = [COL_F1, COL_F2, COL_FC, COL_WALL, COL_STAIRS, COL_TANK_L, COL_TANK_R, COL_HIGH, COL_WELL,
             COL_P_FLOAT, COL_P_CRATE, COL_P_DOOR]

DOOR_PIVOT = (11.7, 6.0, 7.0)
PART_PIVOTS = {
    PART_WHEEL: (17.0, 0.0, 3.4),
    PART_FLOAT: (-8.0, 0.0, -6.5),
    PART_PUMP: (2.0, 2.5, 8.6),
    PART_CRATE: (6.5, 2.5, 7.2),
    PART_SWITCH: (6.5, 6.0, 10.5),
    PART_DOOR: DOOR_PIVOT,
}
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger_Watermill": (2.6, 1.6, 3.2),
    "ANCHOR_trigger_trough_block_Watermill": (3.0, 1.6, 1.6),
    "ANCHOR_trigger_lift_top_Watermill": (4.0, 4.0, 2.4),
    "ANCHOR_trigger_switch_Watermill": (1.2, 1.2, 1.2),
    "ANCHOR_trigger_door_core_Watermill": (2.0, 3.2, 3.0),
}
LIGHT_ANCHORS = [
    ("ANCHOR_light_Watermill_01", (0.0, -5.0, 4.2), "#8FB6D8", 1.8, 9.0),      # L1 入口冷蓝
    ("ANCHOR_light_Watermill_02", (15.5, 0.0, 4.2), "#F0A83C", 2.5, 9.0),      # L1 水轮室暖黄
    ("ANCHOR_light_Watermill_03", (2.0, 2.5, 10.5), "#7FC4C0", 1.8, 9.0),      # L2 水槽冷青
    ("ANCHOR_light_Watermill_04", (6.5, 6.0, 12.4), "#F0A83C", 2.0, 8.0),      # L2 开关暖黄
    ("ANCHOR_light_Watermill_05", (0.0, 0.0, 22.6), "#CFE3F0", 3.0, 14.0),     # Core 天窗冷白
    ("ANCHOR_light_Watermill_06", (6.5, 0.0, 15.2), "#6A4C93", 0.8, 9.0),      # Core 池边微弱紫
    ("ANCHOR_light_Watermill_07", (0.0, 0.0, 17.0), "#3FA9A4", 1.6, 10.0),     # Core Boss 周围偏青
]
CAM_TARGETS = {
    "ANCHOR_cam_Watermill_boss_intro": (0.0, 0.0, 15.2),
    "ANCHOR_cam_Watermill_boss_end": (0.0, 0.0, 14.8),
}
ANCHOR_LIST = [
    ("ANCHOR_entry_Watermill", (0.0, -7.0, 0.0)),
    ("ANCHOR_exit_trigger_Watermill", (0.0, -7.9, 0.0)),
    ("ANCHOR_checkpoint_Watermill_01", (0.0, -5.5, 0.0)),
    ("ANCHOR_checkpoint_Watermill_02", (12.6, 6.0, 7.0)),
    ("ANCHOR_checkpoint_Watermill_03", (8.2, 2.3, 14.0)),
    ("ANCHOR_trigger_trough_block_Watermill", (1.0, 7.2, 2.0)),
    ("ANCHOR_trigger_lift_top_Watermill", (-8.0, 0.0, 7.0)),
    ("ANCHOR_trigger_switch_Watermill", (6.5, 6.0, 10.5)),
    ("ANCHOR_trigger_door_core_Watermill", (9.3, 6.0, 7.0)),
    ("ANCHOR_water_in_Watermill", (-10.0, 4.0, 1.8)),
    ("ANCHOR_water_wheel_in_Watermill", (16.4, 0.0, 6.2)),
    ("ANCHOR_water_tank_l_Watermill", (-2.5, 2.5, 7.2)),
    ("ANCHOR_water_tank_r_Watermill", (6.5, 2.5, 7.2)),
    ("ANCHOR_diary_Watermill_01", (-7.5, 5.8, 0.7)),
    ("ANCHOR_diary_Watermill_02", (5.4, 6.9, 10.9)),
    ("ANCHOR_enemy_guardian_Watermill_01", (0.0, 0.0, 14.0)),
    ("ANCHOR_boss_glow_Watermill_01", (4.8, 0.0, 15.2)),
    ("ANCHOR_boss_glow_Watermill_02", (-2.4, 4.157, 15.2)),
    ("ANCHOR_boss_glow_Watermill_03", (-2.4, -4.157, 15.2)),
    ("ANCHOR_cam_Watermill_boss_intro", (8.0, 3.0, 16.5)),
    ("ANCHOR_cam_Watermill_boss_end", (7.5, -7.5, 20.5)),
] + [("ANCHOR_water_well_Watermill_%d" % i, (-8.0, 0.0, -8.0 + i)) for i in range(8)]

PATH_ROUTES = {
    "entry -> trough block(解谜1)": [(0.0, -7.0, 0.0, 2.4), (0.0, -5.5, 0.0, 2.4), (0.0, 5.6, 0.0, 2.4),
                                     (1.0, 5.6, 0.0, 2.4)],
    "entry -> water wheel room(水轮)": [(0.0, -7.0, 0.0, 2.4), (0.0, -5.5, 0.0, 2.4), (0.0, 0.0, 0.0, 2.4),
                                        (8.0, 0.0, 0.0, 2.4), (12.0, 0.0, 0.0, 2.2), (14.2, 0.0, 0.0, 2.4)],
    "L2 float top -> tanks/pump -> door core": [(-5.2, 0.0, 7.0, 4.0), (-4.0, -1.5, 7.0, 2.4), (2.0, -1.2, 7.0, 2.4),
                                                (6.5, -1.0, 7.0, 2.4), (9.6, 0.0, 7.0, 2.4), (9.6, 4.0, 7.0, 2.4),
                                                (9.3, 6.0, 7.0, 2.4)],
    "door core -> stairs -> core(检查点02/03)": [(12.6, 6.0, 7.0, 3.0), (14.0, 6.1, 7.13, 3.0), (21.6, 6.1, 10.55, 3.0),
                                                (22.8, 6.1, 10.5, 2.4), (23.25, 7.5, 10.5, 2.0), (23.3, 9.3, 10.87, 3.0),
                                                (16.0, 9.5, 14.0, 3.0), (14.5, 9.5, 14.0, 2.4), (14.5, 6.5, 14.0, 2.4),
                                                (13.2, 3.0, 14.0, 2.4), (11.5, 2.3, 14.0, 2.4), (9.8, 2.3, 14.0, 2.4),
                                                (8.2, 2.3, 14.0, 2.4), (5.2, 4.6, 14.0, 2.4), (0.0, 5.2, 14.0, 20.0)],
}
WALKABLE_SUPPORT = [
    "ANCHOR_entry_Watermill", "ANCHOR_exit_trigger_Watermill", "ANCHOR_checkpoint_Watermill_01",
    "ANCHOR_checkpoint_Watermill_02", "ANCHOR_checkpoint_Watermill_03",
    "ANCHOR_trigger_lift_top_Watermill", "ANCHOR_enemy_guardian_Watermill_01",
]
C_WALK = [COL_F1, COL_F2, COL_FC, COL_STAIRS]
VIS_EXTRA_PART = [PART_FLOAT]
MOTION_TESTS = [
    (PART_WHEEL, "rot", ('X', [0, 45, 90, 135, 180, 225, 270, 315]), "绕 X 轴旋转 (轮面 YZ)"),
    (PART_FLOAT, "trans", ((0, 0, 1), [0, 2, 4, 6, 8, 10, 12, 13.5]), "沿 +Z 行程 13.5m (-6.5 -> 7.0)"),
    (PART_PUMP, "rot", ('X', [0, 30, 60, 90, 120, 150, 180, 210, 240, 270, 300, 330]), "绕 X 轴旋转"),
    (PART_CRATE, "trans", ((0, 0, 1), [0, 0.3, 0.6, 0.9, 1.5]), "随水位沿 +Z 上升 1.5m"),
    (PART_SWITCH, "trans", ((0, 0, -1), [0, -0.05, -0.10]), "按下 -Z 0.10m"),
    (PART_DOOR, "trans", ((0, 0, 1), [0, 1.0, 2.0, 3.0, 4.0, 4.5]), "沿 +Z 上提 4.5m"),
]
MOTION_IGNORE = {PART_PUMP: ["WI_Pipe"]}
AREA_CHECKS = [
    ("S2 一层大厅 22x16", 22.0, 16.0, ">=10 宽"),
    ("S2 水轮室 8x8", 8.0, 8.0, ">=10 宽(独立谜题间)"),
    ("S2 Boss 房 (直径22, 净高10)", 22.0, 22.0, "24~28 直径(实测 22)"),
]

SPEC = dict(
    scene_name=SCENE_NAME, cols=list(COLS), tag=TAG, body_prefix=PREFIX,
    gltf_basename="scene_watermill.glb", report_basename="scene_watermill_export_report.txt",
    budget_visible=BUDGET_VISIBLE,
    expected_counts={COL_BODY: len(BODY_NAMES), COL_PART: len(PART_NAMES), COL_PROP: len(PROP_NAMES),
                     COL_OV: len(OV_NAMES), COL_COL: len(COL_NAMES), COL_ANC: len(ANCHOR_LIST) + len(LIGHT_ANCHORS)},
    part_expected=PART_PIVOTS,
    col_part_expected={COL_P_FLOAT: PART_PIVOTS[PART_FLOAT], COL_P_CRATE: PART_PIVOTS[PART_CRATE],
                       COL_P_DOOR: PART_PIVOTS[PART_DOOR]},
    anchor_expected=[n for (n, _) in ANCHOR_LIST] + [n for (n, *_rest) in LIGHT_ANCHORS],
    entry_name="ANCHOR_entry_Watermill", entry_pos=(0.0, -7.0, 0.0),
    trigger_size=TRIGGER_SIZE, path_routes=PATH_ROUTES, walkable_support=WALKABLE_SUPPORT,
    cwalk=C_WALK, vis_extra_part=VIS_EXTRA_PART, motion_tests=MOTION_TESTS, motion_ignore=MOTION_IGNORE,
    area_checks=AREA_CHECKS,
    origin_detail="场景原点=一层大厅地面中心 (0,0,0); ANCHOR_entry_Watermill=(0,-7,0) 位于 z=0 地面层 (S2 规格入口 (0,-7,0), 面朝 +Y); 6 个 PART_ 原点均在轴心/运动基准, COL_PART_* 原点与对应 PART_ 一致; 静态主体/覆盖层/非 PART 碰撞原点在 (0,0,0)",
    floor_checks=[("WI_Floor_L1", 0.0), ("WI_Floor_L2", 7.0), ("WI_Core_Floor", 14.0)],
    export_active="WI_Floor_L1",
    report_intro=[
        "坐标系        : 内部场景独立文件, 直接放在世界原点 (0,0,0) 加载 (不要加外部水车磨坊的 place (32,-14,10.5)); 场景原点=一层大厅地面中心 z=0; 入口 ANCHOR_entry_Watermill 在 Blender (0,-7,0) / glTF (0,0,7), 玩家面朝 +Y (Blender) = -Z (glTF)",
        "空间布局      : L1 长方形大厅 22x16 (x -11..11, y -8..8, z=0, 层高 7), +X 端水轮室 8x8 (x 13..21, y -4..4, 经 2m 厚墙门洞 y±2.2 相连, 地面下行回水槽 4x6 深 1.5); L2 长方形 22x16 (z=7, 层高 7), 东墙 (x 11..12.2) 门洞 y 4.4..7.6 后接东侧室外楼梯间 (x 12.2..23.8, y 1.2..11.0): 折返两跑各 20 级宽 3.0 升 7m 坡度 23.63°, 顶平台 (z=14) 经核心层东侧门洞 (角度 3°..22°) 进入 Core; Core 圆形 Boss 房 内半径 11 (z=14, 净高 10, 天窗半径 3), 中央泥池 r4 低于地面 0.5, 四周 4 处浅泥坑 r1.2",
    ],
    report_body=[
        "可动件 PART_ (原点=轴心/运动基准, 场景局部坐标; 已加 WatermillInt 段避免与外部水车/其他内部场景重名):",
        " - PART_WatermillInt_Wheel          (17, 0, 3.4)      绕 glTF X 轴旋转 (轮面 YZ); 直径 6 宽 2, 16 桨板 8 辐条; 污染时卡住, 净化后转动",
        " - PART_WatermillInt_FloatPlatform  (-8, 0, -6.5)     4x4x0.4 木浮台, 原点=顶面中心; 沿 Blender +Z = glTF +Y 平移, 行程 +13.5m (z -6.5 -> z 7.0 到 L2)",
        " - PART_WatermillInt_PumpWheel      (2.0, 2.5, 8.6)   绕 glTF X 轴旋转; 直径 2.4 宽 1.0, 装在两槽间石水管 (y2.5 z8.6) 上",
        " - PART_WatermillInt_FloatCrate     (6.5, 2.5, 7.2)   1.5m 木箱, 原点=底面中心; 在右槽 Tank_R 内随水位沿 +Z 上升 (满水到顶面 z 10.2 与高台平齐, 行程 +1.5m)",
        " - PART_WatermillInt_Switch         (6.5, 6.0, 10.5)  圆形石盘按钮 (r0.5), 原点=按钮中心; 可下压 Blender -Z = glTF -Y 0.10m",
        " - PART_WatermillInt_Door_Core      (11.7, 6.0, 7.0)  3.2(沿Y) x 0.4(沿X) x 4.5(高) 石质闸门, 原点=底面中心; 沿 Blender +Z = glTF +Y 上提 4.5m (升到 z 11.54..16.0, 上方过 L2 顶板开口)",
        " - COL_PART_WatermillInt_FloatPlatform / _FloatCrate / _Door_Core 原点与对应 PART 一致, 需随 PART 同步碰撞位置",
        "",
        "覆盖层 OVERLAY_* (独立对象, M_Corrupt; 按谜题分组, 污染时显示/净化对应谜题后隐藏):",
        " - 解谜 1 水槽堵塞: OVERLAY_WatermillInt_Sludge_Trough_01, _02(主堵塞 6m), _03 (一层水槽三段淤泥; 冲开后隐藏)",
        " - 水轮/水井: OVERLAY_WatermillInt_Sludge_Wheel (水轮下部三分之一陷泥; 净化后隐藏), OVERLAY_WatermillInt_Sludge_Well (井底淤泥)",
        " - 解谜 2 联动水槽: OVERLAY_WatermillInt_Sludge_Pipe (二层石水管堵塞); 核心门: OVERLAY_WatermillInt_Roots_Door (根须封住二层核心门, 南面/西面 x~11.5)",
        " - Boss 房: OVERLAY_WatermillInt_Sludge_Boss_Pool (中央泥池起伏淤泥, 对应 Boss '泥沼怪')",
        " - 全场: OVERLAY_WatermillInt_Haze_Floor (薄雾层, M_Corrupt alpha 0.28; 不透明度由引擎控制)",
    ],
    report_notes=[
        " - 入口/出口: ANCHOR_entry_Watermill (0,-7,0) 出生面朝 +Y; ANCHOR_exit_trigger_Watermill (0,-7.9,0, size 2.6x1.6x3.2) 出口触发盒。",
        " - 检查点: ANCHOR_checkpoint_Watermill_01 (0,-5.5,0) 一层入口 / _02 (12.6,6,7) 核心门后楼梯底平台 / _03 (8.2,2.3,14) 核心层门内。",
        " - 谜题 1 水槽: ANCHOR_trigger_trough_block_Watermill (1.0,7.2,2.0); 水从进水口 ANCHOR_water_in_Watermill (-10,4,1.8) 沿 +Y 侧墙石槽流向水轮室, 水轮顶部落水点 ANCHOR_water_wheel_in_Watermill (16.4,0,6.2); 冲开 OVERLAY_..._Sludge_Trough_02 后水道贯通。",
        " - 升降水井: 水井 6x6 深 8 (井口 x -11..-5, y -3..3, 井底 z -8), 水位锚点 ANCHOR_water_well_Watermill_0..7 在 (-8,0,z) z=-8..-1 (每米); PART_..._FloatPlatform 顶面从 z -6.5 随水位升到 z 7 (L2 -X 侧, ANCHOR_trigger_lift_top_Watermill (-8,0,7, size 4x4x2.4)); 井壁 8 道亮色刻线。",
        " - 谜题 2 联动水槽: 左槽 Tank_L (x -4.5..-0.5, y 0.5..4.5, 槽口 z 9.5) / 右槽 Tank_R (x 4.5..8.5, y 0.5..4.5, 槽口 z 10.0); 石水管 y 2.5 z 8.6 连接两槽; PART_..._PumpWheel 在管上 x=2.0; 水面基准锚点 ANCHOR_water_tank_l_Watermill (-2.5,2.5,7.2) / ANCHOR_water_tank_r_Watermill (6.5,2.5,7.2); 右槽满水时 PART_..._FloatCrate 升到顶面 z 10.2 与高台 (x 4.5..8.5, y 4.5..7.5, 顶 z 10.2) 平齐; PART_..._Switch 在高台上 (6.5,6.0,10.5), ANCHOR_trigger_switch_Watermill 同位置 size 1.2³; 命中开关 -> 核心门开。",
        " - 核心门: ANCHOR_trigger_door_core_Watermill (9.3,6.0,7, size 2.0x3.2x3.0) 门内 2m; PART_..._Door_Core 位于 L2 东墙 (x 11.7, y 6.0) 上提 4.5m 露出东侧楼梯间: 西跑(南道) x13.8->21.8 y4.6..7.6 z7->10.5; 中歇台 x21.8..23.8 y4.6..8.0 z10.5 (south of y8; north flight y8..11 starts at x23.8); 东跑(北道) x23.8->15.8 y8.0..11.0 z10.5->14.0; 顶平台 x12.2..15.8 y1.2..11.0 z14; 过道 tab x9.3..12.2 y1.0..3.4 z14 经 Core 东侧门洞 (半径 r11..12.2 弧, 角度 3°..22°) 进 Core。",
        " - Boss 房: ANCHOR_enemy_guardian_Watermill_01 (0,0,14); 发光点 ANCHOR_boss_glow_Watermill_01..03 (r=4.8, z=15.2); 演出相机 ANCHOR_cam_Watermill_boss_intro (8.0,3.0,16.5) / ANCHOR_cam_Watermill_boss_end (7.5,-7.5,20.5)。",
        " - 日记: ANCHOR_diary_Watermill_01 (-7.5,5.8,0.7) 一层水槽旁 / ANCHOR_diary_Watermill_02 (5.4,6.9,10.9) 二层高台。",
        " - 动态光: ANCHOR_light_Watermill_01..07 (共 7 个 <=8; extras: color=#RRGGBB, intensity 0..5, radius 米); 一层 2 (入口冷蓝 + 水轮室暖黄引导), 二层 2 (水槽冷青 + 开关暖黄), 核心层 3 (天窗冷白主光 / 池边微弱紫 / Boss 周围偏青)。",
        "",
        "注意事项:",
        " - 独立内部场景: 放在世界原点 (0,0,0) 加载, 不要把外部水车磨坊的 place (32,-14,10.5) 加进来; 场景原点=一层大厅地面中心 z=0。",
        " - 前缀识别: WI_* = 静态可见主体 (35), PART_* = 互动部件 (6), PROP_* = 道具 (8, 单个 <=150 三角面), OVERLAY_* = 污染覆盖层 (9, M_Corrupt), COL_* = 碰撞代理 (12, 线框不渲染), ANCHOR_* = 锚点 (36)。",
        " - COL_* 无材质、不渲染, 仅用于碰撞; 水井口四周有不可见碰撞护栏 (COL_WatermillInt_Well_Rim) 防止玩家掉入; L2 地面碰撞为整块盒体 (浮台开口由引擎/平台碰撞处理); Boss 房地面碰撞为整块盒体 (泥池由引擎/池面逻辑处理)。",
        " - 顶点色 COLOR_0 为线性 RGB, 不要做 sRGB 解码; 所有网格带 UV 与 Col; 无贴图依赖。",
        " - M_Corrupt 的 alpha 用于 OVERLAY_..._Haze_Floor 薄雾; 其余网格不透明; 全部 doubleSided=true。",
        " - 导出不含相机/灯光/预览灯架 (ScenePreview_Rig_Watermill 的 PV_Cam/PV_Sun_Key/PV_Sun_Fill 未导出); 7 个动态光由 ANCHOR_light_* 描述, 由引擎创建; 水面不在模型里, 由引擎按 ANCHOR_water_* 锚点放置。",
    ],
)

# ----------------------------------------------------------------------------- geometry helpers
def add_u_channel_x(g, x0, x1, y0, y1, z_bot, z_rim, wall=0.15, z_inner=None):
    if z_inner is None:
        z_inner = z_bot + 0.2
    poly = [(y0, z_bot), (y1, z_bot), (y1, z_rim), (y1 - wall, z_rim), (y1 - wall, z_inner),
            (y0 + wall, z_inner), (y0 + wall, z_rim), (y0, z_rim)]
    g.add_prism(poly, 'yz', x0, x1)


def add_u_channel_y(g, y0, y1, x0, x1, z_bot, z_rim, wall=0.15, z_inner=None):
    if z_inner is None:
        z_inner = z_bot + 0.2
    poly = [(x0, z_bot), (x1, z_bot), (x1, z_rim), (x1 - wall, z_rim), (x1 - wall, z_inner),
            (x0 + wall, z_inner), (x0 + wall, z_rim), (x0, z_rim)]
    g.add_prism(poly, 'xz', y0, y1)


def sludge_strip(g, x0, x1, yc, zc, n=7, r=0.32, ay=0.12, az=0.12, ph=0.0, sides=5):
    pts = []
    for i in range(n):
        t = i / float(n - 1)
        x = x0 + (x1 - x0) * t
        y = yc + ay * math.sin(t * 6.5 + ph)
        z = zc + az * math.sin(t * 8.0 + ph * 1.7)
        pts.append((x, y, z))
    rads = [r * (0.86 + 0.24 * math.sin(i * 1.3 + ph)) for i in range(n)]
    g.add_tube(pts, rads, sides=sides)


def build(scn):
    cols = {}
    for n in COLS:
        c = bpy.data.collections.new(n)
        scn.collection.children.link(c)
        cols[n] = c
    M_GB = lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))
    body = cols[COL_BODY]

    def B(name, g, plan="1", bevel=0.0, jitter=0.0, seed=SEED, smooth=False):
        return make_obj(name, g, M_GB, body, plan_levels=plan, bevel=bevel, jitter=jitter, seed=seed, smooth=smooth)

    # ================================================================ L1 FLOORS
    g = Geo()
    g.add_box_mm(-5.0, 11.0, -8.0, 8.0, -0.2, 0.0)        # hall main (east of well)
    g.add_box_mm(-11.0, -5.0, 3.0, 8.0, -0.2, 0.0)        # hall NW of well
    g.add_box_mm(-11.0, -5.0, -8.0, -3.0, -0.2, 0.0)      # hall SW of well
    g.add_box_mm(-1.3, 1.3, -8.6, -8.0, -0.2, 0.0)        # south door threshold
    g.add_box_mm(11.0, 13.0, -2.2, 2.2, -0.2, 0.0)        # passage through thick wall
    g.add_box_mm(13.0, 15.0, -4.0, 4.0, -0.2, 0.0)        # chamber west strip
    g.add_box_mm(19.0, 21.0, -4.0, 4.0, -0.2, 0.0)        # chamber east strip
    g.add_box_mm(15.0, 19.0, 3.0, 4.0, -0.2, 0.0)         # chamber north strip
    g.add_box_mm(15.0, 19.0, -4.0, -3.0, -0.2, 0.0)       # chamber south strip
    B("WI_Floor_L1", g, "1")

    # wheel chamber pool (bottom + 4 pit walls, pool hole x 15..19, y -3..3, floor -1.5)
    g = Geo()
    g.add_box_mm(15.0, 19.0, -3.0, 3.0, -1.7, -1.5)
    g.add_box_mm(14.75, 15.0, -3.0, 3.0, -1.5, -0.18)
    g.add_box_mm(19.0, 19.25, -3.0, 3.0, -1.5, -0.18)
    g.add_box_mm(15.0, 19.0, 3.0, 3.25, -1.5, -0.18)
    g.add_box_mm(15.0, 19.0, -3.25, -3.0, -1.5, -0.18)
    B("WI_Chamber_Pool", g, "1")

    # ================================================================ L2 FLOOR (opening for float platform + east door threshold)
    g = Geo()
    g.add_box_mm(-11.0, -10.3, -8.0, 8.0, 6.7, 7.0)
    g.add_box_mm(-5.7, 11.0, -8.0, 8.0, 6.7, 7.0)
    g.add_box_mm(-10.3, -5.7, 2.3, 8.0, 6.7, 7.0)
    g.add_box_mm(-10.3, -5.7, -8.0, -2.3, 6.7, 7.0)
    g.add_box_mm(11.0, 12.2, 4.36, 7.64, 6.7, 7.0)        # door threshold in thick east wall
    B("WI_Floor_L2", g, "2")

    # ================================================================ L1 WALLS
    g = Geo()
    g.add_box_mm(-11.6, -1.3, -8.6, -8.0, 0.0, 7.0)
    g.add_box_mm(1.3, 11.0, -8.6, -8.0, 0.0, 7.0)
    g.add_box_mm(-1.3, 1.3, -8.6, -8.0, 3.2, 7.0)
    g.add_box_mm(-11.6, 11.0, 8.0, 8.6, 0.0, 7.0)
    g.add_box_mm(-11.6, -11.0, -8.6, 8.6, -8.0, 7.0)
    g.add_box_mm(11.0, 13.0, -8.6, -2.2, 0.0, 7.0)
    g.add_box_mm(11.0, 13.0, 2.2, 8.6, 0.0, 7.0)
    g.add_box_mm(11.0, 13.0, -2.2, 2.2, 5.6, 7.0)
    B("WI_Wall_L1", g, "1", bevel=0.04, jitter=0.015, seed=SEED + 1)

    # ================================================================ L2 WALLS z 7..14; east wall thick 1.2 with door gap y 4.36..7.64 (full height)
    g = Geo()
    g.add_box_mm(-11.6, 11.6, -8.6, -8.0, 7.0, 14.0)
    g.add_box_mm(-11.6, 11.6, 8.0, 8.6, 7.0, 14.0)
    g.add_box_mm(-11.6, -11.0, -8.0, 8.0, 7.0, 14.0)
    g.add_box_mm(11.0, 12.2, -8.6, 4.36, 7.0, 14.0)
    g.add_box_mm(11.0, 12.2, 7.64, 8.6, 7.0, 14.0)
    B("WI_Wall_L2", g, "2", bevel=0.04, jitter=0.015, seed=SEED + 2)

    # ================================================================ WHEEL CHAMBER WALLS / ROOF
    g = Geo()
    g.add_box_mm(13.0, 21.6, 4.0, 4.6, 0.0, 7.0)
    g.add_box_mm(13.0, 21.6, -4.6, -4.0, 0.0, 7.0)
    g.add_box_mm(21.0, 21.6, -4.6, 4.6, 0.0, 7.0)
    B("WI_Chamber_Walls", g, "1", bevel=0.04, jitter=0.015, seed=SEED + 3)
    g = Geo()
    g.add_box_mm(13.0, 21.6, -4.6, 4.6, 6.8, 7.0)
    B("WI_Chamber_Roof", g, "1")

    # ================================================================ L2 CEILING (under core floor), hole above rising door
    g = Geo()
    g.add_box_mm(-11.6, 11.6, -8.6, 8.6, 13.2, 13.49)
    o = B("WI_Ceiling_L2", g, "2")
    cg = Geo()
    cg.add_box_mm(11.25, 12.1, 4.2, 7.8, 13.1, 13.6)
    boolean_cut(o, cg)

    # ================================================================ WELL SHAFT
    g = Geo()
    g.add_box_mm(-11.0, -5.0, -3.0, 3.0, -8.2, -8.0)
    g.add_box_mm(-5.25, -5.0, -3.0, 3.0, -8.0, -0.18)
    g.add_box_mm(-11.0, -5.0, 3.0, 3.25, -8.0, -0.18)
    g.add_box_mm(-11.0, -5.0, -3.25, -3.0, -8.0, -0.18)
    B("WI_Well_Shaft", g, "1", jitter=0.01, seed=SEED + 4)

    g = Geo()
    for i in range(8):
        zc = -7.5 + i * 1.0
        g.add_box_mm(-8.45, -7.55, 2.94, 3.0, zc - 0.03, zc + 0.03)
    B("WI_Well_Scales", g, "1")

    g = Geo()
    for (px, py) in ((-10.4, -2.4), (-10.4, 2.4), (-5.6, -2.4), (-5.6, 2.4)):
        g.add_box_mm(px - 0.1, px + 0.1, py - 0.1, py + 0.1, -7.9, 6.65)
    B("WI_Wheel_Guides", g, "1", bevel=0.02, jitter=0.006, seed=SEED + 5)

    # ================================================================ TROUGH / BASIN / SUPPORTS
    g = Geo()
    add_u_channel_x(g, -10.8, 10.8, 6.45, 7.95, 1.0, 2.0, wall=0.15, z_inner=1.2)
    B("WI_Trough", g, "1", bevel=0.02, jitter=0.008, seed=SEED + 6)

    g = Geo()
    add_u_channel_y(g, 3.2, 6.45, -10.8, -9.2, 1.0, 2.0, wall=0.15, z_inner=1.2)
    g.add_box_mm(-10.75, -9.25, 3.25, 6.4, 0.0, 1.0)
    B("WI_Trough_Basin", g, "1", bevel=0.02, jitter=0.008, seed=SEED + 7)

    g = Geo()
    for x in (-8.5, -5.5, -2.5, 0.5, 3.5, 6.5, 9.5):
        g.add_box_mm(x - 0.07, x + 0.07, 6.68, 6.82, 0.0, 1.0)
        g.add_box_mm(x - 0.07, x + 0.07, 7.58, 7.72, 0.0, 1.0)
        g.add_box_mm(x - 0.08, x + 0.08, 6.55, 7.85, 0.88, 1.0)
    B("WI_Trough_Supports", g, "1", bevel=0.02)

    # ================================================================ FLUME
    g = Geo()
    add_u_channel_x(g, 13.0, 16.2, -0.45, 0.45, 6.45, 6.95, wall=0.08, z_inner=6.58)
    B("WI_Flume", g, "1", bevel=0.015)
    g = Geo()
    for x in (13.8, 15.4):
        g.add_box_mm(x - 0.035, x + 0.035, -0.035, 0.035, 6.93, 7.0)
    B("WI_Flume_Rods", g, "1")

    # ================================================================ TANKS / PIPE / HIGH PLATFORM / SWITCH BASE
    g = Geo()
    g.add_box_mm(-4.5, -0.5, 0.5, 4.5, 7.0, 7.2)
    g.add_box_mm(-4.5, -0.5, 0.5, 0.75, 7.2, 9.5)
    g.add_box_mm(-4.5, -0.5, 4.25, 4.5, 7.2, 9.5)
    g.add_box_mm(-4.5, -4.25, 0.75, 4.25, 7.2, 9.5)
    g.add_box_mm(-0.75, -0.5, 0.75, 4.25, 7.2, 9.5)
    B("WI_Tank_L", g, "2", bevel=0.03, jitter=0.01, seed=SEED + 8)

    g = Geo()
    g.add_box_mm(4.5, 8.5, 0.5, 4.5, 7.0, 7.2)
    g.add_box_mm(4.5, 8.5, 0.5, 0.75, 7.2, 10.0)
    g.add_box_mm(4.5, 8.5, 4.25, 4.5, 7.2, 10.0)
    g.add_box_mm(4.5, 4.75, 0.75, 4.25, 7.2, 10.0)
    g.add_box_mm(8.25, 8.5, 0.75, 4.25, 7.2, 10.0)
    B("WI_Tank_R", g, "2", bevel=0.03, jitter=0.01, seed=SEED + 9)

    g = Geo()
    g.add_cyl((2.0, 2.5, 8.6), (1, 0, 0), 0.30, 5.0, 10)
    g.add_cyl((0.2, 2.5, 8.6), (1, 0, 0), 0.38, 0.16, 10)
    g.add_cyl((3.8, 2.5, 8.6), (1, 0, 0), 0.38, 0.16, 10)
    B("WI_Pipe", g, "2")

    g = Geo()
    g.add_box_mm(4.5, 8.5, 4.5, 7.5, 7.0, 10.2)
    g.add_box_mm(4.35, 8.65, 4.35, 7.65, 10.0, 10.2)
    B("WI_HighPlatform", g, "2", bevel=0.03, jitter=0.01, seed=SEED + 10)

    g = Geo()
    g.add_box_mm(5.9, 7.1, 5.4, 6.6, 10.2, 10.24)
    g.add_box_mm(6.1, 6.9, 5.6, 6.4, 10.22, 10.36) if False else None
    B("WI_SwitchBase", g, "2")

    # door frame on hall side of east door (in front of door, hall interior x 10.72..11.0)
    g = Geo()
    g.add_box_mm(10.72, 11.0, 4.12, 4.4, 7.0, 11.9)
    g.add_box_mm(10.72, 11.0, 7.6, 7.88, 7.0, 11.9)
    g.add_box_mm(10.72, 11.0, 4.12, 7.88, 11.5, 11.9)
    B("WI_DoorFrame_Core", g, "2", bevel=0.03)

    # ================================================================ STAIRS (east stairwell: bottom landing -> +X flight -> mid landing -> -X flight -> top landing + tab)
    g = Geo()
    g.add_box_mm(12.2, 13.8, 4.4, 7.6, 6.7, 7.0)                     # bottom landing (behind door)
    for i in range(20):                                            # flight 1 ascending +X
        xa = 13.8 + 0.4 * i
        top = 7.0 + 0.175 * (i + 1)
        g.add_box_mm(xa, xa + 0.4, 4.6, 7.6, max(7.0, top - 0.45), top)
    g.add_box_mm(21.8, 23.8, 4.6, 8.0, 10.2, 10.5)                 # mid landing (stops at y=8 so flight 2 is not built over it)
    for i in range(20):                                            # flight 2 ascending -X
        xb = 23.8 - 0.4 * i
        top = 10.5 + 0.175 * (i + 1)
        g.add_box_mm(xb - 0.4, xb, 8.0, 11.0, top - 0.45, top)
    g.add_box_mm(12.2, 15.8, 1.2, 11.0, 13.7, 14.0)                # top landing
    g.add_box_mm(9.3, 12.2, 1.0, 3.4, 13.7, 14.0)                  # tab through core doorway into core
    B("WI_Stairs", g, "2,3")

    g = Geo()
    g.add_box_mm(12.2, 24.2, 0.8, 1.2, 7.0, 14.2)
    g.add_box_mm(12.2, 24.2, 11.0, 11.4, 7.0, 14.2)
    g.add_box_mm(23.8, 24.2, 0.8, 11.4, 7.0, 14.4)
    g.add_box_mm(14.0, 21.8, 7.6, 8.0, 7.0, 11.4)
    g.add_box_mm(12.2, 13.9, 4.1, 4.4, 7.0, 8.2)
    g.add_box_mm(12.2, 13.9, 7.6, 7.9, 7.0, 8.2)
    B("WI_Stair_Annex", g, "2,3", bevel=0.03, jitter=0.01, seed=SEED + 11)

    # ================================================================ CORE (z 14, r 11, height 10; doorway gap angles 3..22)
    g = Geo()
    g.add_arc_ring(4.0, 11.0, 13.5, 14.0, 0.0, 360.0, 32, closed=True)
    o = B("WI_Core_Floor", g, "3")
    cg = Geo()
    cg.add_box_mm(9.3, 12.2, 1.0, 3.4, 13.3, 14.2)
    boolean_cut(o, cg)

    g = Geo()
    g.add_disc(0.0, 0.0, 13.2, 13.5, 4.0, 24)
    B("WI_Core_PoolBottom", g, "3")

    g = Geo()
    g.add_arc_ring(10.6, 11.0, 14.0, 14.4, 22.0, 360.0 + 3.0, 24)
    B("WI_Core_Rim", g, "3", bevel=0.03)

    g = Geo()
    g.add_arc_ring(11.0, 12.2, 14.0, 24.0, 22.0, 360.0 + 3.0, 28)
    B("WI_Core_Walls", g, "3", bevel=0.04, jitter=0.015, seed=SEED + 12)

    g = Geo()
    g.add_arc_ring(3.0, 12.2, 23.6, 24.0, 0.0, 360.0, 24, closed=True)
    g.add_arc_ring(3.0, 3.4, 23.3, 24.0, 0.0, 360.0, 24, closed=True)
    B("WI_Core_Ceiling", g, "3")

    g = Geo()
    for ang in (60.0, 150.0, 210.0, 330.0):
        rad = math.radians(ang)
        g.add_box((10.72 * math.cos(rad), 10.72 * math.sin(rad), 19.0), (0.5, 0.8, 10.0),
                  rot=Matrix.Rotation(rad, 3, 'Z'))
    B("WI_Core_Ribs", g, "3", bevel=0.03, jitter=0.008, seed=SEED + 13)

    g = Geo()
    for ang in (90.0, 180.0):
        rad = math.radians(ang)
        g.add_box((10.88 * math.cos(rad), 10.88 * math.sin(rad), 17.2), (0.22, 1.7, 3.2),
                  rot=Matrix.Rotation(rad, 3, 'Z'))
    B("WI_Core_Reliefs", g, "3", bevel=0.02)

    g = Geo()
    for (px, py) in ((4.95, 4.95), (-4.95, 4.95), (4.95, -4.95), (-4.95, -4.95)):
        g.add_disc(px, py, 14.0, 14.025, 1.2, 12)
    B("WI_Core_MudPits", g, "3")

    # ================================================================ ENTRY FRAME + WINDOWS
    g = Geo()
    g.add_box_mm(-1.55, -1.3, -8.25, -7.9, 0.0, 3.45)
    g.add_box_mm(1.3, 1.55, -8.25, -7.9, 0.0, 3.45)
    g.add_box_mm(-1.55, 1.55, -8.25, -7.9, 3.2, 3.45)
    B("WI_Entry_Frame", g, "1", bevel=0.03)

    g_pane = Geo()
    g_frame = Geo()

    def add_window(px, py, pz, axis, w=0.4, h=2.2, out=1):
        if axis == 'y':
            g_pane.add_box_mm(px - w / 2.0, px + w / 2.0, py - 0.02, py + 0.02, pz - h / 2.0, pz + h / 2.0)
            fy = py + 0.05 * out
            for sgn in (-1, 1):
                g_frame.add_box_mm(px + sgn * (w / 2.0 + 0.07) - 0.06, px + sgn * (w / 2.0 + 0.07) + 0.06,
                                   fy - 0.12, fy + 0.12, pz - h / 2.0 - 0.12, pz + h / 2.0 + 0.12)
            g_frame.add_box_mm(px - w / 2.0 - 0.2, px + w / 2.0 + 0.2, fy - 0.13, fy + 0.13, pz - h / 2.0 - 0.15, pz - h / 2.0 - 0.03)
            g_frame.add_box_mm(px - w / 2.0 - 0.2, px + w / 2.0 + 0.2, fy - 0.13, fy + 0.13, pz + h / 2.0 + 0.03, pz + h / 2.0 + 0.15)
            g_frame.add_box_mm(px - 0.025, px + 0.025, fy - 0.05, fy + 0.05, pz - h / 2.0, pz + h / 2.0)
        else:
            g_pane.add_box_mm(px - 0.02, px + 0.02, py - w / 2.0, py + w / 2.0, pz - h / 2.0, pz + h / 2.0)
            fx = px + 0.05 * out
            for sgn in (-1, 1):
                g_frame.add_box_mm(fx - 0.12, fx + 0.12, py + sgn * (w / 2.0 + 0.07) - 0.06, py + sgn * (w / 2.0 + 0.07) + 0.06,
                                   pz - h / 2.0 - 0.12, pz + h / 2.0 + 0.12)
            g_frame.add_box_mm(fx - 0.13, fx + 0.13, py - w / 2.0 - 0.2, py + w / 2.0 + 0.2, pz - h / 2.0 - 0.15, pz - h / 2.0 - 0.03)
            g_frame.add_box_mm(fx - 0.13, fx + 0.13, py - w / 2.0 - 0.2, py + w / 2.0 + 0.2, pz + h / 2.0 + 0.03, pz + h / 2.0 + 0.15)
            g_frame.add_box_mm(fx - 0.05, fx + 0.05, py - 0.025, py + 0.025, pz - h / 2.0, pz + h / 2.0)

    add_window(-6.6, 7.97, 4.6, 'y', out=-1)
    add_window(3.4, 7.97, 4.6, 'y', out=-1)
    add_window(-6.0, -7.97, 10.6, 'y', out=1)
    add_window(6.0, -7.97, 10.6, 'y', out=1)
    add_window(20.97, -3.4, 5.2, 'x', out=-1, w=0.5, h=1.6)
    add_window(20.97, 3.4, 5.2, 'x', out=-1, w=0.5, h=1.6)
    B("WI_Win_Panes", g_pane, "1,2")
    B("WI_Win_Frames", g_frame, "1,2", bevel=0.02)

    return cols

# ----------------------------------------------------------------------------- PART / PROP builders
def build_parts(cols):
    col = cols[COL_PART]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    g = Geo()
    for k in range(16):
        a = 2 * math.pi * k / 16.0
        c = (17.0, 2.5 * math.cos(a), 3.4 + 2.5 * math.sin(a))
        g.add_box(c, (2.0, 0.8, 0.12), rot=Matrix.Rotation(a, 3, 'X'))
    for k in range(8):
        a = 2 * math.pi * k / 8.0
        g.add_box((17.0, 1.55 * math.cos(a), 3.4 + 1.55 * math.sin(a)), (0.16, 2.32, 0.20),
                  rot=Matrix.Rotation(a, 3, 'X'))
    for xx in (16.08, 17.92):
        g.add_ring_tube((xx, 0.0, 3.4), 2.75, 0.13, segs=16, sides=4, axis='x', closed=True)
    g.add_cyl((17.0, 0.0, 3.4), (1, 0, 0), 0.45, 2.1, 12)
    g.add_cyl((18.0, 0.0, 3.4), (1, 0, 0), 0.20, 5.2, 10)
    make_obj(PART_WHEEL, g, M_GB, col, origin=PART_PIVOTS[PART_WHEEL], plan_levels="1")

    g = Geo()
    for i in range(5):
        y0 = -2.0 + i * 0.8 + 0.02
        y1 = -2.0 + (i + 1) * 0.8 - 0.02
        g.add_box_mm(-10.0, -6.0, y0, y1, -6.82, -6.5)
    for yb in (-1.7, 0.0, 1.7):
        g.add_box_mm(-10.0, -6.0, yb - 0.08, yb + 0.08, -6.9, -6.82)
    for xb in (-9.85, -6.15):
        g.add_box_mm(xb - 0.06, xb + 0.06, -2.0, 2.0, -6.9, -6.82)
    for (px, py) in ((-9.85, -1.85), (-9.85, 1.85), (-6.15, -1.85), (-6.15, 1.85)):
        g.add_box_mm(px - 0.15, px + 0.15, py - 0.15, py + 0.15, -6.95, -6.49)
    make_obj(PART_FLOAT, g, M_GB, col, origin=PART_PIVOTS[PART_FLOAT], plan_levels="1,2")

    g = Geo()
    g.add_ring_tube((2.0, 2.5, 8.6), 1.08, 0.07, segs=14, sides=4, axis='x', closed=True)
    for k in range(8):
        a = 2 * math.pi * k / 8.0
        g.add_box((2.0, 2.5 + 0.78 * math.cos(a), 8.6 + 0.78 * math.sin(a)), (0.90, 0.62, 0.08),
                  rot=Matrix.Rotation(a, 3, 'X'))
        g.add_box((2.0, 2.5 + 0.52 * math.cos(a), 8.6 + 0.52 * math.sin(a)), (0.07, 0.95, 0.07),
                  rot=Matrix.Rotation(a, 3, 'X'))
    g.add_cyl((2.0, 2.5, 8.6), (1, 0, 0), 0.17, 1.10, 12)
    g.add_cyl((2.0, 2.5, 8.6), (1, 0, 0), 0.08, 4.6, 8)
    make_obj(PART_PUMP, g, M_GB, col, origin=PART_PIVOTS[PART_PUMP], plan_levels="2")

    g = Geo()
    g.add_box_mm(-0.75, 0.75, -0.75, 0.75, 0.05, 1.5)
    g.add_box_mm(-0.78, 0.78, -0.78, 0.78, 0.17, 0.31)
    g.add_box_mm(-0.78, 0.78, -0.78, 0.78, 1.29, 1.43)
    for (sx, sy) in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
        x0, x1 = sorted((0.6 * sx, 0.78 * sx))
        y0, y1 = sorted((0.6 * sy, 0.78 * sy))
        g.add_box_mm(x0, x1, y0, y1, 0.05, 1.5)
    make_obj(PART_CRATE, g, M_GB, col, origin=PART_PIVOTS[PART_CRATE], plan_levels="2", local=True)

    g = Geo()
    g.add_cyl_mm(0.0, 0.0, -0.15, 0.15, 0.50, 14)
    g.add_cyl_mm(0.0, 0.0, 0.15, 0.21, 0.22, 10)
    make_obj(PART_SWITCH, g, M_GB, col, origin=PART_PIVOTS[PART_SWITCH], plan_levels="2", local=True)

    # door: local X thickness 0.4, Y width 3.2, Z height 4.5 (starts 0.04 above origin bottom)
    g = Geo()
    g.add_box_mm(-0.2, 0.2, -1.6, 1.6, 0.04, 4.5)
    g.add_cyl((-0.23, 0.0, 3.2), (1, 0, 0), 0.55, 0.06, 14)
    for by in (-0.5, 0.0, 0.5):
        g.add_box_mm(-0.24, -0.2, by - 0.06, by + 0.06, 0.7, 2.3)
    make_obj(PART_DOOR, g, M_GB, col, origin=DOOR_PIVOT, plan_levels="2,3", local=True)


def _add_sack(g, cx, cy, cz, scale=1.0):
    prof = [(0.0, 0.0), (0.26, 0.0), (0.36, 0.10), (0.40, 0.28), (0.34, 0.50), (0.20, 0.66), (0.10, 0.74), (0.0, 0.76)]
    if abs(scale - 1.0) > 1e-6:
        prof = [(r * scale, z * scale) for (r, z) in prof]
    g.add_lathe(prof, cx=cx, cy=cy, segs=8)


def _add_barrel(g, cx, cy, cz, scale=1.0):
    prof = [(0.0, 0.0), (0.34, 0.0), (0.38, 0.14), (0.42, 0.45), (0.38, 0.76), (0.34, 0.90), (0.0, 0.90)]
    if abs(scale - 1.0) > 1e-6:
        prof = [(r * scale, z * scale) for (r, z) in prof]
    g.add_lathe(prof, cx=cx, cy=cy, segs=10)


def build_props(cols):
    col = cols[COL_PROP]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))
    for name, (cx, cy, cz, sc) in (
            ("PROP_WatermillInt_Sack_01", (-9.7, -6.3, 0.0, 1.0)),
            ("PROP_WatermillInt_Sack_02", (-9.0, -6.8, 0.0, 0.9)),
            ("PROP_WatermillInt_Sack_03", (-10.1, -5.5, 0.0, 1.05))):
        g = Geo()
        _add_sack(g, cx, cy, 0.0, sc)
        make_obj(name, g, M_GB, col, plan_levels="1", jitter=0.01, seed=SEED + int(abs(cx) * 13 + abs(cy) * 7))
    for name, (cx, cy, cz, sc) in (
            ("PROP_WatermillInt_Barrel_01", (-9.5, 1.5, 0.0, 1.0)),
            ("PROP_WatermillInt_Barrel_02", (9.5, 6.4, 7.0, 1.0)),
            ("PROP_WatermillInt_Barrel_03", (10.0, 5.3, 7.0, 0.92))):
        g = Geo()
        _add_barrel(g, cx, cy, cz, sc)
        make_obj(name, g, M_GB, col, plan_levels="1" if cz < 1 else "2", jitter=0.008, seed=SEED + int(abs(cx) * 11 + abs(cy) * 5))
    g = Geo()
    hull = [(-0.55, -1.5), (-0.62, -1.2), (-0.62, 0.9), (-0.4, 1.5), (0.4, 1.5), (0.62, 0.9), (0.62, -1.2), (0.55, -1.5)]
    cx0, cy0 = 9.2, -5.4
    hullw = [(cx0 + p[0], cy0 + p[1]) for p in hull]
    g.add_prism(hullw, 'xy', 0.0, 0.52)
    g.add_box_mm(cx0 - 0.16, cx0 + 0.16, cy0 - 1.45, cy0 + 1.45, 0.52, 0.62)
    make_obj("PROP_WatermillInt_Boat", g, M_GB, col, plan_levels="1", jitter=0.01, seed=SEED + 31)
    g = Geo()
    for yy in (-6.15, -5.55):
        g.add_box_mm(-10.90, -10.83, yy - 0.035, yy + 0.035, 0.0, 2.7)
    for i in range(6):
        zc = 0.3 + i * 0.42
        g.add_box_mm(-10.89, -10.84, -6.12, -5.58, zc - 0.03, zc + 0.03)
    make_obj("PROP_WatermillInt_Ladder", g, M_GB, col, plan_levels="1")


# ----------------------------------------------------------------------------- overlay builders
def build_overlay(cols):
    col = cols[COL_OV]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    def O(name, g, plan="1", jitter=0.0, seed=SEED):
        return make_obj(name, g, M_GB, col, plan_levels=plan, jitter=jitter, seed=seed)

    for name, x0, x1, n, ph, sd in ((OV_SLUDGE_T1, -8.5, -5.5, 7, 0.4, 91), (OV_SLUDGE_T2, -1.5, 4.5, 13, 1.7, 92),
                                    (OV_SLUDGE_T3, 5.5, 8.5, 7, 3.1, 93)):
        g = Geo()
        sludge_strip(g, x0, x1, 7.05, 1.50, n=n, r=0.34, ay=0.10, az=0.10, ph=ph)
        sludge_strip(g, x0, x1, 7.35, 1.52, n=n, r=0.32, ay=0.10, az=0.12, ph=ph + 2.0)
        if name == OV_SLUDGE_T2:
            sludge_strip(g, x0, x1, 7.20, 1.60, n=n, r=0.30, ay=0.08, az=0.14, ph=ph + 4.0)
        O(name, g, "1", jitter=0.012, seed=SEED + sd)

    g = Geo()
    for (xx, rr, r0) in ((16.42, 3.10, 0.34), (17.0, 3.10, 0.36), (17.58, 3.10, 0.34)):
        pts = []
        for i in range(9):
            t = i / 8.0
            a = math.radians(200.0 + t * 140.0)
            pts.append((xx, rr * math.cos(a), 3.4 + rr * math.sin(a)))
        g.add_tube(pts, r0, sides=4)
    sludge_strip(g, 15.3, 18.7, -1.4, -1.15, n=7, r=0.42, ay=0.25, az=0.08, ph=0.8)
    sludge_strip(g, 15.3, 18.7, 1.4, -1.2, n=7, r=0.40, ay=0.2, az=0.08, ph=2.2)
    O(OV_SLUDGE_WHEEL, g, "1", jitter=0.012, seed=SEED + 94)

    g = Geo()
    g.add_box_mm(-10.8, -5.2, -2.8, 2.8, -8.0, -7.66)
    sludge_strip(g, -10.6, -5.4, -1.4, -7.45, n=8, r=0.34, ay=0.35, az=0.10, ph=0.5)
    sludge_strip(g, -10.6, -5.4, 1.2, -7.48, n=8, r=0.32, ay=0.30, az=0.10, ph=2.4)
    sludge_strip(g, -10.6, -5.4, 0.0, -7.42, n=8, r=0.30, ay=0.20, az=0.10, ph=4.1)
    O(OV_SLUDGE_WELL, g, "1", jitter=0.015, seed=SEED + 95)

    g = Geo()
    for (yc, zc, ph, rr) in ((2.42, 8.68, 0.3, 0.40), (2.58, 8.54, 1.9, 0.38), (2.5, 8.66, 3.4, 0.42)):
        pts = []
        for i in range(8):
            t = i / 7.0
            pts.append((0.9 + t * 2.4, yc + 0.09 * math.sin(t * 7.0 + ph), zc + 0.09 * math.cos(t * 6.0 + ph)))
        g.add_tube(pts, [rr * (0.85 + 0.25 * math.sin(i * 1.2 + ph)) for i in range(8)], sides=5)
    O(OV_SLUDGE_PIPE, g, "2", jitter=0.01, seed=SEED + 96)

    # roots on hall-facing (-X) side of east door (door front x=11.5, y 4.4..7.6, z 7..11.5)
    g = Geo()
    root_defs = [
        ([(11.42, 4.9, 7.1), (11.38, 5.2, 8.4), (11.42, 4.8, 9.9), (11.38, 5.3, 11.35)], 0.14),
        ([(11.42, 7.1, 7.1), (11.36, 6.9, 8.6), (11.40, 7.2, 9.8), (11.38, 6.9, 11.3)], 0.13),
        ([(11.46, 4.45, 7.3), (11.40, 5.4, 8.3), (11.40, 6.3, 9.2), (11.46, 7.45, 10.4)], 0.12),
        ([(11.46, 7.55, 7.5), (11.40, 6.8, 8.7), (11.40, 5.9, 9.6), (11.46, 4.6, 10.8)], 0.12),
        ([(11.34, 5.0, 9.0), (11.32, 6.0, 9.25), (11.34, 7.0, 9.05)], 0.11),
    ]
    for pts, r0 in root_defs:
        g.add_tube(pts, [r0 * (1.0 - 0.35 * i / max(1, len(pts) - 1)) for i in range(len(pts))], sides=4)
    O(OV_ROOTS_DOOR, g, "2", jitter=0.012, seed=SEED + 97)

    g = Geo()
    g.add_disc(0.0, 0.0, 13.5, 13.72, 3.92, 18)
    for k in range(6):
        a = k * math.pi / 3.0 + 0.3
        pts = []
        for i in range(8):
            t = i / 7.0
            rr = 0.35 + t * 3.35
            aa = a + 0.25 * math.sin(t * 3.4 + k)
            pts.append((rr * math.cos(aa), rr * math.sin(aa), 13.84 + 0.10 * math.sin(t * 7.0 + k * 1.3)))
        g.add_tube(pts, [0.30 - 0.10 * (i / 7.0) for i in range(8)], sides=4)
    for (rr, ph) in ((1.6, 0.5), (2.85, 2.1)):
        pts = []
        for i in range(16):
            a = 2 * math.pi * i / 16.0
            pts.append((rr * math.cos(a), rr * math.sin(a), 13.86 + 0.07 * math.sin(a * 5.0 + ph)))
        g.add_tube(pts, 0.16, sides=4, closed=True)
    O(OV_SLUDGE_BOSS, g, "3", jitter=0.012, seed=SEED + 98)

    g = Geo()
    g.add_box_mm(-11.0, 11.0, -8.0, 8.0, 0.02, 0.06)
    g.add_box_mm(-11.0, 11.0, -8.0, 8.0, 7.02, 7.06)
    g.add_disc(0.0, 0.0, 14.02, 14.06, 10.8, 16)
    O(OV_HAZE, g, "1,2,3")


# ----------------------------------------------------------------------------- collision builders
def build_collision(cols):
    col = cols[COL_COL]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))
    objs = {}

    def finish(name, g, origin=(0.0, 0.0, 0.0), plan=PLAN_ALL):
        ob = make_obj(name, g, None, col, origin=origin, plan_levels=plan)
        ob.display_type = 'WIRE'
        ob.hide_render = True
        me = ob.data
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32)
        rgba[:, :3] = 0.55
        attr.data.foreach_set("color", rgba.ravel())
        me.color_attributes.active_color = attr
        objs[name] = ob
        return ob

    g = Geo()
    g.add_box_mm(-5.0, 11.0, -8.0, 8.0, -0.2, 0.0)
    g.add_box_mm(-11.0, -5.0, 3.0, 8.0, -0.2, 0.0)
    g.add_box_mm(-11.0, -5.0, -8.0, -3.0, -0.2, 0.0)
    g.add_box_mm(11.0, 13.0, -2.2, 2.2, -0.2, 0.0)
    g.add_box_mm(13.0, 21.0, -4.0, 4.0, -0.2, 0.0)
    finish(COL_F1, g, plan="1")

    g = Geo()
    g.add_box_mm(-11.0, 12.2, -8.0, 8.0, 6.7, 7.0)
    finish(COL_F2, g, plan="2")

    g = Geo()
    g.add_box_mm(-11.0, 11.0, -11.0, 11.0, 13.5, 14.0)
    finish(COL_FC, g, plan="3")

    g = Geo()
    g.add_box_mm(-11.6, -1.3, -8.6, -8.0, 0.0, 7.0)
    g.add_box_mm(1.3, 11.0, -8.6, -8.0, 0.0, 7.0)
    g.add_box_mm(11.0, 13.0, -8.6, -2.2, 0.0, 7.0)
    g.add_box_mm(11.0, 13.0, 2.2, 8.6, 0.0, 7.0)
    g.add_box_mm(-11.6, -11.0, -8.6, 8.6, 0.0, 7.0)
    g.add_box_mm(13.0, 21.6, 4.0, 4.6, 0.0, 7.0)
    g.add_box_mm(13.0, 21.6, -4.6, -4.0, 0.0, 7.0)
    g.add_box_mm(21.0, 21.6, -4.6, 4.6, 0.0, 7.0)
    g.add_box_mm(-10.8, 10.8, 6.45, 7.95, 0.0, 2.0)
    finish(COL_WALL, g, plan="1")

    # stairs: bottom landing, flight1 ramp, mid landing, flight2 ramp, top landing, tab
    g = Geo()
    g.add_box_mm(12.2, 13.8, 4.4, 7.6, 6.7, 7.0)
    g.add_ramp_x(4.6, 7.6, 13.8, 21.8, 7.0875, 10.5875, thick=0.24)
    g.add_box_mm(21.8, 23.8, 4.6, 8.0, 10.2, 10.5)
    g.add_ramp_x(8.0, 11.0, 23.8, 15.8, 10.5875, 14.0875, thick=0.24)
    g.add_box_mm(12.2, 15.8, 1.2, 11.0, 13.7, 14.0)
    g.add_box_mm(9.3, 12.2, 1.0, 3.4, 13.7, 14.0)
    finish(COL_STAIRS, g, plan="2,3")

    g = Geo(); g.add_box_mm(-4.5, -0.5, 0.5, 4.5, 7.0, 9.5)
    finish(COL_TANK_L, g, plan="2")
    g = Geo(); g.add_box_mm(4.5, 8.5, 0.5, 4.5, 7.0, 10.0)
    finish(COL_TANK_R, g, plan="2")
    g = Geo(); g.add_box_mm(4.5, 8.5, 4.5, 7.5, 7.0, 10.2)
    finish(COL_HIGH, g, plan="2")

    g = Geo()
    g.add_box_mm(-5.0, -4.7, -3.0, 3.0, 0.0, 0.4)
    g.add_box_mm(-11.0, -5.0, 3.0, 3.3, 0.0, 0.4)
    g.add_box_mm(-11.0, -5.0, -3.3, -3.0, 0.0, 0.4)
    finish(COL_WELL, g, plan="1")

    g = Geo(); g.add_box_mm(-2.0, 2.0, -2.0, 2.0, -0.4, 0.0)
    finish(COL_P_FLOAT, g, origin=PART_PIVOTS[PART_FLOAT], plan="1,2")
    g = Geo(); g.add_box_mm(-0.75, 0.75, -0.75, 0.75, 0.0, 1.5)
    finish(COL_P_CRATE, g, origin=PART_PIVOTS[PART_CRATE], plan="2")
    g = Geo(); g.add_box_mm(-0.2, 0.2, -1.6, 1.6, 0.04, 4.5)
    finish(COL_P_DOOR, g, origin=DOOR_PIVOT, plan="2,3")
    return objs

# ----------------------------------------------------------------------------- anchors
def build_anchors(cols, scn):
    col = cols[COL_ANC]
    for name, loc in ANCHOR_LIST:
        props = None
        rot = None
        if name in TRIGGER_SIZE:
            props = {"size": list(TRIGGER_SIZE[name])}
        if name in CAM_TARGETS:
            rot = aim_rot(loc, CAM_TARGETS[name])
        make_empty(name, loc, col, props=props, rot=rot)
    for (name, loc, color, intensity, radius) in LIGHT_ANCHORS:
        make_empty(name, loc, col, props={"color": color, "intensity": float(intensity), "radius": float(radius)})


# ----------------------------------------------------------------------------- materials / painting
WOOD_NAMES = {"WI_Trough_Supports", "WI_Flume", "WI_Wheel_Guides", PART_WHEEL, PART_FLOAT, PART_PUMP, PART_CRATE}
ACCENT_NAMES = {"WI_Flume_Rods", "WI_Well_Scales", PART_SWITCH}


def role_for(name):
    if name.startswith("OVERLAY_"):
        return "corrupt"
    if name.startswith("PROP_"):
        return "wood"
    if name in ACCENT_NAMES:
        return "accent"
    if name in WOOD_NAMES:
        return "wood"
    return "stone"


def assign_materials(scn):
    print("\n=== %s 材质分配 ===" % TAG)
    roles = {}
    for cn in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cn)
        if not col:
            continue
        for ob in col.objects:
            if ob.type == 'MESH':
                roles[ob.name] = role_for(ob.name)
    lib.assign_materials([COL_BODY, COL_PART, COL_PROP, COL_OV], roles,
                         [("stone", "M_Stone"), ("wood", "M_Wood"), ("accent", "M_Accent"), ("corrupt", "M_Corrupt")])


def _base_floor(name):
    if name.startswith("PROP_"):
        return 7.0 if name in ("PROP_WatermillInt_Barrel_02", "PROP_WatermillInt_Barrel_03") else 0.0
    if name.startswith("PART_"):
        if name in (PART_PUMP, PART_CRATE, PART_SWITCH, PART_DOOR):
            return 7.0
        if name == PART_FLOAT:
            return -6.5
        return 0.0
    if name.startswith("OVERLAY_"):
        if name in (OV_SLUDGE_PIPE, OV_ROOTS_DOOR):
            return 7.0
        if name == OV_SLUDGE_BOSS:
            return 14.0
        if name == OV_SLUDGE_WELL:
            return -8.0
        return 0.0
    if "Core" in name:
        return 14.0
    if name in ("WI_Stairs", "WI_Stair_Annex"):
        return 7.0
    if ("L2" in name) or ("Tank" in name) or name in ("WI_Pipe", "WI_HighPlatform", "WI_SwitchBase", "WI_DoorFrame_Core"):
        return 7.0
    return 0.0


def _paint_object(ob):
    me = ob.data
    if len(me.polygons) == 0:
        return
    A = lib.paint_arrays(ob)
    name = A['name']
    role = role_for(name)
    base_z = _base_floor(name)
    zrel = A['z'] - base_z
    x, y, z = A['x'], A['y'], A['z']
    fr, up, down = A['fr'], A['up'], A['down']
    seed = A['seed']
    alpha = None

    if name.startswith("OVERLAY_"):
        rgb, alpha = lib.col_corrupt(A, name, zrel, alpha_val=0.28)
    elif role == "stone":
        if name == "WI_Win_Panes":
            dark = hex2lin('#141C26')
            cool = hex2lin('#344A62')
            s = sinnoise(x * 0.6, y * 0.6, z * 0.8, seed)
            rgb = dark[None, :] * (0.75 + 0.45 * s[:, None]) + cool[None, :] * (0.22 * s[:, None])
        elif name == "WI_Core_MudPits":
            base = hex2lin('#3C362A')
            s = sinnoise(x * 2.2, y * 2.2, z * 2.0, seed)
            rgb = base[None, :] * (0.72 + 0.45 * s[:, None])
        elif name in ("WI_Core_PoolBottom", "WI_Chamber_Pool"):
            base = hex2lin('#4A4E45')
            s = sinnoise(x * 1.4, y * 1.4, z * 2.0, seed)
            rgb = base[None, :] * (0.74 + 0.42 * s[:, None])
            rgb *= (1.0 + 0.10 * up - 0.16 * down)[:, None]
        else:
            base_hex, moss_hex, flat = '#8B8579', '#4F6445', False
            if ("Core" in name) or ("_L3" in name):
                base_hex, moss_hex = '#7C7684', '#4A6A5A'
                if name in ("WI_Core_Floor", "WI_Core_PoolBottom"):
                    flat = True
            if "Floor" in name:
                base_hex, flat = '#8E897D', True
            if name in ("WI_Tank_L", "WI_Tank_R", "WI_HighPlatform", "WI_SwitchBase", "WI_Pipe"):
                base_hex, moss_hex = '#82887F', '#3F6A62'
            if name == "WI_Core_Reliefs":
                base_hex, moss_hex = '#999488', '#4F6E5C'
            if name in ("WI_Trough", "WI_Trough_Basin", "WI_Entry_Frame", "WI_DoorFrame_Core", "WI_Core_Rim"):
                base_hex, moss_hex = '#8F8B80', '#3F6656'
            if name == "WI_Well_Shaft":
                base_hex, moss_hex = '#6F7468', '#3C6158'
            rgb = lib.col_stone(A, base_hex, zrel, seed, flat=flat, moss_hex=moss_hex)
            if name in ("WI_Trough", "WI_Trough_Basin"):
                inner = (np.abs(y - 7.2) < 0.62) & (z < 1.95) & (x > -10.65) & (x < 10.65)
                rgb = np.where(inner[:, None], rgb * 0.80 + hex2lin('#2D4A44')[None, :] * 0.20, rgb)
    elif role == "wood":
        if name.startswith("PROP_WatermillInt_Sack"):
            dark = hex2lin('#7C6442')
            light = hex2lin('#CDB183')
            t = np.clip(0.5 + 0.30 * np.sin((x * 1.1 + y * 1.1 + z * 3.4) * 3.0 + seed * 0.1) + 0.22 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rgb *= (1.0 + 0.10 * up - 0.14 * down)[:, None]
        elif name.startswith("PROP_WatermillInt_Barrel"):
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#4B321D', light_hex='#8E633D')
            band = ((zrel % 0.9) < 0.12) | ((zrel % 0.9) > 0.78)
            rgb = np.where(band[:, None], hex2lin('#474C55')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
        elif name == "PROP_WatermillInt_Boat":
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#33251A', light_hex='#7A5A3A')
            rgb *= (0.86 + 0.22 * np.clip(zrel / 0.6, 0, 1))[:, None]
        elif name == "PROP_WatermillInt_Ladder":
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#5A3D24', light_hex='#A47A4F', coord_mode='z')
        else:
            cm = 'z' if name in ("WI_Trough_Supports",) else ('x' if name in ("WI_Flume", PART_FLOAT) else 'default')
            rgb = lib.col_wood(A, name, zrel, seed, coord_mode=cm)
            if name == PART_CRATE:
                lx = x - 6.5
                ly = y - 2.5
                lz = z - 7.2
                frame = (np.maximum(np.abs(lx), np.abs(ly)) > 0.63) | (lz < 0.16) | (lz > 1.30)
                rgb = np.where(frame[:, None], rgb * 1.22, rgb * 0.82)
            elif name == PART_FLOAT:
                lz = z - (-6.5)
                rgb = np.where((lz < -0.33)[:, None], rgb * 0.78, rgb)
                corner = (np.abs(x + 8.0) > 1.70) & (np.abs(y) > 1.70)
                rgb = np.where(corner[:, None], hex2lin('#474C55')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
            elif name == PART_WHEEL:
                hub = np.sqrt(y ** 2 + (z - 3.4) ** 2) < 0.50
                rgb = np.where(hub[:, None], hex2lin('#51463C')[None, :] * (0.85 + 0.25 * fr[:, None]), rgb)
                rim = np.sqrt(y ** 2 + (z - 3.4) ** 2) > 2.62
                rgb = np.where(rim[:, None], hex2lin('#6B4A2A')[None, :] * (0.9 + 0.25 * fr[:, None]), rgb)
    else:  # accent
        if name == "WI_Flume_Rods":
            rgb = hex2lin('#5E636B')[None, :] * (0.8 + 0.35 * (fr[:, None] * 0.5 + 0.5))
            rgb *= (1.0 + 0.10 * up - 0.10 * down)[:, None]
        elif name == "WI_Well_Scales":
            rgb = hex2lin('#E8CE84')[None, :] * (0.95 + 0.12 * fr[:, None] + 0.10 * sinnoise(x, y, z, seed)[:, None])
        elif name == PART_SWITCH:
            base = hex2lin('#B4863A')
            bright = hex2lin('#F0D27A')
            rgb = base[None, :] * (0.85 + 0.25 * fr[:, None])
            top = (A['nz'] > 0.6)[:, None]
            rgb = np.where(top, bright[None, :] * (0.86 + 0.18 * sinnoise(x, y, z, seed)[:, None]), rgb)
        else:
            rgb = lib.col_accent(A, '#B4863A', seed)
    rgb = np.asarray(rgb, dtype=np.float32)
    if name.startswith("PART_") or name.startswith("OVERLAY_"):
        h = np.clip(zrel / 1.4, 0.0, 1.0)
        rgb = rgb * (0.78 + 0.22 * h)[:, None]
    lib.write_col(ob, rgb, alpha)


def paint_all(scn):
    print("\n=== %s 顶点色绘制 (含覆盖层) ===" % TAG)
    n = 0
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cname)
        if not col:
            continue
        for ob in col.objects:
            if ob.type == 'MESH':
                _paint_object(ob)
                n += 1
    print("  已绘制对象:", n)


# ----------------------------------------------------------------------------- previews
R4_VIEWS = [
    ("entry", (0.0, -7.0, 1.6), (0.0, 3.0, 2.0), 18.0),
    ("puzzle", (-2.5, -4.0, 1.7), (8.0, 4.5, 2.4), 16.0),
    ("boss_entrance", (8.0, 3.0, 15.5), (0.0, 0.0, 15.2), 16.0),
    ("core", (0.0, 5.6, 16.2), (0.0, 0.0, 14.6), 16.0),
]


def render_previews(scn):
    cam, rig_col = lib.setup_preview(scn, RIG_NAME)
    lib.render_top(scn, cam, 1, "scene_watermill_r2_top_L1.png", center=(5.0, 2.0, 50.0), ortho=36.0)
    lib.render_top(scn, cam, 2, "scene_watermill_r2_top_L2.png", center=(6.0, 6.0, 50.0), ortho=44.0)
    lib.render_top(scn, cam, 3, "scene_watermill_r2_top_L3.png", center=(0.0, 1.0, 50.0), ortho=28.0)
    lib.render_top(scn, cam, None, "scene_watermill_r2_top.png", center=(6.0, 6.0, 50.0), ortho=46.0)
    lib.render_round4(scn, RIG_NAME, "scene_watermill", R4_VIEWS,
                      mat_names=("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"), lum_from="puzzle")
    lib.render_round5(scn, RIG_NAME, "scene_watermill", R4_VIEWS, COL_OV)


def main():
    t0 = time.time()
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    lib.clean_scene(SCENE_NAME, "Scene_Watermill")
    scn = bpy.data.scenes.new(SCENE_NAME)
    try:
        bpy.context.window.scene = scn
    except Exception as e:
        print("window.scene:", e)
    scn.unit_settings.system = 'METRIC'
    cols = build(scn)
    build_parts(cols)
    build_props(cols)
    build_overlay(cols)
    build_collision(cols)
    build_anchors(cols, scn)
    bpy.context.view_layer.update()
    lib.path_check(SPEC)
    assign_materials(scn)
    bpy.context.view_layer.update()
    paint_all(scn)
    lib.bake_ao_static(scn, COL_BODY, COL_PROP, AO_STRENGTH, AO_SAMPLES, AO_DISTANCE, tag=TAG)
    lib.motion_check(scn, SPEC)
    lib.collision_checks(scn, SPEC)
    lib.report_stats(scn, SPEC)
    render_previews(scn)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend)
        print("saved:", blend)
    except Exception as e:
        print("SAVE FAIL:", repr(e))
    print("S2 build done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()
