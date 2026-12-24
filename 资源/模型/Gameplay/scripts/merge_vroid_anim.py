#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 majo-no-tabitabi 的 VRoid 村民与共享人形动画库（anim_ual / anim_miko）合并为独立 glb。

用法：
  python merge_vroid_anim.py [--src <majo-no-tabitabi 仓库>] [--only chief]

输入（全部 CC0，默认源自 D:/game/A_Broom_Journey/majo-no-tabitabi/assets/models）：
  chars/char_*_v2.glb（VRoid 角色，本体无动画）
  chars/anim_ual.glb（84 clip，Quaternius UAL）与 chars/anim_miko.glb（56 clip，原创）
输出：
  资源/模型/Gameplay/villagers/{chief,miller,wheelwright,keeper,shepherd,merchant1}.glb

处理要点：
- 删除角色 face 网格的 morph targets 并重排 accessors/bufferViews，回收约 1.5MB/角色的体积；
- 按节点名把动画库通道重映射到角色节点，按需追加 accessor / bufferView 到角色 BIN；
- clip 重命名为小写 `_loop` 后缀（引擎以 `_loop` 判循环）；
- 仅把 `J_Bip_C_Hips.position` 轨道乘以 hipsHeight / 0.887（与 majo 的 rig.js 重定向一致）。
零第三方依赖（纯 stdlib），输入为 glTF 2.0 binary。
"""
import argparse
import copy
import json
import os
import struct
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[4]
OUT_DIR = REPO_ROOT / "资源" / "模型" / "Gameplay" / "villagers"
DEFAULT_SRC = Path(os.environ.get("MAJO_MODELS_DIR", r"D:/game/A_Broom_Journey/majo-no-tabitabi/assets/models"))

# (输出名, majo manifest 角色 id)
NPCS = [
    ("chief", "char_town_a"),
    ("miller", "char_villager_b"),
    ("wheelwright", "char_villager_c"),
    ("keeper", "char_granny"),
    ("shepherd", "char_villager_a"),
    ("merchant1", "char_town_b"),
]

# (动画库 id, 库内 clip 名, 输出 clip 名)
CLIPS = [
    ("anim_ual", "Idle_Loop", "idle_loop"),
    ("anim_ual", "Idle_FoldArms_Loop", "idle_fold_loop"),
    ("anim_ual", "Idle_Lantern_Loop", "idle_lantern_loop"),
    ("anim_ual", "Walk_Loop", "walk_loop"),
    ("anim_ual", "Idle_Talking_Loop", "talk_loop"),
    ("anim_miko", "Wave", "wave"),
]

LIB_HIPS = 0.887


def read_glb(path):
    data = Path(path).read_bytes()
    magic, version, length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        raise SystemExit(f"not a glTF 2.0 binary: {path}")
    off = 12
    j = None
    binc = bytearray()
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        chunk = data[off + 8: off + 8 + clen]
        if ctype == 0x4E4F534A:
            j = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            binc = bytearray(chunk)
        off += 8 + clen
    if j is None:
        raise SystemExit(f"glb has no JSON chunk: {path}")
    return j, binc


def write_glb(path, j, binc):
    while len(binc) % 4:
        binc.append(0)
    j = dict(j)
    j["buffers"] = [{"byteLength": len(binc)}]
    s = json.dumps(j, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    while len(s) % 4:
        s += b" "
    total = 12 + 8 + len(s) + 8 + len(binc)
    out = bytearray()
    out += struct.pack("<4sII", b"glTF", 2, total)
    out += struct.pack("<II", len(s), 0x4E4F534A) + s
    out += struct.pack("<II", len(binc), 0x004E4942) + binc
    Path(path).write_bytes(out)


COMP = {5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def accessor_bytes(j, binc, ai):
    acc = j["accessors"][ai]
    if "sparse" in acc:
        raise SystemExit(f"sparse accessor {ai} not supported")
    bv = j["bufferViews"][acc["bufferView"]]
    fmt, sz = COMP[acc["componentType"]]
    ncomp = NCOMP[acc["type"]]
    stride = bv.get("byteStride") or sz * ncomp
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    nbytes = sz * ncomp
    if stride == nbytes:
        return bytes(binc[base: base + acc["count"] * nbytes])
    out = bytearray()
    for i in range(acc["count"]):
        out += binc[base + i * stride: base + i * stride + nbytes]
    return bytes(out)


def compact_character(src_j, src_bin):
    """删除 morph targets，重排 accessors/bufferViews（只保留被引用者），回收体积。"""
    j = copy.deepcopy(src_j)
    used_acc = []

    def mark(i):
        if i is not None:
            used_acc.append(i)

    for mesh in j.get("meshes", []):
        mesh.pop("weights", None)
        for prim in mesh.get("primitives", []):
            for v in prim.get("attributes", {}).values():
                mark(v)
            mark(prim.get("indices"))
            prim.pop("targets", None)
            ex = prim.get("extras")
            if isinstance(ex, dict):
                ex.pop("targetNames", None)
                if not ex:
                    prim.pop("extras", None)
    for sk in j.get("skins", []):
        mark(sk.get("inverseBindMatrices"))

    used_bv = set()
    for ai in used_acc:
        acc = j["accessors"][ai]
        if "sparse" in acc:
            raise SystemExit(f"sparse accessor {ai} not supported")
        bv = acc.get("bufferView")
        if bv is not None:
            used_bv.add(bv)
    for im in j.get("images", []):
        bv = im.get("bufferView")
        if bv is not None:
            used_bv.add(bv)

    acc_map = {}
    new_acc = []
    for old in sorted(set(used_acc)):
        acc_map[old] = len(new_acc)
        new_acc.append(copy.deepcopy(j["accessors"][old]))
    bv_map = {}
    new_bv = []
    new_bin = bytearray()
    for old in sorted(used_bv):
        bv = j["bufferViews"][old]
        start = bv.get("byteOffset", 0)
        chunk = src_bin[start: start + bv["byteLength"]]
        while len(new_bin) % 4:
            new_bin.append(0)
        nb = {"buffer": 0, "byteOffset": len(new_bin), "byteLength": len(chunk)}
        for k in ("byteStride", "target"):
            if k in bv:
                nb[k] = bv[k]
        new_bin += chunk
        bv_map[old] = len(new_bv)
        new_bv.append(nb)

    for acc in new_acc:
        bv = acc.get("bufferView")
        if bv is not None:
            acc["bufferView"] = bv_map[bv]
    for mesh in j["meshes"]:
        for prim in mesh.get("primitives", []):
            prim["attributes"] = {k: acc_map[v] for k, v in prim["attributes"].items()}
            if "indices" in prim:
                prim["indices"] = acc_map[prim["indices"]]
    for sk in j.get("skins", []):
        if "inverseBindMatrices" in sk:
            sk["inverseBindMatrices"] = acc_map[sk["inverseBindMatrices"]]
    for im in j.get("images", []):
        if "bufferView" in im:
            im["bufferView"] = bv_map[im["bufferView"]]
    j["accessors"] = new_acc
    j["bufferViews"] = new_bv
    return j, new_bin


def append_accessor(dst_j, dst_bin, src_j, src_bin, ai, scale=None):
    acc = copy.deepcopy(src_j["accessors"][ai])
    if "sparse" in acc:
        raise SystemExit(f"sparse accessor {ai} not supported")
    data = bytearray(accessor_bytes(src_j, src_bin, ai))
    if scale is not None:
        if acc["componentType"] != 5126 or acc["type"] != "VEC3":
            raise SystemExit(f"hips translation accessor {ai} is not float VEC3")
        vals = list(struct.unpack("<" + "f" * (len(data) // 4), data))
        for i in range(0, len(vals), 3):
            vals[i] *= scale
            vals[i + 1] *= scale
            vals[i + 2] *= scale
        data = bytearray(struct.pack("<" + "f" * len(vals), *vals))
        for key in ("min", "max"):
            if key in acc:
                acc[key] = [v * scale for v in acc[key]]
    while len(dst_bin) % 4:
        dst_bin.append(0)
    bv_idx = len(dst_j["bufferViews"])
    dst_j["bufferViews"].append({"buffer": 0, "byteOffset": len(dst_bin), "byteLength": len(data)})
    dst_bin += data
    acc["bufferView"] = bv_idx
    acc.pop("byteOffset", None)
    acc_idx = len(dst_j["accessors"])
    dst_j["accessors"].append(acc)
    return acc_idx


def merge_character(char_j, char_bin, hips_height, libs):
    j, binc = compact_character(char_j, char_bin)
    node_index = {}
    for i, n in enumerate(j.get("nodes", [])):
        if n.get("name"):
            node_index.setdefault(n["name"], i)
    k = hips_height / LIB_HIPS
    anims = []
    skipped = 0
    for lib_id, clip_name, out_name in CLIPS:
        lj, lbin = libs[lib_id]
        idx = next((i for i, a in enumerate(lj.get("animations", [])) if a.get("name") == clip_name), -1)
        if idx < 0:
            raise SystemExit(f"clip '{clip_name}' not found in {lib_id}")
        src = lj["animations"][idx]
        anim = {"name": out_name, "channels": [], "samplers": []}
        for ch in src["channels"]:
            tgt = ch["target"]
            node = lj["nodes"][tgt["node"]]
            nm = node.get("name")
            path = tgt["path"]
            if path == "weights":
                continue
            ci = node_index.get(nm)
            if ci is None:
                skipped += 1
                continue
            s = src["samplers"][ch["sampler"]]
            scale = k if (nm == "J_Bip_C_Hips" and path == "translation") else None
            in_idx = append_accessor(j, binc, lj, lbin, s["input"])
            out_idx = append_accessor(j, binc, lj, lbin, s["output"], scale=scale)
            anim["samplers"].append({
                "input": in_idx,
                "output": out_idx,
                "interpolation": s.get("interpolation", "LINEAR"),
            })
            anim["channels"].append({
                "sampler": len(anim["samplers"]) - 1,
                "target": {"node": ci, "path": path},
            })
        if anim["channels"]:
            anims.append(anim)
    j["animations"] = anims
    return j, binc, skipped


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default=str(DEFAULT_SRC))
    ap.add_argument("--only", default="", help="只生成指定 NPC（输出名）")
    args = ap.parse_args()
    src = Path(args.src)
    assets_dir = src.parent   # manifest 的 file 字段相对 assets/ 目录
    manifest = json.loads((assets_dir / "manifest.json").read_text(encoding="utf-8"))
    libs = {}
    for lib_id in ("anim_ual", "anim_miko"):
        libs[lib_id] = read_glb(assets_dir / manifest[lib_id]["file"])
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    total = 0
    for out_name, char_id in NPCS:
        if args.only and args.only != out_name:
            continue
        entry = manifest[char_id]
        cj, cb = read_glb(assets_dir / entry["file"])
        hips = float(entry.get("hipsHeight", LIB_HIPS))
        j, b, skipped = merge_character(cj, cb, hips, libs)
        j.setdefault("asset", {})["generator"] = "merge_vroid_anim.py (VRoid CC0 + anim_ual/anim_miko CC0)"
        out_path = OUT_DIR / f"{out_name}.glb"
        write_glb(out_path, j, b)
        total += out_path.stat().st_size
        print(f"{out_name:12s} <- {Path(entry['file']).name:24s} hips={hips:.3f} clips={len(j['animations'])} "
              f"skippedChannels={skipped} size={out_path.stat().st_size / 1024.0:.0f} KB")
    print(f"done: {total / 1024.0 / 1024.0:.1f} MB -> {OUT_DIR}")


if __name__ == "__main__":
    main()
