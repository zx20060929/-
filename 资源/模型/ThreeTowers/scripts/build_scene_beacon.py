# -*- coding: utf-8 -*-
# 《三塔之村》内部场景 S3：烽火塔内部 (Beacon Tower Interior)
# 集合 Scene_Beacon / 导出 scene_beacon.glb
# 命名: 对象名全局唯一 -> 主体 WB_*, PART/PROP/OVERLAY/COL 带 BeaconInt 段, 锚点后缀 _Beacon
import bpy, bmesh, os, math, time, random, sys
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

_SD = os.path.dirname(os.path.abspath(__file__))
if _SD not in sys.path:
    sys.path.insert(0, _SD)
import scene_lib as lib
from scene_lib import Geo, make_obj, make_empty, boolean_cut, aim_rot, ROOT, PREVIEW_DIR, SEED, hex2lin, sinnoise

SCENE_NAME = "Scene_Beacon"
COL_BODY = "Scene_Beacon"
COL_PART = "Scene_Beacon_Interactive"
COL_PROP = "Scene_Beacon_Props"
COL_OV = "Scene_Beacon_Overlay_Corrupt"
COL_COL = "Scene_Beacon_Collision"
COL_ANC = "Scene_Beacon_Anchors"
COLS = (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC)
PREFIX = "WB_"
TAG = "S3 烽火塔内部"
RIG_NAME = "ScenePreview_Rig_Beacon"
BUDGET_VISIBLE = 20000
AO_STRENGTH = 0.65
AO_SAMPLES = 128
AO_DISTANCE = 2.5
PLAN_ALL = "1,2,3,4,5"

R_IN, R_OUT = 4.8, 8.0
PLAT4 = 32.8
BRIDGE_FINAL_Z = 32.78
BRIDGE_LIFT = 3.0

BODY_NAMES = [
    "WB_Floor_Entry", "WB_Spiral_Ramp", "WB_Landings", "WB_Stair_Rail", "WB_Shaft_Walls", "WB_Entry_Frame",
    "WB_Shaft_Bands", "WB_Window_Panes", "WB_Window_Frames", "WB_Landing_Corbels", "WB_Mural",
    "WB_Top_Floor", "WB_Top_Parapet", "WB_Top_Merlons", "WB_Top_Emblem",
]


def pol(r, a_deg, z):
    a = math.radians(a_deg)
    return (r * math.cos(a), r * math.sin(a), z)


def turn_z(k, a):
    if k < 3:
        if a <= 150.0:
            return 9.0 * k + 6.0 * (a + 90.0) / 240.0
        if a <= 195.0:
            return 9.0 * k + 6.0
        return 9.0 * k + 6.0 + 3.0 * (a - 195.0) / 75.0
    if a <= 42.0:
        return 27.0 + 5.8 * (a + 90.0) / 132.0
    if a <= 198.0:
        return PLAT4
    return PLAT4 + 3.2 * (a - 198.0) / 72.0


# ---- PART pivots
BRAZIER_POS = [pol(5.6, 172.5, 6.0 + 9.0 * k) for k in range(3)]
BRAZIER_FAR_POS = pol(5.6, 183.0, PLAT4)
VINE_POS = [pol(6.4, 30.0, 3.0 + 9.0 * k) for k in range(3)]
HAY_POS = pol(6.1, 57.0, PLAT4)
ROPE_P0 = pol(7.07, 72.0, PLAT4 + 1.0)
ROPE_P1 = pol(7.07, 168.0, PLAT4 + 1.0)
FLAG_POS = pol(7.0, 190.0, PLAT4)
CH_A = pol(6.4, 72.0, 0.0)
CH_B = pol(6.4, 168.0, 0.0)
_chu = ((CH_B[0] - CH_A[0]) / 9.5118, (CH_B[1] - CH_A[1]) / 9.5118)
BRIDGE_ORIGIN = (CH_A[0] - _chu[0] * 0.244, CH_A[1] - _chu[1] * 0.244, BRIDGE_FINAL_Z - BRIDGE_LIFT)
LAMP_POS = [pol(8.4, a, 36.0) for a in (45.0, 135.0, 225.0, 315.0)]


def pname(x):
    return "PART_BeaconInt_" + x


PART_VINES = [pname("Vine_%02d" % (i + 1)) for i in range(3)]
PART_BRAZIERS = [pname("Brazier_%02d" % (i + 1)) for i in range(3)]
PART_FUELS = [pname("Fuel_%02d" % (i + 1)) for i in range(3)]
PART_BRAZIER_FAR = pname("Brazier_Far")
PART_WINDFLAG = pname("WindFlag")
PART_HAY = pname("HayStrip")
PART_ROPE = pname("HayRope")
PART_BRIDGE = pname("Bridge_Beam")
PART_LAMPS = [pname("Lamp_%02d" % (i + 1)) for i in range(4)]
PART_NAMES = PART_VINES + PART_BRAZIERS + PART_FUELS + [PART_BRAZIER_FAR, PART_WINDFLAG, PART_HAY, PART_ROPE, PART_BRIDGE] + PART_LAMPS
PART_PIVOTS = {}
for i, n in enumerate(PART_VINES):
    PART_PIVOTS[n] = VINE_POS[i]
for i, n in enumerate(PART_BRAZIERS):
    PART_PIVOTS[n] = BRAZIER_POS[i]
for i, n in enumerate(PART_FUELS):
    p = BRAZIER_POS[i]
    PART_PIVOTS[n] = (p[0], p[1], p[2] + 1.2)
PART_PIVOTS[PART_BRAZIER_FAR] = BRAZIER_FAR_POS
PART_PIVOTS[PART_WINDFLAG] = FLAG_POS
PART_PIVOTS[PART_HAY] = HAY_POS
PART_PIVOTS[PART_ROPE] = ROPE_P0
PART_PIVOTS[PART_BRIDGE] = BRIDGE_ORIGIN
for i, n in enumerate(PART_LAMPS):
    PART_PIVOTS[n] = LAMP_POS[i]

PROP_NAMES = ["PROP_BeaconInt_Barrel_01", "PROP_BeaconInt_Barrel_02", "PROP_BeaconInt_Barrel_03",
              "PROP_BeaconInt_Ladder_Broken", "PROP_BeaconInt_HayBundle_01", "PROP_BeaconInt_HayBundle_02"]

OV_NAMES = ["OVERLAY_BeaconInt_Vines_Wall_01", "OVERLAY_BeaconInt_Vines_Wall_02",
            "OVERLAY_BeaconInt_Vines_Wall_03", "OVERLAY_BeaconInt_Vines_Wall_04",
            "OVERLAY_BeaconInt_Crystals_Brazier_01", "OVERLAY_BeaconInt_Crystals_Brazier_02",
            "OVERLAY_BeaconInt_Crystals_Brazier_03", "OVERLAY_BeaconInt_Crystals_Far",
            "OVERLAY_BeaconInt_Vines_Far", "OVERLAY_BeaconInt_Haze_Floor", "OVERLAY_BeaconInt_Fog_Shaft"]

COL_NAMES = ["COL_BeaconInt_Floor_Entry", "COL_BeaconInt_Spiral", "COL_BeaconInt_Wall_Inner",
             "COL_BeaconInt_Railing", "COL_BeaconInt_Floor_Top"] + ["COL_PART_BeaconInt_Vine_%02d" % (i + 1) for i in range(3)] + ["COL_PART_BeaconInt_Bridge_Beam"]

# anchors
def p3(x, y, z):
    return (round(x, 3), round(y, 3), round(z, 3))


ENTRY_POS = (0.0, -7.0, 0.0)
diary1 = pol(6.6, 185.0, 6.0)
cp02 = pol(6.6, 160.0, 15.0)
cp03 = pol(6.6, 50.0, PLAT4)
trig_b = [pol(5.6, 156.0, 6.0 + 9.0 * k) for k in range(3)]
trig_far = pol(6.2, 168.0, PLAT4)
flame = [(BRAZIER_POS[i][0], BRAZIER_POS[i][1], BRAZIER_POS[i][2] + 1.7) for i in range(3)]
flame_far = (BRAZIER_FAR_POS[0], BRAZIER_FAR_POS[1], BRAZIER_FAR_POS[2] + 1.7)
lamp_flame = [(p[0], p[1], 38.1) for p in LAMP_POS]
CAM_TARGETS = {
    "ANCHOR_cam_Beacon_boss_intro": (0.0, 0.0, 37.4),
    "ANCHOR_cam_Beacon_boss_end": (24.0, -24.0, 30.0),
}
ANCHOR_LIST = [
    ("ANCHOR_entry_Beacon", ENTRY_POS),
    ("ANCHOR_exit_trigger_Beacon", (0.0, -7.85, 0.0)),
    ("ANCHOR_checkpoint_Beacon_01", (0.0, -5.5, 0.0)),
    ("ANCHOR_checkpoint_Beacon_02", cp02),
    ("ANCHOR_checkpoint_Beacon_03", cp03),
    ("ANCHOR_checkpoint_Beacon_04", (0.8, -5.5, 36.0)),
    ("ANCHOR_trigger_brazier_01", trig_b[0]),
    ("ANCHOR_trigger_brazier_02", trig_b[1]),
    ("ANCHOR_trigger_brazier_03", trig_b[2]),
    ("ANCHOR_trigger_hay", (HAY_POS[0], HAY_POS[1], PLAT4)),
    ("ANCHOR_trigger_far", trig_far),
    ("ANCHOR_flame_01", flame[0]), ("ANCHOR_flame_02", flame[1]), ("ANCHOR_flame_03", flame[2]),
    ("ANCHOR_flame_far", flame_far),
    ("ANCHOR_lamp_flame_01", lamp_flame[0]), ("ANCHOR_lamp_flame_02", lamp_flame[1]),
    ("ANCHOR_lamp_flame_03", lamp_flame[2]), ("ANCHOR_lamp_flame_04", lamp_flame[3]),
    ("ANCHOR_enemy_guardian_Beacon_01", (0.0, 0.0, 36.0)),
    ("ANCHOR_cam_Beacon_boss_intro", (0.0, -8.6, 39.2)),
    ("ANCHOR_cam_Beacon_boss_end", (7.2, -7.2, 39.5)),
    ("ANCHOR_diary_Beacon_01", diary1),
]
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger_Beacon": (2.6, 1.6, 3.2),
    "ANCHOR_trigger_brazier_01": (1.5, 1.5, 2.0),
    "ANCHOR_trigger_brazier_02": (1.5, 1.5, 2.0),
    "ANCHOR_trigger_brazier_03": (1.5, 1.5, 2.0),
    "ANCHOR_trigger_hay": (2.4, 2.6, 1.2),
    "ANCHOR_trigger_far": (1.5, 1.5, 1.5),
}
LIGHT_ANCHORS = [
    ("ANCHOR_light_Beacon_01", (0.0, -3.5, 4.0), "#8FB6D8", 1.4, 9.0),
    ("ANCHOR_light_Beacon_02", (6.06, 3.5, 13.0), "#CFE3F0", 1.6, 10.0),
    ("ANCHOR_light_Beacon_03", (-3.5, 6.06, 22.0), "#F0D8A8", 1.8, 10.0),
    ("ANCHOR_light_Beacon_04", (3.98, 6.12, 34.6), "#D9742B", 2.2, 8.0),
    ("ANCHOR_light_Beacon_05", (-3.2, 5.54, 35.5), "#CFE3F0", 2.0, 9.0),
    ("ANCHOR_light_Beacon_06", (0.0, 0.0, 41.5), "#F4E8C8", 3.0, 14.0),
    ("ANCHOR_light_Beacon_07", (0.0, 0.0, 38.2), "#6A4C93", 1.0, 10.0),
]
WALKABLE_SUPPORT = [
    "ANCHOR_entry_Beacon", "ANCHOR_exit_trigger_Beacon", "ANCHOR_checkpoint_Beacon_01",
    "ANCHOR_checkpoint_Beacon_02", "ANCHOR_checkpoint_Beacon_03", "ANCHOR_checkpoint_Beacon_04",
    "ANCHOR_trigger_brazier_01", "ANCHOR_trigger_brazier_02", "ANCHOR_trigger_brazier_03",
    "ANCHOR_trigger_hay", "ANCHOR_trigger_far", "ANCHOR_enemy_guardian_Beacon_01",
]


