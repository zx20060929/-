# -*- coding: utf-8 -*-
# 《三塔之村》内部场景 S5：潮闸堡 (Tidegate Fort Interior)
# 集合 Scene_TideFort / 导出 scene_tide_fort.glb
import bpy, bmesh, os, math, time, random, sys
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

_SD = os.path.dirname(os.path.abspath(__file__))
if _SD not in sys.path:
    sys.path.insert(0, _SD)
import scene_lib as lib
from scene_lib import Geo, make_obj, make_empty, boolean_cut, aim_rot, ROOT, PREVIEW_DIR, SEED, hex2lin, sinnoise

SCENE_NAME = "Scene_TideFort"
COL_BODY = "Scene_TideFort"
COL_PART = "Scene_TideFort_Interactive"
COL_PROP = "Scene_TideFort_Props"
COL_OV = "Scene_TideFort_Overlay_Corrupt"
COL_COL = "Scene_TideFort_Collision"
COL_ANC = "Scene_TideFort_Anchors"
COLS = (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC)
PREFIX = "TF_"
TAG = "S5 潮闸堡内部"
RIG_NAME = "ScenePreview_Rig_TideFort"
BUDGET_VISIBLE = 30000
AO_STRENGTH = 0.65
AO_SAMPLES = 128
AO_DISTANCE = 3.5
PLAN_ALL = "1,2,3"

BODY_NAMES = [
    "TF_Outer_Ground", "TF_Outer_Rim", "TF_Piers", "TF_Outer_Walls", "TF_Entry_Arch", "TF_Outer_Decor",
    "TF_Stairs", "TF_Inner_Ground", "TF_Inner_Walls", "TF_Bridgeheads", "TF_Valve_Houses", "TF_Ditch_Scales",
    "TF_Corridor", "TF_Boss_Floor", "TF_Boss_Walls", "TF_Boss_Pillars", "TF_NetRack",
]

BRIDGE_Z0 = -2.42
PART_BRIDGE_O = (0.0, 48.0, BRIDGE_Z0)
VALVE_FILL_W = (-9.58, 43.1, 2.05)
VALVE_DRAIN_W = (9.58, 52.9, 2.05)
GAUGE_O = (2.5, 53.0, 0.9)
GATE_O = (0.0, 62.0, 0.9)
ORB_O = (0.0, 82.0, 0.5)

P_BRIDGE = "PART_TideFortInt_Bridge"
P_VFILL = "PART_TideFortInt_Valve_Fill"
P_VDRAIN = "PART_TideFortInt_Valve_Drain"
P_GAUGE = "PART_TideFortInt_Gauge"
P_GATE = "PART_TideFortInt_Gate_Inner"
P_ORB = "PART_TideFortInt_OrbPedestal"
PART_NAMES = [P_BRIDGE, P_VFILL, P_VDRAIN, P_GAUGE, P_GATE, P_ORB]
PART_PIVOTS = {P_BRIDGE: PART_BRIDGE_O, P_VFILL: VALVE_FILL_W, P_VDRAIN: VALVE_DRAIN_W,
               P_GAUGE: GAUGE_O, P_GATE: GATE_O, P_ORB: ORB_O}

PROP_NAMES = ["PROP_TideFortInt_Barrel_01", "PROP_TideFortInt_Barrel_02", "PROP_TideFortInt_Barrel_03",
              "PROP_TideFortInt_Crate_01"]

OV_NAMES = ["OVERLAY_TideFortInt_Haze_Floor_01", "OVERLAY_TideFortInt_Haze_Floor_02",
            "OVERLAY_TideFortInt_Haze_Floor_03", "OVERLAY_TideFortInt_DarkWater_Pool",
            "OVERLAY_TideFortInt_Sludge_Ditch", "OVERLAY_TideFortInt_Roots_Wall",
            "OVERLAY_TideFortInt_Crystals_Orb"]

COL_NAMES = ["COL_TideFortInt_Floor_Outer", "COL_TideFortInt_Bank_Outer", "COL_TideFortInt_Floor_Inner",
             "COL_TideFortInt_Ditch_Wall", "COL_TideFortInt_Floor_Boss", "COL_TideFortInt_Stairs",
             "COL_TideFortInt_Wall_Outer", "COL_TideFortInt_Pillars_Boss",
             "COL_PART_TideFortInt_Bridge", "COL_PART_TideFortInt_Gate_Inner"]

CAM_TARGETS = {
    "ANCHOR_cam_TideFort_boss_intro": (0.0, 90.0, 2.2),
    "ANCHOR_cam_TideFort_boss_end": (0.0, 82.0, 2.0),
}
ANCHOR_LIST = [
    ("ANCHOR_entry_TideFort", (0.0, 2.0, 0.0)),
    ("ANCHOR_exit_trigger_TideFort", (0.0, -1.1, 0.0)),
    ("ANCHOR_checkpoint_TideFort_01", (0.0, 4.0, 0.0)),
    ("ANCHOR_checkpoint_TideFort_02", (0.0, 38.0, 0.9)),
    ("ANCHOR_checkpoint_TideFort_03", (0.0, 70.0, 0.9)),
    ("ANCHOR_enemy_shade_TideFort_01", (-6.0, 14.0, 0.0)),
    ("ANCHOR_enemy_shade_TideFort_02", (6.0, 20.0, 0.0)),
    ("ANCHOR_enemy_knight_TideFort_01", (-14.0, 18.0, 0.0)),
    ("ANCHOR_enemy_knight_TideFort_02", (14.0, 22.0, 0.0)),
    ("ANCHOR_enemy_captain_TideFort_01", (0.0, 92.0, 0.9)),
    ("ANCHOR_patrol_shade01_TideFort_01", (-7.0, 12.0, 0.0)),
    ("ANCHOR_patrol_shade01_TideFort_02", (-6.0, 17.0, 0.0)),
    ("ANCHOR_patrol_shade01_TideFort_03", (-2.0, 19.0, 0.0)),
    ("ANCHOR_patrol_shade02_TideFort_01", (6.0, 17.0, 0.0)),
    ("ANCHOR_patrol_shade02_TideFort_02", (7.0, 22.0, 0.0)),
    ("ANCHOR_patrol_shade02_TideFort_03", (2.0, 21.0, 0.0)),
    ("ANCHOR_patrol_knight01_TideFort_01", (-16.0, 10.0, 0.0)),
    ("ANCHOR_patrol_knight01_TideFort_02", (-16.0, 19.0, 0.0)),
    ("ANCHOR_patrol_knight01_TideFort_03", (-16.0, 27.0, 0.0)),
    ("ANCHOR_patrol_knight02_TideFort_01", (16.0, 10.0, 0.0)),
    ("ANCHOR_patrol_knight02_TideFort_02", (16.0, 22.0, 0.0)),
    ("ANCHOR_patrol_knight02_TideFort_03", (16.0, 27.0, 0.0)),
    ("ANCHOR_diary_TideFort_01", (-16.0, 28.0, 0.95)),
    ("ANCHOR_diary_TideFort_02", (10.0, 38.0, 1.6)),
    ("ANCHOR_water_pool_TideFort_01", (0.0, 17.0, -0.3)),
    ("ANCHOR_water_ditch_TideFort_0", (0.0, 48.0, -1.3)),
    ("ANCHOR_water_ditch_TideFort_1", (0.0, 48.0, -0.3)),
    ("ANCHOR_water_ditch_TideFort_2", (0.0, 48.0, 0.7)),
    ("ANCHOR_water_ditch_TideFort_3", (0.0, 48.0, 1.7)),
    ("ANCHOR_water_ditch_TideFort_4", (0.0, 48.0, 2.7)),
    ("ANCHOR_trigger_valve_fill_TideFort", VALVE_FILL_W),
    ("ANCHOR_trigger_valve_drain_TideFort", VALVE_DRAIN_W),
    ("ANCHOR_trigger_gauge_TideFort", (2.5, 53.0, 2.9)),
    ("ANCHOR_trigger_bridge_TideFort", (0.0, 48.0, 1.0)),
    ("ANCHOR_trigger_gate_inner_TideFort", (0.0, 62.0, 2.9)),
    ("ANCHOR_orb_TideFort", (0.0, 82.0, 2.0)),
    ("ANCHOR_cam_TideFort_boss_intro", (0.0, 66.5, 3.6)),
    ("ANCHOR_cam_TideFort_boss_end", (4.5, 74.5, 4.0)),
]
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger_TideFort": (2.6, 1.6, 3.2),
    "ANCHOR_trigger_valve_fill_TideFort": (1.4, 1.4, 1.4),
    "ANCHOR_trigger_valve_drain_TideFort": (1.4, 1.4, 1.4),
    "ANCHOR_trigger_gauge_TideFort": (1.2, 1.2, 1.2),
    "ANCHOR_trigger_bridge_TideFort": (2.4, 7.6, 1.2),
    "ANCHOR_trigger_gate_inner_TideFort": (4.4, 1.2, 4.8),
}
LIGHT_ANCHORS = [
    ("ANCHOR_light_TideFort_01", (0.0, 3.0, 6.5), "#CFE3F0", 1.4, 12.0),
    ("ANCHOR_light_TideFort_02", (0.0, 17.0, 6.0), "#7FC4C0", 2.4, 16.0),
    ("ANCHOR_light_TideFort_03", (3.6, 52.4, 6.0), "#F0A83C", 2.4, 10.0),
    ("ANCHOR_light_TideFort_04", (0.0, 48.0, 5.0), "#8FB6D8", 1.8, 12.0),
    ("ANCHOR_light_TideFort_05", (0.0, 82.0, 13.5), "#F4E8C8", 3.2, 20.0),
    ("ANCHOR_light_TideFort_06", (0.0, 82.0, 2.6), "#3B7FC4", 1.6, 7.0),
    ("ANCHOR_light_TideFort_07", (0.0, 82.0, 4.6), "#F0A83C", 2.2, 10.0),
]
WALKABLE_SUPPORT = [
    "ANCHOR_entry_TideFort", "ANCHOR_exit_trigger_TideFort", "ANCHOR_checkpoint_TideFort_01",
    "ANCHOR_checkpoint_TideFort_02", "ANCHOR_checkpoint_TideFort_03", "ANCHOR_enemy_captain_TideFort_01",
]

