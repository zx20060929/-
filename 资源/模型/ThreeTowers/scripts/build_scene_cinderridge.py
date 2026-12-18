# -*- coding: utf-8 -*-
# 《三塔之村》内部场景 S6：余烬岗 (Cinderwatch Ridge Interior)
# 集合 Scene_CinderRidge / 导出 scene_cinder_ridge.glb
import bpy, bmesh, os, math, time, random, sys
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

_SD = os.path.dirname(os.path.abspath(__file__))
if _SD not in sys.path:
    sys.path.insert(0, _SD)
import scene_lib as lib
from scene_lib import Geo, make_obj, make_empty, boolean_cut, aim_rot, ROOT, PREVIEW_DIR, SEED, hex2lin, sinnoise

SCENE_NAME = "Scene_CinderRidge"
COL_BODY = "Scene_CinderRidge"
COL_PART = "Scene_CinderRidge_Interactive"
COL_PROP = "Scene_CinderRidge_Props"
COL_OV = "Scene_CinderRidge_Overlay_Corrupt"
COL_COL = "Scene_CinderRidge_Collision"
COL_ANC = "Scene_CinderRidge_Anchors"
COLS = (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC)
PREFIX = "CR_"
TAG = "S6 余烬岗内部"
RIG_NAME = "ScenePreview_Rig_CinderRidge"
BUDGET_VISIBLE = 30000
AO_STRENGTH = 0.65
AO_SAMPLES = 128
AO_DISTANCE = 3.5
PLAN_ALL = "1,2,3"

BODY_NAMES = [
    "CR_Outer_Terraces", "CR_Outer_Cliffs", "CR_Entry_Arch", "CR_Outer_Decor", "CR_Stairs",
    "CR_Inner_Ground", "CR_Inner_Walls", "CR_Corridor_Floor", "CR_Boss_Floor", "CR_Boss_Walls",
    "CR_Boss_Pillars", "CR_Inner_Rune",
]

Z_INNER = 3.2
Z_BOSS = 3.2

P_BRAZIERS = ["PART_CinderRidgeInt_Brazier_%02d" % (i + 1) for i in range(4)]
BRAZIER_POS = [(0.0, 36.0, Z_INNER), (8.0, 44.0, Z_INNER), (-8.0, 44.0, Z_INNER), (0.0, 52.0, Z_INNER)]
P_MURAL = "PART_CinderRidgeInt_Mural"
MURAL_O = (0.0, 55.68, 5.5)
P_GATE = "PART_CinderRidgeInt_Gate_Inner"
GATE_O = (0.0, 56.0, Z_INNER)
P_ORB = "PART_CinderRidgeInt_OrbPedestal"
ORB_O = (0.0, 78.0, 3.6)
PART_NAMES = P_BRAZIERS + [P_MURAL, P_GATE, P_ORB]
PART_PIVOTS = {}
for i, n in enumerate(P_BRAZIERS):
    PART_PIVOTS[n] = BRAZIER_POS[i]
PART_PIVOTS[P_MURAL] = MURAL_O
PART_PIVOTS[P_GATE] = GATE_O
PART_PIVOTS[P_ORB] = ORB_O

PROP_NAMES = ["PROP_CinderRidgeInt_BrazierDead_%02d" % (i + 1) for i in range(8)] + \
             ["PROP_CinderRidgeInt_CharredStakes_01", "PROP_CinderRidgeInt_BrokenShieldRack_01"]

OV_NAMES = ["OVERLAY_CinderRidgeInt_Haze_Floor_01", "OVERLAY_CinderRidgeInt_Haze_Floor_02",
            "OVERLAY_CinderRidgeInt_Haze_Floor_03"] + \
           ["OVERLAY_CinderRidgeInt_Ash_Brazier_%02d" % (i + 1) for i in range(4)] + \
           ["OVERLAY_CinderRidgeInt_Roots_Wall", "OVERLAY_CinderRidgeInt_Crystals_Orb",
            "OVERLAY_CinderRidgeInt_Roots_Gate"]

COL_NAMES = ["COL_CinderRidgeInt_Floor_Outer_01", "COL_CinderRidgeInt_Floor_Outer_02",
             "COL_CinderRidgeInt_Floor_Outer_03", "COL_CinderRidgeInt_Slope_01", "COL_CinderRidgeInt_Slope_02",
             "COL_CinderRidgeInt_Cliff_Edge", "COL_CinderRidgeInt_Floor_Inner", "COL_CinderRidgeInt_Floor_Boss",
             "COL_CinderRidgeInt_Wall_Outer", "COL_CinderRidgeInt_Pillars_Boss",
             "COL_PART_CinderRidgeInt_Gate_Inner"]

