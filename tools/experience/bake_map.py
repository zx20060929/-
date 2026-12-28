#!/usr/bin/env python3
"""离线烘焙羊皮纸风格外景导航图 `资源/界面/map_outdoor.png`（1024×1024 RGB，北向上）。

- 16-bit 高度图（row 0 = 北 y=+150，col 0 = 西 x=-150）+ hillshade + 高度/坡度羊皮纸色带；
- 独立解析冻结 `terrain_preview.glb` 的 POSITION / COLOR_0（normalized uint16/float），
  用 `r > 1.25*g and g > 1.2*b` 提取沙色道路格，不修改原资产或 majo_lib.py；
- 河道按 `terrain_meta.json` 的 `river.centerline` 与 `width_range` 绘制；
- 三建筑（圆标）与三堡垒（菱形）从 `scenes.json` outdoor doors 解析映射，并与 terrain_meta 地标核对；
- 内框、右上罗盘玫瑰（N 朝上）、比例尺；坐标 u=(x+150)/300、v=(150-y)/300（v=0 在北端）。
"""
from __future__ import annotations

import json
import math
import random
import struct
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
TERRAIN_DIR = REPO / "资源" / "模型" / "ThreeTowers" / "terrain"
PREVIEW_GLB = REPO / "资源" / "模型" / "ThreeTowers" / "export" / "terrain_preview.glb"
SCENES_JSON = REPO / "资源" / "玩法数据" / "scenes.json"
OUT_PNG = REPO / "资源" / "界面" / "map_outdoor.png"
REPORT_JSON = HERE / "map_report.json"

W = H = 1024
XMIN = XMAX_INV = -150.0  # u = (x - xmin) / 300
SIZE_M = 300.0

# scenes.json 的 doors[].to → terrain_meta 地标 id（门所属建筑/堡垒）
DOOR_TO_LANDMARK = {
    "scene_windmill": ("windmill", "building", "风", (46, 136, 124)),
    "scene_watermill": ("watermill", "building", "水", (58, 112, 178)),
    "scene_beacon": ("beacon", "building", "火", (205, 98, 42)),
    "scene_wind_outpost": ("windwatch", "fort", "哨", (124, 92, 156)),
    "scene_tide_fort": ("tidegate", "fort", "潮", (42, 118, 148)),
    "scene_cinder_ridge": ("emberhold", "fort", "烬", (176, 66, 48)),
}


def read_glb_json_bin(path: Path):
    data = path.read_bytes()
    jl, jt = struct.unpack_from("<II", data, 12)
    assert jt == 0x4E4F534A
    j = json.loads(data[20:20 + jl])
    boff = 20 + jl
    bl, bt = struct.unpack_from("<II", data, boff)
    assert bt == 0x004E4942
    return j, data[boff + 8: boff + 8 + bl]


def read_accessor(j, b, ai):
    acc = j["accessors"][ai]
    bv = j["bufferViews"][acc["bufferView"]]
    ncomp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
    fmt, sz = {5121: ("B", 1), 5123: ("H", 2), 5126: ("f", 4)}[acc["componentType"]]
    stride = bv.get("byteStride") or sz * ncomp
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    norm = acc.get("normalized", False)
    scale = 65535.0 if (norm and acc["componentType"] == 5123) else (255.0 if norm else 1.0)
    out = []
    for i in range(acc["count"]):
        vals = struct.unpack_from("<" + fmt * ncomp, b, base + i * stride)
        out.append(tuple(v / scale for v in vals) if norm else vals)
    return out


def load_road_cells_from_preview() -> set[tuple[int, int]]:
    """独立实现：从 terrain_preview.glb 顶点色提取沙色道路格（引擎世界 XY 整数格）。"""
    j, b = read_glb_json_bin(PREVIEW_GLB)
    prims = [p for m in j["meshes"] for p in m["primitives"]]
    cells: set[tuple[int, int]] = set()
    for p in prims:
        if "COLOR_0" not in p["attributes"]:
            continue
        pos = read_accessor(j, b, p["attributes"]["POSITION"])
        col = read_accessor(j, b, p["attributes"]["COLOR_0"])
        for pt, c in zip(pos, col, strict=True):
            r, g, bl = c[0], c[1], c[2]
            if r > 1.25 * g and g > 1.2 * bl:
                # glTF (x, y, z) → 引擎 (x, -z, y)
                ex, ey = pt[0], -pt[2]
                if XMIN <= ex < 150.0 and XMIN <= ey < 150.0:
                    cells.add((math.floor(ex), math.floor(ey)))
    return cells


