# -*- coding: utf-8 -*-
"""majo-no-tabitabi CC0 静态模型的 Blender 导入助手（供 build_gameplay_assets.py 使用）。

约定（与 MeshBuilder 产物保持一致）：
- 导入后立刻把节点变换（含 ×100 缩放等）烘焙进顶点，多个网格节点合并为一个对象；
- 最终顶点写入引擎世界坐标（Z-up 米制），对象原点 (0,0,0)，导出时 export_yup=True；
- 纯色材质（房屋 / 水井 / 摊位 / 栅栏）经 Blender 往返后保持 glTF `baseColorFactor`；
  顶点色材质（KayKit 树 / 灌木 / 石头、Quaternius 精修道具）保持 `baseColorFactor × COLOR_0`；
- 重着色同时兼容两种材质：纯色改 Principled Base Color，顶点色改 Mix 节点的常量色 B。
"""
import json
import math
import struct
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

MAJO_DIR = Path(__file__).resolve().parents[1] / "third_party" / "majo"
PREVIEW_GLB = Path(__file__).resolve().parents[2] / "ThreeTowers" / "export" / "terrain_preview.glb"

_SOURCES = None


def sources():
    global _SOURCES
    if _SOURCES is None:
        _SOURCES = json.loads((MAJO_DIR / "SOURCES.json").read_text(encoding="utf-8"))["assets"]
    return _SOURCES


def meta(asset_id):
    return sources()[asset_id]


# ---------------------------------------------------------------------------
# 导入 / 合并 / 变换
# ---------------------------------------------------------------------------
def _deselect_all():
    for o in bpy.context.view_layer.objects:
        try:
            o.select_set(False)
        except Exception:
            pass


def bounds(obj):
    vs = obj.data.vertices
    xs = [v.co.x for v in vs]
    ys = [v.co.y for v in vs]
    zs = [v.co.z for v in vs]
    return min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)


def rename(obj, name):
    obj.name = name
    if obj.data is not None:
        obj.data.name = name


def import_joined(asset_id):
    """导入 glb，烘焙每个 mesh 的 world 变换并合并为单个对象（局部坐标，未缩放）。"""
    path = MAJO_DIR / meta(asset_id)["file"]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path))
    added = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in added if o.type == 'MESH']
    if not meshes:
        raise RuntimeError(f"majo asset {asset_id}: no mesh in {meta(asset_id)['file']}")
    for o in meshes:
        mw = o.matrix_world.copy()
        o.parent = None
        o.data.transform(mw)
        o.matrix_world = Matrix.Identity(4)
    for o in added:
        if o.type != 'MESH':
            bpy.data.objects.remove(o, do_unlink=True)
    _deselect_all()
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.select_set(False)
    return obj


def clone_mesh(obj):
    new = obj.copy()
    new.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(new)
    return new


def join_objects(objs, name):
    if len(objs) == 1:
        obj = objs[0]
    else:
        _deselect_all()
        for o in objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        bpy.ops.object.join()
        obj = bpy.context.view_layer.objects.active
        obj.select_set(False)
    rename(obj, name)
    return obj


def _pick_scale(dx, dy, dz, height, max_footprint, scale):
    if scale is not None:
        return float(scale)
    if height is not None:
        return float(height) / max(dz, 1.0e-6)
    if max_footprint is not None:
        return float(max_footprint) / max(dx, dy, 1.0e-6)
    return 1.0


def _placement(x, y, z, yaw, cx, cy, base_z, s):
    """先以底面中心为原点（底部 z=0），再缩放、绕 Z 旋转、平移到 (x,y,z)。"""
    return (Matrix.Translation(Vector((x, y, z)))
            @ Matrix.Rotation(yaw, 4, 'Z')
            @ Matrix.Scale(s, 4)
            @ Matrix.Translation(Vector((-cx, -cy, -base_z))))


# ---------------------------------------------------------------------------
# 重着色
# ---------------------------------------------------------------------------
def _set_principled_color(mat, rgba):
    nt = mat.node_tree
    if nt is None:
        return False
    bsdf = nt.nodes.get("Principled BSDF")
    if bsdf is None:
        return False
    base = bsdf.inputs["Base Color"]
    if not base.is_linked:
        base.default_value = rgba
        return True
    # 顶点色材质：glTF 导入器生成 Mix(顶点色, 常量色) → 常量色即 baseColorFactor
    for n in nt.nodes:
        if n.bl_idname == "ShaderNodeMix":
            for s in n.inputs:
                if s.name == "B" and s.type == 'RGBA' and not s.is_linked:
                    s.default_value = rgba
                    return True
    return False