ROUTE_R = 7.28
FLAT_R = 7.0


def add_turn_pts(pts, k, a0, a1, step=10.0, r=ROUTE_R, w=2.4):
    a = a0
    while a < a1 - 1e-6:
        na = min(a1, a + step)
        if na >= 269.99:
            na = 269.2
        pts.append((round(r * math.cos(math.radians(na)), 3), round(r * math.sin(math.radians(na)), 3), round(turn_z(k, na), 3), w))
        a = min(a1, a + step)


def landing_pts(pts, k, angles=(160.0, 172.5, 195.0)):
    for a in angles:
        p = pol(FLAT_R, a, 9.0 * k + 6.0)
        pts.append((round(p[0], 3), round(p[1], 3), 9.0 * k + 6.0, 3.2))


def full_turn(pts, k):
    add_turn_pts(pts, k, -90.0, 150.0)
    landing_pts(pts, k)
    add_turn_pts(pts, k, 195.0, 270.0)


def route_to_landing(k):
    pts = [(0.0, -7.0, 0.0, 2.4), (0.0, -6.4, 0.0, 2.4)]
    for j in range(k):
        full_turn(pts, j)
    add_turn_pts(pts, k, -90.0, 150.0)
    landing_pts(pts, k, (160.0, 172.5))
    return pts


def route_to_top(stop_at_near=False):
    pts = [(0.0, -7.0, 0.0, 2.4), (0.0, -6.4, 0.0, 2.4)]
    for j in range(3):
        full_turn(pts, j)
    add_turn_pts(pts, 3, -90.0, 42.0)
    p = pol(FLAT_R, 57.0, PLAT4)
    pts.append((round(p[0], 3), round(p[1], 3), PLAT4, 3.0))
    if stop_at_near:
        return pts
    for a, w in ((120.0, 2.0), (183.0, 3.0)):
        p = pol(FLAT_R, a, PLAT4)
        pts.append((round(p[0], 3), round(p[1], 3), PLAT4, w))
    add_turn_pts(pts, 3, 198.0, 270.0)
    pts += [(0.0, -5.0, 36.0, 4.0), (0.0, 0.0, 36.0, 20.0)]
    return pts


PATH_ROUTES = {
    "entry -> 一层平台/火盆01 (checkpoint_01)": route_to_landing(0),
    "entry -> 二层平台/火盆02 (checkpoint_02)": route_to_landing(1),
    "entry -> 三层平台/火盆03": route_to_landing(2),
    "entry -> 四层近端平台/干草带 (checkpoint_03)": route_to_top(True),
    "entry -> 桥/远端 -> 塔顶 Boss (checkpoint_04, guardian)": route_to_top(),
}
C_WALK = ["COL_BeaconInt_Floor_Entry", "COL_BeaconInt_Spiral", "COL_BeaconInt_Floor_Top"]
MOTION_TESTS = [(PART_BRIDGE, "trans", ((0, 0, 1), [0.0, 0.75, 1.5, 2.25, 3.0]), "沿 +Z 升起 3.0m (z 29.78 -> 32.78, 补上缺口)")]
MOTION_IGNORE = {PART_BRIDGE: ["WB_Landings", "WB_Landing_Corbels", "WB_Stair_Rail"]}
AREA_CHECKS = [
    ("S3 烽火塔竖井 内半径8 (直径16)", 16.0, 16.0, "竖井(螺旋阶梯)"),
    ("S3 塔顶 Boss 平台 直径20", 20.0, 20.0, "24~28 直径(规格半径10, 实测20)"),
]