R_OUTER = [(0.0, 2.0, 0.0, 2.4), (0.0, 6.2, 0.0, 2.4), (-14.0, 6.2, 0.0, 2.4), (-14.0, 27.5, 0.0, 2.4),
           (0.0, 27.5, 0.0, 3.0), (0.0, 29.4, 0.0, 2.4), (0.0, 30.4, 0.09, 2.4), (0.0, 33.9, 0.8775, 2.4), (0.0, 34.3, 0.9, 2.4), (0.0, 38.0, 0.9, 3.0)]
R_VALVES = [(0.0, 38.0, 0.9, 3.0), (-6.0, 40.5, 0.9, 2.4), (-9.2, 42.4, 0.9, 2.4), (-6.0, 42.4, 0.9, 2.4), (0.0, 42.4, 0.9, 2.4),
            (6.0, 42.4, 0.9, 2.4), (8.6, 42.6, 0.9, 2.4)]
R_DEEP = [(0.0, 53.0, 0.9, 2.4), (0.0, 56.0, 0.9, 2.4), (0.0, 60.0, 0.9, 2.4), (0.0, 66.0, 0.9, 2.4), (0.0, 70.0, 0.9, 3.0),
          (0.0, 77.4, 0.9, 2.4), (0.0, 78.6, 0.9, 2.4), (2.404, 79.596, 0.9, 2.4), (3.4, 82.0, 0.9, 2.4), (2.404, 84.404, 0.9, 2.4),
          (0.0, 85.4, 0.9, 2.4), (0.0, 88.0, 0.9, 2.4), (0.0, 92.0, 0.9, 2.4)]
PATH_ROUTES = {
    "entry -> 外院西岸 -> 台阶 -> 内院 (checkpoint_01/02)": R_OUTER,
    "checkpoint_02 -> 内院南岸阀门 (valve_fill)": R_VALVES,
    "内院北岸 -> 核心门 -> 走廊 -> 深处 (checkpoint_03)": R_DEEP,
    "深处入口 -> 宝珠环道 -> 队长 (captain)": R_DEEP[4:],
}
C_WALK = ["COL_TideFortInt_Floor_Outer", "COL_TideFortInt_Bank_Outer", "COL_TideFortInt_Floor_Inner",
          "COL_TideFortInt_Floor_Boss", "COL_TideFortInt_Stairs"]
MOTION_TESTS = [
    (P_BRIDGE, "trans", ((0, 0, 1), [0.0, 0.83, 1.66, 2.49, 3.32]), "沿 +Z 升起 3.32m (z -2.42 -> 0.90, 水位2格与内院地面齐平)"),
    (P_VFILL, "rot", ('X', [0, 45, 90, 135, 180, 225, 270, 315]), "转轮绕 X 轴旋转"),
    (P_VDRAIN, "rot", ('X', [0, 45, 90, 135, 180, 225, 270, 315]), "转轮绕 X 轴旋转"),
    (P_GATE, "trans", ((0, 0, 1), [0.0, 1.125, 2.25, 3.375, 4.5]), "沿 +Z 上提 4.5m"),
]
MOTION_IGNORE = {}
AREA_CHECKS = [
    ("S5 外院 40x30 (水池 24x18)", 40.0, 30.0, ">=10 宽"),
    ("S5 内院 24x28 (深沟 24x8)", 24.0, 28.0, ">=10 宽"),
    ("S5 Boss 圆厅 直径28", 28.0, 28.0, "24~28 直径"),
]

