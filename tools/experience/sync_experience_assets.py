#!/usr/bin/env python3
"""同步并缩放烘焙扫帚/箱子/木桶到 `资源/模型/Experience/`（全部 CC0，先过 verify_key）。

manifest 的 `scale` 原本要求运行时施加；此处把该 uniform scale 直接乘进 POSITION 与
节点 translation，节点 scale 归一（原本无 scale），使导出的 GLB 自带真实米制尺寸。
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
OUT_DIR = REPO / "资源" / "模型" / "Experience"

sys.path.insert(0, str(HERE))
import verify_majo_manifest as lic  # noqa: E402

# (输出文件名, manifest key, 角色用途说明)
ITEMS = [
    ("prop_broom.glb", "prop_broom", "骑帚载具模型（扫帚，原长轴沿 glTF +Y）"),
    ("prop_crate_medium.glb", "prop_crate_medium", "浅木箱（KayKit 原模型高仅约 0.18m，亦同步备查）"),
    ("prop_crate_large.glb", "prop_crate_large", "推荐牵星线推箱：高 0.67m、约 1m 见方的独立 CC0 木箱"),
    ("prop_barrel_large.glb", "prop_barrel_large", "牵星线木桶：直径约 0.99m、高约 1.10m"),
]


def read_glb(path: Path) -> tuple[dict, bytearray]:
    data = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF" and version == 2 and total == len(data), f"bad glb: {path}"
    off = 12
    j = None
    binc = bytearray()
    while off < total:
        clen, ctype = struct.unpack_from("<II", data, off)
        chunk = data[off + 8: off + 8 + clen]
        if ctype == 0x4E4F534A:
            j = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            binc = bytearray(chunk)
        off += 8 + clen
    assert j is not None
    return j, binc


def write_glb(path: Path, j: dict, binc: bytearray):
    while len(binc) % 4:
        binc.append(0)
    j = dict(j)
    j["buffers"] = [{"byteLength": len(binc)}]
    s = json.dumps(j, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    while len(s) % 4:
        s += b" "
    out = struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(s) + 8 + len(binc))
    out += struct.pack("<II", len(s), 0x4E4F534A) + s
    out += struct.pack("<II", len(binc), 0x004E4942) + binc
    path.write_bytes(out)


def bake_uniform_scale(j: dict, binc: bytearray, s: float):
    # 缩放 POSITION accessor（去重，防止共享 accessor 重复乘）
    scaled_acc = set()
    for mesh in j.get("meshes", []):
        for prim in mesh.get("primitives", []):
            ai = prim.get("attributes", {}).get("POSITION")
            if ai is None or ai in scaled_acc:
                continue
            scaled_acc.add(ai)
            acc = j["accessors"][ai]
            assert acc["componentType"] == 5126 and acc["type"] == "VEC3"
            bv = j["bufferViews"][acc["bufferView"]]
            base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
            stride = bv.get("byteStride") or 12
            for i in range(acc["count"]):
                o = base + i * stride
                x, y, z = struct.unpack_from("<3f", binc, o)
                struct.pack_into("<3f", binc, o, x * s, y * s, z * s)
            if "min" in acc:
                acc["min"] = [v * s for v in acc["min"]]
            if "max" in acc:
                acc["max"] = [v * s for v in acc["max"]]
            acc.pop("normalized", None)

    for n in j.get("nodes", []):
        if "translation" in n:
            n["translation"] = [v * s for v in n["translation"]]
        if "scale" in n:
            ns = n["scale"]
            assert abs(ns[0] - ns[1]) < 1e-4 and abs(ns[1] - ns[2]) < 1e-4, f"非 uniform 节点 scale: {n}"
            n["scale"] = [1.0, 1.0, 1.0]


def node_world_positions_bbox(j: dict, binc: bytearray):
    """计算全部 mesh 节点在场景 root 变换下的世界 AABB（纯 stdlib 矩阵）。"""
    def mat_mul(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]

    def trs(n):
        if "matrix" in n:
            m = n["matrix"]  # column-major
            return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
        t = n.get("translation", [0, 0, 0])
        q = n.get("rotation", [0, 0, 0, 1])
        sc = n.get("scale", [1, 1, 1])
        x, y, z, w = q
        r = [
            [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
        ]
        out = [[r[i][j] * sc[j] for j in range(3)] + [t[i]] for i in range(3)]
        out.append([0.0, 0.0, 0.0, 1.0])
        return out

    world_mats = []

    def visit(ni, parent_m):
        m = mat_mul(parent_m, trs(j["nodes"][ni]))
        world_mats.append((ni, m))
        for c in j["nodes"][ni].get("children", []):
            visit(c, m)

    ident = [[1.0 if i == j else 0.0 for j in range(4)] for i in range(4)]
    for ni in j.get("scenes", [{}])[0].get("nodes", range(len(j.get("nodes", [])))):
        visit(ni, ident)

    mn = [float("inf")] * 3
    mx = [float("-inf")] * 3
    tris = 0
    for ni, m in world_mats:
        n = j["nodes"][ni]
        if "mesh" not in n:
            continue
        for p in j["meshes"][n["mesh"]]["primitives"]:
            if "indices" in p:
                acc_i = j["accessors"][p["indices"]]
                tris += acc_i["count"] // 3
            ai = p["attributes"].get("POSITION")
            if ai is None:
                continue
            acc = j["accessors"][ai]
            bv = j["bufferViews"][acc["bufferView"]]
            base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
            stride = bv.get("byteStride") or 12
            for i in range(acc["count"]):
                x, y, z = struct.unpack_from("<3f", binc, base + i * stride)
                wx = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3]
                wy = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3]
                wz = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3]
                for k, v in enumerate((wx, wy, wz)):
                    mn[k] = min(mn[k], v)
                    mx[k] = max(mx[k], v)
    dims = [round(mx[k] - mn[k], 4) for k in range(3)]
    return {"min": [round(v, 4) for v in mn], "max": [round(v, 4) for v in mx], "dims": dims, "tris": tris}


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    sources = {}
    credits_rows = []
    report_items = []

    for out_name, key, role in ITEMS:
        info = lic.verify_key(key)
        assert info["license"] == "CC0", f"{key} 不是 CC0"
        manifest_entry = lic.load_manifest()[key]
        scale = float(manifest_entry.get("scale", 1.0))
        src_path = Path(info["absPath"])
        j, binc = read_glb(src_path)
        bake_uniform_scale(j, binc, scale)
        j.setdefault("asset", {})["generator"] = "sync_experience_assets.py (majo CC0, manifest scale baked)"
        out_path = OUT_DIR / out_name
        write_glb(out_path, j, binc)
        j2, b2 = read_glb(out_path)
        bb = node_world_positions_bbox(j2, b2)
        sha = hashlib.sha256(out_path.read_bytes()).hexdigest()
        sources[key] = {
            "file": out_name,
            "majoKey": key,
            "majoPath": info["file"],
            "license": info["license"],
            "author": info["author"],
            "source": info["source"],
            "bakedScale": scale,
            "modifications": f"manifest scale={scale} 乘入 POSITION 与节点 translation（NORMAL 方向不变）；未改几何拓扑与材质",
            "sha256": sha,
            "boundsGltfYUp": bb,
            "role": role,
        }
        credits_rows.append(
            f"| `{out_name}` | `{key}` | `{info['file']}` | {info['author']} | {info['source']} | "
            f"{info['license']} | manifest scale={scale} 已烘焙进顶点与节点位移，真实包围盒 {bb['dims']} m |"
        )
        report_items.append({"file": out_name, "key": key, "bytes": out_path.stat().st_size, "bbox": bb})
        print(f"{out_name:26s} <- {key:22s} scale={scale} dims={bb['dims']} tris={bb['tris']} size={out_path.stat().st_size}")

    (OUT_DIR / "SOURCES.json").write_text(
        json.dumps(
            {
                "origin": "majo-no-tabitabi assets/manifest.json（全部经 verify_majo_manifest.verify_key 校验为 CC0）",
                "note": "glTF 标准 Y-up；经引擎 gltfToWorldMatrix C(x,y,z)=(x,-z,y) 转为引擎 Z-up。scale 已烘焙，加载 scale 应为 1。",
                "recommendedPushCrate": "prop_crate_large.glb",
                "assets": sources,
            },
            ensure_ascii=False,
            indent=2,
        ),
        encoding="utf-8",
    )
    md = "\n".join([
        "# 扫帚 / 箱子 / 木桶来源与许可（`资源/模型/Experience/`）",
        "",
        "全部素材来自 majo-no-tabitabi `assets/manifest.json` 中许可精确为 **CC0** 的条目，",
        "复制/缩放前均通过 `tools/experience/verify_majo_manifest.py` 的 `verify_key` 校验。",
        "原始 glb 内的 manifest `scale` 已离线烘焙进 POSITION 与节点 translation（法线方向不变），因此游戏加载时节点缩放保持 1。",
        "",
        "- **推箱建议**：`prop_crate_medium` 原模型是浅筐（烘焙后高约 0.18m），已一并输出备查；",
        "  牵星线推箱建议主 Agent 使用 **`prop_crate_large.glb`**（约 1.00 × 0.67 × 0.96 m）或自行决定缩放 `prop_crate_medium.glb`。",
        "- 引擎坐标：glTF Y-up 经 `C(x,y,z)=(x,-z,y)` 转为引擎 Z-up（glTF +Y 高度 → 引擎 +Z 高度）。",
        "",
        "| 输出文件 | majo key | 原始路径（assets/） | 作者 | 来源 | 许可 | 本项目改动与实测包围盒 |",
        "|---|---|---|---|---|---|---|",
        *credits_rows,
        "",
    ])
    (OUT_DIR / "CREDITS.md").write_text(md, encoding="utf-8")
    print("wrote SOURCES.json and CREDITS.md")


if __name__ == "__main__":
    main()