def recolor(obj, mapping):
    """mapping: {材质名: (r,g,b,a) 线性 RGBA}；同名材质重名（.001 等）按前缀匹配。"""
    for mat in obj.data.materials:
        if mat is None:
            continue
        for key, rgba in mapping.items():
            if mat.name == key or mat.name.startswith(key + "."):
                if not _set_principled_color(mat, rgba):
                    print(f"[majo_lib] WARN recolor '{key}' on '{mat.name}' not applied")


# ---------------------------------------------------------------------------
# 高层入口
# ---------------------------------------------------------------------------
def make_majo_object(asset_id, x, y, z, yaw=0.0, height=None, max_footprint=None, scale=None,
                     recolor_map=None, name=None):
    """放置单件 majo 模型。返回 (obj, (size_x, size_y, size_z))（缩放后的包围盒尺寸）。"""
    obj = import_joined(asset_id)
    x0, x1, y0, y1, z0, z1 = bounds(obj)
    dx, dy, dz = x1 - x0, y1 - y0, z1 - z0
    s = _pick_scale(dx, dy, dz, height, max_footprint, scale)
    if recolor_map:
        recolor(obj, recolor_map)
    obj.data.transform(_placement(x, y, z, yaw, (x0 + x1) * 0.5, (y0 + y1) * 0.5, z0, s))
    if name:
        rename(obj, name)
    return obj, (dx * s, dy * s, dz * s)


def scatter(asset_id, spots, name, height=None, max_footprint=None, scale=None, recolor_map=None):
    """同一模型复制到多个位置（spots = [(x, y, z, yaw), ...]）并合并成一个契约节点。"""
    base = import_joined(asset_id)
    x0, x1, y0, y1, z0, z1 = bounds(base)
    dx, dy, dz = x1 - x0, y1 - y0, z1 - z0
    s = _pick_scale(dx, dy, dz, height, max_footprint, scale)
    if recolor_map:
        recolor(base, recolor_map)
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    copies = [base] + [clone_mesh(base) for _ in range(len(spots) - 1)]
    for o, (x, y, z, yaw) in zip(copies, spots):
        o.data.transform(_placement(x, y, z, yaw, cx, cy, z0, s))
    return join_objects(copies, name)


# ---------------------------------------------------------------------------
# 地形沙色道路掩膜（terrain_preview.glb 顶点色，1m 栅格）
# ---------------------------------------------------------------------------
def load_road_cells(glb_path=None):
    """解析冻结的 terrain_preview.glb 顶点色：沙色道路顶点 → 引擎世界 XY 的 1m 栅格集合。"""
    payload = Path(glb_path or PREVIEW_GLB).read_bytes()
    jl = struct.unpack_from('<I', payload, 12)[0]
    doc = json.loads(payload[20:20 + jl].decode('utf-8'))
    bin0 = 20 + jl + 8
    prim = doc['meshes'][0]['primitives'][0]

    def read_accessor(idx):
        acc = doc['accessors'][idx]
        bv = doc['bufferViews'][acc['bufferView']]
        fmt, sz = {5126: ('f', 4), 5123: ('H', 2), 5121: ('B', 1)}[acc['componentType']]
        nc = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[acc['type']]
        stride = bv.get('byteStride', sz * nc)
        base = bv.get('byteOffset', 0) + acc.get('byteOffset', 0)
        norm = acc.get('normalized', False)
        mx = 255.0 if sz == 1 else (65535.0 if sz == 2 else 1.0)
        out = []
        for i in range(acc['count']):
            row = struct.unpack_from('<' + fmt * nc, payload, bin0 + base + i * stride)
            if norm:
                row = tuple(v / mx for v in row)
            out.append(row)
        return out

    pos = read_accessor(prim['attributes']['POSITION'])
    col = read_accessor(prim['attributes']['COLOR_0'])
    cells = set()
    for p, c in zip(pos, col):
        r, g, b = c[0], c[1], c[2]
        if r > 1.25 * g and g > 1.2 * b:
            cells.add((int(math.floor(p[0])), int(math.floor(-p[2]))))
    return cells


def near_road(cells, x, y, radius_cells=3):
    cx, cy = int(math.floor(x)), int(math.floor(y))
    for dx in range(-radius_cells, radius_cells + 1):
        for dy in range(-radius_cells, radius_cells + 1):
            if (cx + dx, cy + dy) in cells:
                return True
    return False
