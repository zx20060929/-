#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 majo-no-tabitabi 的女主 Akari（char_akari_miko.glb）与共享人形动画库（anim_ual / anim_miko）
合并为独立的可运行主角 glb，并移植 majo 的女主姿态修正（heroineRotationTrack）。

用法：
  python merge_akari_anim.py [--src <majo-no-tabitabi/assets/models>]

输入（全部 CC0，默认源自 D:/game/A_Broom_Journey/majo-no-tabitabi/assets/models）：
  chars/char_akari_miko.glb（旅行魔女装，239 节点 / 201 骨骼 / 11 网格 / 15 材质，本体无动画）
  chars/anim_ual.glb（84 clip，Quaternius UAL）与 chars/anim_miko.glb（56 clip，原创）
输出：
  资源/角色/Akari/akari.glb（14 clip，前三个固定为 Idle / Walk / Run）

处理要点：
- 剥离 face 网格的 morph targets（78 个表情目标）并重排 accessors/bufferViews 回收体积；
- 按节点名把动画库通道重映射到角色节点，跳过角色不存在的节点；
- clip 重命名并保持固定顺序：Idle / Walk / Run 供查看器与旧测试取索引 0/1/2，
  其余 `_loop` 结尾者由引擎自动判定循环；
- 按 majo src/actors/heroine-motion.js 的 heroineRotationTrack 对
  J_Bip_[LRC]_(UpperLeg|LowerLeg|Foot|UpperArm|LowerArm|Shoulder|Hand|Chest|UpperChest)
  的旋转逐关键帧做对数角修正（按 clip 源名映射 idle/run/jump/land/cast 模式）；