SPEC = dict(
    scene_name=SCENE_NAME, cols=list(COLS), tag=TAG, body_prefix=PREFIX,
    gltf_basename="scene_beacon.glb", report_basename="scene_beacon_export_report.txt",
    budget_visible=BUDGET_VISIBLE,
    expected_counts={COL_BODY: len(BODY_NAMES), COL_PART: len(PART_NAMES), COL_PROP: len(PROP_NAMES),
                     COL_OV: len(OV_NAMES), COL_COL: len(COL_NAMES), COL_ANC: len(ANCHOR_LIST) + len(LIGHT_ANCHORS)},
    part_expected=PART_PIVOTS,
    col_part_expected={"COL_PART_BeaconInt_Vine_01": VINE_POS[0], "COL_PART_BeaconInt_Vine_02": VINE_POS[1],
                       "COL_PART_BeaconInt_Vine_03": VINE_POS[2], "COL_PART_BeaconInt_Bridge_Beam": BRIDGE_ORIGIN},
    anchor_expected=[n for (n, _) in ANCHOR_LIST] + [n for (n, *_r) in LIGHT_ANCHORS],
    entry_name="ANCHOR_entry_Beacon", entry_pos=ENTRY_POS,
    trigger_size=TRIGGER_SIZE, path_routes=PATH_ROUTES, walkable_support=WALKABLE_SUPPORT,
    cwalk=C_WALK, vis_extra_part=[], motion_tests=MOTION_TESTS, motion_ignore=MOTION_IGNORE,
    area_checks=AREA_CHECKS,
    origin_detail="场景原点=一层入口地面中心 (0,0,0); ANCHOR_entry_Beacon=(0,-7,0) 位于 z=0 地面 (面朝 +Y); 全部 PART 原点在轴心/运动基准 (brazier 底心、bridge 近端起点初始 z=29.78); COL_PART_* 原点与对应 PART 一致; 静态主体/覆盖层/非 PART 碰撞原点在 (0,0,0)",
    floor_checks=[("WB_Floor_Entry", 0.0), ("WB_Top_Floor", 36.0)],
    export_active="WB_Floor_Entry",
    report_intro=[
        "坐标系        : 内部场景独立文件, 直接放在世界原点 (0,0,0) 加载 (不要加外部烽火塔的 place (20,115,60)); 场景原点=塔底入口地面中心 z=0; 入口 ANCHOR_entry_Beacon 在 Blender (0,-7,0) / glTF (0,0,7), 玩家面朝 +Y (Blender) = -Z (glTF)",
        "空间布局      : 圆形竖井 内半径 8 总高 40 (z0..40, 中央空腔 r4.8); 塔壁 r8..9 z0..35.52 全周封闭 (仅 -Y 正门洞: -98.63°..-81.37° 宽2.4m × 高3.0m, 门楣以上 z3.02..35.52 封墙, 墙顶嵌入顶板底 35.5 封缝); 螺旋阶梯宽 3.2 (r4.8..8.0, 可视=6°细分光滑螺旋坡面+防滑横条+外缘护缘), 每圈升 9m 共四圈 (z0->36, 环内壁); 每圈 3/4 位置(--> 角度 150°..195°) 有层平台 (扇形 r3.2..8, 顶面 z=6/15/24), 平台中央放大铁火盆; 第四圈 z27->32.8 到近端平台 (42°..72°), 缺口 72°..168° (96°弧长约10.7m), 远端平台 168°..198°, 再升至 z36 塔顶; 塔顶 Boss 平台保持完整圆形 r10 (z=36, 露天, 板厚0.49): 仅南侧 209°..270° r4.7..8.0 开最小弧形楼梯井口 (净高 2.21m @209°, 板底 z35.5 - 坡面 z33.289), 井口内弧 (r4.76, 209°..267°) 与 209° 径向边设石质收边 (高0.23m) + 0.9m 矮护栏/立柱, 270° 为螺旋梯到达口 (薄石门槛条 z35.96..36.03 + 内外端柱, 敞开可上人), 其余平台面 (中央 r<4.67 圆盘 + 中环 4.70..7.99 + 外圈 r8.01..10 环形平台边) 全部保留, 非大扇形挖空; 中央火焰徽记, 12 垛口 (高1.1 宽0.8), 4 座灯座 r8.4 @45/135/225/315°",
    ],
    report_body=[
        "可动件 PART_ (原点=轴心/运动基准, 场景局部坐标; 已加 BeaconInt 段避免重名):",
        " - PART_BeaconInt_Vine_01..03       (r6.4 @30°, z 3.0/12.0/21.0)  宽3.2(径向) x 厚1.2(沿路) x 高2.5 黑紫藤蔓横在楼梯上; 原点=底面中心; 烧毁后隐藏 (COL_PART_BeaconInt_Vine_01..03 同步移除)",
        " - PART_BeaconInt_Brazier_01..03    (r5.6 @172.5°, z 6.0/15.0/24.0) 大铁火盆 直径1.4 高1.2 三足, 原点=盆底中心; 层平台中央; 点燃/未点燃由引擎换材质或火焰特效",
        " - PART_BeaconInt_Fuel_01..03       (与火盆同 xy, z+1.2) 盆中柴与炭块; 点燃时引擎替换为火焰 (对应 ANCHOR_flame_01..03)",
        " - PART_BeaconInt_Brazier_Far       (r5.6 @183°, z=32.8) 远端平台火盆; 原点=盆底中心; ANCHOR_flame_far (z=34.5) 在其上方 0.5m",
        " - PART_BeaconInt_WindFlag          (r7.0 @190°, z=32.8) 风向旗 (旗杆+青绿风向旗, 对着缺口), 原点=旗杆底中心",
        " - PART_BeaconInt_HayStrip          (r6.1 @57°, z=32.8) 近端平台干草带 宽2(切向) x 长4(径向), 原点=中心",
        " - PART_BeaconInt_HayRope           (近端 P0=(2.185,6.723,33.8)) 横跨缺口的干草绳 长约10.5m 离地1.0m (10 束干草+细绳, 无碰撞, 火焰沿其蔓延)",
        " - PART_BeaconInt_Bridge_Beam       (原点=近端起点 (2.189,6.209,29.78)) 3.2 宽 x 10.0 长 石桥 (5 段石梁), 沿 +Z 升 3.0m 到 z=32.78 (顶面与近/远端平台齐平, 补上缺口); COL_PART_BeaconInt_Bridge_Beam 同步",
        " - PART_BeaconInt_Lamp_01..04       (r8.4 @45/135/225/315°, z=36.0) 塔顶灯座 石柱+铁罩 高1.8, 原点=底面中心; ANCHOR_lamp_flame_01..04 在罩口上方 0.3m (z=38.1)",
        "",
        "覆盖层 OVERLAY_* (独立对象, M_Corrupt; 按谜题分组, 污染时显示/点亮后隐藏):",
        " - 沿墙藤蔓: OVERLAY_BeaconInt_Vines_Wall_01..04 (每圈一条)",
        " - 火盆晶簇: OVERLAY_BeaconInt_Crystals_Brazier_01..03, OVERLAY_BeaconInt_Crystals_Far (封住火盆, 点燃后消失)",
        " - 远端平台藤蔓: OVERLAY_BeaconInt_Vines_Far",
        " - 全场薄雾: OVERLAY_BeaconInt_Haze_Floor (顶点 alpha≈0.28, M_Corrupt BLEND; 不透明度由引擎控制)",
        " - 竖井雾团: OVERLAY_BeaconInt_Fog_Shaft (竖井中部半透明深色雾团, 随火盆点亮渐隐)",
    ],
    report_notes=[
        " - 入口/出口: ANCHOR_entry_Beacon (0,-7,0) 出生面朝 +Y; ANCHOR_exit_trigger_Beacon (0,-7.85,0, size 2.6x1.6x3.2)。",
        " - 检查点: 01 (0,-5.5,0) 入口 / 02 (-6.2,2.26,15) 第二圈平台 / 03 (4.24,5.06,32.8) 第四圈近端平台 / 04 (0.8,-5.5,36) 塔顶入口前 (井口内侧平台)。",
        " - 谜题 1..3 (一至三圈): 每个层平台火盆 ANCHOR_trigger_brazier_01..03 (平台面 z=6/15/24, size 1.5x1.5x2.0) + 对应楼梯藤蔓 PART_Vine_0x; 点燃火盆 -> 烧毁藤蔓消失 -> 打开前路; 引擎可在 ANCHOR_flame_0x 加暖黄光/火焰特效。",
        " - 谜题 4 (第四圈 风加火): 近端平台干草带 PART_HayStrip (ANCHOR_trigger_hay (r6.1@57° -> (3.32,5.12), z=32.8)) 点燃 -> 火焰沿 PART_HayRope 从近端蔓延到远端火盆 PART_Brazier_Far (ANCHOR_trigger_far / ANCHOR_flame_far z=34.5) -> 点燃远端火盆 -> PART_Bridge_Beam 沿 +Z 升起 3.0m 补上缺口 -> 通过石桥到远端平台并沿剩余阶梯上塔顶; 风向暗示: 近端平台墙面 WB_Mural 浮雕 (火焰随风偏向远方) + PART_WindFlag 风向旗。",
        " - 塔顶 Boss: ANCHOR_enemy_guardian_Beacon_01 (0,0,36) 灰烬守卫; 4 灯座 ANCHOR_lamp_flame_01..04 (r8,z=38.1); 演出相机 ANCHOR_cam_Beacon_boss_intro (0,-8.6,39.2) 看向 Boss / ANCHOR_cam_Beacon_boss_end (7.2,-7.2,39.5) 看向塔外远景。",
        " - 日记: ANCHOR_diary_Beacon_01 (-6.57,-0.575,6.7) 第一圈平台 (格伦的日记)。",
        " - 动态光: ANCHOR_light_Beacon_01..07 (共 7 个 <=8; extras color=#RRGGBB, intensity, radius): 第1圈入口冷蓝微弱 / 第2圈窗光冷白 / 第3圈窗光偏暖 / 第4圈近端壁画暖橙 + 缺口上空冷白 / 塔顶主光 + Boss 周围偏紫。",
        "",
        "注意事项:",
        " - 独立内部场景: 放在世界原点 (0,0,0) 加载, 不要把外部烽火塔的 place (20,115,60) 加进来; 场景原点=塔底地面中心 z=0。",
        " - 前缀识别: WB_* = 静态可见主体 (15 对象), PART_* = 互动部件 (18), PROP_* = 道具 (6, 单个<=150), OVERLAY_* = 污染覆盖层 (11, M_Corrupt), COL_* = 碰撞代理 (9, 线框不渲染), ANCHOR_* = 锚点 (30)。",
        " - COL_* 无材质、不渲染; COL_BeaconInt_Spiral 40 个扇形楔体 (34 坡面 + 6 平面, 6 三角/个; 近似光滑螺旋坡面, 路线处与可视坡面高差 <=0.09m); COL_BeaconInt_Wall_Inner / Railing 多边形圆筒近似; COL_BeaconInt_Floor_Entry 为 6 三角扁平锥; COL_BeaconInt_Floor_Top 为带最小楼梯井口的 50 面碰撞 (中央六边形 r5.2 + 2 环扇 270°..420°/420°..569° + 西南悬挑台 209°..240°/240°..270° 两段 r8..10; 楼梯井口 209°..270° r4.7..8.0 与可视几何一致无碰撞); COL_PART_BeaconInt_Vine_* 为 8 三角三棱柱挡块; COL_PART_BeaconInt_Bridge_Beam 为 6 三角平顶锥; COL_PART_BeaconInt_Vine_* 烧毁后移除, COL_PART_BeaconInt_Bridge_Beam 随桥 Z 同步上升。",
        " - 顶点色 COLOR_0 为线性 RGB, 不要 sRGB 解码; 所有网格带 UV 与 Col; 无贴图依赖; M_Corrupt 的 alpha 仅用于 OVERLAY_..._Haze_Floor / Fog_Shaft; 全部 doubleSided=true。",
        " - 导出不含相机/灯光/预览灯架 (ScenePreview_Rig_Beacon 的 PV_Cam/PV_Sun_Key/PV_Sun_Fill 未导出); 7 个动态光由 ANCHOR_light_* 描述, 由引擎创建。",
    ],
)


# ============================================================================ geometry helpers
def arc_pt(r, a_deg, z):
    a = math.radians(a_deg)
    return (r * math.cos(a), r * math.sin(a), z)