SPEC = dict(
    scene_name=SCENE_NAME, cols=list(COLS), tag=TAG, body_prefix=PREFIX,
    gltf_basename="scene_tide_fort.glb", report_basename="scene_tide_fort_export_report.txt",
    budget_visible=BUDGET_VISIBLE,
    expected_counts={COL_BODY: len(BODY_NAMES), COL_PART: len(PART_NAMES), COL_PROP: len(PROP_NAMES),
                     COL_OV: len(OV_NAMES), COL_COL: len(COL_NAMES), COL_ANC: len(ANCHOR_LIST) + len(LIGHT_ANCHORS)},
    part_expected=PART_PIVOTS,
    col_part_expected={"COL_PART_TideFortInt_Bridge": PART_BRIDGE_O, "COL_PART_TideFortInt_Gate_Inner": GATE_O},
    anchor_expected=[n for (n, _) in ANCHOR_LIST] + [n for (n, *_r) in LIGHT_ANCHORS],
    entry_name="ANCHOR_entry_TideFort", entry_pos=(0.0, 2.0, 0.0),
    trigger_size=TRIGGER_SIZE, path_routes=PATH_ROUTES, walkable_support=WALKABLE_SUPPORT,
    cwalk=C_WALK, vis_extra_part=[], motion_tests=MOTION_TESTS, motion_ignore=MOTION_IGNORE,
    area_checks=AREA_CHECKS,
    origin_detail="场景原点=外院入口地面中心 (0,0,0); ANCHOR_entry_TideFort=(0,2,0) 位于 z=0 地面 (面朝 +Y); 全部 PART 原点在轴心/运动基准 (bridge 桥面中心初始 z=-2.42; valve 转轮轴心; gauge 底心; gate 底心; orb 底座底心); COL_PART_* 原点与对应 PART 一致; 静态主体/覆盖层/非 PART 碰撞原点在 (0,0,0)",
    floor_checks=[("TF_Outer_Ground", 0.0), ("TF_Inner_Ground", 0.9), ("TF_Boss_Floor", 0.9)],
    export_active="TF_Outer_Ground",
    report_intro=[
        "坐标系        : 内部场景独立文件, 放置在原点 (0,0,0) (不要加外部潮闸堡的 place (78,-98,6)); 场景原点=外院入口地面中心 z=0; 入口 ANCHOR_entry_TideFort 在 Blender (0,2,0) / glTF (0,0,-2), 玩家面朝 +Y (Blender) = -Z (glTF)",
        "空间布局      : 外院 x[-20,20] y[0,30] z=0 (中央下沉水池 x[-12,12] y[8,26] 池底 z=-0.8, 周围石岸道, 池中 4 半沉石墩顶 z≈0.05); 台阶 y30..34 宽8 升0.9m (6级, 坡度12.7°); 内院 x[-12,12] y[34,62] z=0.9 (深沟 x[-12,12] y[44,52] 宽8 深4.0 沟底 z=-3.1, 南北石岸); 短走廊 y62..68 宽4.8; 深处圆形水厅 圆心(0,82) 内半径14 z=0.9 (中央下沉小水盆 r2.5 深0.4, 盆底 z=0.5, 4 条放射水槽 + 6 根断柱 + 中央宝珠台)",
    ],
    report_body=[
        "可动件 PART_ (原点=轴心/运动基准, 场景局部坐标; 已加 TideFortInt 段避免重名):",
        " - PART_TideFortInt_Bridge       (0,48,-2.42)  2.4 宽 x 7.96 长 x 0.3 厚木板浮桥 + 4 浮筒, 原点=桥面中心(顶面); 初始沉在沟底(z=-2.42), 水位 2 格时沿 +Z 升 3.32m 到 z=0.90 与内院地面齐平; COL_PART_TideFortInt_Bridge 同步",
        " - PART_TideFortInt_Valve_Fill   (-9.58,43.1,2.05) 注水阀转轮 直径1.2 原点=轴心(轮面 YZ, 绕 X 旋转), 石质阀屋 1.6x1.6x1.8 在旁 (x -11.4..-9.8, y 42.3..43.9)",
        " - PART_TideFortInt_Valve_Drain  (9.58,52.9,2.05)  排水阀转轮 直径1.2 原点=轴心(绕 X 旋转), 阀屋 (x 9.8..11.4, y 52.1..53.7)",
        " - PART_TideFortInt_Gauge        (2.5,53.0,0.9)    水位刻度柱 0.5x0.5x4.5 石质, 5 条刻度线 (自下而上, 第 2 条金色高亮 M_Accent 表示正确水位 2 格), 原点=底面中心",
        " - PART_TideFortInt_Gate_Inner   (0,62,0.9)        4.0 宽 x 0.5 厚 x 4.5 高石闸门 (内门), 原点=底面中心; 沿 +Z 上提 4.5m; COL_PART_TideFortInt_Gate_Inner 同步",
        " - PART_TideFortInt_OrbPedestal  (0,82,0.5)        石质宝珠台 直径1.2 高1.2, 顶部凹坑, 位于下沉水盆中心底部 (盆底 z=0.5); ANCHOR_orb_TideFort (0,82,2.0) 在坑口上方",
        "",
        "覆盖层 OVERLAY_* (独立对象, M_Corrupt; 按区域/谜题分组):",
        " - 薄雾: OVERLAY_TideFortInt_Haze_Floor_01 (外院) / _02 (内院) / _03 (走廊+深处), 顶点 alpha≈0.28 (BLEND, 可调)",
        " - OVERLAY_TideFortInt_DarkWater_Pool: 外院水池发黑死水 (半透明黑水面体块, 引擎可替换/隐藏)",
        " - OVERLAY_TideFortInt_Sludge_Ditch: 深沟淤泥+枯草 (沟底)",
        " - OVERLAY_TideFortInt_Roots_Wall: 沿外院/内院/深处墙面的黑紫根须",
        " - OVERLAY_TideFortInt_Crystals_Orb: 宝珠台/水盆周围晶簇 (队长被击败后隐藏)",
        "",
        "水位规则 (引擎): 水位 0..4 格, 相对内院地面 z=0.9 的高度分别为 -2.2/-1.2/-0.2/+0.8/+1.8m -> 水面 z = -1.3/-0.3/0.7/1.7/2.7; 水位 2 格时水面 z=0.7, PART_Bridge 升到 z=0.90 与地面齐平可通行; >=3 格淹没桥头。水面不在模型里, 由引擎在 ANCHOR_water_ditch_TideFort_0..4 / ANCHOR_water_pool_TideFort_01 处放置水面。",
    ],
    report_notes=[
        " - 入口/出口: ANCHOR_entry_TideFort (0,2,0) 面朝 +Y; ANCHOR_exit_trigger_TideFort (0,-1.1,0, size 2.6x1.6x3.2)。",
        " - 检查点: 01 (0,4,0) 外院入口 / 02 (0,38,0.9) 内院南岸 / 03 (0,70,0.9) 深处水厅入口。",
        " - 外院战斗: 蚀影 ANCHOR_enemy_shade_TideFort_01/02 在水池 (-6,14)/(6,20) 从水中浮出; 空甲骑士 ANCHOR_enemy_knight_TideFort_01/02 在岸道 (-14,18)/(14,22); 每组 3 个巡逻点 ANCHOR_patrol_*_TideFort_01..03。",
        " - 内院试炼 (闸门与浮桥): 命中注水阀 ANCHOR_trigger_valve_fill_TideFort (转轮心 (-9.58,43.1,2.05)) 水位 +1; 排水阀 ANCHOR_trigger_valve_drain_TideFort (9.58,52.9,2.05) 水位 -1; clamp 0..4; 水位=2 时 PART_Bridge 从 z=-2.42 升到 z=0.90 (桥面中心, ANCHOR_trigger_bridge_TideFort (0,48,1.0, size 2.4x7.6x1.2)); 刻度柱 ANCHOR_trigger_gauge_TideFort (2.5,53,2.9); >=3 格桥头被淹 (引擎判定)。内门 PART_Gate_Inner (0,62,0.9) 上提 4.5m (ANCHOR_trigger_gate_inner_TideFort (0,62,2.9, size 4.4x1.2x4.8))。",
        " - 深处 Boss: 水之圆厅 圆心 (0,82) r14; ANCHOR_enemy_captain_TideFort_01 (0,92,0.9) 面朝 -Y; ANCHOR_orb_TideFort (0,82,2.0) 宝珠; 演出相机 ANCHOR_cam_TideFort_boss_intro (0,66.5,3.6) 看向 (0,90,2.2) / ANCHOR_cam_TideFort_boss_end (4.5,74.5,4.0) 看向 (0,82,2.0)。",
        " - 日记: ANCHOR_diary_TideFort_01 (-16,28,0.95) 外院 / ANCHOR_diary_TideFort_02 (10,38,1.6) 内院。",
        " - 动态光: ANCHOR_light_TideFort_01..07 (共 7 个 <=8; extras color/intensity/radius): 外院 2 (入口冷白 + 水池反光冷青), 内院 2 (刻度柱暖金 + 沟中冷蓝), 深处 3 (顶部主光 + 水盆冷蓝 + 宝珠台暖金)。",
        "",
        "注意事项:",
        " - 独立内部场景: 放在世界原点 (0,0,0) 加载, 不要加外部潮闸堡的 place (78,-98,6); 场景原点=外院入口地面中心 z=0。",
        " - 前缀识别: TF_* = 静态可见主体 (17 对象), PART_* = 互动部件 (6), PROP_* = 道具 (4, 单个<=150), OVERLAY_* = 覆盖层 (7, M_Corrupt), COL_* = 碰撞代理 (10, 线框不渲染), ANCHOR_* = 锚点 (45)。",
        " - COL_* 无材质、不渲染; 外院水池与深沟为不可走危险区 (无碰撞地面, 由引擎按水位处理); COL_TideFortInt_Bank_Outer 为池周石岸道; COL_TideFortInt_Floor_Inner 为内院南北石岸; COL_PART_TideFortInt_Bridge / Gate 随对应 PART 变换同步。",
        " - 顶点色 COLOR_0 为线性 RGB, 不要 sRGB 解码; 所有网格带 UV 与 Col; 无贴图依赖; M_Corrupt 的 alpha 用于薄雾与 DarkWater_Pool; 全部 doubleSided=true。",
        " - 导出不含相机/灯光/预览灯架 (ScenePreview_Rig_TideFort 的 PV_Cam/PV_Sun_Key/PV_Sun_Fill 未导出); 7 个动态光由 ANCHOR_light_* 描述, 由引擎创建。",
    ],
)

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

    # ---- Outer ground: walkway ring around sunken pool
    g = Geo()
    g.add_box_mm(-20.0, 20.0, 0.0, 8.0, -0.3, 0.0)
    g.add_box_mm(-20.0, -12.0, 8.0, 26.0, -0.3, 0.0)
    g.add_box_mm(12.0, 20.0, 8.0, 26.0, -0.3, 0.0)
    g.add_box_mm(-20.0, 20.0, 26.0, 30.0, -0.3, 0.0)
    g.add_box_mm(-1.6, 1.6, -1.2, 0.0, -0.3, 0.0)
    B("TF_Outer_Ground", g, "1")

    # ---- Pool rim: curbs + basin floor z=-0.8 + 4 basin walls
    g = Geo()
    g.add_box_mm(-12.3, -12.0, 7.7, 26.3, 0.0, 0.09)
    g.add_box_mm(12.0, 12.3, 7.7, 26.3, 0.0, 0.09)
    g.add_box_mm(-12.0, 12.0, 7.7, 8.0, 0.0, 0.09)
    g.add_box_mm(-12.0, 12.0, 26.0, 26.3, 0.0, 0.09)
    g.add_box_mm(-12.0, 12.0, 8.0, 26.0, -1.0, -0.8)
    g.add_box_mm(-12.18, -12.0, 8.0, 26.0, -0.8, 0.0)
    g.add_box_mm(12.0, 12.18, 8.0, 26.0, -0.8, 0.0)
    g.add_box_mm(-12.0, 12.0, 7.82, 8.0, -0.8, 0.0)
    g.add_box_mm(-12.0, 12.0, 26.0, 26.18, -0.8, 0.0)
    B("TF_Outer_Rim", g, "1", bevel=0.03, jitter=0.008, seed=SEED + 2)

    # ---- Half-sunk stone piers in pool
    g = Geo()
    for (px, py) in ((-6.0, 13.0), (6.0, 15.0), (-5.5, 20.5), (6.0, 22.0)):
        g.add_box_mm(px - 0.9, px + 0.9, py - 0.9, py + 0.9, -0.8, 0.05)
        g.add_box_mm(px - 1.0, px + 1.0, py - 1.0, py + 1.0, 0.02, 0.10)
    B("TF_Piers", g, "1", bevel=0.04, jitter=0.02, seed=SEED + 3)

    # ---- Outer walls (south gate gap x±1.6, north stairs gap x±4)
    g = Geo()
    g.add_box_mm(-20.6, -1.6, -0.6, 0.0, 0.0, 5.0)
    g.add_box_mm(1.6, 20.6, -0.6, 0.0, 0.0, 5.0)
    for (y0, y1, h) in ((0.0, 10.0, 5.0), (10.0, 20.0, 4.6), (20.0, 30.6, 5.2)):
        g.add_box_mm(-20.6, -20.0, y0, y1, 0.0, h)
    for (y0, y1, h) in ((0.0, 11.0, 4.7), (11.0, 21.0, 5.1), (21.0, 30.6, 4.8)):
        g.add_box_mm(20.0, 20.6, y0, y1, 0.0, h)
    g.add_box_mm(-20.6, -4.0, 30.0, 30.6, 0.0, 5.0)
    g.add_box_mm(4.0, 20.6, 30.0, 30.6, 0.0, 5.0)
    B("TF_Outer_Walls", g, "1", bevel=0.05, jitter=0.018, seed=SEED + 4)

    # ---- Outer decor: merlons + broken sluice frame/channel
    g = Geo()
    for i in range(6):
        xx = -18.0 + i * 6.8
        g.add_box_mm(xx - 0.5, xx + 0.5, -0.65, 0.0, 5.0, 5.55)
        if abs(xx) > 3:
            g.add_box_mm(xx - 0.5, xx + 0.5, 30.0, 30.65, 5.0, 5.55)
    for yy in (6.0, 15.0, 24.0):
        g.add_box_mm(-20.65, -20.0, yy - 0.5, yy + 0.5, 5.0, 5.55)
        g.add_box_mm(20.0, 20.65, yy - 0.5, yy + 0.5, 5.0, 5.55)
    g.add_box_mm(15.6, 15.9, 27.2, 27.5, 0.0, 2.6)
    g.add_box_mm(18.3, 18.6, 27.2, 27.5, 0.0, 2.6)
    g.add_box_mm(15.5, 18.7, 27.2, 27.5, 2.4, 2.8)
    g.add_box_mm(14.0, 20.0, 29.2, 29.7, 0.0, 0.35)
    g.add_box_mm(14.0, 17.0, 29.15, 29.25, 0.0, 0.55)
    g.add_box_mm(-19.8, -17.2, 12.0, 12.5, 0.0, 0.45)
    B("TF_Outer_Decor", g, "1", bevel=0.02, jitter=0.01, seed=SEED + 5)

    # ---- Entry arch
    g = Geo()
    for sx in (-1, 1):
        x0 = sx * 1.6
        g.add_box_mm(x0 - 0.35, x0 + 0.35, -0.75, 0.15, 0.0, 4.6)
    g.add_box_mm(-2.15, 2.15, -0.8, 0.2, 4.2, 5.0)
    g.add_box_mm(-1.75, 1.75, -0.85, 0.25, 4.55, 5.25)
    g.add_box_mm(-0.42, 0.42, -0.89, -0.8, 5.3, 6.14)
    g.add_box_mm(-0.06, 0.06, -0.92, -0.84, 5.62, 6.02)
    B("TF_Entry_Arch", g, "1", bevel=0.04, jitter=0.012, seed=SEED + 6)

    # ---- Stairs y30..34 x±4 (smooth ramp + thin step nosings)
    g = Geo()
    g.add_box_mm(-4.0, 4.0, 29.2, 30.6, -0.3, 0.0)
    g.add_ramp(-4.0, 4.0, 30.0, 34.0, 0.0, 0.9, thick=0.35)
    for k in range(1, 6):
        zt = 0.9 * k / 6.0
        yy = 30.0 + k * (4.0 / 6.0)
        g.add_box_mm(-4.0, 4.0, yy - 0.05, yy + 0.06, zt - 0.05, zt + 0.045)
    B("TF_Stairs", g, "1,2", bevel=0.02)

    # ---- Inner ground: south/north banks + ditch floor & walls
    g = Geo()
    g.add_box_mm(-12.0, 12.0, 34.0, 44.0, 0.5, 0.9)
    g.add_box_mm(-12.0, 12.0, 52.0, 62.0, 0.5, 0.9)
    g.add_box_mm(-12.0, 12.0, 44.0, 52.0, -3.3, -3.1)
    g.add_box_mm(-12.0, 12.0, 43.7, 44.0, -3.1, 0.9)
    g.add_box_mm(-12.0, 12.0, 52.0, 52.3, -3.1, 0.9)
    g.add_box_mm(-12.3, -12.0, 44.0, 52.0, -3.1, 0.9)
    g.add_box_mm(12.0, 12.3, 44.0, 52.0, -3.1, 0.9)
    B("TF_Inner_Ground", g, "2", bevel=0.03, jitter=0.012, seed=SEED + 7)

    # ---- Inner walls (south gap x±4, north gate slot x±2 full height, gate posts)
    g = Geo()
    g.add_box_mm(-12.6, -4.0, 34.0, 34.6, 0.9, 7.4)
    g.add_box_mm(4.0, 12.6, 34.0, 34.6, 0.9, 7.4)
    g.add_box_mm(-12.6, -12.0, 34.0, 62.6, 0.9, 7.0)
    g.add_box_mm(12.0, 12.6, 34.0, 62.6, 0.9, 7.0)
    g.add_box_mm(-12.6, -2.7, 62.0, 62.6, 0.9, 7.2)
    g.add_box_mm(2.7, 12.6, 62.0, 62.6, 0.9, 7.2)
    for sx in (-1, 1):
        g.add_box_mm(sx * 2.45 - 0.25, sx * 2.45 + 0.25, 61.8, 62.8, 0.9, 6.9)
    B("TF_Inner_Walls", g, "2", bevel=0.04, jitter=0.015, seed=SEED + 8)

    # ---- Bridgeheads (stone abutments flanking bridge at y44 / y52)
    g = Geo()
    for yc in (43.75, 52.25):
        for sx in (-1, 1):
            x0 = sx * 1.22
            x1 = sx * 2.5
            g.add_box_mm(min(x0, x1), max(x0, x1), yc - 0.25, yc + 0.25, 0.35, 0.9)
    B("TF_Bridgeheads", g, "2", bevel=0.03, jitter=0.01, seed=SEED + 9)

    # ---- Valve houses
    g = Geo()
    g.add_box_mm(-11.4, -9.8, 42.3, 43.9, 0.9, 2.7)
    g.add_box_mm(-11.55, -9.65, 42.15, 44.05, 2.7, 2.92)
    g.add_box_mm(9.8, 11.4, 52.1, 53.7, 0.9, 2.7)
    g.add_box_mm(9.65, 11.55, 51.95, 53.85, 2.7, 2.92)
    B("TF_Valve_Houses", g, "2", bevel=0.04, jitter=0.012, seed=SEED + 10)

    # ---- Ditch scale marks on north wall south face (x 5.2..5.9)
    g = Geo()
    for i, zz in enumerate((-1.3, -0.3, 0.7, 1.7, 2.7)):
        w = 0.72 if i == 2 else 0.52
        g.add_box_mm(5.2, 5.2 + w, 51.94, 52.02, zz - 0.05, zz + 0.05)
    g.add_box_mm(5.15, 5.25, 51.94, 52.02, -1.45, 2.85)
    B("TF_Ditch_Scales", g, "2")

    # ---- Corridor floor + side walls (y62..68)
    g = Geo()
    g.add_box_mm(-2.4, 2.4, 62.0, 68.0, 0.5, 0.9)
    g.add_box_mm(-2.4, 2.4, 68.0, 68.5, 0.5, 0.885)
    g.add_box_mm(-2.4, -2.0, 62.6, 68.0, 0.9, 5.8)
    g.add_box_mm(2.0, 2.4, 62.6, 68.0, 0.9, 5.8)
    B("TF_Corridor", g, "2,3", bevel=0.04, jitter=0.012, seed=SEED + 11)

    # ---- Boss floor: basin bottom r2.5 z=0.5, ring r2.5..14 z0.9, channel inlays
    g = Geo()
    g.add_disc(0.0, 82.0, 0.1, 0.5, 2.5, 16)
    g.add_arc_ring(2.5, 14.0, 0.5, 0.9, 0.0, 360.0, 40, closed=True, cx=0.0, cy=82.0)
    for ang in (45.0, 135.0, 225.0, 315.0):
        rad = math.radians(ang)
        rm, half = 9.1, 4.8
        g.add_box((rm * math.cos(rad), 82.0 + rm * math.sin(rad), 0.905), (half * 2.0, 1.2, 0.012), rot=Matrix.Rotation(rad, 3, 'Z'))
        for off in (-0.66, 0.66):
            ox = rm * math.cos(rad) - off * math.sin(rad)
            oy = 82.0 + rm * math.sin(rad) + off * math.cos(rad)
            g.add_box((ox, oy, 0.93), (half * 2.0, 0.10, 0.06), rot=Matrix.Rotation(rad, 3, 'Z'))
    B("TF_Boss_Floor", g, "3", bevel=0.02)

    # ---- Boss walls: 30 segments of 12 deg (gateway 258..282 skipped), ruined heights
    g = Geo()
    for i in range(30):
        a0 = i * 12.0
        a1 = a0 + 12.0
        ac = (a0 + a1) / 2.0
        if 258.0 <= ac <= 282.0:
            continue
        h = (7.6, 6.4, 8.2, 5.8, 7.0, 8.4, 6.0, 7.4, 8.0, 5.6)[i % 10]
        g.add_arc_ring(14.0, 15.2, 0.9, h, a0, a1, 2, closed=False, cx=0.0, cy=82.0)
    B("TF_Boss_Walls", g, "3", bevel=0.04, jitter=0.018, seed=SEED + 12)

    # ---- Boss pillars (6 broken pillars r10.4 at 0/60/120/180/240/300)
    g = Geo()
    hs = (3.0, 4.4, 5.5, 3.4, 4.8, 6.0)
    for i, ang in enumerate((0.0, 60.0, 120.0, 180.0, 240.0, 300.0)):
        rad = math.radians(ang)
        px, py = 10.4 * math.cos(rad), 82.0 + 10.4 * math.sin(rad)
        h = hs[i]
        g.add_box_mm(px - 0.55, px + 0.55, py - 0.55, py + 0.55, 0.9, 0.9 + h)
        g.add_box_mm(px - 0.7, px + 0.7, py - 0.7, py + 0.7, 0.9, 1.25)
        g.add_box_mm(px - 0.55, px + 0.35, py - 0.35, py + 0.55, 0.9 + h, 0.9 + h + 0.35)
    B("TF_Boss_Pillars", g, "3", bevel=0.04, jitter=0.02, seed=SEED + 13)

    # ---- Net rack (wood) on outer north-west strip
    g = Geo()
    for (yy, zz, hh) in ((27.2, 0.0, 2.3), (28.4, 0.0, 2.3)):
        g.add_box_mm(-16.3, -16.1, yy - 0.08, yy + 0.08, zz, hh)
        g.add_box_mm(-14.9, -14.7, yy - 0.08, yy + 0.08, zz, hh)
    for yy in (27.12, 28.48):
        g.add_box_mm(-16.4, -14.6, yy - 0.06, yy + 0.06, 2.2, 2.36)
    g.add_box_mm(-15.85, -15.15, 27.28, 28.32, 1.05, 2.15)
    B("TF_NetRack", g, "1", bevel=0.02)

    return cols


