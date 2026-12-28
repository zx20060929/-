#!/usr/bin/env python3
"""纯 stdlib 生成原创小道具 GLB：`资源/模型/Gameplay/experience_props.glb`。

4 个独立根节点（每个 node 指向独立 mesh），材质均用 baseColorFactor + alphaMode=OPAQUE。
坐标：按 glTF 标准 Y-up 写入（高度沿 +Y，底面 y=0）；引擎经 scene.cpp 的
`C(x,y,z)=(x,-z,y)` 转换后即为 Z-up、底面引擎 z=0。报告同时给出两种坐标系 bbox。
"""
from __future__ import annotations

import json
import math
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
OUT_GLB = REPO / "资源" / "模型" / "Gameplay" / "experience_props.glb"
REPORT_JSON = HERE / "props_report.json"

Vec3 = tuple[float, float, float]


def vsub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vcross(a: Vec3, b: Vec3) -> Vec3:
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def vnorm(a: Vec3) -> Vec3:
    ln = math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) or 1.0
    return (a[0] / ln, a[1] / ln, a[2] / ln)


def orient_outward(mb: MeshBuilder, ref_center: Vec3, mats=None):
    """对闭合凸包部件翻转朝内三角形，保证法线与正面绕序朝外。"""
    for m_idx, p in mb.parts.items():
        if mats is not None and m_idx not in mats:
            continue
        for t in range(0, len(p["idx"]), 3):
            i0, i1, i2 = p["idx"][t], p["idx"][t + 1], p["idx"][t + 2]
            a, b, c = p["pos"][i0], p["pos"][i1], p["pos"][i2]
            nrm = p["nrm"][i0]
            cx, cy, cz = (a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3
            dot = nrm[0] * (cx - ref_center[0]) + nrm[1] * (cy - ref_center[1]) + nrm[2] * (cz - ref_center[2])
            if dot < 0:
                p["idx"][t + 1], p["idx"][t + 2] = i2, i1


class MeshBuilder:
    """按三角形列表累加顶点（平面法线，简单可靠、无接缝索引问题）。"""

    def __init__(self):
        self.parts: dict[int, dict[str, list]] = {}

    def tri(self, mat: int, a: Vec3, b: Vec3, c: Vec3, uvs=None):
        nrm = vnorm(vcross(vsub(b, a), vsub(c, a)))
        p = self.parts.setdefault(mat, {"pos": [], "nrm": [], "uv": [], "idx": []})
        base = len(p["pos"])
        for pt in (a, b, c):
            p["pos"].append(pt)
            p["nrm"].append(nrm)
        for uv in (uvs or [(0.0, 0.0), (1.0, 0.0), (0.5, 1.0)]):
            p["uv"].append(uv)
        p["idx"].extend((base, base + 1, base + 2))

    def quad(self, mat: int, a: Vec3, b: Vec3, c: Vec3, d: Vec3):
        self.tri(mat, a, b, c, [(0, 0), (1, 0), (1, 1)])
        self.tri(mat, a, c, d, [(0, 0), (1, 1), (0, 1)])


def build_flatbread() -> MeshBuilder:
    mb = MeshBuilder()
    n = 24
    r = 0.16
    rings = [(0.0, r * 0.94), (0.003, r), (0.015, r * 0.99), (0.0175, r * 0.86)]
    for s in range(n):
        a0 = 2 * math.pi * s / n
        a1 = 2 * math.pi * (s + 1) / n
        x0, z0 = r * 0.94 * math.cos(a0), r * 0.94 * math.sin(a0)
        x1, z1 = r * 0.94 * math.cos(a1), r * 0.94 * math.sin(a1)
        # 从上方看 y 向上，底面法线朝下 => 顶点顺时针
        mb.tri(0, (0.0, 0.0, 0.0), (x1, 0.0, z1), (x0, 0.0, z0))
        for k in range(len(rings) - 1):
            y0, rr0 = rings[k]
            y1, rr1 = rings[k + 1]
            mb.quad(0, (rr0 * math.cos(a0), y0, rr0 * math.sin(a0)), (rr0 * math.cos(a1), y0, rr0 * math.sin(a1)),
                    (rr1 * math.cos(a1), y1, rr1 * math.sin(a1)), (rr1 * math.cos(a0), y1, rr1 * math.sin(a0)))
        outer0 = (r * 0.86 * math.cos(a0), 0.0175, r * 0.86 * math.sin(a0))
        outer1 = (r * 0.86 * math.cos(a1), 0.0175, r * 0.86 * math.sin(a1))
        mb.tri(0, (0.0, 0.018, 0.0), outer0, outer1)
    orient_outward(mb, (0.0, 0.009, 0.0))
    return mb


def build_bread_loaf() -> MeshBuilder:
    mb = MeshBuilder()
    seg = 16
    lat = 6
    lx, lz, h = 0.16, 0.09, 0.14
    # 网格点：ring r=0 底(y=0) 到 r=lat 顶(y=h)
    pts: list[list[Vec3]] = []
    for r in range(lat + 1):
        phi = (math.pi / 2) * r / lat
        ring_r = math.cos(phi)
        y = h * (math.sin(phi) ** 0.85)
        ring = []
        for s in range(seg):
            th = 2 * math.pi * s / seg
            x = lx * ring_r * math.cos(th)
            z = lz * ring_r * math.sin(th)
            # 交叉浅割纹：在顶面两条对角带内轻微下压
            if r >= lat - 2 and (abs(x - z * 1.4) < 0.014 or abs(x + z * 1.4) < 0.014):
                yv = y - 0.004
            else:
                yv = y
            ring.append((x, max(0.0, yv), z))
        pts.append(ring)
    for r in range(lat):
        for s in range(seg):
            s1 = (s + 1) % seg
            a, b, c, d = pts[r][s], pts[r][s1], pts[r + 1][s1], pts[r + 1][s]
            # 判断是否在交叉割纹上 -> 浅色内瓤材质 1
            mx = (a[0] + c[0]) * 0.5
            mz = (a[2] + c[2]) * 0.5
            is_score = r >= lat - 3 and (abs(mx - mz * 1.4) < 0.014 or abs(mx + mz * 1.4) < 0.014)
            mat = 1 if is_score else 0
            mb.quad(mat, a, b, c, d)
    for s in range(seg):
        s1 = (s + 1) % seg
        mb.tri(0, (0.0, 0.0, 0.0), pts[0][s1], pts[0][s])
    orient_outward(mb, (0.0, 0.05, 0.0))
    return mb


def build_scarf() -> MeshBuilder:
    mb = MeshBuilder()
    # 领圈在水平面（glTF XZ 平面），C 形开口朝 +Z，外径约 0.35m（外半径 0.175）
    r_mid = 0.158
    half_w = 0.017
    half_h = 0.007
    n_arc = 12
    start = math.radians(115)
    end = math.radians(425)  # 留 50° 前开口
    for s in range(n_arc):
        a0 = start + (end - start) * s / n_arc
        a1 = start + (end - start) * (s + 1) / n_arc
        mat = 0 if (s // 2) % 2 == 0 else 1  # 赭红 / 暖橙条纹
        corners = []
        for a in (a0, a1):
            cx, cz = math.cos(a), math.sin(a)
            ring = [
                ((r_mid - half_w) * cx, -half_h, (r_mid - half_w) * cz),
                ((r_mid + half_w) * cx, -half_h, (r_mid + half_w) * cz),
                ((r_mid + half_w) * cx, half_h, (r_mid + half_w) * cz),
                ((r_mid - half_w) * cx, half_h, (r_mid - half_w) * cz),
            ]
            corners.append(ring)
        q0, q1 = corners
        for k in range(4):
            k1 = (k + 1) % 4
            mb.quad(mat, q0[k], q1[k], q1[k1], q0[k1])

    # 两条短飘带从开口两端垂下（沿 -Y 垂长约 0.35m），宽度 0.045m，带轻微外飘与分段条纹
    for side, a_end in ((-1, start), (1, end)):
        sx, sz = math.cos(a_end) * r_mid, math.sin(a_end) * r_mid
        tx, tz = -math.sin(a_end) * side, math.cos(a_end) * side  # 带宽方向近似切向
        segs = 4
        prev_l = prev_r = None
        for k in range(segs + 1):
            t = k / segs
            y = -0.005 - 0.35 * t
            out = 0.02 * t + 0.012 * math.sin(t * math.pi)
            cx = sx + math.cos(a_end) * out
            cz = sz + math.sin(a_end) * out
            left_v = (cx - tx * 0.022, y, cz - tz * 0.022)
            rr = (cx + tx * 0.022, y, cz + tz * 0.022)
            if prev_l is not None and prev_r is not None:
                mat = k % 2  # 条纹交替
                mb.quad(mat, prev_l, prev_r, rr, left_v)
            prev_l, prev_r = left_v, rr
    return mb


def build_tk_pad() -> MeshBuilder:
    mb = MeshBuilder()
    n = 32
    r_out = 0.65
    # 石盘 y=0..0.078，铜环顶到 y=0.080，总高精确 0.08m
    for s in range(n):
        a0 = 2 * math.pi * s / n
        a1 = 2 * math.pi * (s + 1) / n
        c0 = math.cos(a0)
        d0 = math.cos(a1)
        # 底面（朝下）
        mb.tri(0, (0.0, 0.0, 0.0), (r_out * d0, 0.0, r_out * math.sin(a1)), (r_out * c0, 0.0, r_out * math.sin(a0)))
        # 外壁
        mb.quad(0, (r_out * c0, 0.0, r_out * math.sin(a0)), (r_out * d0, 0.0, r_out * math.sin(a1)),
                (r_out * d0, 0.078, r_out * math.sin(a1)), (r_out * c0, 0.078, r_out * math.sin(a0)))
        # 顶面圆环（铜环外径以内均为石面）
        r_in_stone = 0.43
        p0 = (r_in_stone * c0, 0.078, r_in_stone * math.sin(a0))
        p1 = (r_in_stone * d0, 0.078, r_in_stone * math.sin(a1))
        q0 = (r_out * c0, 0.078, r_out * math.sin(a0))
        q1 = (r_out * d0, 0.078, r_out * math.sin(a1))
        mb.quad(0, p0, p1, q1, q0)

        # 铜色环（外 r=0.585，内 r=0.43，从 y=0.076 凸到 0.080）
        ro, ri = 0.585, 0.43
        ot0, ot1 = (ro * c0, 0.080, ro * math.sin(a0)), (ro * d0, 0.080, ro * math.sin(a1))
        it0, it1 = (ri * c0, 0.080, ri * math.sin(a0)), (ri * d0, 0.080, ri * math.sin(a1))
        ob0, ob1 = (ro * c0, 0.076, ro * math.sin(a0)), (ro * d0, 0.076, ro * math.sin(a1))
        ib0, ib1 = (ri * c0, 0.076, ri * math.sin(a0)), (ri * d0, 0.076, ri * math.sin(a1))
        mb.quad(1, it0, ot0, ot1, it1)  # 顶环面
        mb.quad(1, ob0, ob1, ot1, ot0)  # 外壁
        mb.quad(1, it1, it0, ib0, ib1)  # 内壁
    orient_outward(mb, (0.0, 0.04, 0.0), mats={0})
    return mb


def make_material(name: str, rgba, metallic=0.0, roughness=0.8) -> dict:
    return {
        "name": name,
        "pbrMetallicRoughness": {
            "baseColorFactor": list(rgba),
            "metallicFactor": metallic,
            "roughnessFactor": roughness,
        },
        "alphaMode": "OPAQUE",
        "doubleSided": True,
    }


def build_glb(meshes_spec: list[tuple[str, MeshBuilder, list[dict]]]) -> tuple[dict, bytearray]:
    materials: list[dict] = []
    mat_map: dict[str, int] = {}
    bin_buf = bytearray()
    buffer_views: list[dict] = []
    accessors: list[dict] = []
    meshes_json: list[dict] = []
    nodes: list[dict] = []

    def append_data(data: bytes, target: int) -> int:
        while len(bin_buf) % 4:
            bin_buf.append(0)
        off = len(bin_buf)
        bin_buf.extend(data)
        idx = len(buffer_views)
        buffer_views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target})
        return idx

    for node_name, mb, mat_defs in meshes_spec:
        local_mats = []
        for md in mat_defs:
            key = md["name"]
            if key not in mat_map:
                mat_map[key] = len(materials)
                materials.append(md)
            local_mats.append(mat_map[key])

        prims = []
        for mat_idx in sorted(mb.parts.keys()):
            p = mb.parts[mat_idx]
            flat_pos = [c for v in p["pos"] for c in v]
            flat_nrm = [c for v in p["nrm"] for c in v]
            flat_uv = [c for v in p["uv"] for c in v]
            pos_bytes = struct.pack("<" + "f" * len(flat_pos), *flat_pos)
            nrm_bytes = struct.pack("<" + "f" * len(flat_nrm), *flat_nrm)
            uv_bytes = struct.pack("<" + "f" * len(flat_uv), *flat_uv)
            idx_bytes = struct.pack("<" + "I" * len(p["idx"]), *p["idx"])

            bv_pos = append_data(pos_bytes, 34962)
            a_pos = len(accessors)
            mn = [min(v[k] for v in p["pos"]) for k in range(3)]
            mx = [max(v[k] for v in p["pos"]) for k in range(3)]
            accessors.append({"bufferView": bv_pos, "componentType": 5126, "count": len(p["pos"]), "type": "VEC3",
                              "min": [round(v, 6) for v in mn], "max": [round(v, 6) for v in mx]})

            bv_nrm = append_data(nrm_bytes, 34962)
            a_nrm = len(accessors)
            accessors.append({"bufferView": bv_nrm, "componentType": 5126, "count": len(p["nrm"]), "type": "VEC3"})

            bv_uv = append_data(uv_bytes, 34962)
            a_uv = len(accessors)
            accessors.append({"bufferView": bv_uv, "componentType": 5126, "count": len(p["uv"]), "type": "VEC2"})

            bv_idx = append_data(idx_bytes, 34963)
            a_idx = len(accessors)
            accessors.append({"bufferView": bv_idx, "componentType": 5125, "count": len(p["idx"]), "type": "SCALAR"})

            prims.append({
                "attributes": {"POSITION": a_pos, "NORMAL": a_nrm, "TEXCOORD_0": a_uv},
                "indices": a_idx,
                "material": local_mats[mat_idx],
                "mode": 4,
            })
        mi = len(meshes_json)
        meshes_json.append({"name": node_name, "primitives": prims})
        nodes.append({"name": node_name, "mesh": mi})

    gltf = {
        "asset": {"version": "2.0", "generator": "build_experience_props.py (pure Python original CC0)"},
        "scene": 0,
        "scenes": [{"name": "ExperienceProps", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes_json,
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_buf)}],
    }
    return gltf, bin_buf


