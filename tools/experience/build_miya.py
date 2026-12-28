#!/usr/bin/env python3
"""构建米娅 `资源/角色/Miya/miya.glb`（1.20m，5 个指定 CC0 clip，无 morph targets）。

路线：Blender 5.1 缩放蒙皮基体 + 烘焙骨骼 rest/顶点 + 服装暖杏米黄改色 → 纯 Python
复用冻结 `merge_vroid_anim.py` 的 compact/merge 逻辑挂入 5 个 CC0 clip。
"""
from __future__ import annotations

import importlib.util
import json
import math
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))
import verify_majo_manifest as lic  # noqa: E402

BLENDER = Path(r"C:/Program Files/Blender Foundation/Blender 5.1/blender.exe")
BLENDER_SCRIPT = HERE / "build_miya_blender.py"
FROZEN_MERGE = REPO / "资源" / "模型" / "Gameplay" / "scripts" / "merge_vroid_anim.py"

# 选用 HairSample_Female 身体的 CC0 村民 char_villager_b（仓内 miller 同源），实测基体高 ~1.535m
BASE_KEY = "char_villager_b"
TARGET_HEIGHT = 1.20
OUT_DIR = REPO / "资源" / "角色" / "Miya"
OUT_GLB = OUT_DIR / "miya.glb"

CLIP_SPEC = [
    ("anim_ual", "Idle_Loop", "idle_loop"),
    ("anim_ual", "Idle_FoldArms_Loop", "idle_fold_loop"),
    ("anim_ual", "Walk_Loop", "walk_loop"),
    ("anim_ual", "Idle_Talking_Loop", "talk_loop"),
    ("anim_miko", "Wave", "wave"),
]


def load_merge_mod():
    spec = importlib.util.spec_from_file_location("merge_vroid_anim_ro", FROZEN_MERGE)
    if spec is None or spec.loader is None:
        raise SystemExit(f"无法加载 {FROZEN_MERGE}")
    mod: Any = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def read_glb(path: Path) -> tuple[dict, bytearray]:
    data = Path(path).read_bytes()
    magic, version, total = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF" and version == 2 and total == len(data)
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
    if j is None:
        raise ValueError(f"GLB 缺少 JSON chunk: {path}")
    return j, binc


def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def node_local_matrix(n):
    if "matrix" in n:
        m = n["matrix"]
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    t = n.get("translation", [0, 0, 0])
    x, y, z, w = n.get("rotation", [0, 0, 0, 1])
    sc = n.get("scale", [1, 1, 1])
    r = [
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ]
    out = [[r[i][j] * sc[j] for j in range(3)] + [t[i]] for i in range(3)]
    out.append([0.0, 0.0, 0.0, 1.0])
    return out


def skinned_world_bbox(j: dict, binc: bytearray):
    """用当前 rest 节点矩阵 + inverseBindMatrices 对蒙皮顶点做 LBS，检验真实绑定姿态身高（不破坏蒙皮的关键指标）。"""
    nodes = j["nodes"]
    world: list[Any] = [None] * len(nodes)

    def walk(ni, pm):
        m = mat_mul(pm, node_local_matrix(nodes[ni]))
        world[ni] = m
        for c in nodes[ni].get("children", []):
            walk(c, m)

    ident = [[1.0 if i == k else 0.0 for k in range(4)] for i in range(4)]
    for r in j["scenes"][0]["nodes"]:
        walk(r, ident)

    def read_acc(ai):
        acc = j["accessors"][ai]
        bv = j["bufferViews"][acc["bufferView"]]
        comp = {"SCALAR": 1, "VEC3": 3, "VEC4": 4, "MAT4": 16}[acc["type"]]
        fmt = {5126: "f", 5123: "H", 5121: "B"}[acc["componentType"]]
        sz = struct.calcsize(fmt)
        stride = bv.get("byteStride") or sz * comp
        base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        rows = []
        for i in range(acc["count"]):
            vals = struct.unpack_from("<" + fmt * comp, binc, base + i * stride)
            rows.append(vals if comp > 1 else vals[0])
        return rows

    mn = [float("inf")] * 3
    mx = [float("-inf")] * 3
    skinned_meshes = 0
    for ni, n in enumerate(nodes):
        if "mesh" not in n:
            continue
        mw: Any = world[ni]
        if mw is None:
            continue
        joint_mats: list[Any] = []
        if "skin" in n:
            skinned_meshes += 1
            sk = j["skins"][n["skin"]]
            joints = sk["joints"]
            ibm_rows = read_acc(sk["inverseBindMatrices"])
            ibms = []
            for r in ibm_rows:
                ibms.append([[r[c * 4 + k] for c in range(4)] for k in range(4)])
            joint_mats = [mat_mul(world[joints[k]], ibms[k]) for k in range(len(joints))]
        for prim in j["meshes"][n["mesh"]]["primitives"]:
            attrs = prim["attributes"]
            pos = read_acc(attrs["POSITION"])
            jts = read_acc(attrs["JOINTS_0"]) if ("skin" in n and "JOINTS_0" in attrs) else None
            wts = read_acc(attrs["WEIGHTS_0"]) if jts is not None else None
            for i, p in enumerate(pos):
                px, py, pz = p
                if jts is not None and wts is not None:
                    tx = ty = tz = 0.0
                    wsum = 0.0
                    for jt, w in zip(jts[i], wts[i], strict=True):
                        if w <= 0:
                            continue
                        m = joint_mats[jt]
                        tx += w * (m[0][0] * px + m[0][1] * py + m[0][2] * pz + m[0][3])
                        ty += w * (m[1][0] * px + m[1][1] * py + m[1][2] * pz + m[1][3])
                        tz += w * (m[2][0] * px + m[2][1] * py + m[2][2] * pz + m[2][3])
                        wsum += w
                    if wsum > 0:
                        px, py, pz = tx / wsum, ty / wsum, tz / wsum
                wx = mw[0][0] * px + mw[0][1] * py + mw[0][2] * pz + mw[0][3]
                wy = mw[1][0] * px + mw[1][1] * py + mw[1][2] * pz + mw[1][3]
                wz = mw[2][0] * px + mw[2][1] * py + mw[2][2] * pz + mw[2][3]
                for k, v in enumerate((wx, wy, wz)):
                    mn[k] = min(mn[k], v)
                    mx[k] = max(mx[k], v)
    dims = [mx[k] - mn[k] for k in range(3)]
    return {"min": [round(v, 4) for v in mn], "max": [round(v, 4) for v in mx], "dims": [round(v, 4) for v in dims], "height": round(dims[1], 4), "skinnedMeshNodes": skinned_meshes}