def add_ramp_seg(g, r0, r1, a0, a1, z0, z1, thick=0.35, steps=1):
    for s in range(steps):
        t0, t1 = s / float(steps), (s + 1) / float(steps)
        aa0 = a0 + (a1 - a0) * t0
        aa1 = a0 + (a1 - a0) * t1
        za = z0 + (z1 - z0) * t0
        zb = z0 + (z1 - z0) * t1
        i0 = arc_pt(r0, aa0, za); o0 = arc_pt(r1, aa0, za)
        o1 = arc_pt(r1, aa1, zb); i1 = arc_pt(r0, aa1, zb)
        verts = [(i0[0], i0[1], za), (o0[0], o0[1], za), (o1[0], o1[1], zb), (i1[0], i1[1], zb),
                 (i0[0], i0[1], za - thick), (o0[0], o0[1], za - thick), (o1[0], o1[1], zb - thick), (i1[0], i1[1], zb - thick)]
        faces = [(0, 1, 2), (0, 2, 3), (7, 6, 5), (7, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
        g.add(verts, faces)


# ---- spiral walk spans (visible = smooth fine ramp); collision = 44 cheap wedges approximating it
RAMP_SPANS = []
for _k in range(3):
    RAMP_SPANS.append((_k, -90.0, 150.0, 9.0 * _k, 9.0 * _k + 6.0))
    RAMP_SPANS.append((_k, 195.0, 270.0, 9.0 * _k + 6.0, 9.0 * _k + 9.0))
RAMP_SPANS.append((3, -90.0, 42.0, 27.0, PLAT4))
RAMP_SPANS.append((3, 198.0, 270.0, PLAT4, 36.0))


def col_wedge_list():
    R = []
    for k in range(3):
        b = 9.0 * k
        for i in range(5):
            a0 = -90.0 + 48.0 * i
            R.append((a0, a0 + 48.0, b + 1.2 * i, b + 1.2 * (i + 1)))
        R.append((150.0, 195.0, b + 6.0, b + 6.0))
        for i in range(3):
            a0 = 195.0 + 25.0 * i
            R.append((a0, a0 + 25.0, b + 6.0 + 1.0 * i, b + 6.0 + 1.0 * (i + 1)))
    for i in range(6):
        a0 = -90.0 + 22.0 * i
        R.append((a0, a0 + 22.0, 27.0 + (5.8 / 6.0) * i, 27.0 + (5.8 / 6.0) * (i + 1)))
    for i in range(3):
        a0 = 42.0 + 52.0 * i
        R.append((a0, a0 + 52.0, PLAT4, PLAT4))
    for i in range(4):
        a0 = 198.0 + 18.0 * i
        R.append((a0, a0 + 18.0, PLAT4 + 0.8 * i, PLAT4 + 0.8 * (i + 1)))
    return R


def add_flat_pyramid(g, x0, x1, y0, y1, z_top, depth=0.45):
    v = [(x0, y0, z_top), (x1, y0, z_top), (x1, y1, z_top), (x0, y1, z_top),
         ((x0 + x1) / 2.0, (y0 + y1) / 2.0, z_top - depth)]
    g.add(v, [(0, 1, 2), (0, 2, 3), (0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)])


def add_flat_cone(g, pts, z_top, depth=0.45, apex=None):
    """closed flat-topped cone over a convex polygon pts (CCW xy); top z_top, apex below centroid: 2n-2 tris"""
    n = len(pts)
    verts = [(p[0], p[1], z_top) for p in pts]
    if apex is None:
        apex = (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n)
    verts.append((apex[0], apex[1], z_top - depth))
    faces = [(0, i, i + 1) for i in range(1, n - 1)] + [(i, (i + 1) % n, n) for i in range(n)]
    g.add(verts, faces)


def pol2(r, a_deg):
    a = math.radians(a_deg)
    return (r * math.cos(a), r * math.sin(a))


def add_col_wedge(g, r0, r1, a0, a1, z0, z1, thick=0.45):
    i0 = arc_pt(r0, a0, z0); o0 = arc_pt(r1, a0, z0)
    o1 = arc_pt(r1, a1, z1); i1 = arc_pt(r0, a1, z1)
    am = (a0 + a1) / 2.0
    ap = arc_pt((r0 + r1) / 2.0, am, min(z0, z1) - thick)
    verts = [i0, o0, o1, i1, ap]
    faces = [(0, 1, 2), (0, 2, 3), (0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)]
    g.add(verts, faces)


def add_tube_ring(g, apothem_in, apothem_out, z0, z1, sides=6, cx=0.0, cy=0.0):
    ri = apothem_in / math.cos(math.pi / sides)
    ro = apothem_out / math.cos(math.pi / sides)
    verts = []
    for i in range(sides):
        a = 2 * math.pi * i / sides
        c, s = math.cos(a), math.sin(a)
        verts.extend([(cx + ri * c, cy + ri * s, z0), (cx + ro * c, cy + ro * s, z0),
                      (cx + ro * c, cy + ro * s, z1), (cx + ri * c, cy + ri * s, z1)])
    faces = []
    for i in range(sides):
        j = (i + 1) % sides
        o, p = 4 * i, 4 * j
        faces.extend([(o, o + 1, p + 1, p), (o + 1, o + 2, p + 2, p + 1), (o + 2, o + 3, p + 3, p + 2), (o + 3, o, p, p + 3)])
    g.add(verts, faces)


def add_oriented_local(g, pivot, ang_deg, local_geo):
    """local_geo: (verts_local, faces) in local xy (x radial, y tangent, z up); rotate by ang around pivot xy."""
    rad = math.radians(ang_deg)
    c, s = math.cos(rad), math.sin(rad)
    verts = [(pivot[0] + c * v[0] - s * v[1], pivot[1] + s * v[0] + c * v[1], pivot[2] + v[2]) for v in local_geo[0]]
    g.add(verts, local_geo[1])


def box_local(cx, cy, cz, sx, sy, sz):
    hx, hy, hz = sx / 2.0, sy / 2.0, sz / 2.0
    pts = [(cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz), (cx + hx, cy + hy, cz - hz), (cx - hx, cy + hy, cz - hz),
           (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz), (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz)]
    faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return (pts, faces)


def oriented_box(g, ang_deg, radius, zc, sx, sy, sz):
    g.add_oriented_box(ang_deg, radius, zc, sx, sy, sz)


# ============================================================================ body
def build(scn):
    cols = {}
    for n in COLS:
        c = bpy.data.collections.new(n)
        scn.collection.children.link(c)
        cols[n] = c
    M_GB = lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))
    body = cols[COL_BODY]

    def B(name, g, plan="1,2,3,4", bevel=0.0, jitter=0.0, seed=SEED, smooth=False):
        return make_obj(name, g, M_GB, body, plan_levels=plan, bevel=bevel, jitter=jitter, seed=seed, smooth=smooth)

    # ---- Floor_Entry: disc r8 z -0.4..0 + door threshold
    g = Geo()
    g.add_disc(0.0, 0.0, -0.4, 0.0, 8.0, 32)
    g.add_box_mm(-1.3, 1.3, -9.1, -7.5, -0.25, 0.0)
    B("WB_Floor_Entry", g, "1")

    # ---- Spiral ramp (visible): smooth fine helix (6° segments) + raised anti-slip strips + outer kerb
    g = Geo()
    for (k, a0, a1, z0, z1) in RAMP_SPANS:
        n = max(1, int(math.ceil((a1 - a0) / 6.0)))
        add_ramp_seg(g, R_IN, R_OUT, a0, a1, z0, z1, thick=0.35, steps=n)
    # outer kerb: smooth strip r7.74..8.0 riding on the ramp (closes gap to shaft wall)
    for (k, a0, a1, z0, z1) in RAMP_SPANS:
        nseg = max(1, int(math.ceil((a1 - a0) / 10.0)))
        for i in range(nseg):
            aa0 = a0 + (a1 - a0) * i / float(nseg)
            aa1 = a0 + (a1 - a0) * (i + 1) / float(nseg)
            add_ramp_seg(g, 7.74, 8.0, aa0, aa1, turn_z(k, aa0) + 0.08, turn_z(k, aa1) + 0.08, thick=0.40, steps=1)
    # anti-slip transverse strips (r 4.9..7.1, staying inside of route radius 7.3)
    for (k, a0, a1, z0, z1) in RAMP_SPANS:
        arc_total = math.radians(a1 - a0) * 6.0
        ss = 0.9
        while ss < arc_total - 0.5:
            ang = a0 + math.degrees(ss / 6.0)
            rad = math.radians(ang)
            zc = turn_z(k, ang)
            g.add_box((6.0 * math.cos(rad), 6.0 * math.sin(rad), zc + 0.018),
                      (2.2, 0.095, 0.036), rot=Matrix.Rotation(rad, 3, 'Z'))
            ss += 1.4
    B("WB_Spiral_Ramp", g, "1,2,3,4")

    # ---- Landings / turn-4 platforms (sector r3.2..8, solved side edges)
    g = Geo()
    for k in range(3):
        zt = 9.0 * k + 6.0
        g.add_arc_ring(3.2, 8.0, zt - 0.4, zt, 150.0, 195.0, 4)
    g.add_arc_ring(3.2, 8.0, PLAT4 - 0.4, PLAT4, 42.0, 72.0, 4)
    g.add_arc_ring(3.2, 8.0, PLAT4 - 0.4, PLAT4, 168.0, 198.0, 4)
    B("WB_Landings", g, "1,2,3,4")

    # ---- Landing corbels (support brackets under landings)
    g = Geo()
    for k in range(3):
        zt = 9.0 * k + 6.0
        for ang in (158.0, 172.5, 187.0):
            g.add_oriented_box(ang, 5.4, zt - 0.62, 4.2, 0.32, 0.36)
    for (a0, a1) in ((48.0, 66.0), (174.0, 192.0)):
        for ang in (a0, (a0 + a1) / 2.0, a1):
            g.add_oriented_box(ang, 5.4, PLAT4 - 0.62, 4.2, 0.32, 0.36)
    B("WB_Landing_Corbels", g, "1,2,3,4", bevel=0.02)

    # ---- Stair rail (helical handrail + posts; landing inner arcs)
    g = Geo()

    def rail_path(pts_xyz, post_stride=1):
        g.add_tube(pts_xyz, 0.065, sides=4)
        for i in range(0, len(pts_xyz), post_stride):
            p = pts_xyz[i]
            g.add_box((p[0], p[1], p[2] - 0.5), (0.07, 0.07, 1.0))

    def arc_rail(k, a0, a1, r, step, zfun):
        pts = []
        a = a0
        while a <= a1 + 1e-6:
            z = zfun(k, a) + 1.0
            pts.append((r * math.cos(math.radians(a)), r * math.sin(math.radians(a)), z))
            a += step
        if pts[-1][0] != pts[0][0] or abs(a - step - a1) > 1e-6:
            pass
        rail_path(pts, 2)

    for k in range(3):
        arc_rail(k, -90.0, 150.0, 4.82, 10.0, turn_z)
        if k != 0:
            # landing inner arc at r 3.3 z = 6+9k（第一层平台内侧留空，供从楼梯射中火盆 01）
            zt = 9.0 * k + 6.0
            pts = [(3.3 * math.cos(math.radians(a)), 3.3 * math.sin(math.radians(a)), zt + 1.0) for a in np.linspace(150.0, 195.0, 7)]
            rail_path(pts, 2)
            # radial connectors at 150 and 195
            for ang in (150.0, 195.0):
                g.add_box((4.06 * math.cos(math.radians(ang)), 4.06 * math.sin(math.radians(ang)), zt + 1.0), (1.55, 0.07, 0.07),
                          rot=Matrix.Rotation(math.radians(ang), 3, 'Z'))
        arc_rail(k, 195.0, 270.0, 4.82, 10.0, turn_z)
    # turn 4
    arc_rail(3, -90.0, 42.0, 4.82, 10.0, turn_z)
    pts = [(3.3 * math.cos(math.radians(a)), 3.3 * math.sin(math.radians(a)), PLAT4 + 1.0) for a in np.linspace(42.0, 72.0, 5)]
    rail_path(pts, 2)
    pts = [(3.3 * math.cos(math.radians(a)), 3.3 * math.sin(math.radians(a)), PLAT4 + 1.0) for a in np.linspace(168.0, 198.0, 5)]
    rail_path(pts, 2)
    for ang, rr in ((42.0, 4.06), (198.0, 4.06)):
        g.add_box((rr * math.cos(math.radians(ang)), rr * math.sin(math.radians(ang)), PLAT4 + 1.0), (1.55, 0.07, 0.07),
                  rot=Matrix.Rotation(math.radians(ang), 3, 'Z'))
    arc_rail(3, 198.0, 270.0, 4.82, 10.0, turn_z)
    # ---- Plan A: top stairwell closure (opening r4.7..8.0 @ 209..270): stone curb + low guard rail
    ZCB, ZCT = 35.96, 36.22               # curb bottom (embedded 3cm into floor top 35.99) .. top
    ZHR = 36.89                           # handrail center (0.90m above floor top 35.99)
    # stone curb along inner arc r4.69..4.83 @ 209..267 + radial curb along 209 (r4.69..8.15)
    g.add_arc_ring(4.69, 4.83, ZCB, ZCT, 209.0, 267.0, 4)
    g.add_oriented_box(209.0, 6.42, (ZCB + ZCT) / 2.0, 3.46, 0.13, ZCT - ZCB)
    # arrival threshold strip at 270 (r4.8..8.0, tangential width 0.18, top z=36.03)
    g.add_box((0.0, -6.40, 35.995), (0.18, 3.20, 0.07))
    # low guard handrail (r4.76 @ 209..267) + radial 209 handrail (r4.76..7.95), 0.065 tube
    g.add_tube([pol(4.76, a, ZHR) for a in (209.0, 220.6, 232.2, 243.8, 255.4, 267.0)], 0.065, sides=4)
    g.add_tube([pol(rr, 209.0, ZHR) for rr in (4.76, 6.355, 7.95)], 0.065, sides=4)
    # stone posts (0.10 sq, z 35.96..36.89) on inner arc + 209 radial rail
    for ang, rr in ((209.0, 4.76), (238.0, 4.76), (209.0, 5.40), (209.0, 6.355)):
        g.add_oriented_box(ang, rr, 36.425, 0.10, 0.10, 0.93)
    # capped newel posts at the two arrival edges (inner 267 / outer 270 r7.92) and 209 radial outer end
    for ang, rr in ((267.0, 4.76), (209.0, 7.95), (270.0, 7.92)):
        g.add_oriented_box(ang, rr, 36.455, 0.13, 0.13, 0.99)
        g.add_oriented_box(ang, rr, 36.965, 0.18, 0.18, 0.07)
    B("WB_Stair_Rail", g, "1,2,3,4,5")

    # ---- Shaft walls r8..9, z0..35.52 (top embeds 2cm into top slab bottom 35.5 to seal the rim slot);
    #      south door gap -98.63..-81.37 (2.4m wide) only below door head; infill panel closes it z3.02..35.52
    #      (8mm proud r8.008..9.008, overlaps wall ends 0.9 deg each side to avoid coincident faces)
    g = Geo()
    g.add_arc_ring(8.0, 9.0, 0.0, 35.52, -81.37, 261.37, 40)
    g.add_arc_ring(8.008, 9.008, 3.02, 35.52, 260.47, 279.53, 4)
    B("WB_Shaft_Walls", g, "1,2,3,4,5", bevel=0.03, jitter=0.012, seed=SEED + 1)

    # ---- Entry frame portal
    g = Geo()
    for sx in (-1, 1):
        x0 = sx * 1.3
        g.add_box_mm(x0 - 0.18 if sx > 0 else x0 - 0.18, x0 + 0.18, -9.05, -8.45, 0.0, 3.25)
    g.add_box_mm(-1.66, 1.66, -9.05, -8.45, 3.0, 3.45)
    g.add_box_mm(-1.56, 1.56, -9.1, -8.9, 3.45, 3.72)
    B("WB_Entry_Frame", g, "1", bevel=0.03)

    # ---- Shaft bands (cornice rings at each floor, inner lip)
    g = Geo()
    for z in (9.0, 18.0, 27.0):
        g.add_arc_ring(7.82, 8.0, z - 0.12, z + 0.12, -80.0, 260.0, 40)
    B("WB_Shaft_Bands", g, "1,2,3,4", bevel=0.015)

    # ---- Windows: 2 per turn -> 8 panes + frames, on inner wall
    g_pane = Geo()
    g_frame = Geo()
    for k in range(4):
        for ang, hz in ((30.0, 3.6), (120.0, 4.1)):
            zc = 9.0 * k + hz
            rad = math.radians(ang)
            rot = Matrix.Rotation(rad, 3, 'Z')
            g_pane.add_box((7.90 * math.cos(rad), 7.90 * math.sin(rad), zc), (0.16, 0.40, 2.2), rot=rot)
            for off in (-0.27, 0.27):
                g_frame.add_box((7.86 * math.cos(rad) - off * math.sin(rad), 7.86 * math.sin(rad) + off * math.cos(rad), zc),
                                (0.26, 0.10, 2.5), rot=rot)
            for offz in (-1.2, 1.2):
                g_frame.add_box((7.86 * math.cos(rad), 7.86 * math.sin(rad), zc + offz), (0.28, 0.64, 0.12), rot=rot)
    B("WB_Window_Panes", g_pane, "1,2,3,4")
    B("WB_Window_Frames", g_frame, "1,2,3,4", bevel=0.015)

    # ---- Mural on wall at near platform (angle 57, z 32.8 + 2.0)
    g = Geo()
    ang = 57.0
    rad = math.radians(ang)
    rot = Matrix.Rotation(rad, 3, 'Z')
    cx, cy = 7.87 * math.cos(rad), 7.87 * math.sin(rad)
    g.add_box((cx, cy, PLAT4 + 2.1), (0.10, 3.6, 2.6), rot=rot)                 # panel (dark stone backing)
    # flame glyphs (raised, closer to interior): 3 flames leaning toward far platform (counter-clockwise = +angle)
    for i, off in enumerate((-1.05, 0.0, 1.05)):
        bx = (7.75) * math.cos(rad) - off * math.sin(rad)
        by = (7.75) * math.sin(rad) + off * math.cos(rad)
        g.add_box((bx, by, PLAT4 + 1.9), (0.1, 0.42, 0.9), rot=rot)
        bx2 = (7.75) * math.cos(rad) - (off + 0.22) * math.sin(rad)
        by2 = (7.75) * math.sin(rad) + (off + 0.22) * math.cos(rad)
        g.add_box((bx2, by2, PLAT4 + 2.5), (0.1, 0.22, 0.7), rot=rot)
    # wind lines
    for offz in (0.3, -0.35):
        bx = 7.75 * math.cos(rad) - 0.2 * math.sin(rad)
        by = 7.75 * math.sin(rad) + 0.2 * math.cos(rad)
        g.add_box((bx, by, PLAT4 + 2.1 + offz), (0.1, 2.9, 0.09), rot=rot)
    B("WB_Mural", g, "4", bevel=0.01)

    # ---- Top floor (platform r10, z 35.5..35.99) with minimal curved stairwell opening r4.7..8.0 @ angles 209..270 (net height 2.21m @209)
    g = Geo()
    g.add_disc(0.0, 0.0, 35.5, 35.99, 4.67, 16)
    g.add_arc_ring(4.70, 7.99, 35.5, 35.99, 270.0, 569.0, 24)
    g.add_arc_ring(8.01, 10.0, 35.5, 35.99, 0.0, 360.0, 24, closed=True)
    B("WB_Top_Floor", g, "4,5")

    # ---- Parapet ring + 12 merlons
    g = Geo()
    g.add_arc_ring(9.55, 10.0, 35.99, 36.55, 0.0, 360.0, 24, closed=True)
    B("WB_Top_Parapet", g, "4,5", bevel=0.02)

    g = Geo()
    for i in range(12):
        ang = 15.0 + i * 30.0
        rad = math.radians(ang)
        g.add_box((9.775 * math.cos(rad), 9.775 * math.sin(rad), 36.82), (0.45, 0.8, 0.55), rot=Matrix.Rotation(rad, 3, 'Z'))
    B("WB_Top_Merlons", g, "4,5", bevel=0.02)

    # ---- Top emblem (flame relief, r2.6 disc + ring + rays)
    g = Geo()
    g.add_disc(0.0, 0.0, 35.985, 36.01, 1.3, 20)
    g.add_arc_ring(2.35, 2.85, 35.985, 36.01, 0.0, 360.0, 24, closed=True)
    for i in range(8):
        ang = i * 45.0
        rad = math.radians(ang)
        g.add_box((1.8 * math.cos(rad), 1.8 * math.sin(rad), 36.0), (1.0, 0.22, 0.035), rot=Matrix.Rotation(rad, 3, 'Z'))
    B("WB_Top_Emblem", g, "4,5")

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