# ============================================================================ parts
def _wheel_geo(g, cx, cy, cz):
    g.add_ring_tube((cx, cy, cz), 0.52, 0.065, segs=14, sides=4, axis='x', closed=True)
    for ang in (0.0, 45.0, 90.0, 135.0):
        g.add_box((cx, cy, cz), (0.09, 1.02, 0.07), rot=Matrix.Rotation(math.radians(ang), 3, 'X'))
    g.add_cyl((cx, cy, cz), (1, 0, 0), 0.14, 0.24, 8)


def build_parts(cols):
    col = cols[COL_PART]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    # Bridge: deck top z=0 (local), 2.4(x) x 7.96(y) x 0.3, floats underneath
    g = Geo()
    ox, oy, oz = PART_BRIDGE_O
    g.add_box_mm(ox - 1.2, ox + 1.2, oy - 3.98, oy + 3.98, oz - 0.3, oz)
    for i in range(8):
        yy = oy - 3.5 + i * 1.0
        g.add_box_mm(ox - 1.2, ox + 1.2, yy - 0.04, yy + 0.04, oz - 0.02, oz + 0.02)
    for sx in (-1, 1):
        x0 = ox + sx * 1.2
        g.add_box_mm(x0 - 0.09, x0 + 0.09, oy - 3.98, oy + 3.98, oz, oz + 0.16)
    for yy in (-2.9, -1.0, 1.0, 2.9):
        g.add_cyl((ox, oy + yy, oz - 0.40), (1, 0, 0), 0.22, 2.1, 8)
    make_obj(P_BRIDGE, g, M_GB, col, origin=PART_BRIDGE_O, plan_levels="2")

    g = Geo()
    _wheel_geo(g, VALVE_FILL_W[0], VALVE_FILL_W[1], VALVE_FILL_W[2])
    make_obj(P_VFILL, g, M_GB, col, origin=VALVE_FILL_W, plan_levels="2")
    g = Geo()
    _wheel_geo(g, VALVE_DRAIN_W[0], VALVE_DRAIN_W[1], VALVE_DRAIN_W[2])
    make_obj(P_VDRAIN, g, M_GB, col, origin=VALVE_DRAIN_W, plan_levels="2")

    # Gauge pillar: 0.5 x 0.5 x 4.5, 5 tick bands (2nd from bottom gold -> accent), origin bottom center
    g = Geo()
    gx, gy, gz = GAUGE_O
    g.add_box_mm(gx - 0.25, gx + 0.25, gy - 0.25, gy + 0.25, gz, gz + 4.5)
    g.add_box_mm(gx - 0.33, gx + 0.33, gy - 0.33, gy + 0.33, gz, gz + 0.28)
    g.add_box_mm(gx - 0.32, gx + 0.32, gy - 0.27, gy - 0.22, gz + 0.55, gz + 0.73)  # level 0 tick (accent geometry)
    g.add_box_mm(gx - 0.32, gx + 0.32, gy - 0.27, gy - 0.22, gz + 1.45, gz + 1.63)  # level 1 (2格, 金色)
    g.add_box_mm(gx - 0.32, gx + 0.32, gy - 0.27, gy - 0.22, gz + 2.35, gz + 2.53)
    g.add_box_mm(gx - 0.32, gx + 0.32, gy - 0.27, gy - 0.22, gz + 3.25, gz + 3.43)
    g.add_box_mm(gx - 0.32, gx + 0.32, gy - 0.27, gy - 0.22, gz + 4.05, gz + 4.23)
    make_obj(P_GAUGE, g, M_GB, col, origin=GAUGE_O, plan_levels="2")

    # Inner gate: 4.0(x) x 0.5(y) x 4.5(z), local bottom origin
    g = Geo()
    gx, gy, gz = GATE_O
    g.add_box_mm(gx - 2.0, gx + 2.0, gy - 0.25, gy + 0.25, gz + 0.04, gz + 4.5)
    g.add_cyl((gx, gy - 0.28, gz + 2.3), (0, 1, 0), 0.55, 0.08, 14)
    for bx in (-1.2, 0.0, 1.2):
        g.add_box_mm(gx + bx - 0.09, gx + bx + 0.09, gy - 0.31, gy - 0.25, gz + 0.6, gz + 4.1)
    make_obj(P_GATE, g, M_GB, col, origin=GATE_O, plan_levels="2,3")

    # Orb pedestal: diameter 1.2, height 1.2, top pit; origin bottom center on basin bottom z=0.5
    g = Geo()
    ox2, oy2, oz2 = ORB_O
    g.add_lathe([(0.0, oz2 + 0.0), (0.58, oz2 + 0.0), (0.60, oz2 + 0.18), (0.46, oz2 + 0.30),
                 (0.42, oz2 + 1.0), (0.52, oz2 + 1.12), (0.55, oz2 + 1.2), (0.42, oz2 + 1.2),
                 (0.34, oz2 + 1.02), (0.0, oz2 + 1.0)], cx=ox2, cy=oy2, segs=10)
    make_obj(P_ORB, g, M_GB, col, origin=ORB_O, plan_levels="3")