def find_hips_height(j: dict) -> float:
    idx = next(i for i, n in enumerate(j["nodes"]) if n.get("name") == "J_Bip_C_Hips")
    # 计算 hips 节点相对场景根的 rest 平移 y
    parent = {}
    for i, n in enumerate(j["nodes"]):
        for c in n.get("children", []):
            parent[c] = i
    chain = []
    cur = idx
    while cur is not None:
        chain.append(cur)
        cur = parent.get(cur)
    m = [[1.0 if a == b else 0.0 for b in range(4)] for a in range(4)]
    for ni in reversed(chain):
        m = mat_mul(m, node_local_matrix(j["nodes"][ni]))
    return m[1][3]


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    base_info = lic.verify_key(BASE_KEY)
    assert base_info["license"] == "CC0"
    ual_info = lic.verify_key("anim_ual")
    miko_info = lic.verify_key("anim_miko")
    assert ual_info["license"] == "CC0" and miko_info["license"] == "CC0"

    mod = load_merge_mod()
    libs = {k: read_glb(lic.verify_key(k)["absPath"]) for k in ("anim_ual", "anim_miko")}

    # 源 glTF POSITION accessor 的精确原始身高（米）
    raw_j, raw_b = read_glb(base_info["absPath"])
    ymins = [raw_j["accessors"][p["attributes"]["POSITION"]]["min"][1] for m in raw_j["meshes"] for p in m["primitives"]]
    ymaxs = [raw_j["accessors"][p["attributes"]["POSITION"]]["max"][1] for m in raw_j["meshes"] for p in m["primitives"]]
    source_height = max(ymaxs) - min(ymins)
    scale_s = TARGET_HEIGHT / source_height

    with tempfile.TemporaryDirectory(prefix="miya_build_") as tmp:
        mid_glb = Path(tmp) / "miya_base_scaled.glb"
        cmd = [
            str(BLENDER), "--background", "--factory-startup", "--python", str(BLENDER_SCRIPT),
            "--", base_info["absPath"], str(mid_glb), f"{scale_s:.8f}",
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=300)
        (HERE / "miya_blender.log").write_text(proc.stdout + "\n--- STDERR ---\n" + proc.stderr, encoding="utf-8")
        if proc.returncode != 0 or not mid_glb.is_file():
            raise SystemExit(f"Blender 米娅中间体生成失败，见 miya_blender.log\n{proc.stdout[-2000:]}\n{proc.stderr[-2000:]}")

        bj, bb = mod.read_glb(mid_glb)
        hips_rest = find_hips_height(bj)
        # merge_character 内部对 J_Bip_C_Hips 乘 hips_height / 0.887；由于骨骼 rest 已整体缩放，
        # 目标 hipsHeight 即为缩放后 hips rest 高度，使源库髋高 0.878 精确落到新骨架髋高。
        mod.CLIPS = CLIP_SPEC
        cj, cb = mod.read_glb(base_info["absPath"])
        # 基体已由 Blender 导出（节点/网格/IBM 已缩放且去形态键），故直接以 bj/bb 为基底合并
        j, binc, skipped = mod.merge_character(bj, bb, hips_rest, libs)
        j.setdefault("asset", {})["generator"] = "build_miya.py (Blender scaled VRoid CC0 + anim_ual/anim_miko CC0)"
        mod.write_glb(OUT_GLB, j, binc)

    # 自验
    oj, ob = read_glb(OUT_GLB)
    names = [a["name"] for a in oj.get("animations", [])]
    expected = [c[2] for c in CLIP_SPEC]
    assert names == expected, f"clip 名不符: {names}"
    morphs = [p for m in oj["meshes"] for p in m["primitives"] if "targets" in p]
    assert not morphs and all("weights" not in m for m in oj["meshes"]), "仍有 morph targets"
    assert all("scale" not in n or all(abs(float(s) - 1.0) < 1e-4 for s in n["scale"]) for n in oj["nodes"]), "节点 scale 未归一"

    clips_meta = []
    for a in oj["animations"]:
        dur = 0.0
        for s in a["samplers"]:
            acc = oj["accessors"][s["input"]]
            bv = oj["bufferViews"][acc["bufferView"]]
            base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
            vals = struct.unpack_from("<" + "f" * acc["count"], ob, base)
            assert all(math.isfinite(v) for v in vals)
            dur = max(dur, max(vals))
        clips_meta.append({"name": a["name"], "duration": round(dur, 4), "channels": len(a["channels"])})

    bb_info = skinned_world_bbox(oj, ob)
    height = bb_info["height"]
    assert 1.10 <= height <= 1.30, f"蒙皮估算身高超范围: {height}"

    report = {
        "ok": True,
        "route": "Blender 5.1 网格局部顶点+骨骼 edit_bones rest 等比缩放（对象 scale 保持 1，等价 Apply Scale 且避免父子双缩放）→ 纯 Python merge_vroid_anim 合并 5 clip",
        "baseManifestKey": BASE_KEY,
        "baseFile": base_info["file"],
        "baseLicense": base_info["license"],
        "baseAuthor": base_info["author"],
        "baseSource": base_info["source"],
        "sourceHeightFromAccessor": round(source_height, 5),
        "scaleApplied": round(scale_s, 6),
        "targetHeight": TARGET_HEIGHT,
        "measuredSkinnedHeight": height,
        "skinnedBBoxGltfYUp": bb_info,
        "hipsRestHeight": round(hips_rest, 4),
        "hipsScaleFactorAppliedToAnim": round(hips_rest / 0.887, 6),
        "joints": len(oj["skins"][0]["joints"]) if oj.get("skins") else 0,
        "nodes": len(oj["nodes"]),
        "meshCount": len(oj["meshes"]),
        "triangles": sum(oj["accessors"][p["indices"]]["count"] // 3 for m in oj["meshes"] for p in m["primitives"] if "indices" in p),
        "morphTargets": 0,
        "clips": clips_meta,
        "skippedChannels": skipped,
        "animationCredits": [
            {"library": "anim_ual", "author": ual_info["author"], "source": ual_info["source"], "license": ual_info["license"]},
            {"library": "anim_miko", "author": miko_info["author"], "source": miko_info["source"], "license": miko_info["license"]},
        ],
        "bytes": OUT_GLB.stat().st_size,
    }
    (HERE / "miya_report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    md = f"""# 米娅 `miya.glb` 来源与许可

## 基体（CC0）

- majo manifest key：`{BASE_KEY}`（原文件 `{base_info['file']}`，manifest 标称许可 `{base_info['license']}`）。
- 选择理由：作者注明 `HairSample_Female` 女性身体，原身高约 1.535m，适合缩放为约 1.2m 的少女/娇小 NPC 米娅。
- 作者：{base_info['author']}
- 原始来源：{base_info['source']}
- 许可：[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)（公有领域，无需署名；此处保留来源备查）。

## 动画（全部 CC0，逐个经 `verify_majo_manifest.verify_key` 校验）

- `idle_loop` / `idle_fold_loop` / `walk_loop` / `talk_loop` ← `anim_ual`（{ual_info['author']}，{ual_info['license']}，来源：{ual_info['source']}）。
- `wave` ← `anim_miko`（{miko_info['author']}，{miko_info['license']}，来源：{miko_info['source']}）。

## 本项目离线修改

1. Blender 5.1 对顶点与骨骼 rest（edit_bones head/tail）做世界空间等比缩放（缩放比见 `miya_report.json`），
   骨骼 rest、蒙皮 inverse-bind 与顶点同步缩放，导出后所有节点 scale=1，蒙皮不会错位。
2. 删除全部形态键（morph targets）与基础自带动画，不写入 weights 动画通道。
3. 服装类材质（`cloth_*` / `NeckTowel`，严格排除 Face/Skin/Eye/Hair/Body）改为暖杏色与米黄色。
4. 按节点名映射挂入上述 5 个 CC0 clip 并重命名为 `{', '.join(expected)}`，
   `J_Bip_C_Hips` 平移按缩放后髋高 / 0.887 缩放。

生成脚本：`tools/experience/build_miya_blender.py`、`tools/experience/build_miya.py`。
"""
    (OUT_DIR / "CREDITS.md").write_text(md, encoding="utf-8")
    print(json.dumps({"miya": str(OUT_GLB), "bytes": OUT_GLB.stat().st_size, "height": height, "joints": report["joints"], "clips": clips_meta}, ensure_ascii=False))


if __name__ == "__main__":
    main()