- 仅把 J_Bip_C_Hips.position 轨道乘以 hipsHeight / 0.887（Akari 为 1.0，保留通用逻辑）。
零第三方依赖（纯 stdlib），输入为 glTF 2.0 binary。
"""
import argparse
import copy
import json
import math
import os
import re
import struct
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[4]
OUT_DIR = REPO_ROOT / "资源" / "角色" / "Akari"
DEFAULT_SRC = Path(os.environ.get("MAJO_MODELS_DIR", r"D:/game/A_Broom_Journey/majo-no-tabitabi/assets/models"))

CHAR_ID = "char_akari"
LIB_HIPS = 0.887

# (动画库 id, 库内 clip 名, 输出 clip 名)；顺序即输出动画数组顺序（前三个为 Idle / Walk / Run 契约）。
CLIPS = [
    ("anim_ual", "Idle_Loop", "Idle"),
    ("anim_ual", "Jog_Fwd_Loop", "Walk"),
    ("anim_ual", "Sprint_Loop", "Run"),
    ("anim_ual", "Jump_Start", "jump_start"),
    ("anim_ual", "Jump_Loop", "jump_loop"),
    ("anim_ual", "NinjaJump_Land", "land"),
    ("anim_ual", "Hit_Chest", "hit"),
    ("anim_ual", "Death01", "death"),
    ("anim_miko", "Cast_Fire", "cast_fire"),
    ("anim_miko", "Cast_Water", "cast_water"),
    ("anim_miko", "Cast_Wind", "cast_wind"),
    ("anim_miko", "Charge_Loop", "charge_loop"),
    ("anim_miko", "Charge_Release", "charge_release"),
    ("anim_miko", "Idle_Fidget_A", "idle_fidget"),
]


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


# ---------------------------------------------------------------------------
# 女主姿态修正（移植自 majo src/actors/heroine-motion.js heroineRotationTrack）
# ---------------------------------------------------------------------------
DEG = 180.0 / math.pi
POSE_BONE = re.compile(r"^J_Bip_([LRC])_(UpperLeg|LowerLeg|Foot|UpperArm|LowerArm|Shoulder|Hand|Chest|UpperChest)$")


def mode_of(name):
    if name == "Idle_Loop":
        return "idle"
    if name in ("Jog_Fwd_Loop", "Sprint_Loop", "Walk_Loop", "Walk_Formal_Loop"):
        return "run" if name in ("Jog_Fwd_Loop", "Sprint_Loop") else "walk"
    if name in ("Jump_Start", "Jump_Loop", "NinjaJump_Start", "NinjaJump_Idle_Loop", "NinjaJump_Loop"):
        return "jump"
    if name in ("Jump_Land", "NinjaJump_Land"):
        return "land"
    if name.startswith("Cast_"):
        return "cast"
    return None


def beyond(angle, start, factor):
    sign = 1.0 if angle >= 0 else -1.0
    return sign * (min(abs(angle), start) + max(0.0, abs(angle) - start) * factor)


def lerp(a, b, t):
    return a + (b - a) * t


def pose(mode, joint, side, x, y, z):
    """返回修正后的对数旋转向量；None 表示该关节在该模式下不改。"""
    if mode == "jump":
        if joint == "UpperLeg":
            return [beyond(x - 16, 34, 0.3), y * 0.5, beyond(z, 5, 0.22)]
        if joint == "LowerLeg":
            return [beyond(x, 35, 0.53), y * 0.3, z * 0.3]
        if joint == "Foot":
            return [x * 0.9, y * 0.72, z * 0.70]
        if joint == "UpperArm":
            return [x * 0.90, y * 0.88, lerp(z, -side * 74, 0.82)]
        if joint == "Hand":
            return [x * 0.75, y * 0.70, z * 0.73]
        if joint in ("Chest", "UpperChest"):
            return [x * 0.76, y * 0.88, z * 0.9]
    if mode == "land":
        if joint in ("Chest", "UpperChest"):
            return [x * 0.65, y * 0.85, z * 0.85]
        if joint == "UpperArm":
            return [x * 0.90, y * 0.88, lerp(z, -side * 70, 0.5)]
        if joint == "Hand":
            return [x * 0.75, y * 0.70, z * 0.73]
    if mode == "cast":
        if joint == "UpperArm":
            return [x + (13 if side < 0 else 5), y * 0.95, z + (5 if side < 0 else -4)]
        if joint == "Hand":
            return [x * 0.81, y * 0.86, z * 0.76]
        if joint == "Shoulder":
            return [x * 0.91, y * 0.90, z * 0.84]
        if joint == "UpperChest":
            return [x * 0.94, y * 0.94, z * 0.90]
    if mode in ("idle", "walk", "run"):
        if mode == "run" and joint == "LowerLeg":
            return [beyond(x, 88, 0.64), y, z]
        if joint in ("Chest", "UpperChest"):
            return [x * (0.72 if mode == "run" else 0.76), y * (0.72 if mode == "run" else 0.86), z * 0.82]
        if joint == "Shoulder":
            return [x * 0.82, y * 0.77, z * 0.78]
        if joint == "Hand":
            return [x * 0.78, y * 0.70, z * 0.68]
        if joint == "UpperArm":
            target = 60.0 if mode == "run" else 66.0
            strength = 0.29 if mode == "run" else 0.16
            return [x * 0.96, y * 0.97, lerp(z, -side * target, strength)]
        if joint == "LowerArm":
            return [x * 0.96, y * (0.93 if mode == "run" else 0.85), z * 0.95]
    return None


def heroine_rotation_track(clip_name, bone_name, source):
    """返回修正后的四元数数组；None 表示不改。source 为 glTF 顺序 (x,y,z,w)*n 的 float 列表。"""
    mode = mode_of(clip_name)
    m = POSE_BONE.match(bone_name)
    if not mode or not m or not source or len(source) % 4:
        return None
    side = 1.0 if m.group(1) == "L" else (-1.0 if m.group(1) == "R" else 0.0)
    joint = m.group(2)
    if pose(mode, joint, side, 0.0, 0.0, 0.0) is None:
        return None
    output = [0.0] * len(source)
    for i in range(0, len(source), 4):
        sign = -1.0 if source[i + 3] < 0 else 1.0
        x = source[i] * sign
        y = source[i + 1] * sign
        z = source[i + 2] * sign
        w = source[i + 3] * sign
        length = math.sqrt(x * x + y * y + z * z)
        t = 2.0 * math.atan2(length, w)
        c = (t * DEG / length) if length > 1e-8 else (2.0 * DEG)
        v = [x * c, y * c, z * c]
        target = pose(mode, joint, side, v[0], v[1], v[2])
        fade = min(1.0, max(0.0, (math.pi - t) / 0.34))
        q = [lerp(v[k], target[k], fade) / DEG for k in range(3)]
        theta = math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2])
        f = ((math.sin(theta / 2.0) / theta) if theta > 1e-8 else 0.5) * sign
        output[i] = q[0] * f
        output[i + 1] = q[1] * f
        output[i + 2] = q[2] * f
        output[i + 3] = math.cos(theta / 2.0) * sign
    return output


def apply_rotation_correction(dst_j, dst_bin, acc_idx, src_clip_name, bone_name):
    """就地把一个已追加的旋转 accessor 的关键帧替换为 majo 女主姿态修正后的值。"""
    acc = dst_j["accessors"][acc_idx]
    if acc.get("componentType") != 5126 or acc.get("type") != "VEC4":
        raise SystemExit(f"rotation accessor {acc_idx} is not float VEC4")
    bv = dst_j["bufferViews"][acc["bufferView"]]
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    n = acc["count"] * 4
    values = list(struct.unpack_from("<" + "f" * n, dst_bin, base))
    fixed = heroine_rotation_track(src_clip_name, bone_name, values)
    if fixed is None:
        return False
    struct.pack_into("<" + "f" * n, dst_bin, base, *fixed)
    return True


def merge_akari(char_j, char_bin, hips_height, libs):
    j, binc = compact_character(char_j, char_bin)
    node_index = {}
    for i, n in enumerate(j.get("nodes", [])):
        if n.get("name"):
            node_index.setdefault(n["name"], i)
    k = hips_height / LIB_HIPS
    anims = []
    skipped = 0
    corrected = 0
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
            if path == "rotation" and nm and apply_rotation_correction(j, binc, out_idx, clip_name, nm):
                corrected += 1
            anim["samplers"].append({
                "input": in_idx,
                "output": out_idx,
                "interpolation": s.get("interpolation", "LINEAR"),
            })
            anim["channels"].append({
                "sampler": len(anim["samplers"]) - 1,
                "target": {"node": ci, "path": path},
            })
        if not anim["channels"]:
            raise SystemExit(f"clip '{clip_name}' has no matching channels")
        anims.append(anim)
    j["animations"] = anims
    return j, binc, skipped, corrected


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default=str(DEFAULT_SRC))
    args = ap.parse_args()
    src = Path(args.src)
    assets_dir = src.parent   # manifest 的 file 字段相对 assets/ 目录
    manifest = json.loads((assets_dir / "manifest.json").read_text(encoding="utf-8"))
    libs = {}
    for lib_id in ("anim_ual", "anim_miko"):
        libs[lib_id] = read_glb(assets_dir / manifest[lib_id]["file"])
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    entry = manifest[CHAR_ID]
    cj, cb = read_glb(assets_dir / entry["file"])
    hips = float(entry.get("hipsHeight", LIB_HIPS))
    j, b, skipped, corrected = merge_akari(cj, cb, hips, libs)
    j.setdefault("asset", {})["generator"] = "merge_akari_anim.py (Akari majo CC0 + anim_ual/anim_miko CC0)"
    out_path = OUT_DIR / "akari.glb"
    write_glb(out_path, j, b)
    print(f"akari <- {Path(entry['file']).name} hips={hips:.3f} joints={len(j['skins'][0]['joints'])} "
          f"clips={len(j['animations'])} skippedChannels={skipped} poseCorrected={corrected} "
          f"size={out_path.stat().st_size / 1024.0:.0f} KB")
    print("clips: " + ", ".join(a["name"] for a in j["animations"]))
    print(f"-> {out_path}")


if __name__ == "__main__":
    main()