CAM_TARGETS = {
    "ANCHOR_cam_CinderRidge_boss_intro": (0.0, 86.0, 4.6),
    "ANCHOR_cam_CinderRidge_boss_end": (0.0, 78.0, 4.4),
}
FLAME_Z = Z_INNER + 1.7
ANCHOR_LIST = [
    ("ANCHOR_entry_CinderRidge", (0.0, 2.0, 0.0)),
    ("ANCHOR_exit_trigger_CinderRidge", (0.0, -1.1, 0.0)),
    ("ANCHOR_checkpoint_CinderRidge_01", (0.0, 4.0, 0.0)),
    ("ANCHOR_checkpoint_CinderRidge_02", (0.0, 38.0, Z_INNER)),
    ("ANCHOR_checkpoint_CinderRidge_03", (0.0, 66.0, Z_INNER)),
    ("ANCHOR_enemy_shade_CinderRidge_01", (-10.0, 14.0, 1.0)),
    ("ANCHOR_enemy_shade_CinderRidge_02", (10.0, 16.0, 1.0)),
    ("ANCHOR_enemy_knight_CinderRidge_01", (-8.0, 26.0, 2.0)),
    ("ANCHOR_enemy_knight_CinderRidge_02", (8.0, 28.0, 2.0)),
    ("ANCHOR_enemy_captain_CinderRidge_01", (0.0, 88.0, Z_BOSS)),
    ("ANCHOR_patrol_shade01_CinderRidge_01", (-12.0, 13.0, 1.0)),
    ("ANCHOR_patrol_shade01_CinderRidge_02", (-10.0, 16.0, 1.0)),
    ("ANCHOR_patrol_shade01_CinderRidge_03", (-6.0, 15.0, 1.0)),
    ("ANCHOR_patrol_shade02_CinderRidge_01", (6.0, 13.0, 1.0)),
    ("ANCHOR_patrol_shade02_CinderRidge_02", (10.0, 16.0, 1.0)),
    ("ANCHOR_patrol_shade02_CinderRidge_03", (8.0, 18.0, 1.0)),
    ("ANCHOR_patrol_knight01_CinderRidge_01", (-12.0, 24.0, 2.0)),
    ("ANCHOR_patrol_knight01_CinderRidge_02", (-8.0, 27.0, 2.0)),
    ("ANCHOR_patrol_knight01_CinderRidge_03", (-4.0, 28.0, 2.0)),
    ("ANCHOR_patrol_knight02_CinderRidge_01", (4.0, 23.0, 2.0)),
    ("ANCHOR_patrol_knight02_CinderRidge_02", (8.0, 28.0, 2.0)),
    ("ANCHOR_patrol_knight02_CinderRidge_03", (12.0, 26.0, 2.0)),
    ("ANCHOR_diary_CinderRidge_01", (14.0, 8.0, 0.95)),
    ("ANCHOR_diary_CinderRidge_02", (10.0, 40.0, 3.9)),
    ("ANCHOR_trigger_brazier_CinderRidge_01", (0.0, 36.0, FLAME_Z)),
    ("ANCHOR_trigger_brazier_CinderRidge_02", (8.0, 44.0, FLAME_Z)),
    ("ANCHOR_trigger_brazier_CinderRidge_03", (-8.0, 44.0, FLAME_Z)),
    ("ANCHOR_trigger_brazier_CinderRidge_04", (0.0, 52.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_01", (0.0, 36.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_02", (8.0, 44.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_03", (-8.0, 44.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_04", (0.0, 52.0, FLAME_Z)),
    ("ANCHOR_trigger_mural_CinderRidge", (0.0, 53.0, Z_INNER)),
    ("ANCHOR_trigger_gate_inner_CinderRidge", (0.0, 56.0, Z_INNER + 2.25)),
    ("ANCHOR_orb_CinderRidge", (0.0, 78.0, 4.8)),
    ("ANCHOR_cam_CinderRidge_boss_intro", (0.0, 62.5, 6.0)),
    ("ANCHOR_cam_CinderRidge_boss_end", (-4.2, 70.5, 5.6)),
]
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger_CinderRidge": (2.6, 1.6, 3.2),
    "ANCHOR_trigger_brazier_CinderRidge_01": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_brazier_CinderRidge_02": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_brazier_CinderRidge_03": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_brazier_CinderRidge_04": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_mural_CinderRidge": (2.0, 2.0, 2.0),
    "ANCHOR_trigger_gate_inner_CinderRidge": (4.4, 1.2, 4.8),
}
LIGHT_ANCHORS = [
    ("ANCHOR_light_CinderRidge_01", (0.0, 4.0, 6.0), "#CFE3F0", 1.4, 12.0),
    ("ANCHOR_light_CinderRidge_02", (0.0, 24.0, 6.5), "#C98A50", 1.8, 14.0),
    ("ANCHOR_light_CinderRidge_03", (0.0, 52.5, 6.4), "#D9742B", 2.4, 10.0),
    ("ANCHOR_light_CinderRidge_04", (0.0, 44.0, 7.2), "#CFE3F0", 1.6, 10.0),
    ("ANCHOR_light_CinderRidge_05", (0.0, 78.0, 13.0), "#F4E8C8", 3.2, 20.0),
    ("ANCHOR_light_CinderRidge_06", (0.0, 78.0, 4.2), "#B8683C", 1.6, 9.0),
    ("ANCHOR_light_CinderRidge_07", (0.0, 78.0, 5.8), "#F0A83C", 2.2, 10.0),
]
WALKABLE_SUPPORT = [
    "ANCHOR_entry_CinderRidge", "ANCHOR_exit_trigger_CinderRidge", "ANCHOR_checkpoint_CinderRidge_01",
    "ANCHOR_checkpoint_CinderRidge_02", "ANCHOR_checkpoint_CinderRidge_03",
    "ANCHOR_trigger_mural_CinderRidge", "ANCHOR_enemy_captain_CinderRidge_01",
]

R_OUTER = [(0.0, 2.0, 0.0, 2.4), (0.0, 8.6, 0.0, 2.4), (0.0, 9.4, 0.2, 2.4), (0.0, 10.6, 0.8, 2.4),
           (0.0, 11.4, 1.0, 2.4), (0.0, 18.6, 1.0, 2.4), (0.0, 19.4, 1.2, 2.4), (0.0, 20.6, 1.8, 2.4),
           (0.0, 21.4, 2.0, 2.4), (0.0, 29.4, 2.0, 2.4), (0.0, 30.4, 2.12, 2.4), (0.0, 33.6, 3.08, 2.4),
           (0.0, 34.4, 3.2, 2.4), (0.0, 38.0, 3.2, 3.0)]
R_INNER = [(0.0, 38.0, 3.2, 3.0), (0.0, 44.0, 3.2, 2.4), (0.0, 53.0, 3.2, 2.4)]
R_DEEP = [(0.0, 54.0, 3.2, 2.4), (0.0, 56.0, 3.2, 2.4), (0.0, 60.0, 3.2, 2.4), (0.0, 65.2, 3.2, 2.4), (0.0, 66.0, 3.2, 3.0),
          (0.0, 72.0, 3.2, 2.4), (0.0, 72.6, 3.2, 2.4), (3.819, 74.182, 3.2, 2.4), (5.4, 78.0, 3.2, 2.4),
          (3.819, 81.818, 3.2, 2.4), (0.0, 83.4, 3.2, 2.4), (0.0, 88.0, 3.2, 2.4)]
PATH_ROUTES = {
    "entry -> 三层台地 -> 台阶 -> 内院 (checkpoint_01/02)": R_OUTER,
    "checkpoint_02 -> 火盆圈 -> 壁画前 (mural)": R_INNER,
    "内院北侧 -> 石门 -> 走廊 -> 队长厅 (checkpoint_03)": R_DEEP,
    "队长厅入口 -> 宝珠环道 -> 队长 (captain)": R_DEEP[4:],
}
C_WALK = ["COL_CinderRidgeInt_Floor_Outer_01", "COL_CinderRidgeInt_Floor_Outer_02",
          "COL_CinderRidgeInt_Floor_Outer_03", "COL_CinderRidgeInt_Slope_01", "COL_CinderRidgeInt_Slope_02",
          "COL_CinderRidgeInt_Floor_Inner", "COL_CinderRidgeInt_Floor_Boss"]
MOTION_TESTS = [
    (P_GATE, "trans", ((0, 0, 1), [0.0, 1.125, 2.25, 3.375, 4.5]), "沿 +Z 上提 4.5m (石门开启)"),
]
MOTION_IGNORE = {}
AREA_CHECKS = [
    ("S6 外院三层台地 40x30", 40.0, 30.0, ">=10 宽"),
    ("S6 内院 直径24", 24.0, 24.0, ">=10 宽"),
    ("S6 队长厅 直径26", 26.0, 26.0, "24~28 直径"),
]

SPEC = dict(
    scene_name=SCENE_NAME, cols=list(COLS), tag=TAG, body_prefix=PREFIX,
    gltf_basename="scene_cinder_ridge.glb", report_basename="scene_cinder_ridge_export_report.txt",
    budget_visible=BUDGET_VISIBLE,
    expected_counts={COL_BODY: len(BODY_NAMES), COL_PART: len(PART_NAMES), COL_PROP: len(PROP_NAMES),
                     COL_OV: len(OV_NAMES), COL_COL: len(COL_NAMES), COL_ANC: len(ANCHOR_LIST) + len(LIGHT_ANCHORS)},
    part_expected=PART_PIVOTS,
    col_part_expected={"COL_PART_CinderRidgeInt_Gate_Inner": GATE_O},
    anchor_expected=[n for (n, _) in ANCHOR_LIST] + [n for (n, *_r) in LIGHT_ANCHORS],
    entry_name="ANCHOR_entry_CinderRidge", entry_pos=(0.0, 2.0, 0.0),
    trigger_size=TRIGGER_SIZE, path_routes=PATH_ROUTES, walkable_support=WALKABLE_SUPPORT,
    cwalk=C_WALK, vis_extra_part=[], motion_tests=MOTION_TESTS, motion_ignore=MOTION_IGNORE,
    area_checks=AREA_CHECKS,
    origin_detail="场景原点=外院入口地面中心 (0,0,0); ANCHOR_entry_CinderRidge=(0,2,0) 位于 z=0 地面 (面朝 +Y); 全部 PART 原点在轴心/运动基准 (brazier 底心; mural 壁画中心; gate 底心; orb 底座底心); COL_PART_* 原点与对应 PART 一致; 静态主体/覆盖层/非 PART 碰撞原点在 (0,0,0)",
    floor_checks=[("CR_Inner_Ground", 3.2), ("CR_Boss_Floor", 3.2), ("CR_Corridor_Floor", 3.19)],
    export_active="CR_Outer_Terraces",
    report_intro=[
        "坐标系        : 内部场景独立文件, 放在世界原点 (0,0,0) 加载 (不要加外部余烬岗的 place (55,95,36)); 场景原点=外院入口地面中心 z=0; 入口 ANCHOR_entry_CinderRidge 在 Blender (0,2,0) / glTF (0,0,-2), 玩家面朝 +Y (Blender) = -Z (glTF)",
        "空间布局      : 外院三层台地 x[-20,20] y[0,30] (T1 y0..9 z=0; 缓坡1 y9..11 宽6 x±3 升1m; T2 y11..19 z=1; 缓坡2 y19..21 宽6 升1m; T3 y21..30 z=2); 台阶 y30..34 宽8 升1.2m 到内院 z=3.2 (8级, 坡度16.7°); 内院圆形 圆心(0,44) 半径12 z=3.2 (南侧 x±4.9 y<34 台阶缺口与台阶齐平相接; 北侧岩壁+壁龛石门+壁画); 岩洞走廊 y56..65 宽4.8 (x±2.4); 深处队长厅 圆心(0,78) 内半径13 z=3.2 (中央圆台 r4 高0.4, 宝珠台, 5 根焦黑石柱, 地面 6 道暗红裂缝)",
    ],
    report_body=[
        "可动件 PART_ (原点=轴心/运动基准, 场景局部坐标; 已加 CinderRidgeInt 段避免重名):",
        " - PART_CinderRidgeInt_Brazier_01..04 (0,36)/(8,44)/(-8,44)/(0,52), z=3.2  内院火盆圈 r8 四只大铁火盆 直径1.4 高1.2 三足铁架, 原点=盆底中心; 按 1->2->3->4 (先近后远) 顺序点燃",
        " - PART_CinderRidgeInt_Mural           (0,55.68,5.5) 北侧岩壁浮雕壁画 宽6 x 高3 (原点=壁画中心, 面板法线朝 -Y): 4 团火焰由左到右由小变大 + 下方 1/2/3/4 圆点, 提示点燃顺序 先近后远",
        " - PART_CinderRidgeInt_Gate_Inner      (0,56,3.2)   4.0 宽 x 0.5 厚 x 4.5 高岩石闸门, 原点=底面中心; 沿 +Z 上提 4.5m 开启; COL_PART_CinderRidgeInt_Gate_Inner 同步",
        " - PART_CinderRidgeInt_OrbPedestal     (0,78,3.6)   石质宝珠台 直径1.2 高1.2 顶部凹坑, 位于队长厅中央圆台 (r4 顶面 z=3.6) 中心; ANCHOR_orb_CinderRidge (0,78,4.8) 在台顶",
        "",
        "覆盖层 OVERLAY_* (独立对象, M_Corrupt; 按区域/谜题分组):",
        " - 薄雾: OVERLAY_CinderRidgeInt_Haze_Floor_01 (外院) / _02 (内院) / _03 (走廊+队长厅), 顶点 alpha≈0.28 (BLEND, 可调)",
        " - OVERLAY_CinderRidgeInt_Ash_Brazier_01..04: 四只火盆里的黑色灰烬堆, 点燃后隐藏",
        " - OVERLAY_CinderRidgeInt_Roots_Wall: 沿岩壁/廊壁缠绕的黑紫根须",
        " - OVERLAY_CinderRidgeInt_Crystals_Orb: 宝珠台/圆台周围紫色晶簇, 队长被击败后隐藏",
        " - OVERLAY_CinderRidgeInt_Roots_Gate: 石门上的根须, 火盆试炼完成/石门升起后隐藏",
    ],
    report_notes=[
        " - 入口/出口: ANCHOR_entry_CinderRidge (0,2,0) 面朝 +Y; ANCHOR_exit_trigger_CinderRidge (0,-1.1,0, size 2.6x1.6x3.2)。",
        " - 检查点: 01 (0,4,0) 外院入口 / 02 (0,38,3.2) 内院 / 03 (0,66,3.2) 走廊尽头队长厅入口。",
        " - 外院战斗: 蚀影 ANCHOR_enemy_shade_CinderRidge_01/02 在第二层台地 (-10,14)/(10,16) z=1; 空甲骑士 ANCHOR_enemy_knight_CinderRidge_01/02 在第三层台地 (-8,26)/(8,28) z=2; 每组 3 个巡逻点 ANCHOR_patrol_*_CinderRidge_01..03。",
        " - 内院试炼 (传信火盆): 四只火盆 ANCHOR_trigger_brazier_CinderRidge_01..04 (盆口中心 z=4.9, size 1.5^3) 位于 (0,36)/(8,44)/(-8,44)/(0,52); 壁画 PART_Mural 提示 1->2->3->4 (由小到大, 先近后远); ANCHOR_trigger_mural_CinderRidge (0,53,3.2) 壁画前站位; 按序命中全部点燃后隐藏 OVERLAY_Roots_Gate 并将 PART_Gate_Inner 上提 4.5m (ANCHOR_trigger_gate_inner_CinderRidge (0,56,5.45, size 4.4x1.2x4.8)); 错误顺序复位全部火盆。",
        " - 深处 Boss: 队长厅 圆心 (0,78) r13; ANCHOR_enemy_captain_CinderRidge_01 (0,88,3.2) 面朝 -Y; ANCHOR_orb_CinderRidge (0,78,4.8) 宝珠; 演出相机 ANCHOR_cam_CinderRidge_boss_intro (0,62.5,6.0) 看向 (0,86,4.6) / ANCHOR_cam_CinderRidge_boss_end (-4.2,70.5,5.6) 看向 (0,78,4.4)。",
        " - 日记: ANCHOR_diary_CinderRidge_01 (14,8,0.95) 外院 / ANCHOR_diary_CinderRidge_02 (10,40,3.9) 内院。",
        " - 动态光: ANCHOR_light_CinderRidge_01..07 (共 7 个 <=8; extras color/intensity/radius): 外院 2 (入口冷白 + 第三台地微弱暖橙), 内院 2 (壁画暖橙 + 中央冷白), 深处 3 (顶部主光 + 地面裂缝暗红 + 宝珠台暖金)。",
        "",
        "注意事项:",
        " - 独立内部场景: 放在世界原点 (0,0,0) 加载, 不要加外部余烬岗的 place (55,95,36); 场景原点=外院入口地面中心 z=0。",
        " - 前缀识别: CR_* = 静态可见主体 (12 对象), PART_* = 互动部件 (7), PROP_* = 道具 (10: 8 只焦黑火盆 PROP_..._BrazierDead_01..08 + 焦木桩 + 断盾架, 单个<=150), OVERLAY_* = 覆盖层 (10, M_Corrupt), COL_* = 碰撞代理 (11, 线框不渲染), ANCHOR_* = 锚点 (44)。",
        " - COL_* 无材质、不渲染; 台地间缓坡 COL_Slope_01/02 与台阶 (含在 COL_Floor_Inner 内) 为坡面; 外院两侧悬崖边缘与三层台地落差由碰撞体/引擎阻挡处理; 队长厅圆台 r4 高0.4 需跳跃 (碰撞地面按 z=3.2 平地处理, 圆台为可视+可行走台阶)。",
        " - 顶点色 COLOR_0 为线性 RGB, 不要 sRGB 解码; 所有网格带 UV 与 Col; 无贴图依赖; M_Corrupt 的 alpha 用于薄雾; 全部 doubleSided=true。",
        " - 导出不含相机/灯光/预览灯架 (ScenePreview_Rig_CinderRidge 的 PV_Cam/PV_Sun_Key/PV_Sun_Fill 未导出); 7 个动态光由 ANCHOR_light_* 描述, 由引擎创建; 点燃火盆后引擎可在 ANCHOR_flame_CinderRidge_01..04 加暖黄光/火焰特效。",
    ],
)

BODY_NAMES = [
    "CR_Outer_Terraces", "CR_Outer_Cliffs", "CR_Entry_Arch", "CR_Outer_Decor", "CR_Stairs",
    "CR_Inner_Ground", "CR_Inner_Walls", "CR_Corridor_Floor", "CR_Boss_Floor", "CR_Boss_Dais",
    "CR_Boss_Walls", "CR_Boss_Pillars", "CR_Inner_Rune",
]

Z_INNER = 3.2
Z_BOSS = 3.2

P_BRAZIERS = ["PART_CinderRidgeInt_Brazier_%02d" % (i + 1) for i in range(4)]
BRAZIER_POS = [(0.0, 36.0, Z_INNER), (8.0, 44.0, Z_INNER), (-8.0, 44.0, Z_INNER), (0.0, 52.0, Z_INNER)]
P_MURAL = "PART_CinderRidgeInt_Mural"
MURAL_O = (0.0, 55.68, 5.5)
P_GATE = "PART_CinderRidgeInt_Gate_Inner"
GATE_O = (0.0, 56.0, Z_INNER)
P_ORB = "PART_CinderRidgeInt_OrbPedestal"
ORB_O = (0.0, 78.0, 3.6)
PART_NAMES = P_BRAZIERS + [P_MURAL, P_GATE, P_ORB]
PART_PIVOTS = {}
for i, n in enumerate(P_BRAZIERS):
    PART_PIVOTS[n] = BRAZIER_POS[i]
PART_PIVOTS[P_MURAL] = MURAL_O
PART_PIVOTS[P_GATE] = GATE_O
PART_PIVOTS[P_ORB] = ORB_O

PROP_NAMES = ["PROP_CinderRidgeInt_BrazierDead_%02d" % (i + 1) for i in range(8)] + \
             ["PROP_CinderRidgeInt_CharredStakes_01", "PROP_CinderRidgeInt_BrokenShieldRack_01"]

OV_NAMES = ["OVERLAY_CinderRidgeInt_Haze_Floor_01", "OVERLAY_CinderRidgeInt_Haze_Floor_02",
            "OVERLAY_CinderRidgeInt_Haze_Floor_03"] + \
           ["OVERLAY_CinderRidgeInt_Ash_Brazier_%02d" % (i + 1) for i in range(4)] + \
           ["OVERLAY_CinderRidgeInt_Roots_Wall", "OVERLAY_CinderRidgeInt_Crystals_Orb",
            "OVERLAY_CinderRidgeInt_Roots_Gate"]

COL_NAMES = ["COL_CinderRidgeInt_Floor_Outer_01", "COL_CinderRidgeInt_Floor_Outer_02",
             "COL_CinderRidgeInt_Floor_Outer_03", "COL_CinderRidgeInt_Slope_01", "COL_CinderRidgeInt_Slope_02",
             "COL_CinderRidgeInt_Cliff_Edge", "COL_CinderRidgeInt_Floor_Inner", "COL_CinderRidgeInt_Floor_Boss",
             "COL_CinderRidgeInt_Wall_Outer", "COL_CinderRidgeInt_Pillars_Boss",
             "COL_PART_CinderRidgeInt_Gate_Inner"]

CAM_TARGETS = {
    "ANCHOR_cam_CinderRidge_boss_intro": (0.0, 86.0, 4.6),
    "ANCHOR_cam_CinderRidge_boss_end": (0.0, 78.0, 4.4),
}
FLAME_Z = Z_INNER + 1.7
ANCHOR_LIST = [
    ("ANCHOR_entry_CinderRidge", (0.0, 2.0, 0.0)),
    ("ANCHOR_exit_trigger_CinderRidge", (0.0, -1.1, 0.0)),
    ("ANCHOR_checkpoint_CinderRidge_01", (0.0, 4.0, 0.0)),
    ("ANCHOR_checkpoint_CinderRidge_02", (0.0, 38.0, Z_INNER)),
    ("ANCHOR_checkpoint_CinderRidge_03", (0.0, 66.0, Z_INNER)),
    ("ANCHOR_enemy_shade_CinderRidge_01", (-10.0, 14.0, 1.0)),
    ("ANCHOR_enemy_shade_CinderRidge_02", (10.0, 16.0, 1.0)),
    ("ANCHOR_enemy_knight_CinderRidge_01", (-8.0, 26.0, 2.0)),
    ("ANCHOR_enemy_knight_CinderRidge_02", (8.0, 28.0, 2.0)),
    ("ANCHOR_enemy_captain_CinderRidge_01", (0.0, 88.0, Z_BOSS)),
    ("ANCHOR_patrol_shade01_CinderRidge_01", (-12.0, 13.0, 1.0)),
    ("ANCHOR_patrol_shade01_CinderRidge_02", (-10.0, 16.0, 1.0)),
    ("ANCHOR_patrol_shade01_CinderRidge_03", (-6.0, 15.0, 1.0)),
    ("ANCHOR_patrol_shade02_CinderRidge_01", (6.0, 13.0, 1.0)),
    ("ANCHOR_patrol_shade02_CinderRidge_02", (10.0, 16.0, 1.0)),
    ("ANCHOR_patrol_shade02_CinderRidge_03", (8.0, 18.0, 1.0)),
    ("ANCHOR_patrol_knight01_CinderRidge_01", (-12.0, 24.0, 2.0)),
    ("ANCHOR_patrol_knight01_CinderRidge_02", (-8.0, 27.0, 2.0)),
    ("ANCHOR_patrol_knight01_CinderRidge_03", (-4.0, 28.0, 2.0)),
    ("ANCHOR_patrol_knight02_CinderRidge_01", (4.0, 23.0, 2.0)),
    ("ANCHOR_patrol_knight02_CinderRidge_02", (8.0, 28.0, 2.0)),
    ("ANCHOR_patrol_knight02_CinderRidge_03", (12.0, 26.0, 2.0)),
    ("ANCHOR_diary_CinderRidge_01", (14.0, 8.0, 0.95)),
    ("ANCHOR_diary_CinderRidge_02", (10.0, 40.0, 3.9)),
    ("ANCHOR_trigger_brazier_CinderRidge_01", (0.0, 36.0, FLAME_Z)),
    ("ANCHOR_trigger_brazier_CinderRidge_02", (8.0, 44.0, FLAME_Z)),
    ("ANCHOR_trigger_brazier_CinderRidge_03", (-8.0, 44.0, FLAME_Z)),
    ("ANCHOR_trigger_brazier_CinderRidge_04", (0.0, 52.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_01", (0.0, 36.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_02", (8.0, 44.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_03", (-8.0, 44.0, FLAME_Z)),
    ("ANCHOR_flame_CinderRidge_04", (0.0, 52.0, FLAME_Z)),
    ("ANCHOR_trigger_mural_CinderRidge", (0.0, 53.0, Z_INNER)),
    ("ANCHOR_trigger_gate_inner_CinderRidge", (0.0, 56.0, Z_INNER + 2.25)),
    ("ANCHOR_orb_CinderRidge", (0.0, 78.0, 4.8)),
    ("ANCHOR_cam_CinderRidge_boss_intro", (0.0, 62.5, 6.0)),
    ("ANCHOR_cam_CinderRidge_boss_end", (-4.2, 70.5, 5.6)),
]
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger_CinderRidge": (2.6, 1.6, 3.2),
    "ANCHOR_trigger_brazier_CinderRidge_01": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_brazier_CinderRidge_02": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_brazier_CinderRidge_03": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_brazier_CinderRidge_04": (1.5, 1.5, 1.5),
    "ANCHOR_trigger_mural_CinderRidge": (2.0, 2.0, 2.0),
    "ANCHOR_trigger_gate_inner_CinderRidge": (4.4, 1.2, 4.8),
}
LIGHT_ANCHORS = [
    ("ANCHOR_light_CinderRidge_01", (0.0, 4.0, 6.0), "#CFE3F0", 1.4, 12.0),
    ("ANCHOR_light_CinderRidge_02", (0.0, 24.0, 6.5), "#C98A50", 1.8, 14.0),
    ("ANCHOR_light_CinderRidge_03", (0.0, 52.5, 6.4), "#D9742B", 2.4, 10.0),
    ("ANCHOR_light_CinderRidge_04", (0.0, 44.0, 7.2), "#CFE3F0", 1.6, 10.0),
    ("ANCHOR_light_CinderRidge_05", (0.0, 78.0, 13.0), "#F4E8C8", 3.2, 20.0),
    ("ANCHOR_light_CinderRidge_06", (0.0, 78.0, 4.2), "#B8683C", 1.6, 9.0),
    ("ANCHOR_light_CinderRidge_07", (0.0, 78.0, 5.8), "#F0A83C", 2.2, 10.0),
]
WALKABLE_SUPPORT = [
    "ANCHOR_entry_CinderRidge", "ANCHOR_exit_trigger_CinderRidge", "ANCHOR_checkpoint_CinderRidge_01",
    "ANCHOR_checkpoint_CinderRidge_02", "ANCHOR_checkpoint_CinderRidge_03",
    "ANCHOR_trigger_mural_CinderRidge", "ANCHOR_enemy_captain_CinderRidge_01",
]

R_OUTER = [(0.0, 2.0, 0.0, 2.4), (0.0, 8.6, 0.0, 2.4), (0.0, 9.4, 0.2, 2.4), (0.0, 10.6, 0.8, 2.4),
           (0.0, 11.4, 1.0, 2.4), (0.0, 18.6, 1.0, 2.4), (0.0, 19.4, 1.2, 2.4), (0.0, 20.6, 1.8, 2.4),
           (0.0, 21.4, 2.0, 2.4), (0.0, 29.4, 2.0, 2.4), (0.0, 30.4, 2.12, 2.4), (0.0, 33.6, 3.08, 2.4),
           (0.0, 34.4, 3.2, 2.4), (0.0, 38.0, 3.2, 3.0)]
R_INNER = [(0.0, 38.0, 3.2, 3.0), (0.0, 44.0, 3.2, 2.4), (0.0, 53.0, 3.2, 2.4)]
R_DEEP = [(0.0, 54.0, 3.2, 2.4), (0.0, 56.0, 3.2, 2.4), (0.0, 60.0, 3.2, 2.4), (0.0, 65.2, 3.2, 2.4), (0.0, 66.0, 3.2, 3.0),
          (0.0, 72.0, 3.2, 2.4), (0.0, 72.6, 3.2, 2.4), (3.819, 74.182, 3.2, 2.4), (5.4, 78.0, 3.2, 2.4),
          (3.819, 81.818, 3.2, 2.4), (0.0, 83.4, 3.2, 2.4), (0.0, 88.0, 3.2, 2.4)]
PATH_ROUTES = {
    "entry -> 三层台地 -> 台阶 -> 内院 (checkpoint_01/02)": R_OUTER,
    "checkpoint_02 -> 火盆圈 -> 壁画前 (mural)": R_INNER,
    "内院北侧 -> 石门 -> 走廊 -> 队长厅 (checkpoint_03)": R_DEEP,
    "队长厅入口 -> 宝珠环道 -> 队长 (captain)": R_DEEP[4:],
}
C_WALK = ["COL_CinderRidgeInt_Floor_Outer_01", "COL_CinderRidgeInt_Floor_Outer_02",
          "COL_CinderRidgeInt_Floor_Outer_03", "COL_CinderRidgeInt_Slope_01", "COL_CinderRidgeInt_Slope_02",
          "COL_CinderRidgeInt_Floor_Inner", "COL_CinderRidgeInt_Floor_Boss"]
MOTION_TESTS = [
    (P_GATE, "trans", ((0, 0, 1), [0.0, 1.125, 2.25, 3.375, 4.5]), "沿 +Z 上提 4.5m (石门开启)"),
]
MOTION_IGNORE = {}
AREA_CHECKS = [
    ("S6 外院三层台地 40x30", 40.0, 30.0, ">=10 宽"),
    ("S6 内院 直径24", 24.0, 24.0, ">=10 宽"),
    ("S6 队长厅 直径26", 26.0, 26.0, "24~28 直径"),
]

SPEC = dict(
    scene_name=SCENE_NAME, cols=list(COLS), tag=TAG, body_prefix=PREFIX,
    gltf_basename="scene_cinder_ridge.glb", report_basename="scene_cinder_ridge_export_report.txt",
    budget_visible=BUDGET_VISIBLE,
    expected_counts={COL_BODY: len(BODY_NAMES), COL_PART: len(PART_NAMES), COL_PROP: len(PROP_NAMES),
                     COL_OV: len(OV_NAMES), COL_COL: len(COL_NAMES), COL_ANC: len(ANCHOR_LIST) + len(LIGHT_ANCHORS)},
    part_expected=PART_PIVOTS,
    col_part_expected={"COL_PART_CinderRidgeInt_Gate_Inner": GATE_O},
    anchor_expected=[n for (n, _) in ANCHOR_LIST] + [n for (n, *_r) in LIGHT_ANCHORS],
    entry_name="ANCHOR_entry_CinderRidge", entry_pos=(0.0, 2.0, 0.0),
    trigger_size=TRIGGER_SIZE, path_routes=PATH_ROUTES, walkable_support=WALKABLE_SUPPORT,
    cwalk=C_WALK, vis_extra_part=[], motion_tests=MOTION_TESTS, motion_ignore=MOTION_IGNORE,
    area_checks=AREA_CHECKS,
    origin_detail="场景原点=外院入口地面中心 (0,0,0); ANCHOR_entry_CinderRidge=(0,2,0) 位于 z=0 地面 (面朝 +Y); 全部 PART 原点在轴心/运动基准 (brazier 底心; mural 壁画中心; gate 底心; orb 底座底心); COL_PART_* 原点与对应 PART 一致; 静态主体/覆盖层/非 PART 碰撞原点在 (0,0,0)",
    floor_checks=[("CR_Inner_Ground", 3.2), ("CR_Boss_Floor", 3.2), ("CR_Corridor_Floor", 3.19)],
    export_active="CR_Outer_Terraces",
    report_intro=[
        "坐标系        : 内部场景独立文件, 放在世界原点 (0,0,0) 加载 (不要加外部余烬岗的 place (55,95,36)); 场景原点=外院入口地面中心 z=0; 入口 ANCHOR_entry_CinderRidge 在 Blender (0,2,0) / glTF (0,0,-2), 玩家面朝 +Y (Blender) = -Z (glTF)",
        "空间布局      : 外院三层台地 x[-20,20] y[0,30] (T1 y0..9 z=0; 缓坡1 y9..11 宽6 x±3 升1m; T2 y11..19 z=1; 缓坡2 y19..21 宽6 升1m; T3 y21..30 z=2); 台阶 y30..34 宽8 升1.2m 到内院 z=3.2 (8级, 坡度16.7°); 内院圆形 圆心(0,44) 半径12 z=3.2 (北侧岩壁+石门+壁画); 岩洞走廊 y56..65 宽4.1 (x±2.05); 深处队长厅 圆心(0,78) 内半径13 z=3.2 (中央圆台 r4 高0.4, 宝珠台, 5 根焦黑石柱, 地面 6 道暗红裂缝)",
    ],
    report_body=[
        "可动件 PART_ (原点=轴心/运动基准, 场景局部坐标; 已加 CinderRidgeInt 段避免重名):",
        " - PART_CinderRidgeInt_Brazier_01..04 (0,36)/(8,44)/(-8,44)/(0,52), z=3.2  内院火盆圈 r8 四只大铁火盆 直径1.4 高1.2 三足铁架, 原点=盆底中心; 按 1->2->3->4 (先近后远) 顺序点燃",
        " - PART_CinderRidgeInt_Mural           (0,55.68,5.5) 北侧岩壁浮雕壁画 宽6 x 高3 (原点=壁画中心, 面板法线朝 -Y): 4 团火焰由左到右由小变大 + 下方 1/2/3/4 圆点, 提示点燃顺序 先近后远",
        " - PART_CinderRidgeInt_Gate_Inner      (0,56,3.2)   4.0 宽 x 0.5 厚 x 4.5 高岩石闸门, 原点=底面中心; 沿 +Z 上提 4.5m 开启; COL_PART_CinderRidgeInt_Gate_Inner 同步",
        " - PART_CinderRidgeInt_OrbPedestal     (0,78,3.6)   石质宝珠台 直径1.2 高1.2 顶部凹坑, 位于队长厅中央圆台 (r4 顶面 z=3.6) 中心; ANCHOR_orb_CinderRidge (0,78,4.8) 在台顶",
        "",
        "覆盖层 OVERLAY_* (独立对象, M_Corrupt; 按区域/谜题分组):",
        " - 薄雾: OVERLAY_CinderRidgeInt_Haze_Floor_01 (外院) / _02 (内院) / _03 (走廊+队长厅), 顶点 alpha≈0.28 (BLEND, 可调)",
        " - OVERLAY_CinderRidgeInt_Ash_Brazier_01..04: 四只火盆里的黑色灰烬堆, 点燃后隐藏",
        " - OVERLAY_CinderRidgeInt_Roots_Wall: 沿岩壁/廊壁缠绕的黑紫根须",
        " - OVERLAY_CinderRidgeInt_Crystals_Orb: 宝珠台/圆台周围紫色晶簇, 队长被击败后隐藏",
        " - OVERLAY_CinderRidgeInt_Roots_Gate: 石门上的根须, 火盆试炼完成/石门升起后隐藏",
    ],
    report_notes=[
        " - 入口/出口: ANCHOR_entry_CinderRidge (0,2,0) 面朝 +Y; ANCHOR_exit_trigger_CinderRidge (0,-1.1,0, size 2.6x1.6x3.2)。",
        " - 检查点: 01 (0,4,0) 外院入口 / 02 (0,38,3.2) 内院 / 03 (0,66,3.2) 走廊尽头队长厅入口。",
        " - 外院战斗: 蚀影 ANCHOR_enemy_shade_CinderRidge_01/02 在第二层台地 (-10,14)/(10,16) z=1; 空甲骑士 ANCHOR_enemy_knight_CinderRidge_01/02 在第三层台地 (-8,26)/(8,28) z=2; 每组 3 个巡逻点 ANCHOR_patrol_*_CinderRidge_01..03。",
        " - 内院试炼 (传信火盆): 四只火盆 ANCHOR_trigger_brazier_CinderRidge_01..04 (盆口中心 z=4.9, size 1.5^3) 位于 (0,36)/(8,44)/(-8,44)/(0,52); 壁画 PART_Mural 提示 1->2->3->4 (由小到大, 先近后远); ANCHOR_trigger_mural_CinderRidge (0,53,3.2) 壁画前站位; 按序命中全部点燃后隐藏 OVERLAY_Roots_Gate 并将 PART_Gate_Inner 上提 4.5m (ANCHOR_trigger_gate_inner_CinderRidge (0,56,5.45, size 4.4x1.2x4.8)); 错误顺序复位全部火盆。",
        " - 深处 Boss: 队长厅 圆心 (0,78) r13; ANCHOR_enemy_captain_CinderRidge_01 (0,88,3.2) 面朝 -Y; ANCHOR_orb_CinderRidge (0,78,4.8) 宝珠; 演出相机 ANCHOR_cam_CinderRidge_boss_intro (0,62.5,6.0) 看向 (0,86,4.6) / ANCHOR_cam_CinderRidge_boss_end (-4.2,70.5,5.6) 看向 (0,78,4.4)。",
        " - 日记: ANCHOR_diary_CinderRidge_01 (14,8,0.95) 外院 / ANCHOR_diary_CinderRidge_02 (10,40,3.9) 内院。",
        " - 动态光: ANCHOR_light_CinderRidge_01..07 (共 7 个 <=8; extras color/intensity/radius): 外院 2 (入口冷白 + 第三台地微弱暖橙), 内院 2 (壁画暖橙 + 中央冷白), 深处 3 (顶部主光 + 地面裂缝暗红 + 宝珠台暖金)。",
        "",
        "注意事项:",
        " - 独立内部场景: 放在世界原点 (0,0,0) 加载, 不要加外部余烬岗的 place (55,95,36); 场景原点=外院入口地面中心 z=0。",
        " - 前缀识别: CR_* = 静态可见主体 (13 对象), PART_* = 互动部件 (7), PROP_* = 道具 (10: 8 只焦黑火盆 PROP_..._BrazierDead_01..08 + 焦木桩 + 断盾架, 单个<=150), OVERLAY_* = 覆盖层 (10, M_Corrupt), COL_* = 碰撞代理 (11, 线框不渲染), ANCHOR_* = 锚点 (44)。",
        " - COL_* 无材质、不渲染; 台地间缓坡 COL_Slope_01/02 与台阶 (含在 COL_Floor_Inner 内) 为坡面; 外院两侧悬崖边缘与三层台地落差由碰撞体/引擎阻挡处理; 队长厅圆台 r4 高0.4 需跳跃 (碰撞地面按 z=3.2 平地处理, 圆台为可视+可行走台阶)。",
        " - 顶点色 COLOR_0 为线性 RGB, 不要 sRGB 解码; 所有网格带 UV 与 Col; 无贴图依赖; M_Corrupt 的 alpha 用于薄雾; 全部 doubleSided=true。",
        " - 导出不含相机/灯光/预览灯架 (ScenePreview_Rig_CinderRidge 的 PV_Cam/PV_Sun_Key/PV_Sun_Fill 未导出); 7 个动态光由 ANCHOR_light_* 描述, 由引擎创建; 点燃火盆后引擎可在 ANCHOR_flame_CinderRidge_01..04 加暖黄光/火焰特效。",
    ],
)


# ============================================================================ body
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

    # ---- Outer terraces: T1, ramp1, T2 (+side blocks y9..11), ramp2, T3 (+side blocks y19..21), entry threshold
    g = Geo()
    g.add_box_mm(-20.0, 20.0, 0.0, 9.0, -0.3, 0.0)
    g.add_box_mm(-1.6, 1.6, -1.2, 0.0, -0.3, 0.0)
    g.add_ramp(-3.0, 3.0, 9.0, 11.0, 0.0, 1.0, thick=0.3)
    g.add_box_mm(-20.0, -3.0, 9.0, 11.0, -0.3, 1.0)
    g.add_box_mm(3.0, 20.0, 9.0, 11.0, -0.3, 1.0)
    g.add_box_mm(-20.0, 20.0, 11.0, 19.0, -0.3, 1.0)
    g.add_ramp(-3.0, 3.0, 19.0, 21.0, 1.0, 2.0, thick=0.3)
    g.add_box_mm(-20.0, -3.0, 19.0, 21.0, -0.3, 2.0)
    g.add_box_mm(3.0, 20.0, 19.0, 21.0, -0.3, 2.0)
    g.add_box_mm(-20.0, 20.0, 21.0, 30.0, -0.3, 2.0)
    B("CR_Outer_Terraces", g, "1", bevel=0.04, jitter=0.012, seed=SEED + 1)

    # ---- Outer cliffs: perimeter rock walls + stairs cheeks + north retaining
    g = Geo()
    g.add_box_mm(-20.8, -1.6, -0.8, 0.0, 0.0, 5.0)
    g.add_box_mm(1.6, 20.8, -0.8, 0.0, 0.0, 5.2)
    g.add_box_mm(-20.8, -20.0, 0.0, 9.0, 0.0, 4.6)
    g.add_box_mm(-20.8, -20.0, 9.0, 19.0, 0.0, 5.4)
    g.add_box_mm(-20.8, -20.0, 19.0, 30.0, 0.0, 6.2)
    g.add_box_mm(20.0, 20.8, 0.0, 9.0, 0.0, 4.8)
    g.add_box_mm(20.0, 20.8, 9.0, 19.0, 0.0, 5.6)
    g.add_box_mm(20.0, 20.8, 19.0, 30.0, 0.0, 6.0)
    g.add_box_mm(-20.8, -4.0, 30.0, 31.2, 0.0, 6.6)
    g.add_box_mm(4.0, 20.8, 30.0, 31.2, 0.0, 6.4)
    g.add_box_mm(-4.8, -4.0, 30.0, 34.2, 0.0, 5.2)
    g.add_box_mm(4.0, 4.8, 30.0, 34.2, 0.0, 5.0)
    g.add_box_mm(-4.8, -2.7, 34.2, 35.2, 0.0, 4.6)
    g.add_box_mm(2.7, 4.8, 34.2, 35.2, 0.0, 4.4)
    B("CR_Outer_Cliffs", g, "1", bevel=0.06, jitter=0.03, seed=SEED + 2)

    # ---- Entry rock arch
    g = Geo()
    for sx in (-1, 1):
        x0 = sx * 1.6
        g.add_box_mm(x0 - 0.42, x0 + 0.42, -0.95, 0.25, 0.0, 4.6)
    g.add_box_mm(-2.3, 2.3, -1.0, 0.3, 4.2, 5.1)
    g.add_box_mm(-1.85, 1.85, -1.05, 0.35, 4.6, 5.35)
    B("CR_Entry_Arch", g, "1", bevel=0.05, jitter=0.025, seed=SEED + 3)

    # ---- Outer decor: rock teeth on wall tops + rubble
    g = Geo()
    for i in range(5):
        xx = -17.0 + i * 8.5
        g.add_box_mm(xx - 0.6, xx + 0.6, -0.75, -0.05, 5.0, 5.7)
        if abs(xx) > 3.0:
            g.add_box_mm(xx - 0.6, xx + 0.6, 30.0, 30.8, 6.5, 7.1)
    for yy in (6.0, 14.0, 22.0):
        g.add_box_mm(-20.75, -20.0, yy - 0.6, yy + 0.6, 4.6 + (0.6 if yy > 10 else 0) + (0.6 if yy > 20 else 0), 5.2 + (0.6 if yy > 10 else 0) + (0.6 if yy > 20 else 0))
        g.add_box_mm(20.0, 20.75, yy - 0.6, yy + 0.6, 4.8 + (0.6 if yy > 10 else 0) + (0.6 if yy > 20 else 0), 5.4 + (0.6 if yy > 10 else 0) + (0.6 if yy > 20 else 0))
    for (px, py, pz, r) in ((-17.5, 4.2, 0.0, 0.5), (18.0, 7.5, 0.0, 0.45), (-18.0, 18.0, 1.0, 0.5), (17.5, 28.5, 2.0, 0.55), (-17.0, 29.0, 2.0, 0.45), (6.8, 9.2, 0.5, 0.35)):
        g.add_box((px, py, pz + r * 0.7), (r * 1.6, r * 1.3, r * 1.1), rot=Matrix.Rotation(math.radians(15.0 * (px % 7)), 3, 'Z'))
    B("CR_Outer_Decor", g, "1", bevel=0.04, jitter=0.03, seed=SEED + 4)

    # ---- Stairs y30..34 x±4, z 2 -> 3.2 (smooth ramp + nosings)
    g = Geo()
    g.add_box_mm(-4.0, 4.0, 29.4, 30.4, 1.7, 2.0)
    g.add_ramp(-4.0, 4.0, 30.0, 34.0, 2.0, 3.2, thick=0.4)
    for k in range(1, 8):
        zt = 2.0 + 1.2 * k / 8.0
        yy = 30.0 + k * 0.5
        g.add_box_mm(-4.0, 4.0, yy - 0.05, yy + 0.06, zt - 0.05, zt + 0.045)
    B("CR_Stairs", g, "1,2", bevel=0.02)

    # ---- Inner ground: circular courtyard r12 at (0,44), z 2.9..3.2, with south stair notch (|x|<4.9, y<34)
    #      (convex pieces so fan triangulation of n-gon caps stays inside the floor: main chord-clipped disc + 2 wing triangles)
    g = Geo()
    _cy, _r, _nx, _ny, _step = 44.0, 12.0, 4.9, 34.0, 9.0
    _dy = _ny - _cy
    _hx = math.sqrt(_r * _r - _dy * _dy)
    _yy = _cy - math.sqrt(_r * _r - _nx * _nx)
    _a_r = math.degrees(math.atan2(_dy, _hx)) % 360.0
    _a_l = math.degrees(math.atan2(_dy, -_hx)) % 360.0
    _spanA = (_a_l + 360.0) - _a_r
    _nA = max(8, int(math.ceil(_spanA / _step)))
    _pA = [(_r * math.cos(math.radians(_a_r + _spanA * i / _nA)), _cy + _r * math.sin(math.radians(_a_r + _spanA * i / _nA))) for i in range(_nA + 1)]
    g.add_prism(_pA, 'xy', 2.9, 3.2)
    g.add_prism([(-_hx, _ny), (-_nx, _ny), (-_nx, _yy)], 'xy', 2.9, 3.2)   # left wing below y=34
    g.add_prism([(_hx, _ny), (_nx, _yy), (_nx, _ny)], 'xy', 2.9, 3.2)      # right wing below y=34
    B("CR_Inner_Ground", g, "2", bevel=0.03, jitter=0.012, seed=SEED + 5)

    # ---- Inner walls: rock ring r12..12.8 with south opening (245..295) & north slot (80..100), north cliff with gate slot, corridor walls + roof
    g = Geo()
    for i in range(36):
        a0 = i * 10.0
        ac = a0 + 5.0
        if 245.0 <= ac <= 295.0 or 80.0 <= ac <= 100.0:
            continue
        h = 6.2 + 1.6 * abs(math.sin(math.radians(ac * 2.0 + 30.0)))
        g.add_arc_ring(12.0, 12.8, Z_INNER - 0.3, h, a0, a0 + 10.0, 1, closed=False, cx=0.0, cy=44.0)
    # north cliff face blocks y 56..56.8 with gate slot x±2.05
    for (x0, x1, h) in ((-9.2, -5.0, 8.8), (-5.0, -2.05, 10.0), (2.05, 5.0, 10.0), (5.0, 9.2, 9.0)):
        g.add_box_mm(x0, x1, 56.0, 56.8, Z_INNER - 0.3, h)
    # side fills linking cliff to ring
    g.add_box_mm(-12.4, -9.2, 55.2, 57.2, Z_INNER - 0.3, 8.2)
    g.add_box_mm(9.2, 12.4, 55.2, 57.2, Z_INNER - 0.3, 8.4)
    # corridor walls (x 2.05..2.6) y 56.8..65.0 + roof
    g.add_box_mm(-2.62, -2.05, 56.8, 65.0, Z_INNER, 6.8)
    g.add_box_mm(2.05, 2.62, 56.8, 65.0, Z_INNER, 6.8)
    g.add_box_mm(-2.72, 2.72, 56.8, 65.0, 6.8, 7.5)
    # cheek fill between corridor mouth & boss hall ring opening
    g.add_box_mm(-4.6, -2.62, 64.8, 65.7, Z_INNER, 6.6)
    g.add_box_mm(2.62, 4.6, 64.8, 65.7, Z_INNER, 6.6)
    B("CR_Inner_Walls", g, "2,3", bevel=0.05, jitter=0.025, seed=SEED + 6)

    # ---- Corridor floor (x±2.4, y 55.8..66, top 3.19)
    g = Geo()
    g.add_box_mm(-2.4, 2.4, 55.8, 66.0, 2.9, 3.19)
    B("CR_Corridor_Floor", g, "2,3")

    # ---- Boss floor: disc r13 at (0,78), z 2.9..3.2 + 6 glowing crack strips
    g = Geo()
    g.add_disc(0.0, 78.0, 2.9, 3.2, 13.0, 36)
    for k, ang in enumerate((20.0, 80.0, 140.0, 200.0, 260.0, 320.0)):
        rad = math.radians(ang)
        rm = 8.4
        g.add_box((rm * math.cos(rad), 78.0 + rm * math.sin(rad), 3.208), (7.2, 0.16, 0.018), rot=Matrix.Rotation(rad, 3, 'Z'))
        for t, w, dz in ((0.35, 0.12, 0.01), (-0.3, 0.1, 0.01)):
            px = rm * math.cos(rad) + t * 5.0 * math.cos(rad) - 1.1 * math.sin(rad)
            py = 78.0 + rm * math.sin(rad) + t * 5.0 * math.sin(rad) + 1.1 * math.cos(rad)
            g.add_box((px, py, 3.208), (1.8, w, 0.018), rot=Matrix.Rotation(rad + 35.0 * (1 if t > 0 else -1), 3, 'Z'))
    B("CR_Boss_Floor", g, "3", bevel=0.02)

    # ---- Boss dais: disc r4 h0.4 at (0,78) top 3.6 + rune ring
    g = Geo()
    g.add_disc(0.0, 78.0, Z_BOSS, 3.6, 4.0, 24)
    g.add_arc_ring(2.05, 2.35, 3.6, 3.615, 0.0, 360.0, 24, closed=True, cx=0.0, cy=78.0)
    for k in range(8):
        ang = math.radians(k * 45.0 + 22.5)
        g.add_box((3.2 * math.cos(ang), 78.0 + 3.2 * math.sin(ang), 3.608), (0.9, 0.14, 0.016), rot=Matrix.Rotation(ang, 3, 'Z'))
    B("CR_Boss_Dais", g, "3", bevel=0.02)

    # ---- Boss walls: 30 segments of 12 deg around (0,78), gateway 252..288 skipped, ruined heights
    g = Geo()
    for i in range(30):
        a0 = i * 12.0
        a1 = a0 + 12.0
        ac = a0 + 6.0
        if 252.0 <= ac <= 288.0:
            continue
        h = (6.6, 5.4, 7.4, 5.0, 6.2, 7.6, 5.2, 6.6, 7.2, 4.8)[i % 10]
        g.add_arc_ring(13.0, 14.2, Z_BOSS - 0.3, h, a0, a1, 2, closed=False, cx=0.0, cy=78.0)
    B("CR_Boss_Walls", g, "3", bevel=0.05, jitter=0.025, seed=SEED + 7)

    # ---- Boss pillars: 5 charred pillars r9.6 at 0/72/144/216/288
    g = Geo()
    hs = (3.6, 4.8, 5.8, 4.2, 5.2)
    for i, ang in enumerate((0.0, 72.0, 144.0, 216.0, 288.0)):
        rad = math.radians(ang)
        px, py = 9.6 * math.cos(rad), 78.0 + 9.6 * math.sin(rad)
        h = hs[i]
        g.add_box_mm(px - 0.55, px + 0.55, py - 0.55, py + 0.55, Z_BOSS, Z_BOSS + h)
        g.add_box_mm(px - 0.72, px + 0.72, py - 0.72, py + 0.72, Z_BOSS, Z_BOSS + 0.35)
        g.add_box_mm(px - 0.55, px + 0.30, py - 0.30, py + 0.55, Z_BOSS + h, Z_BOSS + h + 0.32)
    B("CR_Boss_Pillars", g, "3", bevel=0.05, jitter=0.025, seed=SEED + 8)

    # ---- Inner rune: flame pavement inlay (8 radial strips + ring) on inner court
    g = Geo()
    for k in range(8):
        ang = 22.5 + k * 45.0
        rad = math.radians(ang)
        rm = 6.1
        g.add_box((rm * math.cos(rad), 44.0 + rm * math.sin(rad), 3.208), (6.0, 0.14, 0.016), rot=Matrix.Rotation(rad, 3, 'Z'))
    g.add_arc_ring(8.75, 8.95, 3.2, 3.214, 0.0, 360.0, 24, closed=True, cx=0.0, cy=44.0)
    B("CR_Inner_Rune", g, "2")

    return cols


# ============================================================================ parts
def make_brazier_geo(g, cx, cy, cz):
    prof = [(0.0, 0.50), (0.34, 0.50), (0.64, 0.78), (0.70, 1.10), (0.66, 1.20),
            (0.58, 1.14), (0.48, 0.92), (0.0, 0.86)]
    g.add_lathe([(r, cz + zz) for (r, zz) in prof], cx=cx, cy=cy, segs=12)
    for i in range(3):
        a = math.radians(90.0 + i * 120.0)
        lx, ly = cx + 0.42 * math.cos(a), cy + 0.42 * math.sin(a)
        g.add_box((lx, ly, cz + 0.28), (0.12, 0.12, 0.56), rot=Matrix.Rotation(a, 3, 'Z'))
        g.add_box((cx + 0.52 * math.cos(a), cy + 0.52 * math.sin(a), cz + 0.62), (0.26, 0.1, 0.1), rot=Matrix.Rotation(a, 3, 'Z'))
    g.add_ring_tube((cx, cy, cz + 1.15), 0.67, 0.05, segs=12, sides=4, axis='z', closed=True)


def build_parts(cols):
    col = cols[COL_PART]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    for i, pb in enumerate(BRAZIER_POS):
        g = Geo()
        make_brazier_geo(g, pb[0], pb[1], pb[2])
        make_obj(P_BRAZIERS[i], g, M_GB, col, origin=pb, plan_levels="2")

    # Mural: origin (0,55.68,5.5); panel world y 55.60..55.74, x±3, z 4.0..7.0; glyphs front y 55.53..55.59
    g = Geo()
    mx, my, mz = MURAL_O
    g.add_box_mm(mx - 3.0, mx + 3.0, my - 0.08, my + 0.06, mz - 1.5, mz + 1.5)
    g.add_box_mm(mx - 3.12, mx + 3.12, my - 0.02, my + 0.08, mz + 1.38, mz + 1.52)
    g.add_box_mm(mx - 3.12, mx + 3.12, my - 0.02, my + 0.08, mz - 1.52, mz - 1.38)
    flame_h = (0.9, 1.3, 1.7, 2.1)
    for i, fx in enumerate((-2.1, -0.7, 0.7, 2.1)):
        h = flame_h[i]
        w = 0.40 + 0.04 * i
        zb = mz - 1.1
        # stem + flame tip leaning slightly to +X
        g.add_box_mm(mx + fx - w * 0.5, mx + fx + w * 0.5, my - 0.15, my - 0.09, zb, zb + h * 0.62)
        g.add_box_mm(mx + fx - w * 0.24, mx + fx + w * 0.78, my - 0.15, my - 0.09, zb + h * 0.55, zb + h * 0.9)
        g.add_box_mm(mx + fx + w * 0.10, mx + fx + w * 0.56, my - 0.15, my - 0.09, zb + h * 0.84, zb + h)
        # dots below: i+1 dots
        for d in range(i + 1):
            dx = mx + fx + (d - i / 2.0) * 0.20
            g.add_box_mm(dx - 0.055, dx + 0.055, my - 0.15, my - 0.10, mz - 1.28, mz - 1.17)
    make_obj(P_MURAL, g, M_GB, col, origin=MURAL_O, plan_levels="2")

    # Gate: x±1.95, y 55.75..56.25, z 3.24..7.7 (origin 0,56,3.2)
    g = Geo()
    gx, gy, gz = GATE_O
    g.add_box_mm(gx - 1.95, gx + 1.95, gy - 0.25, gy + 0.25, gz + 0.04, gz + 4.5)
    g.add_cyl((gx, gy - 0.28, gz + 2.4), (0, 1, 0), 0.52, 0.08, 14)
    for bx in (-1.1, 0.0, 1.1):
        g.add_box_mm(gx + bx - 0.09, gx + bx + 0.09, gy - 0.31, gy - 0.25, gz + 0.6, gz + 4.1)
    make_obj(P_GATE, g, M_GB, col, origin=GATE_O, plan_levels="2,3")

    # Orb pedestal on dais top z=3.6
    g = Geo()
    ox, oy, oz = ORB_O
    g.add_lathe([(0.0, oz), (0.58, oz), (0.60, oz + 0.18), (0.46, oz + 0.30), (0.42, oz + 1.0),
                 (0.52, oz + 1.12), (0.55, oz + 1.2), (0.42, oz + 1.2), (0.34, oz + 1.02), (0.0, oz + 1.0)],
                cx=ox, cy=oy, segs=10)
    make_obj(P_ORB, g, M_GB, col, origin=ORB_O, plan_levels="3")


# ============================================================================ props
def build_props(cols):
    col = cols[COL_PROP]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))
    dead_pos = [(-16.0, 5.0, 0.0), (16.0, 5.0, 0.0), (-16.0, 13.0, 1.0), (16.0, 13.0, 1.0),
                (-16.0, 17.0, 1.0), (16.0, 17.0, 1.0), (-14.0, 24.0, 2.0), (14.0, 24.0, 2.0)]
    for i, (cx, cy, cz) in enumerate(dead_pos):
        g = Geo()
        g.add_lathe([(0.0, 0.26), (0.26, 0.26), (0.40, 0.48), (0.44, 0.78), (0.40, 0.9),
                     (0.34, 0.82), (0.28, 0.6), (0.0, 0.5)], cx=cx, cy=cy, segs=8)
        for k in range(3):
            a = math.radians(90.0 + k * 120.0)
            g.add_box((cx + 0.30 * math.cos(a), cy + 0.30 * math.sin(a), cz + 0.16), (0.08, 0.08, 0.32),
                      rot=Matrix.Rotation(a, 3, 'Z'))
        make_obj("PROP_CinderRidgeInt_BrazierDead_%02d" % (i + 1), g, M_GB, col,
                 plan_levels="1" if cz < 0.5 else ("2" if cz < 1.5 else "3"), jitter=0.006, seed=SEED + 20 + i)

    # Charred stakes cluster on T3 (16.2, 27.0, 2.0)
    g = Geo()
    cx, cy, cz = 16.2, 27.0, 2.0
    g.add_box_mm(cx - 0.7, cx + 0.7, cy - 0.6, cy + 0.6, cz, cz + 0.22)
    for k, (ox, oy, hh, rx, ry) in enumerate(((-0.4, -0.2, 1.5, 8, 5), (0.05, 0.15, 1.8, -6, 10), (0.45, -0.1, 1.3, 14, -8),
                                               (0.2, -0.35, 1.1, -10, -12), (-0.25, 0.3, 1.4, 6, 14))):
        g.add_box((cx + ox, cy + oy, cz + 0.15 + hh * 0.5), (0.14, 0.14, hh),
                  rot=Matrix.Rotation(math.radians(ry), 3, 'X') @ Matrix.Rotation(math.radians(rx), 3, 'Y'))
    make_obj("PROP_CinderRidgeInt_CharredStakes_01", g, M_GB, col, plan_levels="3", jitter=0.02, seed=SEED + 30)

    # Broken shield rack on T3 (-16.2, 28.0, 2.0)
    g = Geo()
    cx, cy, cz = -16.2, 28.0, 2.0
    for sx in (-0.8, 0.8):
        g.add_box_mm(cx + sx - 0.08, cx + sx + 0.08, cy - 0.08, cy + 0.08, cz, cz + 2.0)
    g.add_box_mm(cx - 0.95, cx + 0.15, cy - 0.07, cy + 0.07, cz + 1.82, cz + 1.98)   # broken top rail (half missing)
    g.add_box_mm(cx - 0.95, cx + 0.95, cy - 0.07, cy + 0.07, cz + 0.9, cz + 1.02)
    g.add_lathe([(0.0, 0.0), (0.42, 0.0), (0.46, 0.06), (0.30, 0.14), (0.10, 0.18), (0.0, 0.18)], cx=cx - 0.35, cy=cy - 0.25, segs=8)
    make_obj("PROP_CinderRidgeInt_BrokenShieldRack_01", g, M_GB, col, plan_levels="3", jitter=0.012, seed=SEED + 31)


# ============================================================================ overlay
def build_overlay(cols):
    col = cols[COL_OV]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    def O(name, g, plan="1,2,3", jitter=0.0, seed=SEED):
        return make_obj(name, g, M_GB, col, plan_levels=plan, jitter=jitter, seed=seed)

    g = Geo()
    g.add_box_mm(-20.0, 20.0, 0.0, 9.0, 0.04, 0.07)
    g.add_box_mm(-20.0, 20.0, 11.0, 19.0, 1.04, 1.07)
    g.add_box_mm(-20.0, 20.0, 21.0, 30.0, 2.04, 2.07)
    O(OV_NAMES[0], g, "1")
    g = Geo(); g.add_disc(0.0, 44.0, 3.24, 3.27, 11.8, 20)
    O(OV_NAMES[1], g, "2")
    g = Geo(); g.add_box_mm(-2.4, 2.4, 56.0, 66.0, 3.24, 3.27); g.add_disc(0.0, 78.0, 3.24, 3.27, 12.8, 20)
    O(OV_NAMES[2], g, "2,3")

    for i, pb in enumerate(BRAZIER_POS):
        g = Geo()
        cx, cy, cz = pb[0], pb[1], pb[2] + 1.16
        g.add_lathe([(0.0, cz), (0.56, cz), (0.46, cz + 0.14), (0.26, cz + 0.26), (0.0, cz + 0.30)], cx=cx, cy=cy, segs=10)
        for k in range(4):
            a = k * 1.7 + i
            g.add_box((cx + 0.3 * math.cos(a), cy + 0.3 * math.sin(a), cz + 0.27), (0.18, 0.14, 0.10),
                      rot=Matrix.Rotation(a, 3, 'Z'))
        O(OV_NAMES[3 + i], g, "2", jitter=0.012, seed=SEED + 40 + i)

    # Roots_Wall
    g = Geo()
    tubes = [
        ([(-19.95, 5.0, 0.3), (-19.9, 5.8, 1.4), (-19.92, 4.8, 2.6), (-19.9, 5.6, 3.8)], 0.17),
        ([(-19.95, 14.0, 1.2), (-19.9, 15.0, 2.6), (-19.92, 13.8, 4.0), (-19.9, 14.8, 5.0)], 0.16),
        ([(19.95, 24.0, 2.2), (19.9, 25.0, 3.6), (19.92, 23.8, 4.8), (19.9, 25.2, 5.8)], 0.16),
        ([(-11.6, 39.0, 3.4), (-12.1, 39.6, 4.6), (-12.4, 38.8, 5.8), (-12.5, 39.8, 7.0)], 0.17),
        ([(11.8, 48.0, 3.4), (12.2, 48.8, 4.8), (12.5, 47.8, 6.0), (12.6, 48.6, 7.2)], 0.17),
        ([(-6.5, 56.2, 3.6), (-7.0, 56.15, 5.0), (-6.2, 56.1, 6.4), (-6.8, 56.15, 7.8)], 0.16),
        ([(6.4, 56.2, 3.6), (7.0, 56.15, 5.2), (6.2, 56.1, 6.8), (6.6, 56.15, 8.2)], 0.16),
        ([(-2.4, 60.0, 3.5), (-2.15, 60.6, 4.6), (-2.2, 59.8, 5.8), (-2.15, 60.8, 6.6)], 0.15),
        ([(2.4, 62.0, 3.5), (2.15, 62.8, 4.8), (2.2, 61.8, 5.9), (2.15, 62.6, 6.7)], 0.15),
        ([(-12.8, 76.0, 3.4), (-13.2, 76.8, 4.8), (-13.4, 75.8, 6.2), (-13.5, 76.6, 7.6)], 0.17),
        ([(12.6, 80.0, 3.4), (13.0, 80.8, 4.8), (13.3, 79.8, 6.2), (13.4, 80.6, 7.4)], 0.17),
        ([(-3.4, 90.8, 3.4), (-4.0, 91.8, 4.8), (-4.4, 91.4, 6.2)], 0.16),
    ]
    for pts, r0 in tubes:
        g.add_tube(pts, [r0 * (1.0 - 0.55 * i / (len(pts) - 1.0)) for i in range(len(pts))], sides=4)
    O(OV_NAMES[7], g, "1,2,3", jitter=0.012, seed=SEED + 50)

    # Crystals_Orb around orb pedestal & dais
    g = Geo()
    rng = random.Random(SEED + 51)
    for i in range(11):
        a = 2 * math.pi * i / 11.0 + rng.uniform(-0.2, 0.2)
        rr = 0.95 + (1.1 if i % 2 == 0 else 2.3) * rng.random()
        px, py = rr * math.cos(a), 78.0 + rr * math.sin(a)
        base = 3.6 if rr < 2.8 else 3.2
        hh = 0.6 + 0.8 * rng.random()
        pts = [(px, py, base), (px + 0.10 * math.cos(a) * hh, py + 0.10 * math.sin(a) * hh, base + hh * 0.5),
               (px + 0.22 * math.cos(a) * hh, py + 0.22 * math.sin(a) * hh, base + hh)]
        g.add_tube(pts, [0.16, 0.11, 0.012], sides=4)
    O(OV_NAMES[8], g, "3", jitter=0.01, seed=SEED + 51)

    # Roots_Gate: roots on lower gate front & corridor mouth (below mural panel z<4.0, y<55.75)
    g = Geo()
    for pts, r0 in (
            ([(-1.6, 55.70, 3.3), (-1.3, 55.70, 3.55), (-0.6, 55.70, 3.42), (0.2, 55.70, 3.7), (1.0, 55.70, 3.5)], 0.13),
            ([(1.7, 55.70, 3.35), (1.3, 55.70, 3.62), (0.6, 55.70, 3.48), (-0.3, 55.70, 3.78), (-1.2, 55.70, 3.58)], 0.12),
            ([(0.0, 55.70, 3.3), (0.15, 55.70, 3.55), (-0.12, 55.70, 3.82), (0.1, 55.70, 3.98)], 0.12),
            ([(-2.35, 56.2, 3.35), (-2.2, 56.8, 3.9), (-2.2, 57.6, 3.5), (-2.15, 58.4, 4.1)], 0.13),
            ([(2.35, 56.2, 3.35), (2.2, 56.9, 3.85), (2.2, 57.8, 3.5), (2.15, 58.6, 4.05)], 0.13)):
        g.add_tube(pts, [r0 * (1.0 - 0.5 * i / (len(pts) - 1.0)) for i in range(len(pts))], sides=4)
    O(OV_NAMES[9], g, "2,3", jitter=0.01, seed=SEED + 52)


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

    g = Geo(); g.add_box_mm(-20.0, 20.0, 0.0, 9.0, -0.2, 0.0); g.add_box_mm(-1.6, 1.6, -1.3, 0.0, -0.2, 0.0)
    finish(COL_NAMES[0], g, plan="1")
    g = Geo(); g.add_box_mm(-20.0, 20.0, 11.0, 19.0, 0.8, 1.0)
    finish(COL_NAMES[1], g, plan="1")
    g = Geo(); g.add_box_mm(-20.0, 20.0, 21.0, 30.0, 1.8, 2.0)
    finish(COL_NAMES[2], g, plan="1")
    g = Geo(); g.add_ramp(-3.0, 3.0, 9.0, 11.0, 0.0, 1.0, thick=0.25)
    finish(COL_NAMES[3], g, plan="1")
    g = Geo(); g.add_ramp(-3.0, 3.0, 19.0, 21.0, 1.0, 2.0, thick=0.25)
    finish(COL_NAMES[4], g, plan="1")

    g = Geo()
    g.add_box_mm(-20.5, -20.0, 0.0, 30.0, 0.0, 1.6)
    g.add_box_mm(20.0, 20.5, 0.0, 30.0, 0.0, 1.6)
    finish(COL_NAMES[5], g, plan="1")

    g = Geo()
    # inner courtyard collision: 12-gon disc with the same south stair notch (convex pieces: chord-clipped disc + 2 wing tris)
    g.add_prism([(-6.633, 34.0), (-10.392, 38.0), (-12.0, 44.0), (-10.392, 50.0), (-6.0, 54.392), (0.0, 56.0),
                 (6.0, 54.392), (10.392, 50.0), (12.0, 44.0), (10.392, 38.0), (6.633, 34.0)], 'xy', 2.9, 3.2)
    g.add_prism([(-6.633, 34.0), (-4.9, 34.0), (-4.9, 33.047)], 'xy', 2.9, 3.2)
    g.add_prism([(6.633, 34.0), (4.9, 33.047), (4.9, 34.0)], 'xy', 2.9, 3.2)
    g.add_ramp(-4.0, 4.0, 30.0, 34.0, 2.0, 3.2, thick=0.28)
    finish(COL_NAMES[6], g, plan="1,2")

    g = Geo()
    g.add_box_mm(-2.4, 2.4, 55.0, 66.5, 2.9, 3.2)
    g.add_disc(0.0, 78.0, 2.9, 3.2, 13.0, 12)
    finish(COL_NAMES[7], g, plan="2,3")

    g = Geo()
    g.add_box_mm(-20.8, -1.6, -0.8, 0.0, 0.0, 5.0)
    g.add_box_mm(1.6, 20.8, -0.8, 0.0, 0.0, 5.0)
    g.add_box_mm(-20.8, -20.0, 0.0, 30.0, 0.0, 5.0)
    g.add_box_mm(20.0, 20.8, 0.0, 30.0, 0.0, 5.0)
    g.add_box_mm(-20.8, -4.0, 30.0, 31.2, 0.0, 6.0)
    g.add_box_mm(4.0, 20.8, 30.0, 31.2, 0.0, 6.0)
    finish(COL_NAMES[8], g, plan="1")

    g = Geo()
    for ang in (0.0, 72.0, 144.0, 216.0, 288.0):
        rad = math.radians(ang)
        px, py = 9.6 * math.cos(rad), 78.0 + 9.6 * math.sin(rad)
        g.add_box_mm(px - 0.55, px + 0.55, py - 0.55, py + 0.55, Z_BOSS, Z_BOSS + 5.0)
    finish(COL_NAMES[9], g, plan="3")

    g = Geo()
    g.add_box_mm(-1.95, 1.95, 55.75, 56.25, GATE_O[2] + 0.04, GATE_O[2] + 4.5)
    finish(COL_NAMES[10], g, origin=GATE_O, plan="2,3")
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
ACCENT_NAMES = {P_MURAL, "CR_Inner_Rune", "CR_Boss_Dais"} | set(P_BRAZIERS)
WOOD_NAMES = {"PROP_CinderRidgeInt_CharredStakes_01", "PROP_CinderRidgeInt_BrokenShieldRack_01"}


def role_for(name):
    if name.startswith("OVERLAY_"):
        return "corrupt"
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
        if "BrazierDead_01" in name or "BrazierDead_02" in name:
            return 0.0
        if "BrazierDead_03" in name or "BrazierDead_04" in name or "BrazierDead_05" in name or "BrazierDead_06" in name:
            return 1.0
        return 2.0
    if name.startswith("PART_"):
        if name in P_BRAZIERS:
            return Z_INNER
        if name == P_MURAL:
            return 4.0
        if name == P_GATE:
            return Z_INNER
        if name == P_ORB:
            return 3.6
        return 0.0
    if name.startswith("OVERLAY_"):
        if "Haze_Floor_01" in name:
            return 0.0
        if "Haze_Floor" in name:
            return Z_INNER
        if "Ash_Brazier" in name:
            return 4.36
        if "Crystals" in name:
            return 3.2
        return Z_INNER
    if name in ("CR_Outer_Terraces", "CR_Outer_Cliffs", "CR_Entry_Arch", "CR_Outer_Decor"):
        return 0.0
    if name in ("CR_Stairs",):
        return 2.0
    if name in ("CR_Inner_Ground", "CR_Inner_Walls", "CR_Inner_Rune", "CR_Corridor_Floor",
                "CR_Boss_Floor", "CR_Boss_Dais", "CR_Boss_Walls", "CR_Boss_Pillars"):
        return Z_INNER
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
    rad_b = np.sqrt(x * x + (y - 78.0) ** 2)
    rad_i = np.sqrt(x * x + (y - 44.0) ** 2)

    if name.startswith("OVERLAY_"):
        rgb, alpha = lib.col_corrupt(A, name, zrel, alpha_val=0.28)
    elif role == "stone":
        if name == "CR_Outer_Terraces":
            rgb = lib.col_stone(A, '#443F3C', zrel + 0.2, seed, moss=False if False else True, moss_hex='#332C2A')
            ramp = ((y > 9.0) & (y < 21.0) & (np.abs(x) < 3.0))[:, None]
            rgb = np.where(ramp, rgb * 0.88 + hex2lin('#6A3A22')[None, :] * 0.12, rgb)
            ember = (sinnoise(x * 0.9, y * 0.9, z * 4.0, seed) > 0.72)[:, None]
            rgb = np.where(ember, rgb * 0.75 + hex2lin('#8A3A1E')[None, :] * 0.32, rgb)
        elif name in ("CR_Outer_Cliffs", "CR_Inner_Walls", "CR_Boss_Walls"):
            rgb = lib.col_stone(A, '#3C3634', zrel, seed, moss_hex='#2A2424')
            # horizontal strata + ember veins
            strata = (0.5 + 0.5 * np.sin(z * 2.4 + np.sin(x * 0.6 + y * 0.5) * 2.0))[:, None]
            rgb = rgb * (0.80 + 0.30 * strata)
            vein = (sinnoise(x * 1.4, y * 1.4, z * 1.1, seed) > 0.80)[:, None]
            rgb = np.where(vein, rgb * 0.65 + hex2lin('#8A3E20')[None, :] * 0.38, rgb)
        elif name in ("CR_Entry_Arch", "CR_Outer_Decor", "CR_Stairs"):
            rgb = lib.col_stone(A, '#4A423C', zrel, seed, moss_hex='#332C2A')
            warm = (zrel > 3.6)[:, None] if name == "CR_Entry_Arch" else (fr > 0.8)[:, None]
            rgb = np.where(warm, rgb * 0.86 + hex2lin('#8A4A26')[None, :] * 0.22, rgb)
        elif name == "CR_Inner_Ground":
            rgb = lib.col_stone(A, '#38363A', zrel, seed, flat=True, moss_hex='#2E2A2C')
            ring = (0.5 + 0.5 * np.sin(rad_i * 3.4))[:, None]
            rgb = rgb * (0.90 + 0.14 * ring)
            ash = (sinnoise(x * 0.8, y * 0.8, z * 2.0, seed) > 0.66)[:, None]
            rgb = np.where(ash, rgb * 0.8 + hex2lin('#6E6862')[None, :] * 0.26, rgb)
        elif name == "CR_Corridor_Floor":
            rgb = lib.col_stone(A, '#343134', zrel, seed, flat=True, moss_hex='#2C2626')
        elif name == "CR_Boss_Floor":
            rgb = lib.col_stone(A, '#37343A', zrel, seed, flat=True, moss_hex='#2C282C')
            crack = (z > 3.203)[:, None]
            hot = hex2lin('#FF8A3A')[None, :] * (0.85 + 0.25 * sinnoise(x * 2.5, y * 2.5, z * 3.0, seed)[:, None])
            rgb = np.where(crack, hex2lin('#7A2410')[None, :] * 0.6 + hot * 0.6, rgb)
            ring = (0.5 + 0.5 * np.sin(rad_b * 2.2 + 0.6))[:, None]
            rgb = np.where(~crack, rgb * (0.9 + 0.12 * ring), rgb)
        elif name == "CR_Boss_Pillars":
            rgb = lib.col_stone(A, '#2C292A', zrel, seed, moss_hex='#241E1E')
            ember = (sinnoise(x * 2.0, y * 2.0, z * 2.2, seed) > 0.78)[:, None]
            rgb = np.where(ember, rgb * 0.7 + hex2lin('#7A3A1E')[None, :] * 0.35, rgb)
        elif name == P_GATE:
            rgb = lib.col_stone(A, '#47403C', zrel, seed, moss_hex='#332A28')
            med = ((np.abs(x) < 0.56) & (np.abs(zrel - 2.4) < 0.56))[:, None]
            rgb = np.where(med, hex2lin('#B8683C')[None, :] * (0.82 + 0.28 * fr[:, None]), rgb)
            bands = ((np.abs(x + 1.1) < 0.1) | (np.abs(x) < 0.1) | (np.abs(x - 1.1) < 0.1))[:, None]
            rgb = np.where(bands, rgb * 0.76, rgb)
        elif name == P_ORB:
            rgb = lib.col_stone(A, '#8E8474', zrel, seed, moss_hex='#4A4038')
            pit = (zrel > 1.02)[:, None] & (np.abs(x) < 0.4)[:, None] & (np.abs(y - 78.0) < 0.4)[:, None]
            rgb = np.where(pit, hex2lin('#FFB04A')[None, :] * (0.85 + 0.2 * fr[:, None]), rgb)
        else:
            rgb = lib.col_stone(A, '#453E3A', zrel, seed, moss_hex='#322B29')
    elif role == "wood":
        if name == "PROP_CinderRidgeInt_CharredStakes_01":
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#1E1917', light_hex='#4A3830', coord_mode='z')
            ember = (fr > 0.62)[:, None]
            rgb = np.where(ember, hex2lin('#7A3418')[None, :] * (0.7 + 0.4 * fr[:, None]), rgb)
        elif name == "PROP_CinderRidgeInt_BrokenShieldRack_01":
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#2A1F18', light_hex='#6A4E36')
            shield = (zrel > 0.35) & (np.abs(x + 16.55) < 0.5) & (y < 27.85)
            rgb = np.where(shield[:, None], hex2lin('#5A5A60')[None, :] * (0.8 + 0.3 * fr[:, None]), rgb)
        else:
            rgb = lib.col_wood(A, name, zrel, seed)
    else:  # accent
        if name == "CR_Inner_Rune":
            rgb = hex2lin('#B8582A')[None, :] * (0.82 + 0.3 * fr[:, None] + 0.18 * sinnoise(x, y, z, seed)[:, None])
            hot = (fr > 0.6)[:, None]
            rgb = np.where(hot, hex2lin('#F08A3C')[None, :] * (0.9 + 0.2 * fr[:, None]), rgb)
        elif name == "CR_Boss_Dais":
            rgb = lib.col_stone(A, '#4A4340', zrel, seed, moss_hex='#382E2A')
            rune = (zrel > 0.395)[:, None]
            rgb = np.where(rune, hex2lin('#E0702A')[None, :] * (0.85 + 0.25 * fr[:, None]), rgb)
            top = (zrel > 0.39)[:, None]
            rgb = np.where(top & (~rune), rgb * 1.06, rgb)
        elif name == P_MURAL:
            glyph = (y < 55.60)[:, None]
            panel = hex2lin('#3A3330')[None, :] * (0.82 + 0.28 * fr[:, None])
            # flames gradient bottom hot orange -> top bright yellow, brighter for bigger flames
            tt = np.clip((z - 4.1) / 2.2, 0.0, 1.0)[:, None]
            flame = hex2lin('#F08A2C')[None, :] * (1.0 - tt) + hex2lin('#FFE08A')[None, :] * tt
            flame = flame * (0.86 + 0.22 * sinnoise(x * 3.0, y * 2.0, z * 3.0, seed)[:, None])
            dots = (z < 4.32)[:, None]
            rgb = np.where(glyph, np.where(dots, hex2lin('#FFF0B0')[None, :], flame), panel)
            border = ((np.abs(x) > 2.9) | (np.abs(zrel - 1.5) > 1.36) & (np.abs(zrel - 1.5) < 1.52))[:, None]
            rgb = np.where(~glyph & border, hex2lin('#6E5A48')[None, :] * (0.8 + 0.25 * fr[:, None]), rgb)
        elif name in P_BRAZIERS:
            base = hex2lin('#33343A'); rust = hex2lin('#7A4426'); hi = hex2lin('#C98A4A')
            t = np.clip(0.35 + 0.35 * fr + 0.2 * sinnoise(x * 2, y * 2, z * 3, seed), 0, 1)
            rgb = base[None, :] * (1 - t[:, None]) + rust[None, :] * t[:, None]
            rim = (zrel > 1.0)[:, None]
            rgb = np.where(rim, hi[None, :] * (0.78 + 0.3 * fr[:, None]), rgb)
        else:
            rgb = lib.col_accent(A, '#B4863A', seed)
    rgb = np.asarray(rgb, dtype=np.float32)
    if name.startswith("PART_") or name.startswith("OVERLAY_"):
        if "Haze" not in name and name != P_MURAL and name not in P_BRAZIERS:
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
    ("entry", (0.0, 2.0, 1.6), (0.0, 18.0, 3.0), 16.0),
    ("puzzle", (-5.5, 39.5, 5.0), (1.0, 50.0, 4.3), 16.0),
    ("boss_entrance", (0.0, 63.5, 4.8), (0.0, 80.0, 4.4), 16.0),
    ("core", (3.2, 71.5, 5.2), (0.0, 78.0, 4.4), 16.0),
]


def render_previews(scn):
    cam, rig_col = lib.setup_preview(scn, RIG_NAME)
    lib.render_top(scn, cam, None, "scene_cinder_ridge_r2_top.png", center=(0.0, 45.0, 50.0), ortho=104.0)
    lib.render_top(scn, cam, 1, "scene_cinder_ridge_r2_top_L1.png", center=(0.0, 15.0, 50.0), ortho=46.0)
    lib.render_top(scn, cam, 2, "scene_cinder_ridge_r2_top_L2.png", center=(0.0, 45.0, 50.0), ortho=36.0)
    lib.render_top(scn, cam, 3, "scene_cinder_ridge_r2_top_L3.png", center=(0.0, 79.0, 50.0), ortho=36.0)
    lib.render_round4(scn, RIG_NAME, "scene_cinder_ridge", R4_VIEWS,
                      mat_names=("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"), lum_from="puzzle")
    lib.render_round5(scn, RIG_NAME, "scene_cinder_ridge", R4_VIEWS, COL_OV)


def main():
    t0 = time.time()
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    lib.clean_scene(SCENE_NAME, "Scene_CinderRidge")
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
    print("S6 build done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()


