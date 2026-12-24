# -*- coding: utf-8 -*-
"""
《三塔之村》全量玩法：独立卡通玩法资产包生成脚本（只写入 资源/模型/Gameplay/，不触碰 ThreeTowers 资产）。

用法（Windows PowerShell）：
  & "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" -b --factory-startup \
      --python "资源/模型/Gameplay/scripts/build_gameplay_assets.py"

生成（内部网格顶点均为引擎世界坐标；导出 glTF Y-up 后由引擎 gltfToWorldMatrix 还原为相同坐标）：
  1. village_outdoor.glb    室外（sceneGroup=0）：7 房（majo 房屋）、水井 / 集市摊位 / 木栅栏、外围树 / 灌木 / 石头点缀、
                            6 位蒙皮 NPC 的脚底锚点与头顶笑脸（模型在 villagers/，由 merge_vroid_anim.py 生成）、
                            羊与商队货车、练习场三件套、4 个铰链宝箱与心之碎片、路牌与旗帜、
                            面粉与面包、梯田与秧苗水位、5 个室外可燃木桶/货车/草垛与碰撞。
  2. extra_s1_props.glb     S1（sceneGroup=1）：二层西侧凹室厚藤蔓帘 PART_GP_ThickVine_S1 + 碰撞 + 锚点。
  3. extra_s4_wind.glb      S4（sceneGroup=4）：绕开风铃石柱导风铜管（入口/出口与锚点）及 2 只木桶。
  4. extra_s5_water.glb     S5（sceneGroup=5）：副水道阀 B 填/排轮盘、水位 B 标尺水柱、副桥 PART_GP_S5_SideBridge
                            （配合同名 COL_PART_GP_S5_SideBridge）与封闭奖励台及碰撞。
  另输出 manifest.json、CREDITS.md；预览 PNG 输出到系统临时目录 %TEMP%/gp_asset_previews/。
"""

import json
import math
import os
import random
import struct
import tempfile
import zlib
from pathlib import Path

import bpy
import bmesh
from mathutils import Matrix, Vector

import sys as _sys
_sys.path.insert(0, str(Path(__file__).resolve().parent))
import majo_lib   # noqa: E402  majo-no-tabitabi CC0 静态模型导入助手（third_party/majo/）

REPO_ROOT = Path(__file__).resolve().parents[4]
OUT_DIR = REPO_ROOT / "资源" / "模型" / "Gameplay"
TERRAIN_DIR = REPO_ROOT / "资源" / "模型" / "ThreeTowers" / "terrain"
PREVIEW_DIR = Path(tempfile.gettempdir()) / "gp_asset_previews"


# ---------------------------------------------------------------------------
# 纯 stdlib 16-bit 灰度 PNG 解码 + Terrain::heightAt 双线性高度采样
# ---------------------------------------------------------------------------
def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def read_gray16_png(path):
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
    pos = 8
    idat = bytearray()
    w = h = bit_depth = color_type = None
    while pos < len(data):
        length, ctype = struct.unpack_from(">I4s", data, pos)
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            w, h, bit_depth, color_type = struct.unpack_from(">IIBB", chunk, 0)
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    assert bit_depth == 16 and color_type == 0, (bit_depth, color_type)
    raw = zlib.decompress(bytes(idat))
    stride = w * 2
    out = bytearray(h * stride)
    prev = bytearray(stride)
    rp = 0
    for y in range(h):
        filt = raw[rp]
        rp += 1
        row = bytearray(raw[rp:rp + stride])
        rp += stride
        if filt == 1:
            for i in range(2, stride):
                row[i] = (row[i] + row[i - 2]) & 0xFF
        elif filt == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif filt == 3:
            for i in range(stride):
                a = row[i - 2] if i >= 2 else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif filt == 4:
            for i in range(stride):
                a = row[i - 2] if i >= 2 else 0
                c = prev[i - 2] if i >= 2 else 0
                row[i] = (row[i] + _paeth(a, prev[i], c)) & 0xFF
        out[y * stride:(y + 1) * stride] = row
        prev = row
    return w, h, out


class HeightSampler:
    def __init__(self, terrain_dir):
        meta = json.loads((terrain_dir / "terrain_meta.json").read_text(encoding="utf-8"))
        b = meta["bounds"]
        hm = meta["height_map"]
        self.xmin, self.xmax = float(b["xmin"]), float(b["xmax"])
        self.ymin, self.ymax = float(b["ymin"]), float(b["ymax"])
        self.w, self.h, self.pixels = read_gray16_png(terrain_dir / hm["file"])
        assert (self.w, self.h) == (hm["width"], hm["height"])
        self.zmin, self.zmax = float(hm["zmin"]), float(hm["zmax"])
        # 校验解码与地标一致：村庄中心 z≈10.0，风车磨坊 z≈12.0
        assert abs(self.height_at(0.0, 0.0) - 10.0) < 0.05, self.height_at(0.0, 0.0)
        assert abs(self.height_at(-45.0, 25.0) - 12.0) < 0.05, self.height_at(-45.0, 25.0)

    def raw(self, col, row):
        v = struct.unpack_from(">H", self.pixels, (row * self.w + col) * 2)[0]
        return self.zmin + (v / 65535.0) * (self.zmax - self.zmin)

    def height_at(self, x, y):
        cx = max(self.xmin, min(self.xmax, x))
        cy = max(self.ymin, min(self.ymax, y))
        fx = (cx - self.xmin) / (self.xmax - self.xmin) * (self.w - 1)
        fy = (self.ymax - cy) / (self.ymax - self.ymin) * (self.h - 1)
        x0 = max(0, min(self.w - 2, int(math.floor(fx))))
        y0 = max(0, min(self.h - 2, int(math.floor(fy))))
        tx, ty = fx - x0, fy - y0
        h00, h10 = self.raw(x0, y0), self.raw(x0 + 1, y0)
        h01, h11 = self.raw(x0, y0 + 1), self.raw(x0 + 1, y0 + 1)
        return (h00 * (1 - tx) + h10 * tx) * (1 - ty) + (h01 * (1 - tx) + h11 * tx) * ty

    def min_height_rect(self, cx, cy, half_x, half_y):
        zs = [self.height_at(cx + dx, cy + dy)
              for dx in (-half_x, 0.0, half_x) for dy in (-half_y, 0.0, half_y)]
        return min(zs)


# ---------------------------------------------------------------------------
# 材质与几何构建器（顶点直接放在世界坐标，对象原点 (0,0,0)，便于左乘 partPoses）
# ---------------------------------------------------------------------------
PALETTE_HEX = {
    "stone": (0.62, 0.60, 0.56, 1),
    "stone_dark": (0.42, 0.41, 0.39, 1),
    "plaster": (0.94, 0.89, 0.78, 1),
    "plaster_warm": (0.95, 0.82, 0.66, 1),
    "wood": (0.55, 0.35, 0.20, 1),
    "wood_dark": (0.32, 0.20, 0.12, 1),
    "roof_red": (0.78, 0.28, 0.20, 1),
    "roof_blue": (0.25, 0.45, 0.66, 1),
    "roof_green": (0.33, 0.58, 0.36, 1),
    "roof_gold": (0.85, 0.62, 0.20, 1),
    "window": (0.45, 0.78, 0.92, 1),
    "iron": (0.35, 0.37, 0.42, 1),
    "gold": (1.00, 0.78, 0.24, 1),
    "copper": (0.78, 0.46, 0.24, 1),
    "vine": (0.24, 0.52, 0.22, 1),
    "vine_thick": (0.18, 0.38, 0.16, 1),
    "soil": (0.42, 0.29, 0.18, 1),
    "straw": (0.88, 0.74, 0.34, 1),
    "wheat": (0.94, 0.80, 0.36, 1),
    "flour": (0.96, 0.94, 0.88, 1),
    "bread": (0.80, 0.50, 0.22, 1),
    "water": (0.22, 0.62, 0.95, 1),
    "shard": (1.00, 0.45, 0.72, 1),
    "leaf": (0.32, 0.68, 0.28, 1),
    "seedling_green": (0.30, 0.85, 0.22, 1),
    "seedling_dry": (0.72, 0.58, 0.30, 1),
    "skin": (0.96, 0.76, 0.60, 1),
    "hair_dark": (0.24, 0.16, 0.12, 1),
    "hair_gray": (0.82, 0.82, 0.80, 1),
    "cloth_blue": (0.24, 0.46, 0.82, 1),
    "cloth_red": (0.80, 0.22, 0.24, 1),
    "cloth_green": (0.26, 0.62, 0.34, 1),
    "cloth_purple": (0.50, 0.30, 0.68, 1),
    "cloth_brown": (0.52, 0.36, 0.24, 1),
    "eye": (0.08, 0.08, 0.10, 1),
    "smile": (0.45, 0.10, 0.12, 1),
    "flag_red": (0.90, 0.24, 0.22, 1),
    "flag_blue": (0.24, 0.56, 0.94, 1),
    "flag_gold": (0.96, 0.76, 0.22, 1),
    "wool": (0.96, 0.95, 0.92, 1),
    "charcoal": (0.22, 0.21, 0.22, 1),
}


def make_palette():
    mats = {}
    for name, rgba in PALETTE_HEX.items():
        m = bpy.data.materials.new("GP_" + name)
        m.use_nodes = True
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = rgba
            bsdf.inputs["Roughness"].default_value = 0.78
            if name in ("iron", "copper", "gold"):
                bsdf.inputs["Metallic"].default_value = 0.35
        mats[name] = m
    return mats