def make_fuel_geo(g, cx, cy, cz):
    for i, (ox, oy, ang, sc) in enumerate(((0.0, 0.0, 20, 1.0), (0.18, 0.12, 70, 0.8), (-0.16, 0.1, -30, 0.85),
                                          (0.02, -0.18, 40, 0.75), (-0.1, -0.1, 100, 0.7))):
        g.add_box((cx + ox, cy + oy, cz + 0.14 * sc), (0.5 * sc, 0.14 * sc, 0.26 * sc),
                  rot=Matrix.Rotation(math.radians(ang), 3, 'Z') @ Matrix.Rotation(math.radians(22.0 - i * 9.0), 3, 'X'))


def make_lamp_geo(g, cx, cy, cz):
    prof = [(0.0, 0.0), (0.34, 0.0), (0.32, 0.20), (0.24, 0.32), (0.20, 1.05), (0.26, 1.18),
            (0.34, 1.24), (0.34, 1.42), (0.26, 1.50), (0.30, 1.62), (0.22, 1.76), (0.12, 1.80), (0.0, 1.80)]
    g.add_lathe([(r, cz + zz) for (r, zz) in prof], cx=cx, cy=cy, segs=8)


def build_parts(cols):
    col = cols[COL_PART]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    # Vines blocking stairs (rotated local frame: x radial, y tangent)
    for i, pv in enumerate(VINE_POS):
        ang = 30.0
        loc = []
        # main trunk across ramp width
        pts = [(-1.6, 0.0, 0.25), (-0.8, 0.25, 0.5), (0.0, -0.2, 0.45), (0.8, 0.22, 0.55), (1.6, 0.0, 0.3)]
        R = Matrix.Rotation(math.radians(ang), 3, 'Z')

        def W(x, y, z):
            return (pv[0] + R[0][0] * x + R[0][1] * y, pv[1] + R[1][0] * x + R[1][1] * y, pv[2] + z)
        g = Geo()
        g.add_tube([W(*p) for p in pts], [0.34, 0.42, 0.48, 0.42, 0.32], sides=6)
        for j, (xx, yy, hh, ph) in enumerate(((-0.7, 0.0, 2.3, 0.3), (0.55, -0.1, 2.5, 1.4), (0.05, 0.25, 2.0, 2.6), (-1.2, 0.2, 1.5, 3.2))):
            p2 = []
            for s in range(6):
                t = s / 5.0
                p2.append(W(xx + 0.28 * math.sin(t * 4.0 + ph), yy + 0.22 * math.cos(t * 3.5 + ph), 0.3 + t * hh))
            g.add_tube(p2, [0.20 * (1.0 - 0.65 * s / 5.0) + 0.04 for s in range(6)], sides=5)
        # low side tendrils
        for yy in (-0.55, 0.55):
            p3 = [W(-1.4 + 2.8 * t / 4.0, yy * (1.0 + 0.3 * math.sin(t * 3.0)), 0.18 + 0.12 * math.sin(t * 6.0 + yy)) for t in range(5)]
            g.add_tube(p3, 0.14, sides=4)
        make_obj(PART_VINES[i], g, M_GB, col, origin=pv, plan_levels="1,2,3")

    for i, pb in enumerate(BRAZIER_POS):
        g = Geo()
        make_brazier_geo(g, pb[0], pb[1], pb[2])
        make_obj(PART_BRAZIERS[i], g, M_GB, col, origin=pb, plan_levels="1,2,3")
        g = Geo()
        pf = PART_PIVOTS[PART_FUELS[i]]
        make_fuel_geo(g, pf[0], pf[1], pf[2])
        make_obj(PART_FUELS[i], g, M_GB, col, origin=pf, plan_levels="1,2,3")

    g = Geo()
    make_brazier_geo(g, BRAZIER_FAR_POS[0], BRAZIER_FAR_POS[1], BRAZIER_FAR_POS[2])
    make_obj(PART_BRAZIER_FAR, g, M_GB, col, origin=BRAZIER_FAR_POS, plan_levels="4")

    # WindFlag: pole + pennant
    g = Geo()
    fx, fy, fz = FLAG_POS
    g.add_cyl((fx, fy, fz + 1.4), (0, 0, 1), 0.055, 2.8, 6)
    g.add_cyl((fx, fy, fz + 0.06), (0, 0, 1), 0.20, 0.12, 8)
    g.add_cyl((fx, fy, fz + 2.82), (0, 0, 1), 0.10, 0.08, 6)
    # banner pointing toward far platform (+Y from pole)
    g.add_box((fx, fy + 0.65, fz + 2.42), (0.04, 1.05, 0.62))
    g.add_box((fx, fy + 0.5, fz + 2.42), (0.06, 0.5, 0.16))
    make_obj(PART_WINDFLAG, g, M_GB, col, origin=FLAG_POS, plan_levels="4")

    # HayStrip: radial length 4 around r=6.1 at angle 57, tangent width 2
    g = Geo()
    ang = 57.0
    rad = math.radians(ang)
    rot = Matrix.Rotation(rad, 3, 'Z')
    hx, hy, hz = HAY_POS
    for i in range(8):
        sx = -1.75 + i * 0.5
        for j in range(4):
            sy = -0.75 + j * 0.5 + (0.12 if i % 2 else -0.08)
            px = hx + rot[0][0] * sx - rot[0][1] * sy
            py = hy + rot[1][0] * sx + rot[1][1] * sy
            pz = hz + 0.09 + 0.03 * math.sin(i * 1.7 + j * 2.1)
            g.add_box((px, py, pz), (0.48, 0.42, 0.16), rot=rot @ Matrix.Rotation(math.radians(12.0 * math.sin(i + j)), 3, 'Z'))
    make_obj(PART_HAY, g, M_GB, col, origin=HAY_POS, plan_levels="4")

    # HayRope: hanging rope with 10 bundles from near to far across gap
    g = Geo()
    p0 = Vector(ROPE_P0); p1 = Vector(ROPE_P1)
    n_pts = 14
    pts = []
    for i in range(n_pts):
        t = i / (n_pts - 1.0)
        p = p0.lerp(p1, t)
        p.z -= 0.25 * math.sin(math.pi * t)
        pts.append(tuple(p))
    g.add_tube(pts, 0.05, sides=4)
    u = (p1 - p0).normalized()
    side = Vector((-u.y, u.x, 0.0))
    for i in range(10):
        t = 0.07 + i * 0.095
        c = p0.lerp(p1, t)
        c.z -= 0.25 * math.sin(math.pi * t) + 0.0
        ang = math.atan2(u.y, u.x)
        g.add_box((c.x, c.y, c.z), (0.62, 0.20, 0.22), rot=Matrix.Rotation(ang, 3, 'Z') @ Matrix.Rotation(math.radians(35.0), 3, 'X'))
    make_obj(PART_ROPE, g, M_GB, col, origin=ROPE_P0, plan_levels="4")

    # Bridge beam: 5 stone segments along chord, origin near-end start, initial z at 29.78 (top), rises 3.0
    g = Geo()
    ox, oy, oz = BRIDGE_ORIGIN
    ux, uy = _chu
    ang = math.atan2(uy, ux)
    rot = Matrix.Rotation(ang, 3, 'Z')
    seg_len = 2.0
    for i in range(5):
        sc = 0.1 + seg_len * 0.5 + i * (seg_len + 0.025) if False else 0.0
        s0 = i * 2.0 + 0.02
        s1 = i * 2.0 + 1.98
        cx_l = (s0 + s1) / 2.0
        px = ox + rot[0][0] * cx_l
        py = oy + rot[1][0] * cx_l
        g.add_box((px, py, oz - 0.175), (abs(s1 - s0), 3.2, 0.35), rot=rot)
    # side curbs
    cth, sth = math.cos(ang), math.sin(ang)
    for ty in (-1.5, 1.5):
        for i in range(5):
            cx_l = i * 2.0 + 1.0
            px = ox + cth * cx_l - sth * ty
            py = oy + sth * cx_l + cth * ty
            g.add_box((px, py, oz + 0.07), (1.9, 0.16, 0.14), rot=rot)
    make_obj(PART_BRIDGE, g, M_GB, col, origin=BRIDGE_ORIGIN, plan_levels="4")

    for i, pl in enumerate(LAMP_POS):
        g = Geo()
        make_lamp_geo(g, pl[0], pl[1], pl[2])
        make_obj(PART_LAMPS[i], g, M_GB, col, origin=pl, plan_levels="5")