# ============================================================================ props
def _add_barrel(g, cx, cy, cz, scale=1.0):
    prof = [(0.0, 0.0), (0.30, 0.0), (0.34, 0.14), (0.38, 0.42), (0.34, 0.70), (0.30, 0.82), (0.0, 0.82)]
    prof = [(r * scale, cz + z * scale) for (r, z) in prof]
    g.add_lathe(prof, cx=cx, cy=cy, segs=10)


def build_props(cols):
    col = cols[COL_PROP]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))
    for name, (cx, cy, cz, sc) in (("PROP_TideFortInt_Barrel_01", (-18.6, 4.8, 0.0, 1.0)),
                                   ("PROP_TideFortInt_Barrel_02", (-18.0, 5.6, 0.0, 0.9)),
                                   ("PROP_TideFortInt_Barrel_03", (13.8, 36.4, 0.9, 0.95))):
        g = Geo()
        _add_barrel(g, cx, cy, cz, sc)
        make_obj(name, g, M_GB, col, plan_levels="1" if cz < 0.5 else "2", jitter=0.006, seed=SEED + 7)
    g = Geo()
    cx, cy, cz = 14.2, 37.6, 0.9
    g.add_box_mm(cx - 0.6, cx + 0.6, cy - 0.6, cy + 0.6, cz + 0.05, cz + 1.25)
    for (x0, x1, y0, y1) in ((cx - 0.66, cx + 0.66, cy - 0.66, cy - 0.52), (cx - 0.66, cx + 0.66, cy + 0.52, cy + 0.66)):
        g.add_box_mm(x0, x1, y0, y1, cz + 0.05, cz + 1.25)
    make_obj("PROP_TideFortInt_Crate_01", g, M_GB, col, plan_levels="2", jitter=0.008, seed=SEED + 13)