def world_to_px(x: float, y: float) -> tuple[float, float]:
    u = (x - XMIN) / SIZE_M
    v = (150.0 - y) / SIZE_M
    return (u * W, v * H)


def load_font(size: int, bold=False):
    candidates = [
        "C:/Windows/Fonts/msyhbd.ttc" if bold else "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simhei.ttf",
    ]
    for p in candidates:
        if Path(p).is_file():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def main():
    meta = json.loads((TERRAIN_DIR / "terrain_meta.json").read_text(encoding="utf-8"))
    hm = meta["height_map"]
    bounds = meta["bounds"]
    assert (bounds["xmin"], bounds["xmax"], bounds["ymin"], bounds["ymax"]) == (-150.0, 150.0, -150.0, 150.0)
    zmin, zmax = float(hm["zmin"]), float(hm["zmax"])
    zspan = zmax - zmin

    him = Image.open(TERRAIN_DIR / hm["file"])
    assert him.mode == "I;16" or him.mode.startswith("I"), him.mode
    hw, hh = him.size
    assert (hw, hh) == (hm["width"], hm["height"])
    # 采样到 1024×1024：像素 (i,j) 对应世界 x=-150+(i+0.5)*300/1024，y=150-(j+0.5)*300/1024
    src_px = struct.unpack("<" + "H" * (hw * hh), him.tobytes())
    grid = [[0.0] * W for _ in range(H)]
    cell_m = SIZE_M / W
    for j in range(H):
        sy = min(hh - 1, int((j + 0.5) * hh / H))
        row = grid[j]
        for i in range(W):
            sx = min(hw - 1, int((i + 0.5) * hw / W))
            row[i] = zmin + (src_px[sy * hw + sx] / 65535.0) * zspan

    # 坡向阴影光源：西北偏上（世界向量：西 -x、北 +y、天 +z）
    lx, ly, lz = -0.55, 0.62, 0.56
    lnorm = math.sqrt(lx * lx + ly * ly + lz * lz)
    lx, ly, lz = lx / lnorm, ly / lnorm, lz / lnorm

    # 低频羊皮纸斑驳（小随机图上采样，PNG 高压缩率）
    rng = random.Random(202612)
    blotch_small = Image.new("L", (64, 64))
    blotch_small.putdata([rng.randint(0, 255) for _ in range(64 * 64)])
    blotch = blotch_small.resize((W, H), Image.Resampling.BICUBIC).tobytes()

    # 色带：苔绿 / 麦黄 / 岩棕 / 高处浅灰褐，再与羊皮纸暖底混合
    moss = (112, 138, 88)
    wheat = (182, 170, 106)
    rock = (142, 118, 88)
    high = (202, 193, 174)
    parchment = (238, 225, 192)

    out_bytes = bytearray(W * H * 3)
    for j in range(H):
        row = grid[j]
        row_up = grid[max(0, j - 1)]
        row_dn = grid[min(H - 1, j + 1)]
        edge_y = min(j, H - 1 - j)
        for i in range(W):
            z = row[i]
            dz_dx = (row[min(W - 1, i + 1)] - row[max(0, i - 1)]) / (2 * cell_m)
            # row 向下即向南，故世界 y 方向导数取负
            dz_dy = (row_up[i] - row_dn[i]) / (2 * cell_m)
            nx, ny, nz = -dz_dx, -dz_dy, 1.0
            nl = math.sqrt(nx * nx + ny * ny + nz * nz)
            shade = max(0.0, (nx * lx + ny * ly + nz * lz) / nl)
            slope = math.sqrt(dz_dx * dz_dx + dz_dy * dz_dy)

            if z < 14.0:
                t = max(0.0, min(1.0, (z - 2.0) / 12.0))
                base = tuple(moss[k] * (1 - t) + wheat[k] * t for k in range(3))
            elif z < 36.0:
                t = (z - 14.0) / 22.0
                base = tuple(wheat[k] * (1 - t) + rock[k] * t for k in range(3))
            else:
                t = min(1.0, (z - 36.0) / 28.0)
                base = tuple(rock[k] * (1 - t) + high[k] * t for k in range(3))
            # 陡坡岩石化
            if slope > 0.65:
                rs = min(1.0, (slope - 0.65) / 0.7)
                base = tuple(base[k] * (1 - rs) + rock[k] * rs for k in range(3))

            ew = max(0.0, min(1.0, min(i, W - 1 - i, edge_y) / 20.0))
            hill = (0.58 + 0.62 * shade) * ew + 1.0 * (1.0 - ew)
            paper_mix = 0.40  # 保持羊皮纸手绘淡彩感
            blot = (blotch[j * W + i] - 127.5) / 127.5 * 5.0
            ob = (j * W + i) * 3
            for k in range(3):
                v = base[k] * hill * (1.0 - paper_mix) + parchment[k] * paper_mix
                out_bytes[ob + k] = int(max(0, min(255, v + blot)))

    out_img = Image.frombytes("RGB", (W, H), bytes(out_bytes)).filter(ImageFilter.GaussianBlur(radius=0.45))
    draw = ImageDraw.Draw(out_img)

    # 道路（来自 terrain_preview.glb 顶点色格）：先画稍深描边，再画沙色路面
    road_cells = load_road_cells_from_preview()
    px_per_m = W / SIZE_M
    for gx, gy in sorted(road_cells):
        cx = (gx + 0.5 - XMIN) * px_per_m
        cy = (150.0 - (gy + 0.5)) * px_per_m
        r = 1.75
        draw.rectangle([cx - r, cy - r, cx + r, cy + r], fill=(202, 174, 118))
    # 叠加 terrain_meta 道路中心线让道路更连贯（细沙土线）
    for rd in meta.get("roads", []):
        pts = [world_to_px(p[0], p[1]) for p in rd["points"]]
        if len(pts) >= 2:
            draw.line(pts, fill=(214, 188, 134), width=5)
            draw.line(pts, fill=(226, 202, 152), width=3)

    # 河道（半透明叠加蓝色）
    river_overlay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(river_overlay)
    river_pts = [world_to_px(p[0], p[1]) for p in meta["river"]["centerline"]]
    wmin, wmax = meta["river"]["width_range"]
    river_w = max(8, int(((wmin + wmax) * 0.5 + 2.0) * px_per_m))
    rd.line(river_pts, fill=(44, 98, 142, 210), width=river_w + 4)
    rd.line(river_pts, fill=(74, 142, 188, 235), width=river_w)
    rd.line(river_pts, fill=(122, 184, 216, 150), width=max(2, river_w // 4))
    out_img = Image.alpha_composite(out_img.convert("RGBA"), river_overlay).convert("RGB")
    draw = ImageDraw.Draw(out_img)

    # 解析 scenes.json 地标（doors → 地标映射 + 位置与 terrain_meta 交叉核对）
    scenes = json.loads(SCENES_JSON.read_text(encoding="utf-8"))
    outdoor = next(s for s in scenes["scenes"] if s["id"] == "outdoor")
    landmarks = {lm["id"]: lm for lm in meta["landmarks"]}
    markers = []
    for door in outdoor.get("doors", []):
        to_id = door.get("to")
        if to_id not in DOOR_TO_LANDMARK:
            continue
        lm_id, kind, glyph, color = DOOR_TO_LANDMARK[to_id]
        lm = landmarks[lm_id]
        mx, my = float(lm["x"]), float(lm["y"])
        markers.append({
            "doorId": door["id"],
            "anchor": door["anchor"],
            "to": to_id,
            "landmarkId": lm_id,
            "name": lm["name"],
            "kind": kind,
            "glyph": glyph,
            "color": color,
            "x": mx,
            "y": my,
        })
    assert len(markers) == 6, f"预期 6 个地标（三建筑三堡垒），实得 {len(markers)}"

    f_title = load_font(26, bold=True)
    f_label = load_font(18, bold=True)
    f_glyph = load_font(18, bold=True)
    f_small = load_font(14, bold=False)
    f_compass = load_font(26, bold=True)

    ink = (64, 44, 28)
    halo = (244, 233, 205)

    # 村庄标记（小方屋图标）
    vil = landmarks["village"]
    vx, vy = world_to_px(vil["x"], vil["y"])
    draw.rectangle([vx - 9, vy - 5, vx + 9, vy + 9], fill=(246, 236, 212), outline=ink, width=2)
    draw.polygon([(vx - 12, vy - 4), (vx, vy - 15), (vx + 12, vy - 4)], fill=(166, 78, 48), outline=ink)
    draw.text((vx + 14, vy - 10), "麦溪村", font=f_label, fill=ink, stroke_width=3, stroke_fill=halo)

    # 三建筑圆标 + 三堡垒菱形标（按 y 排序避免上方标签被遮挡，文字加羊皮纸色描边）
    for mk in sorted(markers, key=lambda m: m["y"], reverse=True):
        cx, cy = world_to_px(mk["x"], mk["y"])
        col = mk["color"]
        if mk["kind"] == "building":
            r = 15
            draw.ellipse([cx - r - 3, cy - r - 3, cx + r + 3, cy + r + 3], fill=halo, outline=ink, width=2)
            draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=col, outline=(255, 250, 236), width=2)
        else:
            r = 20
            pts = [(cx, cy - r - 3), (cx + r + 3, cy), (cx, cy + r + 3), (cx - r - 3, cy)]
            draw.polygon(pts, fill=halo, outline=ink)
            r = 16
            pts = [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]
            draw.polygon(pts, fill=col, outline=(255, 250, 236))
            draw.line(pts + [pts[0]], fill=ink, width=2)
        # 符号字居中
        gb = draw.textbbox((0, 0), mk["glyph"], font=f_glyph)
        gw, gh = gb[2] - gb[0], gb[3] - gb[1]
        draw.text((cx - gw / 2 - gb[0], cy - gh / 2 - gb[1]), mk["glyph"], font=f_glyph, fill=(255, 252, 240))
        # 中文地名（清理括号说明，标签放标记下方居中）
        short_name = mk["name"].split("（")[0]
        tb = draw.textbbox((0, 0), short_name, font=f_label)
        tw = tb[2] - tb[0]
        ly0 = cy + (22 if mk["kind"] == "building" else 26)
        draw.text((cx - tw / 2 - tb[0], ly0 - tb[1]), short_name, font=f_label, fill=ink, stroke_width=3, stroke_fill=halo)

    # 顶部标题签
    title = "三塔之村 · 外景导览图"
    tb = draw.textbbox((0, 0), title, font=f_title)
    tw = tb[2] - tb[0]
    tx0 = (W - tw) / 2
    draw.rounded_rectangle([tx0 - 22, 28, tx0 + tw + 22, 74], radius=10, fill=(243, 230, 198), outline=(112, 84, 48), width=2)
    draw.text((tx0 - tb[0], 36 - tb[1]), title, font=f_title, fill=ink)

    # 右上罗盘玫瑰（N 严格朝上）
    ccx, ccy = 918, 128
    draw.ellipse([ccx - 56, ccy - 56, ccx + 56, ccy + 56], fill=(242, 230, 200), outline=ink, width=3)
    draw.ellipse([ccx - 46, ccy - 46, ccx + 46, ccy + 46], outline=(130, 98, 58), width=1)
    for ang_deg, length, wd in ((0, 44, 9), (180, 40, 8), (90, 34, 7), (270, 34, 7)):
        a = math.radians(ang_deg)  # 0 = 北（屏幕上方）
        tip = (ccx + math.sin(a) * length, ccy - math.cos(a) * length)
        left = (ccx + math.sin(a - 0.42) * wd * 1.4, ccy - math.cos(a - 0.42) * wd * 1.4)
        right = (ccx + math.sin(a + 0.42) * wd * 1.4, ccy - math.cos(a + 0.42) * wd * 1.4)
        draw.polygon([(ccx, ccy), tip, left], fill=ink)
        draw.polygon([(ccx, ccy), tip, right], fill=(214, 196, 152), outline=ink)
    for ang_deg in (45, 135, 225, 315):
        a = math.radians(ang_deg)
        tip = (ccx + math.sin(a) * 24, ccy - math.cos(a) * 24)
        draw.line([(ccx, ccy), tip], fill=(110, 84, 52), width=2)
    draw.ellipse([ccx - 5, ccy - 5, ccx + 5, ccy + 5], fill=(178, 56, 40), outline=ink)
    draw.text((ccx - 10, ccy - 86), "N", font=f_compass, fill=(168, 42, 30), stroke_width=2, stroke_fill=halo)
    draw.text((ccx - 9, ccy - 49), "北", font=f_small, fill=ink)

    # 比例尺（50m，4 格交替）
    sb_x, sb_y = 76, 936
    total_m = 50.0
    seg_px = (total_m / 4.0) * px_per_m
    for k in range(4):
        x0 = sb_x + k * seg_px
        fill = ink if k % 2 == 0 else (246, 236, 212)
        draw.rectangle([x0, sb_y - 8, x0 + seg_px, sb_y], fill=fill, outline=ink, width=2)
    for k, label in ((0, "0"), (2, "25m"), (4, "50m")):
        lx0 = sb_x + k * seg_px
        draw.text((lx0 - 8, sb_y + 6), label, font=f_small, fill=ink, stroke_width=2, stroke_fill=halo)
    draw.text((sb_x + 4 * seg_px + 14, sb_y - 14), "比例尺（实景米）", font=f_small, fill=ink, stroke_width=2, stroke_fill=halo)

    # 图例（左下比例尺上方，小字简洁）
    legend_y = 862
    draw.rounded_rectangle([54, legend_y - 14, 328, legend_y + 48], radius=8, fill=(242, 230, 200), outline=(124, 94, 56), width=1)
    draw.ellipse([68, legend_y - 2, 84, legend_y + 14], fill=(70, 122, 150), outline=ink)
    draw.text((92, legend_y - 5), "圆标：风/水/火建筑", font=f_small, fill=ink)
    draw.polygon([(76, legend_y + 20), (85, legend_y + 29), (76, legend_y + 38), (67, legend_y + 29)], fill=(140, 90, 110), outline=ink)
    draw.text((92, legend_y + 18), "菱形：三座堡垒", font=f_small, fill=ink)

    # 内外双层边框 + 角花
    draw.rectangle([14, 14, W - 15, H - 15], outline=ink, width=5)
    draw.rectangle([24, 24, W - 25, H - 25], outline=(112, 84, 48), width=2)
    for cx0, cy0, sx, sy in ((24, 24, 1, 1), (W - 24, 24, -1, 1), (24, H - 24, 1, -1), (W - 24, H - 24, -1, -1)):
        draw.line([(cx0, cy0 + sy * 34), (cx0, cy0), (cx0 + sx * 34, cy0)], fill=(168, 126, 60), width=4)
        draw.polygon([(cx0 + sx * 8, cy0 + sy * 14), (cx0 + sx * 14, cy0 + sy * 8), (cx0 + sx * 20, cy0 + sy * 14), (cx0 + sx * 14, cy0 + sy * 20)], fill=(178, 134, 62))

    OUT_PNG.parent.mkdir(parents=True, exist_ok=True)
    out_img.save(OUT_PNG, format="PNG", optimize=True)
    chk = Image.open(OUT_PNG)
    assert chk.size == (1024, 1024) and chk.mode == "RGB"
    size = OUT_PNG.stat().st_size
    assert size < 1.5 * 1024 * 1024, f"地图 PNG 体积超标: {size}"

    REPORT_JSON.write_text(json.dumps({
        "ok": True,
        "file": str(OUT_PNG.relative_to(REPO)).replace("\\", "/"),
        "size": [W, H],
        "mode": chk.mode,
        "bytes": size,
        "roadCellsFromPreviewGlb": len(road_cells),
        "riverCenterlinePoints": len(river_pts),
        "coordConvention": {"u": "(x+150)/300", "v": "(150-y)/300", "northUp": True},
        "markers": markers,
    }, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"map_outdoor.png: {W}x{H} RGB {size/1024:.1f} KB roads={len(road_cells)} markers={len(markers)}")


if __name__ == "__main__":
    main()