# ============================================================================ props
def _add_barrel(g, cx, cy, cz, scale=1.0):
    prof = [(0.0, 0.0), (0.30, 0.0), (0.34, 0.14), (0.38, 0.42), (0.34, 0.70), (0.30, 0.82), (0.0, 0.82)]
    prof = [(r * scale, cz + z * scale) for (r, z) in prof]
    g.add_lathe(prof, cx=cx, cy=cy, segs=10)


def build_props(cols):
    col = cols[COL_PROP]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    b1 = pol(6.7, 165.0, 6.0)
    b2 = pol(6.6, 182.0, 15.0)
    b3 = pol(6.9, 46.0, PLAT4)
    for name, (cx, cy, cz, sc) in (("PROP_BeaconInt_Barrel_01", (b1[0], b1[1], b1[2], 1.0)),
                                   ("PROP_BeaconInt_Barrel_02", (b2[0], b2[1], b2[2], 0.95)),
                                   ("PROP_BeaconInt_Barrel_03", (b3[0], b3[1], b3[2], 0.9))):
        g = Geo()
        _add_barrel(g, cx, cy, cz, sc)
        make_obj(name, g, M_GB, col, plan_levels="1,2,3", jitter=0.006, seed=SEED + 7)

    g = Geo()
    lx, ly, lz = pol(7.0, 160.0, 0.0)
    for i, (ox, oy, oz, rx, ry) in enumerate(((0.0, 0.0, 0.0, 0.0, 0.0), (0.55, 0.0, 0.0, 0.0, 0.0))):
        g.add_box((lx + ox, ly + oy, lz + 0.9 + oz), (0.07, 0.07, 2.2), rot=Matrix.Rotation(math.radians(8.0), 3, 'Y') if i == 0 else Matrix.Rotation(math.radians(-62.0), 3, 'Y'))
    for i in range(4):
        zz = 0.35 + i * 0.45
        g.add_box((lx + 0.28, ly, lz + zz), (0.72, 0.06, 0.06))
    make_obj("PROP_BeaconInt_Ladder_Broken", g, M_GB, col, plan_levels="1")

    for name, p, sc in (("PROP_BeaconInt_HayBundle_01", pol(6.9, 178.0, 15.0), 1.0),
                        ("PROP_BeaconInt_HayBundle_02", pol(7.0, 68.0, PLAT4), 0.9)):
        g = Geo()
        cx, cy, cz = p
        for k in range(3):
            g.add_box((cx + 0.18 * k - 0.18, cy + 0.05 * k, cz + 0.16 + 0.05 * k), (0.9 * sc, 0.36 * sc, 0.28 * sc),
                      rot=Matrix.Rotation(math.radians(25.0 * k + (57.0 if p[2] > 20 else 170.0)), 3, 'Z'))
        make_obj(name, g, M_GB, col, plan_levels="2,4" if p[2] < 20 else "4", jitter=0.008, seed=SEED + 13)


# ============================================================================ overlay
def _crystal_cluster(g, center, n=5, base_r=0.42, h=1.0, seed=0):
    cx, cy, cz = center
    rng = random.Random(seed)
    for i in range(n):
        a = 2 * math.pi * i / n + rng.uniform(-0.3, 0.3)
        rr = base_r * (0.25 + 0.7 * rng.random())
        px, py = cx + rr * math.cos(a), cy + rr * math.sin(a)
        hh = h * (0.55 + 0.5 * rng.random())
        tilt = rng.uniform(-0.28, 0.28)
        pts = [(px, py, cz), (px + 0.14 * math.cos(a) * hh * 0.5, py + 0.14 * math.sin(a) * hh * 0.5, cz + hh * 0.5),
               (px + tilt * math.cos(a) * hh, py + tilt * math.sin(a) * hh, cz + hh)]
        g.add_tube(pts, [0.16, 0.11, 0.012], sides=4)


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
    for k in range(2):
        a = math.radians(ang0 + (ang1 - ang0) * (0.3 + 0.35 * k))
        pts = [(r * math.cos(a + 0.12 * math.sin(i)), r * math.sin(a + 0.12 * math.sin(i)), z0 + (z1 - z0) * i / 4.0) for i in range(5)]
        g.add_tube(pts, 0.10, sides=4)