# ============================================================================ overlay
def _wall_vine(g, r, ang0, ang1, z0, z1, seed, n=3):
    rng = random.Random(seed)
    for k in range(n):
        pts = []
        steps = 8
        for i in range(steps):
            t = i / (steps - 1.0)
            a = math.radians(ang0 + (ang1 - ang0) * t + rng.uniform(-3, 3))
            z = z0 + (z1 - z0) * t + 0.35 * math.sin(t * 6.0 + k * 1.7)
            rr = r - 0.06 - 0.08 * rng.random()
            pts.append((rr * math.cos(a), rr * math.sin(a), z))
        g.add_tube(pts, [0.16 - 0.1 * i / (steps - 1.0) for i in range(steps)], sides=4)


def build_overlay(cols):
    col = cols[COL_OV]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    def O(name, g, plan="1,2,3", jitter=0.0, seed=SEED):
        return make_obj(name, g, M_GB, col, plan_levels=plan, jitter=jitter, seed=seed)

    # Haze 01 outer, 02 inner, 03 deep+corridor
    g = Geo(); g.add_box_mm(-20.0, 20.0, 0.0, 30.0, 0.04, 0.07)
    O(OV_NAMES[0], g, "1")
    g = Geo(); g.add_box_mm(-12.0, 12.0, 34.0, 62.0, 0.94, 0.97)
    O(OV_NAMES[1], g, "2")
    g = Geo(); g.add_box_mm(-2.0, 2.0, 62.0, 68.0, 0.94, 0.97); g.add_disc(0.0, 82.0, 0.94, 0.97, 13.8, 20)
    O(OV_NAMES[2], g, "2,3")

    # DarkWater_Pool: black water sheet in outer pool (alpha set in paint)
    g = Geo()
    g.add_box_mm(-11.75, 11.75, 8.25, 25.75, -0.34, -0.28)
    for i in range(5):
        xx = -8.0 + i * 4.0
        g.add_box_mm(xx - 1.4, xx + 1.4, 15.0 + i * 0.6, 18.0 + i * 0.6, -0.28, -0.24)
    O(OV_NAMES[3], g, "1", jitter=0.01, seed=SEED + 20)

    # Sludge_Ditch: ditch bottom mud + dry grass
    g = Geo()
    g.add_box_mm(-11.8, 11.8, 44.3, 51.7, -3.09, -2.88)
    for i in range(7):
        xx = -10.0 + i * 3.3
        pts = [(xx - 1.4 + 2.8 * t / 4.0, 46.5 + 1.8 * math.sin(t * 2.2 + i), -2.9 + 0.12 * math.sin(t * 5.0 + i * 1.3)) for t in range(5)]
        g.add_tube(pts, [0.30, 0.34, 0.28, 0.24, 0.14], sides=5)
    for i in range(6):
        xx = -9.2 + i * 3.6
        for k in range(3):
            g.add_box((xx + 0.3 * k, 45.2 + 4.6 * ((i + k) % 2), -2.82), (0.08, 0.5, 0.55),
                      rot=Matrix.Rotation(math.radians(18.0 * (k - 1)), 3, 'Y'))
    O(OV_NAMES[4], g, "2", jitter=0.012, seed=SEED + 21)

    # Roots_Wall: vines on outer walls inner faces + inner walls + boss walls
    g = Geo()
    _wall_vine(g, 19.7, 160.0, 200.0, 0.3, 3.6, SEED + 30, n=2)  # outer west wall approximated straight? use tubes below
    g = Geo()
    for (pts, r0) in (
            ([(-19.95, 4.0, 0.2), (-19.9, 5.0, 1.4), (-19.92, 4.2, 2.8), (-19.88, 5.2, 4.4)], 0.17),
            ([(-19.95, 14.0, 0.2), (-19.9, 15.2, 1.6), (-19.92, 13.8, 3.0), (-19.9, 15.0, 4.2)], 0.15),
            ([(19.95, 20.0, 0.2), (19.9, 21.0, 1.8), (19.92, 19.6, 3.2), (19.9, 21.2, 4.4)], 0.16),
            ([(-8.0, 34.55, 1.0), (-7.2, 34.52, 2.6), (-8.2, 34.5, 4.2), (-7.4, 34.5, 6.0)], 0.16),
            ([(6.0, 62.55, 1.0), (6.8, 62.52, 2.8), (5.8, 62.5, 4.4), (6.4, 62.5, 6.4)], 0.16),
            ([(11.95, 42.0, 1.1), (11.9, 43.0, 2.8), (11.92, 41.8, 4.6), (11.9, 43.2, 6.2)], 0.15),
            ([(-11.95, 55.0, 1.1), (-11.9, 56.2, 2.8), (-11.92, 54.8, 4.6), (-11.9, 56.0, 6.2)], 0.15),
            ([(-10.0, 81.5, 1.0), (-10.2, 81.5, 3.0), (-9.9, 81.5, 5.0), (-10.1, 81.5, 7.2)], 0.17),
            ([(9.6, 80.0, 1.0), (9.8, 80.2, 3.0), (9.5, 80.0, 5.0), (9.7, 80.2, 7.0)], 0.16),
            ([(3.0, 67.0, 1.0), (2.3, 67.4, 2.0), (2.2, 68.0, 3.2)], 0.14)):
        g.add_tube(pts, [r0 * (1.0 - 0.55 * i / (len(pts) - 1.0)) for i in range(len(pts))], sides=4)
    O(OV_NAMES[5], g, "1,2,3", jitter=0.012, seed=SEED + 30)

    # Crystals_Orb: crystal cluster around orb pedestal in basin (r 0.9..2.35, base z 0.5..0.9)
    g = Geo()
    rng = random.Random(SEED + 31)
    for i in range(12):
        a = 2 * math.pi * i / 12.0 + rng.uniform(-0.2, 0.2)
        rr = 0.95 + 1.15 * rng.random()
        px, py = rr * math.cos(a), 82.0 + rr * math.sin(a)
        base = 0.5 if rr < 2.4 else 0.9
        hh = 0.7 + 0.9 * rng.random()
        pts = [(px, py, base), (px + 0.10 * math.cos(a) * hh, py + 0.10 * math.sin(a) * hh, base + hh * 0.5),
               (px + 0.24 * math.cos(a) * hh, py + 0.24 * math.sin(a) * hh, base + hh)]
        g.add_tube(pts, [0.17, 0.12, 0.012], sides=4)
    O(OV_NAMES[6], g, "3", jitter=0.01, seed=SEED + 31)