def write_glb(path: Path, j: dict, bin_buf: bytearray):
    while len(bin_buf) % 4:
        bin_buf.append(0)
    s = json.dumps(j, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    while len(s) % 4:
        s += b" "
    total = 12 + 8 + len(s) + 8 + len(bin_buf)
    out = struct.pack("<4sII", b"glTF", 2, total)
    out += struct.pack("<II", len(s), 0x4E4F534A) + s
    out += struct.pack("<II", len(bin_buf), 0x004E4942) + bytes(bin_buf)
    path.write_bytes(out)


def main():
    specs = [
        ("GP_EP_Flatbread", build_flatbread(), [
            make_material("EP_Wheat_Flatbread", (0.85, 0.72, 0.48, 1.0), 0.0, 0.88),
        ]),
        ("GP_EP_Bread_Loaf", build_bread_loaf(), [
            make_material("EP_Golden_Crust", (0.74, 0.45, 0.17, 1.0), 0.0, 0.82),
            make_material("EP_Score_Crumb", (0.93, 0.78, 0.49, 1.0), 0.0, 0.90),
        ]),
        ("GP_EP_Scarf", build_scarf(), [
            make_material("EP_Scarf_OchreRed", (0.66, 0.22, 0.14, 1.0), 0.0, 0.92),
            make_material("EP_Scarf_WarmOrange", (0.88, 0.46, 0.16, 1.0), 0.0, 0.92),
        ]),
        ("GP_EP_TK_Pad", build_tk_pad(), [
            make_material("EP_Pad_Stone", (0.47, 0.46, 0.43, 1.0), 0.05, 0.86),
            make_material("EP_Pad_Copper", (0.72, 0.45, 0.22, 1.0), 0.55, 0.38),
        ]),
    ]
    j, binc = build_glb(specs)
    OUT_GLB.parent.mkdir(parents=True, exist_ok=True)
    write_glb(OUT_GLB, j, binc)

    # 重新解析验证
    data = OUT_GLB.read_bytes()
    magic, ver, length = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF" and ver == 2 and length == len(data)
    jlen, jtype = struct.unpack_from("<II", data, 12)
    assert jtype == 0x4E4F534A and jlen % 4 == 0
    jj = json.loads(data[20:20 + jlen])
    boff = 20 + jlen
    blen, btype = struct.unpack_from("<II", data, boff)
    assert btype == 0x004E4942 and blen % 4 == 0 and boff + 8 + blen == len(data)

    assert [n["name"] for n in jj["nodes"]] == [
        "GP_EP_Flatbread", "GP_EP_Bread_Loaf", "GP_EP_Scarf", "GP_EP_TK_Pad"
    ]
    assert jj["scenes"][0]["nodes"] == [0, 1, 2, 3]
    assert len(jj["meshes"]) == 4 and all(n.get("mesh") == i for i, n in enumerate(jj["nodes"]))

    for m in jj["materials"]:
        bc = m["pbrMetallicRoughness"]["baseColorFactor"]
        assert bc != [1.0, 1.0, 1.0, 1.0], f"白材质: {m['name']}"
        assert m["alphaMode"] == "OPAQUE"

    items = []
    for n in jj["nodes"]:
        mesh = jj["meshes"][n["mesh"]]
        mn = [float("inf")] * 3
        mx = [float("-inf")] * 3
        tris = 0
        for p in mesh["primitives"]:
            for k in ("POSITION", "NORMAL", "TEXCOORD_0"):
                assert k in p["attributes"]
            acc = jj["accessors"][p["attributes"]["POSITION"]]
            mn = [min(mn[k], acc["min"][k]) for k in range(3)]
            mx = [max(mx[k], acc["max"][k]) for k in range(3)]
            tris += jj["accessors"][p["indices"]]["count"] // 3
        dims_yup = [round(mx[k] - mn[k], 4) for k in range(3)]
        # 引擎 C(x,y,z)=(x,-z,y)
        ex_min = (mn[0], -mx[2], mn[1])
        ex_max = (mx[0], -mn[2], mx[1])
        dims_zup = [round(ex_max[k] - ex_min[k], 4) for k in range(3)]
        items.append({
            "node": n["name"],
            "triangles": tris,
            "materials": [mesh["primitives"][k].get("material") for k in range(len(mesh["primitives"]))],
            "gltfYUpBounds": {"min": mn, "max": mx, "dims": dims_yup},
            "engineZUpBoundsAfterC": {
                "min": [round(v, 4) for v in ex_min],
                "max": [round(v, 4) for v in ex_max],
                "dims": dims_zup,
                "bottomZ": round(ex_min[2], 4),
            },
        })
        print(f"{n['name']:20s} tris={tris:3d} gltfDims={dims_yup} engineDims={dims_zup} engineBottomZ={round(ex_min[2], 5)}")

    # 专项尺寸断言（引擎 Z-up 尺寸）
    assert 0.30 <= items[0]["engineZUpBoundsAfterC"]["dims"][0] <= 0.33
    assert abs(items[0]["engineZUpBoundsAfterC"]["dims"][2] - 0.018) < 0.002
    assert items[0]["engineZUpBoundsAfterC"]["bottomZ"] == 0.0
    assert items[1]["triangles"] < 300
    assert 0.29 <= items[1]["engineZUpBoundsAfterC"]["dims"][0] <= 0.34
    assert 0.12 <= items[1]["engineZUpBoundsAfterC"]["dims"][2] <= 0.15
    assert 80 <= items[2]["triangles"] <= 200
    assert abs(items[3]["engineZUpBoundsAfterC"]["dims"][0] - 1.3) < 1e-3
    assert abs(items[3]["engineZUpBoundsAfterC"]["dims"][2] - 0.08) < 1e-3
    assert items[3]["engineZUpBoundsAfterC"]["bottomZ"] == 0.0

    (HERE / "props_report.json").write_text(json.dumps({
        "ok": True,
        "file": str(OUT_GLB.relative_to(REPO)).replace("\\", "/"),
        "bytes": len(data),
        "coordinateConvention": "GLB 内为 glTF Y-up（高度沿 Y）；经引擎 C(x,y,z)=(x,-z,y) 后高度沿引擎 Z、底面 z=0。",
        "items": items,
    }, ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