def build_overlay(cols):
    col = cols[COL_OV]
    M_GB = bpy.data.materials.get("GB_Mat") or lib.make_mat("GB_Mat", (0.5, 0.5, 0.5))

    def O(name, g, plan="1,2,3,4", jitter=0.0, seed=SEED):
        return make_obj(name, g, M_GB, col, plan_levels=plan, jitter=jitter, seed=seed)

    # Vines_Wall_01..04 (one per turn)
    for k, (a0, a1, d0, d1) in enumerate(((-40.0, 70.0, 1.2, 7.2), (20.0, 140.0, 10.4, 16.6),
                                          (-10.0, 120.0, 19.2, 25.8), (30.0, 140.0, 28.2, 34.6))):
        g = Geo()
        _wall_vine(g, 7.86, a0, a1, d0, d1, SEED + 40 + k, n=3)
        O(OV_NAMES[k], g, plan=str(k + 1) if k < 3 else "4", jitter=0.01, seed=SEED + 40 + k)

    # Crystals on each brazier + far
    for i, pb in enumerate(BRAZIER_POS):
        g = Geo()
        _crystal_cluster(g, (pb[0], pb[1], pb[2] + 0.55), n=6, base_r=0.62, h=1.25, seed=SEED + 50 + i)
        O(OV_NAMES[4 + i], g, plan="1,2,3", jitter=0.008, seed=SEED + 50 + i)
    g = Geo()
    _crystal_cluster(g, (BRAZIER_FAR_POS[0], BRAZIER_FAR_POS[1], PLAT4 + 0.55), n=6, base_r=0.62, h=1.25, seed=SEED + 54)
    O(OV_NAMES[7], g, plan="4", jitter=0.008, seed=SEED + 54)

    # Vines_Far: wrapping far platform
    g = Geo()
    for (aa, rr, zz) in ((168.0, 6.0, PLAT4 + 0.2), (183.0, 7.2, PLAT4 + 0.25), (197.0, 5.2, PLAT4 + 0.2), (190.0, 3.6, PLAT4 + 0.2)):
        pts = []
        for i in range(6):
            a = math.radians(aa + (i - 2.5) * 4.5)
            pts.append((rr * math.cos(a), rr * math.sin(a), zz + 0.14 * math.sin(i * 1.3 + aa)))
        g.add_tube(pts, [0.22, 0.24, 0.2, 0.18, 0.14, 0.08], sides=5)
    for i in range(3):
        a = math.radians(176.0 + i * 8.0)
        pts = [(6.9 * math.cos(a), 6.9 * math.sin(a), PLAT4 + 0.1), (7.4 * math.cos(a + 0.1), 7.4 * math.sin(a + 0.1), PLAT4 + 0.8),
               (7.6 * math.cos(a + 0.2), 7.6 * math.sin(a + 0.2), PLAT4 + 1.5)]
        g.add_tube(pts, [0.16, 0.11, 0.04], sides=4)
    O(OV_NAMES[8], g, plan="4", jitter=0.01, seed=SEED + 55)

    # Haze floor: thin translucent sheets on bottom floor / landings / platforms / top
    g = Geo()
    g.add_disc(0.0, 0.0, 0.02, 0.05, 7.9, 20)
    for k in range(3):
        zt = 9.0 * k + 6.0 + 0.02
        g.add_arc_ring(3.3, 7.9, zt, zt + 0.03, 150.0, 195.0, 4)
    g.add_arc_ring(3.3, 7.9, PLAT4 + 0.02, PLAT4 + 0.05, 42.0, 72.0, 3)
    g.add_arc_ring(3.3, 7.9, PLAT4 + 0.02, PLAT4 + 0.05, 168.0, 198.0, 3)
    g.add_disc(0.0, 0.0, 36.02, 36.05, 9.5, 20)
    O(OV_NAMES[9], g, plan=PLAN_ALL, jitter=0.0, seed=SEED + 56)

    # Fog shaft: translucent blobs in shaft middle
    g = Geo()
    for (rr, zc, sx, sy, sz) in ((3.6, 10.0, 1.0, 1.0, 0.55), (2.8, 16.0, 1.1, 0.9, 0.5), (3.3, 22.0, 0.95, 1.05, 0.6), (2.6, 29.0, 1.0, 1.0, 0.5)):
        g.add_lathe([(0.0, zc - sz), (rr * 0.72, zc - sz * 0.8), (rr, zc), (rr * 0.72, zc + sz * 0.8), (0.0, zc + sz)], cx=0.0, cy=0.0, segs=8)
    O(OV_NAMES[10], g, plan="1,2,3,4", jitter=0.01, seed=SEED + 57)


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

    # Floor_Entry: flat quad + 4 side tris (6 tris) covering x±8,y±8 top z=0
    g = Geo()
    add_flat_pyramid(g, -8.0, 8.0, -8.0, 8.0, 0.0, depth=0.45)
    finish(COL_NAMES[0], g, plan="1")

    # Spiral wedges: 44 wedges (30 ramp + 3 landing flat for turns 0-2; 10 ramp + 4 flat for turn 4), 6 tris each
    g = Geo()
    for (a0, a1, z0, z1) in col_wedge_list():
        add_col_wedge(g, R_IN, R_OUT, a0, a1, z0, z1, thick=0.45)
    finish(COL_NAMES[1], g, plan=PLAN_ALL)

    # Wall inner: 24-sided tube, inner apothem 7.92..8.4 (vertex radius <=8.0, matches visual wall r8)
    g = Geo()
    add_tube_ring(g, 7.92, 8.4, 0.0, 36.0, sides=24)
    finish(COL_NAMES[2], g, plan=PLAN_ALL)

    # Railing: low barrier colliders matching visible handrails (no full-height air wall):
    # ramp r=4.82 top=floor+1.0, landing inner arc r=3.3, radial connectors, top guard rail.
    g = Geo()
    def _rail_quad(p0, p1, p2, p3):
        g.add([p0, p1, p2, p3], [(0, 1, 2), (0, 2, 3)])
    def _rail_arc(r, a0, a1, zfun, step=5.0):
        n = max(1, int(math.ceil(abs(a1 - a0) / step)))
        for i in range(n):
            aa = a0 + (a1 - a0) * i / n
            ab = a0 + (a1 - a0) * (i + 1) / n
            za, zb = zfun(aa), zfun(ab)
            _rail_quad(pol(r, aa, za - 0.15), pol(r, ab, zb - 0.15),
                       pol(r, ab, zb + 1.05), pol(r, aa, za + 1.05))
    def _rail_radial(ang, r0, r1, zb, zt):
        _rail_quad(pol(r0, ang, zb), pol(r1, ang, zb), pol(r1, ang, zt), pol(r0, ang, zt))
    for (k, a0, a1, z0, z1) in RAMP_SPANS:
        _rail_arc(4.82, a0, a1, lambda a, kk=k: turn_z(kk, a), step=6.0)
    for k in range(3):
        _rail_arc(4.82, a0, a1, lambda a, kk=k: turn_z(kk, a), step=6.0)
    for k in range(3):
        if k == 0: continue   # 第一层平台内侧不设护栏：火球可从楼梯跨空洞命中火盆 01
        zt = 9.0 * k + 6.0
        _rail_arc(3.3, 150.0, 195.0, lambda a, zz=zt: zz, step=5.0)
        _rail_radial(150.0, 3.3, 4.82, zt - 0.15, zt + 1.05)
        _rail_radial(195.0, 3.3, 4.82, zt - 0.15, zt + 1.05)
    _rail_arc(3.3, 42.0, 72.0, lambda a: PLAT4, step=5.0)
    _rail_arc(3.3, 168.0, 198.0, lambda a: PLAT4, step=5.0)
    _rail_radial(42.0, 3.3, 4.82, PLAT4 - 0.15, PLAT4 + 1.05)
    _rail_radial(198.0, 3.3, 4.82, PLAT4 - 0.15, PLAT4 + 1.05)
    _rail_arc(4.76, 209.0, 267.0, lambda a: 35.90, step=5.0)
    _rail_radial(209.0, 4.69, 8.15, 35.75, 36.95)
    finish(COL_NAMES[3], g, plan=PLAN_ALL)

    # Floor top with minimal stairwell opening 209..270 (50 tris): central hexagon + 2 ring sectors (270..420, 420..569) + SW rim ledge (r8..10 @ 209..240, 240..270)
    g = Geo()
    add_flat_cone(g, [pol2(5.2, 30.0 + 60.0 * i) for i in range(6)], 36.0, depth=0.9)
    for k in range(2):
        a0 = 270.0 + 150.0 * k
        af = a0 + (150.0 if k == 0 else 149.0)
        angs = [a0 + 30.0 * i for i in range(5)] + [af]
        ptsr = [pol2(4.5, a0)] + [pol2(10.0, a) for a in angs] + [pol2(4.5, af)]
        add_flat_cone(g, ptsr, 36.0, depth=0.9)
    for (a0, a1) in ((209.0, 240.0), (240.0, 270.0)):
        ledge = [pol2(8.0, a0), pol2(10.0, a0), pol2(10.0, a1), pol2(8.0, a1)]
        add_flat_cone(g, ledge, 36.0, depth=0.9)
    finish(COL_NAMES[4], g, plan="5")

    # Vine colliders: triangular prism tent blocks (3.2 wide base, 2.5 ridge, 1.2 thick), 8 tris each
    for i, pv in enumerate(VINE_POS):
        g = Geo()
        c, sn = math.cos(math.radians(30.0)), math.sin(math.radians(30.0))
        tri = [(-1.6, 0.02), (1.6, 0.02), (0.0, 2.52)]
        verts = []
        for yy in (-0.6, 0.6):
            for (lx, lz) in tri:
                verts.append((pv[0] + c * lx - sn * yy, pv[1] + sn * lx + c * yy, pv[2] + lz))
        faces = [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)]
        g.add(verts, faces)
        finish(COL_NAMES[5 + i], g, origin=pv, plan="1,2,3")

    # Bridge collider: flat top quad (10.0 x 3.2) + apex below (=6 tris), origin = BRIDGE_ORIGIN
    g = Geo()
    ox, oy, oz = BRIDGE_ORIGIN
    thr = math.atan2(_chu[1], _chu[0])
    ct, st = math.cos(thr), math.sin(thr)
    quad = []
    for (ls, lt) in ((0.0, -1.6), (10.0, -1.6), (10.0, 1.6), (0.0, 1.6)):
        quad.append((ox + ct * ls - st * lt, oy + st * ls + ct * lt, oz))
    apex = (ox + ct * 5.0, oy + st * 5.0, oz - 0.62)
    g.add(quad + [apex], [(0, 1, 2), (0, 2, 3), (0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)])
    finish(COL_NAMES[8], g, origin=BRIDGE_ORIGIN, plan="4")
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
ACCENT_NAMES = {PART_BRAZIER_FAR, PART_WINDFLAG, "WB_Mural", "WB_Top_Emblem", "WB_Window_Panes"} | set(PART_BRAZIERS) | set(PART_LAMPS) | set(PART_FUELS)
WOOD_NAMES = {PART_HAY, PART_ROPE, "WB_Window_Frames", "WB_Entry_Frame"} | set(PROP_NAMES)