# ============================================================================ collision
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

    g = Geo(); g.add_box_mm(-20.0, 20.0, 0.0, 8.0, -0.2, 0.0); g.add_box_mm(-1.6, 1.6, -1.3, 0.0, -0.2, 0.0)
    finish(COL_NAMES[0], g, plan="1")

    g = Geo()
    g.add_box_mm(-20.0, -12.0, 8.0, 26.0, -0.2, 0.0)
    g.add_box_mm(12.0, 20.0, 8.0, 26.0, -0.2, 0.0)
    g.add_box_mm(-20.0, 20.0, 26.0, 30.0, -0.2, 0.0)
    finish(COL_NAMES[1], g, plan="1")

    g = Geo()
    g.add_box_mm(-12.0, 12.0, 34.0, 44.0, 0.5, 0.9)
    g.add_box_mm(-12.0, 12.0, 52.0, 62.0, 0.5, 0.9)
    finish(COL_NAMES[2], g, plan="2")

    g = Geo()
    g.add_box_mm(-12.0, 12.0, 43.7, 44.0, -3.1, 0.9)
    g.add_box_mm(-12.0, 12.0, 52.0, 52.3, -3.1, 0.9)
    finish(COL_NAMES[3], g, plan="2")

    g = Geo()
    g.add_box_mm(-2.4, 2.4, 62.0, 68.0, 0.5, 0.9)
    g.add_box_mm(-2.4, 2.4, 66.0, 70.0, 0.5, 0.9)
    g.add_disc(0.0, 82.0, 0.5, 0.9, 14.0, 12)
    finish(COL_NAMES[4], g, plan="2,3")

    g = Geo()
    g.add_ramp(-4.0, 4.0, 30.0, 34.0, 0.0, 0.9, thick=0.28)
    finish(COL_NAMES[5], g, plan="1,2")

    g = Geo()
    g.add_box_mm(-20.6, -1.6, -0.6, 0.0, 0.0, 5.0)
    g.add_box_mm(1.6, 20.6, -0.6, 0.0, 0.0, 5.0)
    g.add_box_mm(-20.6, -20.0, 0.0, 30.6, 0.0, 5.0)
    g.add_box_mm(20.0, 20.6, 0.0, 30.6, 0.0, 5.0)
    g.add_box_mm(-20.6, -4.0, 30.0, 30.6, 0.0, 5.0)
    g.add_box_mm(4.0, 20.6, 30.0, 30.6, 0.0, 5.0)
    finish(COL_NAMES[6], g, plan="1")

    g = Geo()
    for i, ang in enumerate((0.0, 60.0, 120.0, 180.0, 240.0, 300.0)):
        rad = math.radians(ang)
        px, py = 10.4 * math.cos(rad), 82.0 + 10.4 * math.sin(rad)
        g.add_box_mm(px - 0.55, px + 0.55, py - 0.55, py + 0.55, 0.9, 5.4)
    finish(COL_NAMES[7], g, plan="3")

    g = Geo()
    g.add_box_mm(-1.2, 1.2, 44.02, 51.98, BRIDGE_Z0 - 0.62, BRIDGE_Z0)
    finish(COL_NAMES[8], g, origin=PART_BRIDGE_O, plan="2")

    g = Geo()
    g.add_box_mm(-2.0, 2.0, 61.75, 62.25, GATE_O[2] + 0.04, GATE_O[2] + 4.5)
    finish(COL_NAMES[9], g, origin=GATE_O, plan="2,3")
    return objs


# ============================================================================ anchors
def build_anchors(cols, scn):
    col = cols[COL_ANC]
    for name, loc in ANCHOR_LIST:
        props = {"size": list(TRIGGER_SIZE[name])} if name in TRIGGER_SIZE else None
        rot = aim_rot(loc, CAM_TARGETS[name]) if name in CAM_TARGETS else None
        make_empty(name, loc, col, props=props, rot=rot)
    for (name, loc, color, intensity, radius) in LIGHT_ANCHORS:
        make_empty(name, loc, col, props={"color": color, "intensity": float(intensity), "radius": float(radius)})


# ============================================================================ materials / paint
ACCENT_NAMES = {"TF_Ditch_Scales", P_VFILL, P_VDRAIN, P_GAUGE}
WOOD_NAMES = {"TF_NetRack", P_BRIDGE} | set(PROP_NAMES)