class MeshBuilder:
    def __init__(self):
        self.bm = bmesh.new()
        self.mats = make_palette()

    def _tag(self, verts, mat_name):
        idx = list(self.mats.keys()).index(mat_name)
        fs = {f for v in verts for f in v.link_faces}
        for f in fs:
            f.material_index = idx

    def box(self, center, size, mat, yaw=0.0):
        verts = bmesh.ops.create_cube(self.bm, size=1.0)["verts"]
        M = (Matrix.Translation(Vector(center)) @ Matrix.Rotation(yaw, 4, 'Z') @
             Matrix.Diagonal((size[0], size[1], size[2], 1.0)))
        bmesh.ops.transform(self.bm, matrix=M, verts=verts)
        self._tag(verts, mat)
        return self

    def local_box(self, origin, local_center, size, yaw, mat):
        M = (Matrix.Translation(Vector(origin)) @ Matrix.Rotation(yaw, 4, 'Z') @
             Matrix.Translation(Vector(local_center)) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0)))
        verts = bmesh.ops.create_cube(self.bm, size=1.0)["verts"]
        bmesh.ops.transform(self.bm, matrix=M, verts=verts)
        self._tag(verts, mat)
        return self

    def cyl(self, p0, p1, r0, r1, mat, seg=12):
        p0, p1 = Vector(p0), Vector(p1)
        d = p1 - p0
        length = max(d.length, 1e-4)
        quat = Vector((0, 0, 1)).rotation_difference(d.normalized())
        M = Matrix.Translation((p0 + p1) * 0.5) @ quat.to_matrix().to_4x4()
        verts = bmesh.ops.create_cone(self.bm, cap_ends=True, cap_tris=False, segments=seg,
                                      radius1=r0, radius2=r1, depth=length)["verts"]
        bmesh.ops.transform(self.bm, matrix=M, verts=verts)
        self._tag(verts, mat)
        return self

    def sphere(self, center, radius, mat, scale=None):
        verts = bmesh.ops.create_uvsphere(self.bm, u_segments=12, v_segments=8, radius=radius)["verts"]
        sx, sy, sz = scale if scale else (1.0, 1.0, 1.0)
        M = Matrix.Translation(Vector(center)) @ Matrix.Diagonal((sx, sy, sz, 1.0))
        bmesh.ops.transform(self.bm, matrix=M, verts=verts)
        self._tag(verts, mat)
        return self

    def build(self, name):
        me = bpy.data.meshes.new(name)
        self.bm.to_mesh(me)
        self.bm.free()
        obj = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(obj)
        obj.location = (0.0, 0.0, 0.0)
        for m in self.mats.values():
            obj.data.materials.append(m)
        return obj


def add_col_box(center, size, name, yaw=0.0):
    b = MeshBuilder()
    b.box(center, size, "stone", yaw)
    # 碰撞体不渲染，无需材质；清空槽位节省
    obj = b.build("COL_" + name if not name.startswith("COL_") else name)
    while obj.data.materials:
        obj.data.materials.pop(index=0)
    return obj