def role_for(name):
    if name.startswith("OVERLAY_") or name.startswith("PART_BeaconInt_Vine"):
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
        return 0.0 if "Ladder" in name else (6.0 if "Barrel_01" in name else (15.0 if "Barrel_02" in name else (15.0 if "HayBundle_01" in name else (PLAT4 if ("Barrel_03" in name or "HayBundle_02" in name) else 0.0))))
    if name.startswith("PART_"):
        for i in range(3):
            if name in (PART_VINES[i], PART_BRAZIERS[i], PART_FUELS[i]):
                return 3.0 + 9.0 * i if name == PART_VINES[i] else 6.0 + 9.0 * i
        if name in (PART_BRAZIER_FAR, PART_WINDFLAG, PART_HAY, PART_ROPE):
            return PLAT4
        if name == PART_BRIDGE:
            return 29.78
        if name in PART_LAMPS:
            return 36.0
        return 0.0
    if name.startswith("OVERLAY_"):
        if "Crystals_Brazier" in name:
            i = int(name[-2:]) - 1
            return 6.0 + 9.0 * i
        if "Crystals_Far" in name or "Vines_Far" in name:
            return PLAT4
        if "Haze" in name:
            return 0.0
        if "Fog_Shaft" in name:
            return 3.0
        return 0.0
    if name.startswith("WB_Top"):
        return 36.0
    if name == "WB_Shaft_Walls":
        return 0.0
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
    rad = np.sqrt(x * x + y * y)

    if name.startswith("OVERLAY_"):
        rgb, alpha = lib.col_corrupt(A, name, zrel, alpha_val=0.28)
        if "Fog" in name:
            rgb = rgb * 0.7 + hex2lin('#241A36')[None, :] * 0.3
            alpha = np.full(A['nl'], 0.22, np.float32)
    elif name.startswith("PART_BeaconInt_Vine"):
        rgb, _a = lib.col_corrupt(A, name, zrel, alpha_val=1.0)
        rgb = rgb * (0.82 + 0.22 * np.clip(zrel / 2.5, 0, 1))[:, None]
    elif role == "stone":
        if name == "WB_Top_Floor":
            rgb = lib.col_stone(A, '#8E8678', zrel, seed, flat=True, moss_hex='#4A5F52')
        elif name == "WB_Floor_Entry":
            rgb = lib.col_stone(A, '#7F7768', zrel, seed, flat=True, moss_hex='#46584C')
        elif name == "WB_Spiral_Ramp":
            # warm lower steps, cooler upper; subtle tread bands
            rgb = lib.col_stone(A, '#8A8274', zrel + 4.0, seed, moss_hex='#4A6152')
            tread = (np.sin(z * 9.0) > 0.55)[:, None]
            rgb = np.where(tread, rgb * 0.90, rgb)
        elif name == "WB_Landings":
            rgb = lib.col_stone(A, '#948C7D', zrel + 3.0, seed, moss_hex='#4C6254')
        elif name in ("WB_Shaft_Walls", "WB_Shaft_Bands"):
            rgb = lib.col_stone(A, '#857E72', zrel, seed, moss_hex='#4E5B4C')
            # upper shaft slightly lighter/warmer near top
            h = np.clip(z / 36.0, 0.0, 1.0)
            rgb = rgb * (0.80 + 0.34 * h)[:, None] + hex2lin('#C89A62')[None, :] * (0.10 * h * np.clip(up, 0, 1))[:, None]
        elif name in ("WB_Stair_Rail", "WB_Landing_Corbels"):
            rgb = lib.col_stone(A, '#6E675D', zrel, seed, moss_hex='#4A5C4C')
        else:
            rgb = lib.col_stone(A, '#8A8478', zrel, seed, moss_hex='#4F6445')
    elif role == "wood":
        if name in (PART_HAY, PART_ROPE):
            dark = hex2lin('#8A6A2C'); light = hex2lin('#E4C56A')
            t = np.clip(0.5 + 0.32 * np.sin((x * 2.0 + y * 2.0 + z * 4.0) * 3.0 + seed * 0.1) + 0.2 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rgb *= (1.0 + 0.10 * up - 0.14 * down)[:, None]
        elif name.startswith("PROP_BeaconInt_Barrel"):
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#4B321D', light_hex='#8E633D')
            band = ((zrel % 0.82) < 0.11) | ((zrel % 0.82) > 0.71)
            rgb = np.where(band[:, None], hex2lin('#474C55')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
        elif name in ("WB_Entry_Frame", "WB_Window_Frames"):
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#3A2717', light_hex='#8E6742', coord_mode='z')
        elif name.startswith("PROP_"):
            rgb = lib.col_wood(A, name, zrel, seed, dark_hex='#4A331E', light_hex='#9A7046')
        else:
            rgb = lib.col_wood(A, name, zrel, seed)
    else:  # accent
        if name == "WB_Window_Panes":
            dark = hex2lin('#A8C6DE'); bright = hex2lin('#E8F4FF')
            h = np.clip(0.35 + (z % 9.0) / 9.0 * 0.6, 0, 1)
            rgb = dark[None, :] * (1 - h[:, None] * 0.4) + bright[None, :] * (h[:, None] * 0.75)
            rgb *= (0.9 + 0.18 * sinnoise(x, y, z * 0.6, seed))[:, None]
        elif name == "WB_Mural":
            glyph = (rad < 7.81)[:, None]
            panel = hex2lin('#4A3C30')[None, :] * (0.8 + 0.3 * fr[:, None])
            bright = hex2lin('#F0A83C')[None, :] * (0.85 + 0.3 * sinnoise(x * 3, y * 3, z * 3, seed)[:, None])
            rgb = np.where(glyph, bright, panel)
            # teal wind lines (thin): z offsets around 2.4 and 1.75
            windm = ((np.abs((z - (PLAT4 + 2.4))) < 0.06) | (np.abs((z - (PLAT4 + 1.75))) < 0.06)) & glyph[:, 0]
            rgb = np.where(windm[:, None], hex2lin('#3FA9A4')[None, :] * 1.1, rgb)
        elif name == "WB_Top_Emblem":
            rgb = hex2lin('#D9742B')[None, :] * (0.82 + 0.30 * fr[:, None] + 0.16 * sinnoise(x, y, z, seed)[:, None])
            rgb = rgb * (1.0 + 0.16 * up)[:, None]
            core = (rad < 1.3)[:, None]
            rgb = np.where(core, hex2lin('#F6C46A')[None, :] * (0.9 + 0.15 * sinnoise(x * 2, y * 2, z, seed)[:, None]), rgb)
        elif name in PART_BRAZIERS or name == PART_BRAZIER_FAR:
            base = hex2lin('#3C3F46'); rust = hex2lin('#7A4A2A'); hi = hex2lin('#B4863A')
            t = np.clip(0.35 + 0.35 * fr + 0.2 * sinnoise(x * 2, y * 2, z * 3, seed), 0, 1)
            rgb = base[None, :] * (1 - t[:, None]) + rust[None, :] * t[:, None]
            rim = (zrel > 1.0)[:, None]
            rgb = np.where(rim, hi[None, :] * (0.75 + 0.3 * fr[:, None]), rgb)
        elif name in PART_FUELS:
            rgb = lib.col_accent(A, '#4A3220', seed) * 0.9
            hot = (fr > 0.55)[:, None]
            rgb = np.where(hot, hex2lin('#C25A22')[None, :] * (0.7 + 0.4 * fr[:, None]), rgb)
        elif name == PART_WINDFLAG:
            woodm = (zrel < 2.9)[:, None] & (np.abs(x - FLAG_POS[0]) < 0.14)[:, None] & (np.abs(y - FLAG_POS[1]) < 0.14)[:, None]
            teal = hex2lin('#2E9C8B')[None, :] * (0.85 + 0.3 * sinnoise(x * 3, y * 1.5, z, seed)[:, None])
            bright = hex2lin('#E8F0E2')[None, :] * (0.85 + 0.2 * fr[:, None])
            banner = (y > FLAG_POS[1] + 0.12)[:, None]
            rgb = np.where(woodm, hex2lin('#6B4A2A')[None, :] * (0.85 + 0.2 * fr[:, None]), np.where(banner, teal, bright))
        elif name in PART_LAMPS:
            rgb = lib.col_accent(A, '#6E6A63', seed)
            # warm-lit lantern band
            band = ((zrel > 1.24) & (zrel < 1.5))[:, None]
            rgb = np.where(band, hex2lin('#F0A83C')[None, :] * (0.9 + 0.2 * sinnoise(x * 3, y * 3, z * 2, seed)[:, None]), rgb)
        else:
            rgb = lib.col_accent(A, '#B4863A', seed)
    rgb = np.asarray(rgb, dtype=np.float32)
    if name.startswith("PART_") or name.startswith("OVERLAY_"):
        if not name.startswith("PART_BeaconInt_Vine") and "Haze" not in name and "Fog" not in name:
            h = np.clip(zrel / 1.4, 0.0, 1.0)
            rgb = rgb * (0.80 + 0.20 * h)[:, None]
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
    ("entry", (0.0, -7.0, 1.6), (0.0, 2.0, 2.8), 16.0),
    ("puzzle", (-2.0, -3.0, 10.0), (-5.6, 0.7, 6.8), 16.0),
    ("boss_entrance", (1.4, 4.2, 34.4), (-4.5, 3.6, 33.2), 16.0),
    ("core", (0.0, -5.5, 38.2), (0.0, 0.0, 36.4), 16.0),
]


def render_previews(scn):
    cam, rig_col = lib.setup_preview(scn, RIG_NAME)
    lib.render_top(scn, cam, None, "scene_beacon_r2_top.png", center=(0.0, 0.0, 50.0), ortho=26.0)
    lib.render_top(scn, cam, 1, "scene_beacon_r2_top_L1.png", center=(0.0, 0.0, 50.0), ortho=22.0)
    lib.render_top(scn, cam, 4, "scene_beacon_r2_top_L4.png", center=(0.0, 0.0, 50.0), ortho=22.0)
    lib.render_top(scn, cam, 5, "scene_beacon_r2_top_L5.png", center=(0.0, 0.0, 50.0), ortho=26.0)
    lib.render_round4(scn, RIG_NAME, "scene_beacon", R4_VIEWS,
                      mat_names=("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"), lum_from="puzzle")
    lib.render_round5(scn, RIG_NAME, "scene_beacon", R4_VIEWS, COL_OV)


def main():
    t0 = time.time()
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    lib.clean_scene(SCENE_NAME, "Scene_Beacon")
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
    print("S3 build done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()