def role_for(name):
    if name.startswith("OVERLAY_"):
        return "corrupt"
    if name in ACCENT_NAMES:
        return "accent"
    if name in WOOD_NAMES or name.startswith("PROP_"):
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
        return 0.0 if name.endswith(("01", "02")) and "Crate" not in name else 0.9
    if name.startswith("PART_"):
        if name == P_BRIDGE:
            return BRIDGE_Z0 - 0.62
        if name in (P_VFILL, P_VDRAIN):
            return 0.9
        if name == P_GAUGE:
            return 0.9
        if name == P_GATE:
            return 0.9
        if name == P_ORB:
            return 0.5
        return 0.0
    if name.startswith("OVERLAY_"):
        if "Haze_Floor_01" in name:
            return 0.0
        if "Haze_Floor" in name:
            return 0.9
        if "DarkWater" in name:
            return -0.34
        if "Sludge" in name:
            return -3.09
        if "Crystals" in name:
            return 0.5
        return 0.0
    if name in ("TF_Outer_Ground", "TF_Outer_Rim", "TF_Outer_Walls", "TF_Entry_Arch", "TF_Outer_Decor", "TF_NetRack", "TF_Stairs", "TF_Piers"):
        return 0.0
    if name in ("TF_Inner_Ground", "TF_Inner_Walls", "TF_Bridgeheads", "TF_Valve_Houses", "TF_Ditch_Scales", "TF_Corridor"):
        return 0.9
    if name in ("TF_Boss_Floor", "TF_Boss_Walls", "TF_Boss_Pillars"):
        return 0.9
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
    rad = np.sqrt(x * x + (y - 82.0) ** 2)

    if name.startswith("OVERLAY_"):
        rgb, alpha = lib.col_corrupt(A, name, zrel, alpha_val=0.28)
        if "DarkWater" in name:
            rgb = (hex2lin('#0C1A20')[None, :] * (0.75 + 0.4 * sinnoise(x * 0.8, y * 0.8, z, seed)[:, None]))
            alpha = np.full(A['nl'], 0.55, np.float32)
    elif role == "stone":
        if name == "TF_Outer_Ground":
            rgb = lib.col_stone(A, '#8A8376', zrel, seed, flat=True, moss_hex='#4E6455')
            # wet edge near pool
            wet = ((np.abs(x) < 14.0) & (y > 6.0) & (y < 28.0))[:, None]
            rgb = np.where(wet, rgb * 0.86 + hex2lin('#2E4A44')[None, :] * 0.14, rgb)
        elif name == "TF_Outer_Rim":
            rgb = lib.col_stone(A, '#6F766C', zrel, seed, moss_hex='#3F6656')
            pool = (zrel < -0.05)[:, None]
            rgb = np.where(pool, hex2lin('#3A4A44')[None, :] * (0.8 + 0.35 * sinnoise(x * 1.3, y * 1.3, z * 3.0, seed)[:, None]), rgb)
        elif name == "TF_Piers":
            rgb = lib.col_stone(A, '#66706A', zrel, seed, moss_hex='#3F6A5C')
            wetb = (zrel < 0.15)[:, None]
            rgb = np.where(wetb, rgb * 0.7 + hex2lin('#263E3C')[None, :] * 0.3, rgb)
        elif name in ("TF_Outer_Walls", "TF_Inner_Walls", "TF_Boss_Walls", "TF_Entry_Arch", "TF_Outer_Decor"):
            rgb = lib.col_stone(A, '#8C8578', zrel, seed, moss_hex='#405F52')
            h = np.clip((z - base_z) / 7.0, 0.0, 1.0)
            rgb = rgb * (0.84 + 0.24 * h)[:, None]
        elif name == "TF_Inner_Ground":
            rgb = lib.col_stone(A, '#7E847B', zrel + 0.5, seed, flat=False, moss_hex='#3C665C')
            ditch = ((y > 43.8) & (y < 52.2) & (z < 0.85))[:, None]
            rgb = np.where(ditch, hex2lin('#39443E')[None, :] * (0.72 + 0.45 * sinnoise(x * 1.1, y * 1.1, z * 2.0, seed)[:, None]), rgb)
        elif name == "TF_Bridgeheads":
            rgb = lib.col_stone(A, '#89867A', zrel, seed, moss_hex='#3F645A')
        elif name in ("TF_Stairs", "TF_Corridor"):
            rgb = lib.col_stone(A, '#8A8478', zrel + 0.3, seed, moss_hex='#44604F')
        elif name == "TF_Boss_Floor":
            rgb = lib.col_stone(A, '#7B8088', zrel, seed, flat=True, moss_hex='#3F5E60')
            basin = (rad < 2.5)[:, None]
            wcol = hex2lin('#144A66')[None, :] * (0.8 + 0.3 * sinnoise(x * 1.4, y * 1.4, z * 2.2, seed)[:, None]) \
                   + hex2lin('#3FA9C0')[None, :] * (0.22 * np.clip(np.sin(x * 3.0 + y * 2.0), 0.0, 1.0)[:, None])
            rgb = np.where(basin, wcol, rgb)
            chan = ((z > 0.906) & (z < 0.915))[:, None]
            rgb = np.where(chan, hex2lin('#1C3E4A')[None, :] * (0.8 + 0.35 * sinnoise(x * 2.0, y * 2.0, z, seed)[:, None]), rgb)
            ridge = (z > 0.915)[:, None]
            rgb = np.where(ridge, hex2lin('#A8A392')[None, :] * (0.85 + 0.2 * fr[:, None]), rgb)
            # concentric rings pattern
            ring = (0.5 + 0.5 * np.sin(rad * 3.0))[:, None]
            outer = (~basin) & (~chan) & (~ridge)
            rgb = np.where(outer, rgb * (0.92 + 0.10 * ring), rgb)
        elif name == "TF_Boss_Pillars":
            rgb = lib.col_stone(A, '#6E7278', zrel, seed, moss_hex='#3D5C5E')
        elif name == "TF_Valve_Houses":
            rgb = lib.col_stone(A, '#84867E', zrel, seed, moss_hex='#3F645C')
            top = (zrel > 1.78)[:, None]
            rgb = np.where(top, rgb * 1.10, rgb)
        elif name == P_GATE:
            rgb = lib.col_stone(A, '#8D8B80', zrel, seed, moss_hex='#3F645C')
            med = ((np.abs(x) < 0.58) & (np.abs(zrel - 1.4) < 0.58))[:, None]
            rgb = np.where(med, hex2lin('#B4863A')[None, :] * (0.82 + 0.28 * fr[:, None]), rgb)
        elif name == P_ORB:
            rgb = lib.col_stone(A, '#A29A88', zrel, seed, moss_hex='#4A6158')
            pit = (zrel > 1.02)[:, None] & (rad < 0.4)[:, None]
            rgb = np.where(pit, hex2lin('#3FA9C0')[None, :] * (0.8 + 0.2 * sinnoise(x * 3, y * 3, z * 3, seed)[:, None]), rgb)
        else:
            rgb = lib.col_stone(A, '#89857A', zrel, seed, moss_hex='#4F6445')
    elif role == "wood":
        if name == P_BRIDGE:
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#3E2A18', light_hex='#8E6A44', coord_mode='x')
            floats = (zrel < -0.31)[:, None]
            rgb = np.where(floats, hex2lin('#3C4046')[None, :] * (0.8 + 0.3 * fr[:, None]), rgb)
            curb = (zrel > 0.01)[:, None]
            rgb = np.where(curb, hex2lin('#6B4A2A')[None, :] * (0.85 + 0.25 * fr[:, None]), rgb)
            gap = ((np.abs((y % 1.0) - 0.5) > 0.44) & (~floats[:, 0]))[:, None]
            rgb = np.where(gap, rgb * 0.72, rgb)
        elif name.startswith("PROP_TideFortInt_Barrel"):
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#4B321D', light_hex='#8E633D')
            band = ((zrel % 0.82) < 0.11) | ((zrel % 0.82) > 0.71)
            rgb = np.where(band[:, None], hex2lin('#474C55')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
        elif name == "TF_NetRack":
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#4A3624', light_hex='#9C7A52')
            net = ((x > -15.9) & (x < -15.1) & (z > 1.0) & (z < 2.2))[:, None]
            rgb = np.where(net, hex2lin('#7A8A80')[None, :] * (0.75 + 0.3 * fr[:, None]), rgb)
        else:
            rgb = lib.col_wood(A, name, zrel, seed)
    else:  # accent
        if name == "TF_Ditch_Scales":
            base = hex2lin('#4A4638')
            gold = hex2lin('#C9B27A')
            hi = hex2lin('#FFE08A')
            tick = ((np.abs(z - 0.7) < 0.075) & (x > 5.15))[:, None]
            other = ((x > 5.15) & (~((np.abs(z - 0.7) < 0.075))))[:, None]
            rgb = base[None, :] * (0.8 + 0.3 * fr[:, None])
            rgb = np.where(other, gold[None, :] * (0.85 + 0.2 * fr[:, None]), rgb)
            rgb = np.where(tick, hi[None, :] * (0.95 + 0.12 * sinnoise(x, y, z, seed)[:, None]), rgb)
        elif name in (P_VFILL, P_VDRAIN):
            rgb = lib.col_accent(A, '#8A5A34', seed)
            rim = (np.abs(zrel - 1.15) < 0.25)[:, None]
            rgb = np.where(rim, hex2lin('#D0A85A')[None, :] * (0.82 + 0.25 * fr[:, None]), rgb)
        elif name == P_GAUGE:
            rgb = lib.col_stone(A, '#9A917C', zrel, seed, moss_hex='#55685C')
            marks = ((y < 52.78) & (np.abs(x - 2.5) < 0.34))[:, None]
            tick2 = (np.abs(zrel - 1.54) < 0.10)[:, None]
            others = marks & (~tick2)
            rgb = np.where(others, hex2lin('#D8C48A')[None, :] * (0.85 + 0.2 * fr[:, None]), rgb)
            rgb = np.where(marks & tick2, hex2lin('#FFE08A')[None, :] * (0.95 + 0.15 * fr[:, None]), rgb)
        else:
            rgb = lib.col_accent(A, '#B4863A', seed)
    rgb = np.asarray(rgb, dtype=np.float32)
    if name.startswith("PART_") or name.startswith("OVERLAY_"):
        if "Haze" not in name and "DarkWater" not in name:
            if name in (P_VFILL, P_VDRAIN):
                pass
            else:
                h = np.clip(zrel / 1.4, 0.0, 1.0)
                rgb = rgb * (0.82 + 0.18 * h)[:, None]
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


# ============================================================================ previews
R4_VIEWS = [
    ("entry", (0.0, 2.0, 1.6), (0.0, 16.0, 2.0), 16.0),
    ("puzzle", (-4.0, 41.0, 2.6), (2.0, 48.0, 1.4), 16.0),
    ("boss_entrance", (0.0, 66.5, 2.5), (0.0, 84.0, 2.2), 16.0),
    ("core", (2.0, 75.5, 3.4), (0.0, 82.0, 1.4), 16.0),
]


def render_previews(scn):
    cam, rig_col = lib.setup_preview(scn, RIG_NAME)
    lib.render_top(scn, cam, None, "scene_tidefort_r2_top.png", center=(0.0, 48.0, 50.0), ortho=100.0)
    lib.render_top(scn, cam, 1, "scene_tidefort_r2_top_L1.png", center=(0.0, 15.0, 50.0), ortho=46.0)
    lib.render_top(scn, cam, 2, "scene_tidefort_r2_top_L2.png", center=(0.0, 48.0, 50.0), ortho=58.0)
    lib.render_top(scn, cam, 3, "scene_tidefort_r2_top_L3.png", center=(0.0, 80.0, 50.0), ortho=36.0)
    lib.render_round4(scn, RIG_NAME, "scene_tidefort", R4_VIEWS,
                      mat_names=("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"), lum_from="puzzle")
    lib.render_round5(scn, RIG_NAME, "scene_tidefort", R4_VIEWS, COL_OV)


def main():
    t0 = time.time()
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    lib.clean_scene(SCENE_NAME, "Scene_TideFort")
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
    print("S5 build done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()