def add_col_from(builder_obj, col_name):
    # 复制网格去掉材质作为碰撞代理（用于不规则碰撞外扩）
    me = builder_obj.data.copy()
    me.name = col_name
    while me.materials:
        me.materials.pop(index=0)
    obj = bpy.data.objects.new(col_name, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def add_anchor(name, pos, size=None):
    obj = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(obj)
    obj.empty_display_type = 'PLAIN_AXES'
    obj.empty_display_size = 0.35
    obj.location = Vector(pos)
    if size is not None:
        obj["size"] = [float(size[0]), float(size[1]), float(size[2])]
    return obj


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = 'METRIC'
    sc.unit_settings.scale_length = 1.0


def export_glb(path):
    bpy.ops.export_scene.gltf(
        filepath=str(path),
        export_format='GLB',
        export_yup=True,
        export_extras=True,
        export_apply=True,
        export_materials='EXPORT',
        export_cameras=False,
        export_lights=False,
    )


# ---------------------------------------------------------------------------
# 1. village_outdoor.glb
# ---------------------------------------------------------------------------
def build_house(b, cx, cy, yaw, wall_mat, roof_mat):
    """卡通木筋墙小屋：局部 -Y 为门正面，yaw 使局部 -Y 朝向村中心。"""
    z0 = HS.min_height_rect(cx, cy, 2.9, 2.9) - 0.25
    base_top = z0 + 0.65
    wall_top = base_top + 2.55
    # 石基座 + 灰泥墙体 + 木梁 + 门 + 窗
    b.local_box((cx, cy, 0), (0, 0, z0 + 0.325), (5.4, 5.4, 0.65), yaw, "stone")
    b.local_box((cx, cy, 0), (0, 0, (base_top + wall_top) * 0.5), (5.0, 5.0, 2.55), yaw, wall_mat)
    # 四角与上下木筋条
    for lx in (-2.45, 2.45):
        for ly in (-2.45, 2.45):
            b.local_box((cx, cy, 0), (lx, ly, (base_top + wall_top) * 0.5), (0.22, 0.22, 2.6), yaw, "wood_dark")
    b.local_box((cx, cy, 0), (0, 0, base_top + 0.08), (5.12, 5.12, 0.16), yaw, "wood_dark")
    b.local_box((cx, cy, 0), (0, 0, wall_top - 0.08), (5.12, 5.12, 0.16), yaw, "wood_dark")
    # 木门（局部 -Y 正面）
    b.local_box((cx, cy, 0), (0, -2.52, base_top + 1.05), (1.15, 0.12, 2.1), yaw, "wood_dark")
    b.local_box((cx, cy, 0), (0, -2.60, base_top + 1.05), (0.9, 0.08, 1.95), yaw, "wood")
    b.local_box((cx, cy, 0), (0.28, -2.67, base_top + 1.0), (0.09, 0.08, 0.09), yaw, "gold")
    # 窗
    for lx in (-1.55, 1.55):
        b.local_box((cx, cy, 0), (lx, -2.52, base_top + 1.45), (0.95, 0.1, 0.95), yaw, "wood_dark")
        b.local_box((cx, cy, 0), (lx, -2.58, base_top + 1.45), (0.76, 0.06, 0.76), yaw, "window")
    # 四坡屋顶（四棱锥台）
    eave_z = wall_top
    ridge_z = wall_top + 1.95
    b.local_box((cx, cy, 0), (0, 0, eave_z + 0.08), (5.7, 5.7, 0.22), yaw, roof_mat)
    # 四棱锥顶（用 bmesh create_cone radius1 大、radius2 小，绕 45° 放方锥顶）
    quat = Matrix.Rotation(math.radians(45), 4, 'Z')
    R = Matrix.Translation((0, 0, 0)) @ Matrix.Rotation(yaw, 4, 'Z') @ quat
    verts = bmesh.ops.create_cone(b.bm, cap_ends=True, cap_tris=False, segments=4,
                                  radius1=3.65, radius2=0.55, depth=1.95)["verts"]
    M = Matrix.Translation((cx, cy, (eave_z + ridge_z) * 0.5)) @ R @ Matrix.Rotation(0, 4, 'Z')
    bmesh.ops.transform(b.bm, matrix=M, verts=verts)
    b._tag(verts, roof_mat)
    # 烟囱
    b.local_box((cx, cy, 0), (1.3, 0.9, ridge_z - 0.2), (0.65, 0.65, 1.6), yaw, "stone_dark")
    # 门前景踏板
    b.local_box((cx, cy, 0), (0, -3.1, base_top + 0.1), (1.8, 1.1, 0.25), yaw, "stone")
    return (cx, cy, z0), (cx, cy, base_top)


def build_npc_set(prefix, foot, yaw, shirt_mat, hair_mat, hat_kind):
    """生成村长/磨坊主/水车匠/守塔人等 NPC 的五部件（Body/Head/Hat/ArmL/ArmR）与关节锚点。
    局部约定：模型初始朝向局部 -Y（与引擎 yaw=0 的 forward=(0,-1,0) 对齐）。"""
    fx, fy, fz = foot
    # 局部坐标 -> 世界坐标变换（Rz(yaw)，注意引擎 forward(yaw)=(sin,-cos)，模型局部前向为 (0,-1)，
    # 绕 Z 旋转 yaw 后局部 (0,-1) 变为 (sin(yaw), -cos(yaw))，恰好等于引擎 forward(yaw)！）
    rot = Matrix.Rotation(yaw, 4, 'Z')

    def P(lx, ly, lz):
        v = rot @ Vector((lx, ly, lz))
        return Vector((fx, fy, fz)) + Vector((v.x, v.y, v.z))

    # Body（含腿、鞋、躯干、腰带、脖子底部）
    b = MeshBuilder()
    for sx in (-0.16, 0.16):
        b.cyl(P(sx, 0, 0.05), P(sx, 0, 0.66), 0.12, 0.13, "cloth_brown", 10)      # 裤腿
        b.box(P(sx, -0.06, 0.07), (0.24, 0.36, 0.14), "wood_dark", yaw)              # 鞋
    b.cyl(P(0, 0, 0.60), P(0, 0, 1.36), 0.30, 0.34, shirt_mat, 14)                   # 躯干
    b.cyl(P(0, 0, 0.68), P(0, 0, 0.78), 0.31, 0.31, "wood_dark", 14)                 # 腰带
    b.sphere(P(0, 0, 1.38), 0.13, "skin")                                            # 颈
    b.build(prefix + "Body")

    # Head（头、发/眉、眼睛、鼻子、嘴）
    b = MeshBuilder()
    b.sphere(P(0, 0, 1.64), 0.26, "skin", scale=(1.0, 0.95, 1.08))
    b.sphere(P(0, 0.04, 1.75), 0.25, hair_mat, scale=(1.03, 1.0, 0.75))              # 头顶发
    for ex in (-0.09, 0.09):
        b.sphere(P(ex, -0.235, 1.67), 0.035, "eye")
    b.sphere(P(0, -0.26, 1.61), 0.04, "skin")                                        # 鼻尖
    b.box(P(0, -0.235, 1.53), (0.12, 0.03, 0.03), "smile", yaw)                      # 日常嘴线
    b.build(prefix + "Head")

    # Hat（按职业区分帽型）
    b = MeshBuilder()
    if hat_kind == "chief":
        b.cyl(P(0, 0, 1.86), P(0, 0, 2.06), 0.28, 0.22, "cloth_blue", 14)
        b.cyl(P(0, 0, 1.84), P(0, 0, 1.88), 0.36, 0.36, "gold", 14)
    elif hat_kind == "miller":
        b.cyl(P(0, 0, 1.84), P(0, 0, 2.12), 0.28, 0.24, "flour", 14)
        b.cyl(P(0, 0, 1.82), P(0, 0, 1.86), 0.32, 0.32, "flour", 14)
    elif hat_kind == "wheelwright":
        b.cyl(P(0, 0, 1.85), P(0, 0, 2.02), 0.29, 0.27, "cloth_green", 14)
        b.box(P(0, -0.24, 1.86), (0.36, 0.18, 0.04), "cloth_green", yaw)             # 帽舌
    elif hat_kind == "keeper":
        b.cyl(P(0, 0, 1.83), P(0, 0, 2.24), 0.29, 0.08, "cloth_purple", 12)          # 尖顶守塔帽
    else:  # shepherd / merchant 草帽
        b.cyl(P(0, 0, 1.84), P(0, 0, 1.90), 0.42, 0.42, "straw", 14)
        b.cyl(P(0, 0, 1.90), P(0, 0, 2.10), 0.24, 0.20, "straw", 12)
    b.build(prefix + "Hat")

    # Arms（左/右下垂手臂）
    for suffix, sx in (("ArmL", -0.40), ("ArmR", 0.40)):
        b = MeshBuilder()
        b.cyl(P(sx, 0, 1.30), P(sx * 1.08, -0.02, 0.88), 0.10, 0.085, shirt_mat, 10)
        b.sphere(P(sx * 1.08, -0.02, 0.84), 0.09, "skin")
        b.build(prefix + suffix)

    # 笑脸（上扬弯月弧，平时隐藏，村庄有解放后由 ItemVisual 显示）
    b = MeshBuilder()
    for k in range(5):
        ang = math.radians(205 + k * 32)
        bx = math.cos(ang) * 0.085
        bz = 1.50 + math.sin(ang) * 0.065 + 0.06
        b.sphere(P(bx, -0.246, bz), 0.022, "smile")
    smile_name = "GP_Smile_" + prefix[len("PART_GP_"):]
    b.build(smile_name)

    neck = P(0, 0, 1.42)
    sh_l = P(-0.40, 0, 1.30)
    sh_r = P(0.40, 0, 1.30)
    # 关节锚点：necks/shoulders 供枢轴读取；foot 为脚底原点
    stem = prefix[len("PART_GP_NPC_"):-1]  # Chief / Miller / ...
    a_root = f"ANCHOR_GP_NPC_{stem}"
    a_neck = f"ANCHOR_GP_NPC_{stem}_Neck"
    a_sl = f"ANCHOR_GP_NPC_{stem}_ShoulderL"
    a_sr = f"ANCHOR_GP_NPC_{stem}_ShoulderR"
    add_anchor(a_root, P(0, 0, 0))
    add_anchor(a_neck, neck)
    add_anchor(a_sl, sh_l)
    add_anchor(a_sr, sh_r)
    return {
        "partPrefix": prefix,
        "foot": [fx, fy, fz],
        "yaw": yaw,
        "neck": [neck.x, neck.y, neck.z],
        "shoulderL": [sh_l.x, sh_l.y, sh_l.z],
        "shoulderR": [sh_r.x, sh_r.y, sh_r.z],
        "smileNode": smile_name,
        "footAnchor": a_root,
        "neckAnchor": a_neck,
        "shoulderLAnchor": a_sl,
        "shoulderRAnchor": a_sr,
    }


def build_chest(idx, cx, cy, yaw):
    """宝箱：Base（含碰撞）、PART_GP_Chest_0X_Lid（铰链盖）、Shard（心之碎片晶体）与铰链锚点。"""
    z0 = HS.min_height_rect(cx, cy, 1.0, 0.8) - 0.05
    b_base = MeshBuilder()
    b_base.local_box((cx, cy, 0), (0, 0, z0 + 0.38), (1.35, 0.85, 0.76), yaw, "wood")
    # 铁箍
    for lx in (-0.52, 0.52):
        b_base.local_box((cx, cy, 0), (lx, 0, z0 + 0.38), (0.09, 0.88, 0.78), yaw, "iron")
    # 锁扣
    b_base.local_box((cx, cy, 0), (0, -0.44, z0 + 0.56), (0.16, 0.05, 0.18), yaw, "gold")
    b_base.build(f"GP_Chest_0{idx}_Base")
    add_col_box((cx, cy, z0 + 0.45), (1.42, 0.92, 0.90), f"GP_Chest_0{idx}", yaw)

    # 盖子局部原点（铰链）：后上沿局部 (0, +0.42, z0+0.76)，盖体向局部 -Y 延伸
    hinge_local = Vector((0.0, 0.42, z0 + 0.76))
    b_lid = MeshBuilder()
    # 用绕铰链旋转坐标系的局部构件：直接以铰链世界点为参考平移局部坐标
    R = Matrix.Rotation(yaw, 4, 'Z')
    hinge_world = Vector((cx, cy, 0)) + Vector((R @ hinge_local))

    def LB(lx, ly, lz, sx, sy, sz, mat):
        # lz 相对于 hinge 的偏移（盖体中心约在 ly=-0.42, lz=+0.12）
        M = Matrix.Translation(hinge_world) @ R @ Matrix.Translation((lx, ly, lz)) @ Matrix.Diagonal((sx, sy, sz, 1.0))
        verts = bmesh.ops.create_cube(b_lid.bm, size=1.0)["verts"]
        bmesh.ops.transform(b_lid.bm, matrix=M, verts=verts)
        b_lid._tag(verts, mat)

    LB(0, -0.42, 0.12, 1.40, 0.90, 0.24, "wood_dark")
    for lx in (-0.52, 0.52):
        LB(lx, -0.42, 0.13, 0.09, 0.92, 0.26, "iron")
    LB(0, -0.86, 0.04, 0.18, 0.05, 0.22, "gold")
    b_lid.build(f"PART_GP_Chest_0{idx}_Lid")

    # 心之碎片水晶（盖子打开后显露；收藏后由会话隐藏）
    b_s = MeshBuilder()
    verts = bmesh.ops.create_cone(b_s.bm, cap_ends=True, cap_tris=False, segments=6,
                                  radius1=0.05, radius2=0.24, depth=0.42)["verts"]
    bmesh.ops.transform(b_s.bm, matrix=Matrix.Translation((cx, cy, z0 + 0.95)), verts=verts)
    b_s._tag(verts, "shard")
    verts2 = bmesh.ops.create_cone(b_s.bm, cap_ends=True, cap_tris=False, segments=6,
                                   radius1=0.24, radius2=0.02, depth=0.38)["verts"]
    bmesh.ops.transform(b_s.bm, matrix=Matrix.Translation((cx, cy, z0 + 0.56)), verts=verts2)
    b_s._tag(verts2, "shard")
    shard_pos = Vector((cx, cy, z0 + 0.98))
    b_s.build(f"GP_Chest_0{idx}_Shard")

    add_anchor(f"ANCHOR_GP_Chest_0{idx}", (cx, cy, z0))
    add_anchor(f"ANCHOR_GP_Chest_0{idx}_Hinge", hinge_world)
    axis = (R @ Vector((1, 0, 0))).normalized()
    return {
        "id": f"chest_{idx}",
        "assetId": "GP:village_outdoor",
        "baseNode": f"GP_Chest_0{idx}_Base",
        "lidNode": f"PART_GP_Chest_0{idx}_Lid",
        "shardNode": f"GP_Chest_0{idx}_Shard",
        "anchor": f"ANCHOR_GP_Chest_0{idx}",
        "hingeAnchor": f"ANCHOR_GP_Chest_0{idx}_Hinge",
        "base": [round(cx, 3), round(cy, 3), round(z0, 3)],
        "hinge": [round(hinge_world.x, 3), round(hinge_world.y, 3), round(hinge_world.z, 3)],
        "axis": [round(axis.x, 5), round(axis.y, 5), round(axis.z, 5)],
        "shardBase": [round(shard_pos.x, 3), round(shard_pos.y, 3), round(shard_pos.z, 3)],
        "openAngleRad": 1.92,
        "interactPos": [round(cx, 3), round(cy, 3), round(z0, 3)],
    }


# majo 房屋模型正面朝局部 +Y（旧程序化房屋朝 -Y），额外旋转 180° 让门朝村中心。
HOUSE_MODEL_YAW = math.pi


def build_village_outdoor():
    clear_scene()
    npcs = {}

    # ---- 7 栋卡通房屋（互不重叠，不覆盖练习场与塔身） ----
    # 视觉模型改为 majo-no-tabitabi CC0 的 bld_house_fantasy（木筋小屋）/ bld_mill_house（带风车叶片的磨坊屋），
    # 每个实例按原设计换屋顶色；节点名、碰撞盒契约与门锚点位置沿用原脚本。
    house_specs = [
        (-15.0, -6.0, "bld_house_fantasy", "roof_red", "House_01"),
        (15.0, -13.0, "bld_house_fantasy", "roof_red", "House_02"),
        (18.0, 10.0, "bld_mill_house", "roof_blue", "House_03"),
        (-17.0, -15.0, "bld_house_fantasy", "roof_green", "House_04"),
        (-6.0, 17.5, "bld_mill_house", "roof_gold", "House_05"),
        (4.5, 19.5, "bld_house_fantasy", "roof_red", "House_06"),
        (-20.0, 7.5, "bld_house_fantasy", "roof_blue", "House_07"),
    ]
    houses_manifest = []
    for (hx, hy, model, roof, hname) in house_specs:
        # 门朝向村中心：局部 -Y 经 Rz(yaw) 变为 (sin yaw, -cos yaw) = (dx, dy) -> yaw = atan2(dx, -dy)
        dx, dy = -hx, -hy
        yaw = math.atan2(dx, -dy)
        ground_z = HS.min_height_rect(hx, hy, 2.4, 2.4) - 0.15
        # majo 房屋的正面朝局部 +Y（与旧程序化房屋的 -Y 相反），额外转 180° 让门朝村中心
        _obj, (sx, sy, sz) = majo_lib.make_majo_object(
            model, hx, hy, ground_z, yaw=yaw + HOUSE_MODEL_YAW, max_footprint=5.5,
            recolor_map={"RoofTiles": PALETTE_HEX[roof]}, name="GP_" + hname)
        # 碰撞盒与门锚点：水平尺寸取自缩放后的模型包围盒（+0.25m 余量），高度保持 3.4m
        add_col_box((hx, hy, ground_z + 1.7), (sx + 0.25, sy + 0.25, 3.4), hname, yaw)
        front = max(sx, sy) * 0.5 + 0.6
        add_anchor(f"ANCHOR_GP_{hname}_Door",
                   (hx - math.sin(yaw) * front, hy + math.cos(yaw) * front, ground_z))
        houses_manifest.append({"id": hname, "node": "GP_" + hname, "center": [hx, hy], "yaw": round(yaw, 4)})

    # ---- NPC 6 位（前 4 为设计主要 NPC，后 2 烽火解放后随牧人商队出现） ----
    # P3：村民模型改为 VRoid 蒙皮角色（Gameplay/villagers/<id>.glb，由 scripts/merge_vroid_anim.py 生成）；
    # 本包只保留脚底锚点 ANCHOR_GP_NPC_<名> 与头顶笑脸标记 GP_Smile_NPC_<名>_（会话用 ItemVisual 跟随脚底）。
    # npc_specs: (stem, 出生点 x, y, yaw, 待机 clip)
    npc_specs = [
        ("Chief", 0.0, 4.6, 0.0, "idle_fold_loop"),
        ("Miller", -3.8, 5.2, -0.25, "idle_loop"),
        ("Wheelwright", 4.4, 4.2, 0.25, "idle_loop"),
        ("Keeper", -2.2, -4.8, 2.85, "idle_lantern_loop"),
        ("Shepherd", -9.5, 8.5, 1.2, "idle_loop"),
        ("Merchant1", 10.5, 7.5, -0.9, "idle_fold_loop"),
    ]
    for (stem, nx, ny, yaw, idle_clip) in npc_specs:
        fz = HS.height_at(nx, ny)
        nid = stem.lower()
        add_anchor(f"ANCHOR_GP_NPC_{stem}", (nx, ny, fz))
        # 头顶笑脸标记：悬在脚底上方 2.15m，由会话在村庄有解放后显示
        b = MeshBuilder()
        for k in range(5):
            ang = math.radians(205 + k * 32)
            bx = math.cos(ang) * 0.085
            bz = 2.15 + math.sin(ang) * 0.065
            b.sphere((nx + bx, ny, fz + bz), 0.028, "smile")
        smile_name = f"GP_Smile_NPC_{stem}_"
        b.build(smile_name)
        npcs[stem] = {
            "id": nid,
            "nameKey": "npc." + nid,
            "model": nid + ".glb",
            "idleClip": idle_clip,
            "yaw": yaw,
            "foot": [round(nx, 3), round(ny, 3), round(fz, 3)],
            "smileNode": smile_name,
            "footAnchor": f"ANCHOR_GP_NPC_{stem}",
        }

    # ---- 羊群与商队货车（烽火塔解放后显示） ----
    for i, (sx, sy) in enumerate(((-10.8, 9.6), (-11.8, 7.8), (-9.2, 10.4)), start=1):
        z = HS.height_at(sx, sy)
        b = MeshBuilder()
        b.sphere((sx, sy, z + 0.55), 0.52, "wool", scale=(1.25, 0.95, 0.92))
        b.sphere((sx + 0.5, sy, z + 0.68), 0.24, "wool")
        b.sphere((sx + 0.66, sy, z + 0.64), 0.12, "skin")
        for lx in (-0.3, 0.3):
            for ly in (-0.2, 0.2):
                b.cyl((sx + lx, sy + ly, z + 0.02), (sx + lx, sy + ly, z + 0.36), 0.06, 0.06, "charcoal", 8)
        b.build(f"GP_Sheep_0{i}")

    cart_pos = (12.2, 9.8, HS.height_at(12.2, 9.8))
    cx, cy, cz = cart_pos
    # 商队货车：majo CC0 精修小车（长轴转 90° 对齐 2.1m 碰撞盒）+ 两只货箱，合并为单节点 GP_Caravan_Cart
    cart_parts = []
    cart_obj, _cc = majo_lib.make_majo_object("prop_cart", cx, cy, cz, yaw=math.pi * 0.5, max_footprint=2.2)
    cart_parts.append(cart_obj)
    for (ox, oy, oyaw, oh) in ((cx - 0.42, cy, 0.25, 0.72), (cx + 0.42, cy + 0.04, 1.05, 0.62)):
        crate_obj, _cr = majo_lib.make_majo_object("prop_crate_large", ox, oy, cz + 0.88, yaw=oyaw, height=oh)
        cart_parts.append(crate_obj)
    majo_lib.join_objects(cart_parts, "GP_Caravan_Cart")
    add_col_box((cx, cy, cz + 0.7), (2.1, 1.4, 1.4), "GP_Caravan_Cart")

    # ---- 序章练习场三件套（位置与 session.cpp syncCombatScene 默认偏移一致） ----
    # 1) 火靶：稻草圆靶 + 木架
    fire_pos = Vector((6.0, -10.0, HS.height_at(6.0, -10.0)))
    b = MeshBuilder()
    b.cyl(fire_pos, fire_pos + Vector((0, 0, 2.0)), 0.09, 0.08, "wood_dark", 10)
    b.cyl(fire_pos + Vector((0, 0, 1.45)), fire_pos + Vector((0, 0.18, 1.45)), 0.68, 0.68, "straw", 20)
    b.cyl(fire_pos + Vector((0, 0.18, 1.45)), fire_pos + Vector((0, 0.21, 1.45)), 0.42, 0.42, "roof_red", 20)
    b.cyl(fire_pos + Vector((0, 0.21, 1.45)), fire_pos + Vector((0, 0.23, 1.45)), 0.2, 0.2, "flour", 16)
    b.box(fire_pos + Vector((0, 0.15, 0.12)), (1.1, 0.6, 0.24), "wood")
    b.build("GP_PracticeFire_Target")
    add_anchor("ANCHOR_GP_Practice_Fire", fire_pos + Vector((0, 0, 1.35)))

    # 2) 风车模型：木架 + PART_GP_PracticeMill_Blades 四叶（绕 hub 轴 Y 旋转）
    wind_pos = Vector((13.0, -5.0, HS.height_at(13.0, -5.0)))
    b = MeshBuilder()
    b.cyl(wind_pos, wind_pos + Vector((0, 0, 2.6)), 0.14, 0.10, "wood_dark", 10)
    b.box(wind_pos + Vector((0, 0, 0.15)), (1.1, 1.1, 0.3), "stone")
    b.build("GP_PracticeWind_Frame")

    hub = wind_pos + Vector((0, -0.32, 2.35))
    b = MeshBuilder()
    for k in range(4):
        ang = k * math.pi * 0.5
        # 叶片在 XZ 平面内，沿角度伸出
        dir_xz = Vector((math.cos(ang), 0, math.sin(ang)))
        perp_xz = Vector((-math.sin(ang), 0, math.cos(ang)))
        p0 = hub + dir_xz * 0.18
        p1 = hub + dir_xz * 1.25
        b.cyl(p0, p1, 0.045, 0.045, "wood_dark", 8)
        sail_c = hub + dir_xz * 0.78 + perp_xz * 0.16
        b.box(sail_c, (0.32, 0.05, 0.95), "flour", -ang)
    b.sphere(hub, 0.14, "copper")
    b.build("PART_GP_PracticeMill_Blades")
    add_anchor("ANCHOR_GP_PracticeWind_Hub", hub)
    add_anchor("ANCHOR_GP_Practice_Wind", wind_pos + Vector((0, 0, 1.6)))

    # 3) 水桶：木箍桶 + 可升降水面圆盘 PART_GP_PracticeWater_Surface
    water_pos = Vector((17.0, 2.0, HS.height_at(17.0, 2.0)))
    b = MeshBuilder()
    b.cyl(water_pos, water_pos + Vector((0, 0, 0.95)), 0.52, 0.60, "wood", 16)
    b.cyl(water_pos + Vector((0, 0, 0.18)), water_pos + Vector((0, 0, 0.28)), 0.56, 0.57, "iron", 16)
    b.cyl(water_pos + Vector((0, 0, 0.72)), water_pos + Vector((0, 0, 0.82)), 0.61, 0.62, "iron", 16)
    # 顶部不开口穿模（实心桶内水位盘高于内腔底即可见，在上方 0.86m 桶口展示水位盘）
    b.build("GP_PracticeWater_Bucket")
    b = MeshBuilder()
    surf_base = water_pos + Vector((0, 0, 0.88))
    b.cyl(surf_base - Vector((0, 0, 0.02)), surf_base + Vector((0, 0, 0.02)), 0.54, 0.54, "water", 20)
    b.build("PART_GP_PracticeWater_Surface")
    add_anchor("ANCHOR_GP_Practice_Water", water_pos + Vector((0, 0, 0.95)))

    # ---- 4 个宝箱（路旁、河边、坡顶遗迹感） ----
    chest_specs = [
        (1, -28.0, 16.0, 0.4),
        (2, 46.0, -24.0, -0.6),
        (3, 46.0, 52.0, 2.2),
        (4, -6.0, 74.0, 0.1),
    ]
    chests_manifest = []
    for (idx, cx, cy, yaw) in chest_specs:
        chests_manifest.append(build_chest(idx, cx, cy, yaw))

    # ---- 路牌与村旗 ----
    sign_specs = [(-7.5, -2.0, 0.5), (11.0, 7.0, -0.8), (-5.5, 11.5, 0.0)]
    for i, (sx, sy, yaw) in enumerate(sign_specs, start=1):
        sz = HS.height_at(sx, sy)
        b = MeshBuilder()
        b.cyl((sx, sy, sz), (sx, sy, sz + 2.1), 0.07, 0.06, "wood_dark", 8)
        b.local_box((sx, sy, 0), (0.35, 0, sz + 1.85), (0.85, 0.08, 0.26), yaw, "wood")
        b.local_box((sx, sy, 0), (-0.3, 0, sz + 1.5), (0.8, 0.08, 0.24), yaw + 1.3, "wood")
        b.build(f"GP_RoadSign_0{i}")
        add_col_box((sx, sy, sz + 1.0), (0.22, 0.22, 2.0), f"GP_RoadSign_0{i}")

    flag_spots = [(-3.5, -2.5), (3.5, -2.5), (-3.5, 8.5), (3.5, 8.5), (-24.0, 20.0), (24.0, -12.0)]
    for i, (fx, fy) in enumerate(flag_spots, start=1):
        fz = HS.height_at(fx, fy)
        b = MeshBuilder()
        b.cyl((fx, fy, fz), (fx, fy, fz + 3.6), 0.06, 0.05, "wood_dark", 8)
        fmat = ["flag_red", "flag_blue", "flag_gold"][i % 3]
        b.local_box((fx, fy, 0), (0.45, 0, fz + 3.25), (0.85, 0.03, 0.55), 0.3, fmat)
        b.sphere((fx, fy, fz + 3.62), 0.09, "gold")
        b.build(f"GP_Flag_0{i}")

    # ---- 面粉与面包（风车解放后摆出） ----
    fp = Vector((-1.8, -6.8, HS.height_at(-1.8, -6.8)))
    b = MeshBuilder()
    b.box(fp + Vector((0, 0, 0.78)), (2.2, 1.0, 0.1), "wood")
    for lx in (-0.95, 0.95):
        for ly in (-0.4, 0.4):
            b.box(fp + Vector((lx, ly, 0.38)), (0.1, 0.1, 0.76), "wood_dark")
    for i, off in enumerate(((-0.6, 0, 0.98), (0.0, 0.12, 0.98), (0.55, -0.05, 0.98), (0.2, -0.2, 1.02))):
        b.sphere(fp + Vector(off), 0.2, "bread", scale=(1.4, 0.9, 0.8))
    b.sphere(fp + Vector((-1.35, 0.1, 0.35)), 0.38, "flour", scale=(0.9, 0.9, 1.2))
    b.sphere(fp + Vector((1.35, -0.1, 0.32)), 0.34, "flour", scale=(0.9, 0.9, 1.2))
    b.build("GP_FlourBread_Group")

    # ---- 梯田 + 水位 + 干/绿秧苗两组网格 ----
    terrace_specs = [(-18.0, -25.0), (-11.0, -28.5), (-4.0, -32.0)]
    terrace_water_nodes = []
    terrace_dry_nodes = []
    terrace_green_nodes = []
    terrace_water_low_offsets = []
    for idx, (tx, ty) in enumerate(terrace_specs, start=1):
        tz = HS.min_height_rect(tx, ty, 2.6, 1.8) - 0.12
        soil_top = tz + 0.45
        b = MeshBuilder()
        b.box((tx, ty, tz + 0.225), (5.2, 3.6, 0.45), "stone")
        b.box((tx, ty, soil_top + 0.03), (4.8, 3.2, 0.08), "soil")
        b.build(f"GP_Terrace_Base_0{idx}")
        add_col_box((tx, ty, tz + 0.2), (5.2, 3.6, 0.4), f"GP_Terrace_0{idx}")

        wnode = f"PART_GP_Terrace_Water_0{idx}"
        b = MeshBuilder()
        # 水面圆盘建在高水位（soil_top + 0.22），非灌溉态由会话 partPoses 下沉 0.28m 埋入土层下方隐藏
        b.box((tx, ty, soil_top + 0.22), (4.65, 3.05, 0.03), "water")
        b.build(wnode)
        terrace_water_nodes.append(wnode)
        terrace_water_low_offsets.append(-0.28)

        dry_name = f"GP_Seedling_Dry_0{idx}"
        green_name = f"GP_Seedling_Green_0{idx}"
        # 干苗：majo CC0 小麦（leaves 染成麦秆黄）；绿苗：majo CC0 水稻（保持原绿）
        dry_spots = []
        green_spots = []
        for ix in range(5):
            for iy in range(4):
                px = tx - 1.75 + ix * 0.88
                py = ty - 1.05 + iy * 0.7
                yaw = 0.7 * ix + 0.4 * iy
                dry_spots.append((px, py, soil_top, yaw))
                green_spots.append((px + 0.22, py + 0.08, soil_top, yaw + 1.1))
        majo_lib.scatter("plant_wheat_1", dry_spots, dry_name, height=0.8,
                         recolor_map={"leaves": (0.82, 0.63, 0.26, 1.0)})
        majo_lib.scatter("plant_rice_1", green_spots, green_name, height=0.85)
        terrace_dry_nodes.append(dry_name)
        terrace_green_nodes.append(green_name)
        add_anchor(f"ANCHOR_GP_Terrace_0{idx}", (tx, ty, soil_top))

    # ---- 5 个室外可见可燃道具（木桶/货车/草垛） ----
    ign_specs = [
        ("barrel", -30.0, 20.0, 1.0),
        ("barrel", -28.2, 22.6, 1.0),
        ("cart", 22.0, -8.0, 1.3),
        ("haystack", 26.0, 16.0, 1.6),
        ("haystack", -24.0, -8.0, 1.6),
    ]
    outdoor_ignitables = []
    for i, (kind, px, py, rad) in enumerate(ign_specs, start=1):
        pz = HS.height_at(px, py)
        if kind == "barrel":
            majo_lib.make_majo_object("prop_barrel_large", px, py, pz, yaw=0.35 * i, height=1.1,
                                      name=f"GP_IgnOutdoor_0{i}")
        elif kind == "cart":
            majo_lib.make_majo_object("prop_cart", px, py, pz, yaw=1.3, max_footprint=2.0,
                                      name=f"GP_IgnOutdoor_0{i}")
        else:
            majo_lib.scatter("prop_hay_sheaf",
                             [(px, py, pz, 0.2), (px + 0.34, py + 0.22, pz, 1.4), (px - 0.3, py + 0.28, pz, 2.6)],
                             f"GP_IgnOutdoor_0{i}", height=1.15)
        add_col_box((px, py, pz + 0.6), (rad * 1.3, rad * 1.3, 1.2), f"GP_IgnOutdoor_0{i}")
        outdoor_ignitables.append({
            "id": f"out_ign_prop_{i:02d}",
            "type": kind,
            "position": [round(px, 3), round(py, 3), round(pz, 3)],
            "radius": rad,
            "node": f"GP_IgnOutdoor_0{i}",
        })

    # ---- 村庄新景：水井 / 集市摊位 / 木栅栏（majo CC0 静态件，无玩法依赖） ----
    well_x, well_y = 2.2, 1.2
    well_z = HS.height_at(well_x, well_y)
    majo_lib.make_majo_object("bld_well_roofed", well_x, well_y, well_z, yaw=0.4, height=2.0, name="GP_Well")
    add_col_box((well_x, well_y, well_z + 0.6), (1.5, 1.5, 1.2), "GP_Well")

    stand_x, stand_y = 12.8, 13.0
    stand_z = HS.height_at(stand_x, stand_y)
    _sobj, (ssx, ssy, ssz) = majo_lib.make_majo_object(
        "bld_market_stand", stand_x, stand_y, stand_z, yaw=-0.6, height=2.6, name="GP_MarketStand")
    add_col_box((stand_x, stand_y, stand_z + 1.2), (ssx + 0.2, ssy + 0.2, 2.4), "GP_MarketStand")

    fence_spots = [(-21.5, -22.0, 0.35), (-17.0, -21.5, 0.25), (-12.5, -22.5, 0.2), (-8.0, -23.8, 0.15),
                   (-25.5, -16.5, 1.25), (-24.5, -20.5, 1.05), (-3.0, -21.0, -0.12), (1.4, -19.8, -0.2)]
    for i, (fxp, fyp, fyaw) in enumerate(fence_spots, start=1):
        fz = HS.height_at(fxp, fyp)
        majo_lib.make_majo_object("bld_fence_picket", fxp, fyp, fz, yaw=fyaw, max_footprint=3.4,
                                  name=f"GP_Fence_{i:02d}")

    # ---- 村庄外围环境点缀（树 / 灌木 / 石头，无碰撞；避开沙路、坡地、建筑与交互点） ----
    road_cells = majo_lib.load_road_cells()

    def slope_deg(px, py, step=1.5):
        h0 = HS.height_at(px, py)
        worst = 0.0
        for ddx, ddy in ((step, 0.0), (-step, 0.0), (0.0, step), (0.0, -step)):
            worst = max(worst, abs(HS.height_at(px + ddx, py + ddy) - h0) / step)
        return math.degrees(math.atan(worst))

    excl = []
    def ex(px, py, r):
        excl.append((px, py, r))
    for (hx, hy, _m, _r, _n) in house_specs:
        ex(hx, hy, 5.5)
    for nd in npcs.values():
        ex(nd["foot"][0], nd["foot"][1], 2.5)
    for (_ci, cxx, cyy, _cyaw) in chest_specs:
        ex(cxx, cyy, 3.0)
    for (_k, pgx, pgy, _r) in ign_specs:
        ex(pgx, pgy, 3.2)
    for (pfx, pfy) in ((6.0, -10.0), (13.0, -5.0), (17.0, 2.0)):   # 练习场三件套
        ex(pfx, pfy, 4.5)
    for (tx, ty) in terrace_specs:
        ex(tx, ty, 5.5)
    for (sgx, sgy, _syaw) in sign_specs:
        ex(sgx, sgy, 1.8)
    for (fgx, fgy) in flag_spots:
        ex(fgx, fgy, 1.8)
    ex(-1.8, -6.8, 2.5)                     # 面粉面包摊
    ex(well_x, well_y, 3.0)
    ex(stand_x, stand_y, 4.0)
    for (fxp, fyp, _fy) in fence_spots:
        ex(fxp, fyp, 2.5)
    ex(12.2, 9.8, 3.5)                      # 商队货车
    for (shx, shy) in ((-10.8, 9.6), (-11.8, 7.8), (-9.2, 10.4)):
        ex(shx, shy, 2.5)
    for (bx, by, br) in ((-45.0, 25.0, 18.0), (32.0, -14.0, 16.0), (20.0, 115.0, 14.0),
                         (-110.0, 80.0, 16.0), (78.0, -98.0, 16.0), (55.0, 95.0, 16.0)):
        ex(bx, by, br)                      # 三座建筑与三座堡垒

    rng = random.Random(20261224)
    decor_kinds = (["tree_broadleaf_1"] * 11 + ["tree_broadleaf_3"] * 3 + ["tree_pine_1"] * 4 +
                   ["plant_bush_1"] * 6 + ["plant_bush_3"] * 4 +
                   ["rock_boulder_3"] * 3 + ["rock_moss_1"] * 2 + ["rock_boulder_1"] * 2)
    chosen = []
    attempts = 0
    while len(chosen) < len(decor_kinds) and attempts < 4000:
        attempts += 1
        dx_, dy_ = rng.uniform(-55.0, 55.0), rng.uniform(-55.0, 55.0)
        dist = math.hypot(dx_, dy_)
        if dist < 14.0 or dist > 52.0:
            continue
        if majo_lib.near_road(road_cells, dx_, dy_, 2):
            continue
        if slope_deg(dx_, dy_) > 18.0:
            continue
        if any(math.hypot(dx_ - ex_, dy_ - ey_) < er for (ex_, ey_, er) in excl):
            continue
        if any(math.hypot(dx_ - cx_, dy_ - cy_) < 3.6 for (cx_, cy_) in chosen):
            continue
        chosen.append((dx_, dy_))
    print(f"[decor] candidates attempts={attempts} placed={len(chosen)}/{len(decor_kinds)}")
    assert len(chosen) >= 25, f"only {len(chosen)} decor spots"
    counts = {"GP_Tree": 0, "GP_Bush": 0, "GP_Rock": 0}
    for (dx_, dy_), kind in zip(chosen, decor_kinds):
        dz_ = HS.height_at(dx_, dy_) - 0.05
        yaw_ = rng.uniform(0.0, math.tau)
        if kind.startswith("tree_"):
            prefix, sc = "GP_Tree", rng.uniform(0.85, 1.1)
        elif kind.startswith("plant_bush"):
            prefix, sc = "GP_Bush", rng.uniform(0.9, 1.2)
        else:
            prefix, sc = "GP_Rock", rng.uniform(0.8, 1.3)
        counts[prefix] += 1
        majo_lib.make_majo_object(kind, dx_, dy_, dz_, yaw=yaw_, scale=sc, name=f"{prefix}_{counts[prefix]:02d}")

    path = OUT_DIR / "village_outdoor.glb"
    export_glb(path)
    render_preview("village_outdoor", Vector((0, 0, 10)), 52.0, (42, -50, 34))
    return {
        "assetId": "GP:village_outdoor",
        "file": "village_outdoor.glb",
        "scene": "outdoor",
        "sceneGroup": 0,
        "houses": houses_manifest,
        "npcs": npcs,
        "chests": chests_manifest,
        "flourBreadNodes": ["GP_FlourBread_Group"],
        "beaconReliefNodes": ["GP_Caravan_Cart", "GP_Sheep_01", "GP_Sheep_02", "GP_Sheep_03"],
        "beaconReliefNpcs": ["shepherd", "merchant1"],
        # 外景近距交互半径（宝箱 / 无 E 白名单交互走独立数据路径，见 代码/ThreeTower/src/game/session.cpp）。
        "interactRadius": 2.2,
        "practice": {
            "fireAnchor": "ANCHOR_GP_Practice_Fire",
            "windAnchor": "ANCHOR_GP_Practice_Wind",
            "waterAnchor": "ANCHOR_GP_Practice_Water",
            "fireNode": "GP_PracticeFire_Target",
            "bladesNode": "PART_GP_PracticeMill_Blades",
            "bladesHubAnchor": "ANCHOR_GP_PracticeWind_Hub",
            "bladesAxis": [0.0, 1.0, 0.0],
            "waterSurfaceNode": "PART_GP_PracticeWater_Surface",
            # 水面节点按满水位建模；空桶时整体下沉该高度（= 桶内壁高 0.95 - 沿口余量）。
            "waterRiseMeters": 0.8,
        },
        "terraces": {
            # 台地锚点：引擎侧据此按当前地形高度整体抬升台地（坡地采样差）。
            "anchorNodes": [f"ANCHOR_GP_Terrace_{i + 1:02d}" for i in range(len(terrace_water_nodes))],
            "baseNodes": [f"GP_Terrace_Base_{i + 1:02d}" for i in range(len(terrace_water_nodes))],
            "waterNodes": terrace_water_nodes,
            "waterLowOffsets": terrace_water_low_offsets,
            "dryNodes": terrace_dry_nodes,
            "greenNodes": terrace_green_nodes,
        },
        "ignitablesOutdoor": outdoor_ignitables,
    }


# ---------------------------------------------------------------------------
# 2. extra_s1_props.glb：S1 二层西侧厚藤帘（世界坐标）
# ---------------------------------------------------------------------------
def build_extra_s1():
    clear_scene()
    # 二层地面 z=7.0；在 x=-9.6 处立厚藤帘封住西侧凹角（凹室深约 2.2m，宽 3.4m），藤帘面朝东 +X
    cx, cy = -9.6, -5.0
    z0 = 7.0
    b = MeshBuilder()
    # 藤架木框（静态可见装饰，不带 PART_）
    b.box((cx, cy - 1.75, z0 + 1.55), (0.32, 0.32, 3.1), "wood_dark")
    b.box((cx, cy + 1.75, z0 + 1.55), (0.32, 0.32, 3.1), "wood_dark")
    b.box((cx, cy, z0 + 3.05), (0.36, 3.9, 0.28), "wood_dark")
    b.build("GP_ThickVine_S1_Frame")
    add_col_box((cx, cy - 1.75, z0 + 1.55), (0.36, 0.36, 3.1), "GP_ThickVine_PostL")
    add_col_box((cx, cy + 1.75, z0 + 1.55), (0.36, 0.36, 3.1), "GP_ThickVine_PostR")

    # 厚藤帘本体 PART_GP_ThickVine_S1（缠绕竖藤与交错藤条）
    b = MeshBuilder()
    for i in range(13):
        ly = -1.55 + i * (3.1 / 12.0)
        wob = math.sin(i * 1.7) * 0.09
        b.cyl((cx + wob, cy + ly, z0 + 0.05), (cx - wob, cy + ly * 0.98, z0 + 2.95), 0.09, 0.08, "vine_thick", 8)
        b.cyl((cx + 0.06 + wob, cy + ly, z0 + 0.1), (cx + 0.06 - wob, cy + ly + 0.2, z0 + 2.9), 0.05, 0.04, "vine", 7)
    for k in range(5):
        zz = z0 + 0.4 + k * 0.55
        b.cyl((cx + 0.10, cy - 1.6, zz), (cx - 0.06, cy + 1.6, zz + 0.18), 0.07, 0.06, "vine_thick", 8)
    b.build("PART_GP_ThickVine_S1")
    # 碰撞用同名 PART_ 映射：COL_PART_GP_ThickVine_S1 -> cm.partName = PART_GP_ThickVine_S1
    add_col_box((cx, cy, z0 + 1.5), (0.42, 3.4, 3.0), "COL_PART_GP_ThickVine_S1")
    add_anchor("ANCHOR_GP_ThickVine_S1", (cx, cy, z0 + 1.4), size=[0.6, 3.4, 2.8])

    export_glb(OUT_DIR / "extra_s1_props.glb")
    render_preview("extra_s1_props", Vector((cx, cy, z0 + 1.5)), 6.0, (cx + 6, cy - 5, z0 + 4))
    return {
        "assetId": "GP:extra_s1_props",
        "file": "extra_s1_props.glb",
        "scene": "scene_windmill",
        "sceneGroup": 1,
        "thickVineNode": "PART_GP_ThickVine_S1",
        "thickVineAnchor": "ANCHOR_GP_ThickVine_S1",
        "thickVineColPart": "PART_GP_ThickVine_S1",
        "chestAlcovePos": [-10.8, -5.0, 7.0],
    }


# ---------------------------------------------------------------------------
# 3. extra_s4_wind.glb：S4 导风口弯管与风铃石柱绕柱风路（世界坐标）
# ---------------------------------------------------------------------------
def build_extra_s4():
    clear_scene()
    # 地面 z=1.5；石柱 bbox x∈[-1,1], y∈[51,53]；第3铃在 (0,56,5.5)，铃铛反应盒约 z=5.0
    inlet = Vector((-2.8, 49.0, 3.4))
    outlet = Vector((-2.6, 55.0, 4.8))
    bell3 = Vector((0.0, 56.0, 5.1))
    od = (bell3 - outlet).normalized()

    # 弯管沿西侧绕行（入口朝南 -Y 朝外法线，管体沿西侧 y 49..55 绕过 x=-3.6）
    pts = [
        inlet + Vector((0.0, -0.15, 0.0)),
        Vector((-2.8, 49.6, 3.4)),
        Vector((-3.8, 50.4, 3.8)),
        Vector((-3.8, 54.2, 4.5)),
        outlet - od * 0.25,
    ]
    b = MeshBuilder()
    for i in range(len(pts) - 1):
        b.cyl(pts[i], pts[i + 1], 0.34, 0.34, "copper", 16)
        b.sphere(pts[i + 1], 0.36, "copper")
    # 入口喇叭与铁箍、出口喇叭（管口敞开视觉，不在内腔放碰撞以免挡弹体）
    nrm = Vector((0.0, -1.0, 0.0))
    b.cyl(inlet + nrm * 0.32, inlet + nrm * 0.02, 0.55, 0.36, "copper", 18)
    b.cyl(inlet + nrm * 0.34, inlet + nrm * 0.28, 0.57, 0.57, "iron", 18)
    b.cyl(outlet - od * 0.15, outlet + od * 0.25, 0.35, 0.52, "copper", 18)
    # 支架固定到地面 z=1.5
    for p in (Vector((-2.8, 49.5, 3.4)), Vector((-3.8, 54.0, 4.5))):
        b.cyl((p.x, p.y, 1.5), (p.x, p.y, p.z - 0.3), 0.08, 0.08, "iron", 8)
        b.cyl((p.x - 0.38, p.y, p.z), (p.x + 0.38, p.y, p.z), 0.38, 0.38, "iron", 14)
    b.build("GP_S4_WindDuct")
    # 管外壁碰撞（只放主体段远离入口正前方，不影响弹体入管）
    add_col_box((-3.8, 52.3, 3.6), (0.6, 3.0, 3.6), "GP_S4_DuctBody")

    add_anchor("ANCHOR_GP_S4_DuctInlet", inlet)
    add_anchor("ANCHOR_GP_S4_DuctOutlet", outlet)

    # 2 个装饰木桶（附碰撞）
    for i, (bx, by) in enumerate(((8.5, 45.0), (-8.5, 53.5)), start=1):
        b = MeshBuilder()
        b.cyl((bx, by, 1.5), (bx, by, 2.6), 0.46, 0.46, "wood", 14)
        b.cyl((bx, by, 1.62), (bx, by, 1.72), 0.49, 0.49, "iron", 14)
        b.cyl((bx, by, 2.38), (bx, by, 2.48), 0.49, 0.49, "iron", 14)
        b.build(f"GP_S4_Barrel_0{i}")
        add_col_box((bx, by, 2.05), (1.0, 1.0, 1.1), f"GP_S4_Barrel_0{i}")

    export_glb(OUT_DIR / "extra_s4_wind.glb")
    render_preview("extra_s4_wind", Vector((-1.2, 52.5, 3.8)), 11.0, (8.0, 42.0, 9.5))
    return {
        "assetId": "GP:extra_s4_wind",
        "file": "extra_s4_wind.glb",
        "scene": "scene_wind_outpost",
        "sceneGroup": 4,
        "inletAnchor": "ANCHOR_GP_S4_DuctInlet",
        "outletAnchor": "ANCHOR_GP_S4_DuctOutlet",
        "inlet": [inlet.x, inlet.y, inlet.z],
        "inletNormal": [0.0, -1.0, 0.0],
        "inletRadius": 1.15,
        "outlet": [outlet.x, outlet.y, outlet.z],
        "outletDir": [round(od.x, 6), round(od.y, 6), round(od.z, 6)],
        "rangeEfficiency": 0.9,
    }


# ---------------------------------------------------------------------------
# 4. extra_s5_water.glb：S5 第二水道双水位与副桥（世界坐标）
# ---------------------------------------------------------------------------
def build_extra_s5():
    clear_scene()
    # 内院地面顶面 z=0.9，主渠 y∈[43.7,52.3]；副桥位于 x=6.6 跨越 y∈[43.8,52.4]，向北通往封闭奖励台
    bx = 6.6
    bhinge = Vector((bx, 43.8, 0.88))

    # 副桥：顶面 z=0.92 与地面齐平，建为平整可达姿态；非通行态由会话绕桥铰轴 +X 抬升 65°（吊桥抬起，防玩家坠落）
    b = MeshBuilder()
    b.box((bx, 48.2, 0.77), (2.4, 8.4, 0.30), "wood")
    for sx in (bx - 1.12, bx + 1.12):
        b.box((sx, 48.2, 0.96), (0.16, 8.4, 0.12), "wood_dark")
        for yy in (44.2, 46.2, 48.2, 50.2, 52.2):
            b.box((sx, yy, 0.55), (0.12, 0.12, 0.5), "wood_dark")
    b.build("PART_GP_S5_SideBridge")
    add_col_box((bx, 48.2, 0.77), (2.4, 8.4, 0.30), "COL_PART_GP_S5_SideBridge")

    # 奖励区围栏（x∈[4.8,8.4], y∈[52.4,58.6]），只在南侧桥口通行，玩家绕主桥也进不来
    floor_z = 0.9
    b = MeshBuilder()
    for wx, wy, sx, sy in (
        (4.8, 55.5, 0.35, 6.2),   # 西墙
        (8.4, 55.5, 0.35, 6.2),   # 东墙
        (6.6, 58.6, 3.95, 0.35),  # 北墙
        (5.05, 52.45, 0.55, 0.3), # 南西小垛
        (8.15, 52.45, 0.55, 0.3), # 南东小垛
    ):
        b.box((wx, wy, floor_z + 1.15), (sx, sy, 2.3), "stone")
        b.box((wx, wy, floor_z + 2.32), (sx + 0.1, sy + 0.1, 0.12), "stone_dark")
        add_col_box((wx, wy, floor_z + 1.15), (sx, sy, 2.3), f"GP_S5_BonusWall_{wx:.1f}_{wy:.1f}")
    # 奖励台中央小石台与两个标记旗杆
    b.cyl((bx, 56.0, floor_z), (bx, 56.0, floor_z + 0.45), 0.75, 0.65, "stone_dark", 14)
    b.sphere((bx, 56.0, floor_z + 0.72), 0.26, "water")
    b.build("GP_S5_BonusEnclosure")
    add_col_box((bx, 56.0, floor_z + 0.22), (1.4, 1.4, 0.44), "GP_S5_BonusPedestal")

    # 副水道阀门 B（填/排）均放在出发岸南侧 y=41.8（不在渠对岸，水球 14m 轻松可及）
    fill_pos = Vector((5.3, 41.6, 2.0))
    drain_pos = Vector((7.9, 41.6, 2.0))
    for tag, p in (("FillB", fill_pos), ("DrainB", drain_pos)):
        b = MeshBuilder()
        # 铜阀箱与朝南开的风火水阀轮（轮面朝 -Y 方便水球命中）
        b.box((p.x, p.y + 0.35, floor_z + 0.55), (0.75, 0.6, 1.1), "stone_dark")
        b.cyl((p.x, p.y + 0.2, p.z), (p.x, p.y - 0.18, p.z), 0.48, 0.48, "copper", 16)
        b.cyl((p.x, p.y - 0.2, p.z), (p.x, p.y - 0.32, p.z), 0.12, 0.12, "iron", 10)
        for k in range(4):
            ang = k * math.pi * 0.5
            b.cyl(p + Vector((0, -0.22, 0)),
                  p + Vector((math.cos(ang) * 0.46, -0.22, math.sin(ang) * 0.46)), 0.05, 0.05, "gold", 8)
        b.build(f"GP_S5_ValveB_{tag}")
        add_anchor(f"ANCHOR_S5_ValveB_{'Fill' if tag == 'FillB' else 'Drain'}", p, size=[1.1, 1.1, 1.1])

    # 副水道水位 B 标尺水柱：底部枢轴在地面 z=0.9，柱体高约 3.2m，运行时 scaleZFromPivot 随 B(0..4) 缩放
    col_base = Vector((9.4, 41.6, floor_z))
    b = MeshBuilder()
    for dx in (-0.42, 0.42):
        b.box((col_base.x + dx, col_base.y, col_base.z + 1.75), (0.14, 0.2, 3.5), "stone_dark")
    b.build("GP_S5_LevelB_Frame")
    b = MeshBuilder()
    b.cyl(col_base, col_base + Vector((0, 0, 3.2)), 0.36, 0.36, "water", 16)
    b.build("PART_GP_S5_LevelB_Column")
    add_anchor("ANCHOR_S5_LevelB_Pivot", col_base)

    # 导视指示牌：指向第二水道（在副阀旁立石牌）
    b = MeshBuilder()
    b.box((10.4, 40.6, floor_z + 0.8), (0.9, 0.2, 1.4), "stone")
    b.box((10.4, 40.48, floor_z + 1.05), (0.55, 0.04, 0.22), "water")
    b.build("GP_S5_SecondChannel_Sign")
    add_col_box((10.4, 40.6, floor_z + 0.8), (0.9, 0.2, 1.6), "GP_S5_SecondChannel_Sign")

    export_glb(OUT_DIR / "extra_s5_water.glb")
    render_preview("extra_s5_water", Vector((6.8, 47.5, 2.0)), 17.0, (17.5, 33.0, 12.5))
    return {
        "assetId": "GP:extra_s5_water",
        "file": "extra_s5_water.glb",
        "scene": "scene_tide_fort",
        "sceneGroup": 5,
        "bridgeNode": "PART_GP_S5_SideBridge",
        "bridgeColPart": "PART_GP_S5_SideBridge",
        "bridgeHinge": [bhinge.x, bhinge.y, bhinge.z],
        "bridgeAxis": [1.0, 0.0, 0.0],
        "bridgeRaisedAngleDeg": 65.0,
        "fillAnchor": "ANCHOR_S5_ValveB_Fill",
        "drainAnchor": "ANCHOR_S5_ValveB_Drain",
        "fillPos": [fill_pos.x, fill_pos.y, fill_pos.z],
        "drainPos": [drain_pos.x, drain_pos.y, drain_pos.z],
        "waterColNode": "PART_GP_S5_LevelB_Column",
        "waterColPivotAnchor": "ANCHOR_S5_LevelB_Pivot",
        "waterColPivot": [col_base.x, col_base.y, col_base.z],
        "bonusRewardAnchorPos": [bx, 55.0, floor_z],
        "bonusRewardPos": [bx, 56.0, floor_z + 0.9],
    }


# ---------------------------------------------------------------------------
# 预览渲染（Cycles CPU 16 samples，输出 %TEMP%/gp_asset_previews/）
# ---------------------------------------------------------------------------
def render_preview(tag, target, dist, cam_pos):
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    # 地面参考板
    me = bpy.data.meshes.new("PreviewGround")
    b = MeshBuilder()
    b.box((target.x, target.y, target.z - 6.0 if tag != "village_outdoor" else 4.0), (120, 120, 0.2), "stone")
    g = b.build("PreviewGroundOnly")

    cam_data = bpy.data.cameras.new("PreviewCam")
    cam = bpy.data.objects.new("PreviewCam", cam_data)
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    cam.location = Vector(cam_pos)
    direction = Vector(target) - Vector(cam_pos)
    cam.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    cam_data.lens = 38

    sun_data = bpy.data.lights.new("PreviewSun", type='SUN')
    sun_data.energy = 3.0
    sun = bpy.data.objects.new("PreviewSun", sun_data)
    bpy.context.scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(35), math.radians(20), math.radians(25))

    world = bpy.data.worlds.new("PreviewWorld")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.55, 0.72, 0.92, 1.0)
        bg.inputs[1].default_value = 0.8
    bpy.context.scene.world = world

    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = 16
    sc.render.resolution_x = 960
    sc.render.resolution_y = 620
    sc.render.filepath = str(PREVIEW_DIR / f"{tag}.png")
    bpy.ops.render.render(write_still=True)


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    global HS
    HS = HeightSampler(TERRAIN_DIR)

    print("[GP-Assets] building village_outdoor.glb ...")
    pack_village = build_village_outdoor()
    print("[GP-Assets] building extra_s1_props.glb ...")
    pack_s1 = build_extra_s1()
    print("[GP-Assets] building extra_s4_wind.glb ...")
    pack_s4 = build_extra_s4()
    print("[GP-Assets] building extra_s5_water.glb ...")
    pack_s5 = build_extra_s5()

    manifest = {
        "version": 1,
        "coordinateNote": "All mesh vertices and anchor positions are engine world coordinates (Z-up meters); load with place=(0,0,0) and scale=(0,0,0).",
        "packs": [
            {"assetId": pack_village["assetId"], "file": pack_village["file"], "scene": pack_village["scene"], "sceneGroup": 0},
            {"assetId": pack_s1["assetId"], "file": pack_s1["file"], "scene": pack_s1["scene"], "sceneGroup": 1},
            {"assetId": pack_s4["assetId"], "file": pack_s4["file"], "scene": pack_s4["scene"], "sceneGroup": 4},
            {"assetId": pack_s5["assetId"], "file": pack_s5["file"], "scene": pack_s5["scene"], "sceneGroup": 5},
        ],
        "village": pack_village,
        "s1": pack_s1,
        "s4": pack_s4,
        "s5": pack_s5,
    }
    (OUT_DIR / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")

    credits = """# 独立玩法资产包 CREDITS（资源/模型/Gameplay/）

## 来源与生成方式

- 本目录全部 `.glb`（`village_outdoor.glb`、`extra_s1_props.glb`、`extra_s4_wind.glb`、`extra_s5_water.glb`）由本项目脚本 `scripts/build_gameplay_assets.py` 在 **Blender 5.1** 中构建生成；碰撞盒（`COL_`）、锚点（`ANCHOR_`）、练习场 / 宝箱 / 路牌 / 旗帜 / 梯田台面等几何为本项目原创。
- 村庄房屋、水井、摊位、栅栏、可燃道具、商队货车、梯田作物、外围环境点缀使用 `third_party/majo/` 下的第三方 **CC0** 模型（来自 majo-no-tabitabi 仓库 `assets/models`，经 `scripts/sync_majo_assets.py` 复制、`scripts/majo_lib.py` 导入并重着色）；逐项作者 / 许可证 / 原始来源 URL 见 `third_party/majo/SOURCES.json`。
- 构建命令：

```powershell
& "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" -b --factory-startup `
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
   - 羊 `GP_Sheep_01..03` 与商队货车 `GP_Caravan_Cart`（`prop_cart` + `prop_crate_large`，烽火塔解放后可见）；序章练习场三件套（含 `PART_GP_PracticeMill_Blades` 与 `PART_GP_PracticeWater_Surface`）。
   - 4 个宝箱（`GP_Chest_01..04_Base`、`PART_GP_Chest_0*_Lid` 铰链盖、`GP_Chest_0*_Shard` 心之碎片、铰链锚点）；路牌 `GP_RoadSign_*`、旗帜 `GP_Flag_*`；面粉面包 `GP_FlourBread_Group`；梯田 `GP_Terrace_Base_*`、水位 `PART_GP_Terrace_Water_*`、干/绿秧苗组（`plant_wheat_1` 染麦黄 / `plant_rice_1`）；5 个室外可燃木桶/货车/草垛（`prop_barrel_large` / `prop_cart` / `prop_hay_sheaf`）。
2. `extra_s1_props.glb`（`GP:extra_s1_props`，sceneGroup 1）：S1 二层西侧厚藤帘 `PART_GP_ThickVine_S1` + `COL_PART_GP_ThickVine_S1` + `ANCHOR_GP_ThickVine_S1`。
3. `extra_s4_wind.glb`（`GP:extra_s4_wind`，sceneGroup 4）：绕开风铃石柱的导风铜管 `GP_S4_WindDuct`、入口/出口锚点 `ANCHOR_GP_S4_DuctInlet` / `ANCHOR_GP_S4_DuctOutlet` 与 2 只木桶。
4. `extra_s5_water.glb`（`GP:extra_s5_water`，sceneGroup 5）：副水道阀 B 填/排阀盘与锚点 `ANCHOR_S5_ValveB_Fill` / `ANCHOR_S5_ValveB_Drain`、水位 B 柱 `PART_GP_S5_LevelB_Column`、吊桥式副桥 `PART_GP_S5_SideBridge`（配 `COL_PART_GP_S5_SideBridge`）与封闭奖励台围栏。

所有内部网格顶点与锚点均为**引擎世界坐标（Z-up，米）**，加载时 `place=(0,0,0)`、`scale=(0,0,0)`。详细锚点坐标与枢轴参数见 `manifest.json`。
"""
    (OUT_DIR / "CREDITS.md").write_text(credits, encoding="utf-8")
    print("[GP-Assets] ALL DONE ->", str(OUT_DIR))


if __name__ == "__main__":
    main()
