# -*- coding: utf-8 -*-
# 《三塔之村》地形生成脚本 (Blender 5.3 / bpy + numpy, 无其他依赖)
# 输出: terrain/terrain_height_1025.png (16bit), terrain_splat_1024.png, terrain_grassmask_512.png,
#       terrain_meta.json, terrain_preview.glb, previews/terrain_top_heightmap.png, previews/terrain_oblique_south.png
import bpy, os, json, math, struct, zlib, time
import numpy as np

# ----------------------------------------------------------------------------- CONFIG
CFG = dict(
    SEED=20261214,
    SIZE=300.0,          # 米, 地图 300 x 300, 原点在中心, X 东 Y 北 Z 上
    N=1025,              # 高度图采样数 (1024 格)
    N_SPLAT=1024,
    N_GRASS=512,
    ZMIN=-4.0, ZMAX=76.0,
    PREVIEW_SEG=222,     # 222*222*2 = 98568 三角面 (<100k)
    VILLAGE_Z=10.0,
    LANDMARKS=[
        dict(id="village",    name="麦溪村",           x=0.0,    y=0.0,   R=30.0, z=10.0),
        dict(id="windmill",   name="风车磨坊",         x=-45.0,  y=25.0,  R=10.0, z=12.0),
        dict(id="watermill",  name="水车磨坊",         x=32.0,   y=-14.0, R=9.0,  z=10.5),
        dict(id="beacon",     name="烽火塔（山顶）",   x=20.0,   y=115.0, R=8.0,  z=60.0),
        dict(id="emberhold",  name="余烬岗（山腰岩壁）", x=55.0, y=95.0,  R=14.0, z=36.0),
        dict(id="windwatch",  name="风语哨垒（西北高地顶）", x=-110.0, y=80.0, R=18.0, z=32.0),
        dict(id="tidegate",   name="潮闸堡（河湾）",   x=78.0,   y=-98.0, R=14.0, z=6.0),
    ],
    PLATFORM_BLEND=6.0,          # 台地向外 smoothstep 过渡宽度(米)
    HIGHLAND=dict(cx=-110.0, cy=80.0, top=32.0, r_flat=22.0, r_cliff=4.5),
    RIVER_CTRL=[  # x, y, water z
        (100, 150, 26.0), (88, 100, 20.0), (62, 48, 13.0), (46, 6, 9.0), (46, -6, 8.5), (46, -18, 8.0),
        (46, -30, 7.5), (62, -62, 6.0), (100, -76, 4.5), (112, -104, 3.5), (96, -128, 2.5), (84, -150, 2.0),
    ],
    RIVER_DEPTH=2.5,             # 河底比水面低 2.5 米
    RIVER_HW_BASE=3.5, RIVER_HW_AMP=0.55, RIVER_HW_FREQ=0.1429, RIVER_HW_PHASE=-1.65,  # 河宽 7.0~8.1 米
    RIVER_SWELL=1.2,             # 水下岸坡宽
    RIVER_BANK=2.0,              # 岸线羽化
    RIVER_VALLEY_IN=12.0, RIVER_VALLEY_OUT=58.0,  # 河谷影响范围
    ROAD_WIDTH=3.0, ROAD_FEATHER_SPLAT=0.5, ROAD_GROOVE=0.05, ROAD_SIDE_SLOPE_TAN=0.70,  # 路侧放坡约 35°
    ERODE_ITERS=20, ERODE_TALUS_TAN=1.15, ERODE_RATE=0.4,
    COLORS={
        "stone": "#D9D2BE", "stone_shade": "#A9A290", "moss": "#6FA36F", "roof": "#B8683C",
        "wood": "#8C6A47", "wood_dark": "#5E4630", "metal": "#6B6F73", "fire": "#F0A83C",
        "canvas": "#EFE6D0", "corrupt": "#3A2A4F", "corrupt_bright": "#6A4C93",
        "seal_wind": "#2E9C8B", "seal_water": "#3B7FC4", "seal_fire": "#D9742B",
    },
)

# 道路/坡道 路径 (不含终点; 终点自动落在台地边缘)
# spec_limit: 规格上限 (普通道路 20 度, 烽火塔上山小路 25 度, 西北高地缓坡 25 度); design: 本脚本设计纵坡
ROAD_DEFS = dict(
    road_windmill=dict(name="麦溪村-风车磨坊", kind="road", end_landmark="windmill", z_end=12.0, slope=16.0, spec_limit=20.0,
                       pts=[(0, 0), (-13, 6), (-26, 13)]),
    road_watermill=dict(name="麦溪村-水车磨坊", kind="road", end_landmark="watermill", z_end=10.5, slope=16.0, spec_limit=20.0,
                        pts=[(0, 0), (9, -3), (17, -7)]),
    # 烽火塔: 之字形蜿蜒上山小路 (在山体南坡 x=2..30 之间折返), 最大纵坡 19.5 度
    road_beacon=dict(name="麦溪村-烽火塔山顶(之字形上山小路)", kind="path", end_landmark="beacon", z_end=60.0, slope=18.5, spec_limit=25.0,
                     pts=[(0, 0), (5, 14), (2, 32), (30, 40), (2, 49), (30, 58), (2, 67), (30, 76),
                          (2, 85), (30, 94), (6, 102)]),
    # 余烬岗: 从村庄东北出村, 沿天然山脊(见 SPUR_DEFS)缓缓上山, 全程在河道以西
    road_emberhold=dict(name="麦溪村-余烬岗", kind="road", end_landmark="emberhold", z_end=36.0, slope=18.4, spec_limit=20.0,
                        pts=[(0, 0), (18, 8), (29, 15), (36, 22), (41, 30), (42, 38), (37, 45), (44, 50), (41, 57),
                             (46, 62), (43, 68), (48, 72), (52, 78)]),
    road_windwatch=dict(name="麦溪村-风语哨垒坡道入口", kind="road", end_pt=(-58.0, 14.0), z_end=None, slope=16.0, spec_limit=20.0,
                        pts=[(0, 0), (-16, 2), (-32, 2), (-46, 5)]),
    road_tidegate=dict(name="麦溪村-潮闸堡", kind="road", end_landmark="tidegate", z_end=6.0, slope=16.0, spec_limit=20.0,
                       pts=[(0, 0), (15, -11), (27, -27), (33, -45), (44, -60), (59, -75)]),
    # 西北高地东南缓坡: 从坡脚 (-58,14) 沿山嘴升到高地顶 32m (避开风车磨坊台地)
    ramp_windwatch=dict(name="风语哨垒东南缓坡(坡道)", kind="ramp", end_landmark="windwatch", plateau_r=22.0, z_end=32.0, slope=18.0, spec_limit=25.0,
                        pts=[(-58, 14), (-72, 22), (-84, 32), (-93, 42), (-99, 52), (-98, 58)]),
)

# 山嘴(天然山脊依托): 让道路沿自然山脊/山坡上升, 避免高填方路堤
SPUR_DEFS = dict(
    road_emberhold=dict(z0=10.0, drop=0.62, w0=12.0, w1=22.0, village_mask=True),
    ramp_windwatch=dict(z0=None, drop=0.55, w0=14.0, w1=24.0, village_mask=False),   # z0=None: 取坡脚实际地形高度
)

# ----------------------------------------------------------------------------- small utils
def S(x, a, b):
    """smoothstep: 0 at a, 1 at b"""
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)

def hex2lin(h):
    h = h.lstrip("#")
    r, g, b = (int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))
    def f(c): return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return f(r), f(g), f(b)

def write_png(path, arr):
    """arr: HxW uint8 gray | HxWx3 uint8 RGB | HxWx4 uint8 RGBA | HxW uint16 gray (big-endian)"""
    if arr.dtype == np.uint16:
        H, W = arr.shape; depth, ctype = 16, 0
        rows = [np.frombuffer(row.astype(">u2").tobytes(), dtype=np.uint8) for row in arr]
    elif arr.ndim == 2:
        H, W = arr.shape; depth, ctype = 8, 0
        rows = [row.astype(np.uint8) for row in arr]
    elif arr.shape[2] == 3:
        H, W, _ = arr.shape; depth, ctype = 8, 2
        rows = [row.astype(np.uint8).reshape(-1) for row in arr]
    else:
        H, W, _ = arr.shape; depth, ctype = 8, 6
        rows = [row.astype(np.uint8).reshape(-1) for row in arr]
    raw = b"".join(b"\x00" + r.tobytes() for r in rows)
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, depth, ctype, 0, 0, 0)) \
          + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

# ----------------------------------------------------------------------------- noise
def make_noise(seed):
    rng = np.random.default_rng(seed)
    p = rng.permutation(256)
    perm = np.concatenate([p, p]).astype(np.int64)
    ang = rng.uniform(0, 2 * np.pi, 256)
    return perm, np.cos(ang), np.sin(ang)

def perlin(x, y, nz):
    perm, gc, gs = nz
    xi = np.floor(x).astype(np.int64); yi = np.floor(y).astype(np.int64)
    xf = x - xi; yf = y - yi
    xi &= 255; yi &= 255
    u = xf * xf * xf * (xf * (xf * 6 - 15) + 10)
    v = yf * yf * yf * (yf * (yf * 6 - 15) + 10)
    def g(ix, iy, dx, dy):
        h = perm[perm[ix] + iy]
        return gc[h] * dx + gs[h] * dy
    n00 = g(xi, yi, xf, yf); n10 = g((xi + 1) & 255, yi, xf - 1, yf)
    n01 = g(xi, (yi + 1) & 255, xf, yf - 1); n11 = g((xi + 1) & 255, (yi + 1) & 255, xf - 1, yf - 1)
    nx0 = n00 + u * (n10 - n00); nx1 = n01 + u * (n11 - n01)
    return nx0 + v * (nx1 - nx0)

def fbm(x, y, seed, wavelength=96.0, octaves=5, gain=0.5, lac=2.0):
    nz = make_noise(seed); amp = 1.0; freq = 1.0 / wavelength; total = 0.0; norm = 0.0
    for _ in range(octaves):
        total = total + amp * perlin(x * freq, y * freq, nz)
        norm += amp; amp *= gain; freq *= lac
    return total / (0.62 * norm)   # 约 [-1, 1]

# ----------------------------------------------------------------------------- polylines
def chaikin(pts, iters=2):
    p = np.asarray(pts, dtype=np.float64)
    for _ in range(iters):
        q = np.zeros((2 * len(p), 2)); q[0] = p[0]; q[-1] = p[-1]
        q[1:-1:2] = 0.75 * p[:-1] + 0.25 * p[1:]
        q[2:-1:2] = 0.25 * p[:-1] + 0.75 * p[1:]
        p = q
    return p

def resample(pts, step):
    p = np.asarray(pts, dtype=np.float64)
    d = np.hypot(np.diff(p[:, 0]), np.diff(p[:, 1]))
    cum = np.concatenate([[0.0], np.cumsum(d)]); L = cum[-1]
    n = max(2, int(math.ceil(L / step)) + 1)
    s = np.linspace(0.0, L, n)
    x = np.interp(s, cum, p[:, 0]); y = np.interp(s, cum, p[:, 1])
    return x, y, s, L

def edge_point(center, R, from_pt):
    cx, cy = center; fx, fy = from_pt
    vx, vy = fx - cx, fy - cy; ln = math.hypot(vx, vy)
    return (cx + R * vx / ln, cy + R * vy / ln)

def build_defs():
    """解析 ROAD_DEFS, 生成平滑采样点 (xy, s, L)"""
    lm = {l["id"]: l for l in CFG["LANDMARKS"]}
    out = {}
    for rid, d in ROAD_DEFS.items():
        pts = list(d["pts"])
        if "end_landmark" in d:
            l = lm[d["end_landmark"]]
            R = d.get("plateau_r", l["R"])
            pts.append(edge_point((l["x"], l["y"]), R, pts[-1]))
        elif "end_pt" in d:
            pts.append(d["end_pt"])
        sm = chaikin(pts, 2)
        x, y, s, L = resample(sm, 0.5)
        r = np.hypot(x, y)
        outside = r > 30.5
        s_exit = float(s[np.argmax(outside)]) if outside.any() else 0.0
        out[rid] = dict(defn=d, x=x, y=y, s=s, L=L, s_exit=s_exit, waypoints=pts)
    return out

def river_polyline():
    ctrl = CFG["RIVER_CTRL"]
    pts = [(ctrl[0][0] + (ctrl[0][0] - ctrl[1][0]) * 0.14, ctrl[0][1] + (ctrl[0][1] - ctrl[1][1]) * 0.14, ctrl[0][2])]
    pts += ctrl
    pts.append((ctrl[-1][0] + (ctrl[-1][0] - ctrl[-2][0]) * 0.14, ctrl[-1][1] + (ctrl[-1][1] - ctrl[-2][1]) * 0.14, ctrl[-1][2]))
    P = np.array(pts, dtype=np.float64)
    Xs, Ys, Zs, arc = [], [], [], []
    cum = 0.0
    for k in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[k - 1, :2], P[k, :2], P[k + 1, :2], P[k + 2, :2]
        chord = np.hypot(*(p2 - p1))
        n = max(4, int(math.ceil(chord / 0.5)))
        t = np.linspace(0, 1, n, endpoint=False)
        t2 = t * t; t3 = t2 * t
        xy = 0.5 * ((2 * p1)[None, :] + (-p0 + p2)[None, :] * t[:, None] + (2 * p0 - 5 * p1 + 4 * p2 - p3)[None, :] * t2[:, None]
                    + (-p0 + 3 * p1 - 3 * p2 + p3)[None, :] * t3[:, None])
        z = P[k, 2] + (P[k + 1, 2] - P[k, 2]) * t   # 水面高度沿折线线性插值
        seg = np.hypot(np.diff(xy[:, 0]), np.diff(xy[:, 1]))
        a = cum + np.concatenate([[0.0], np.cumsum(seg)])
        Xs.append(xy[:, 0]); Ys.append(xy[:, 1]); Zs.append(z); arc.append(a)
        cum = a[-1] + math.hypot(*(xy[-1] - P[k + 1, :2]))
    Xs.append(np.array([P[-2, 0]])); Ys.append(np.array([P[-2, 1]])); Zs.append(np.array([P[-2, 2]])); arc.append(np.array([cum]))
    return np.concatenate(Xs), np.concatenate(Ys), np.concatenate(Zs), np.concatenate(arc)

def river_hw(t):
    c = CFG
    return c["RIVER_HW_BASE"] + c["RIVER_HW_AMP"] * (0.5 + 0.5 * np.sin(t * c["RIVER_HW_FREQ"] + c["RIVER_HW_PHASE"]))

# ----------------------------------------------------------------------------- grid & sampling
def bilinear(grid, xq, yq):
    n = grid.shape[0]; xmin = -CFG["SIZE"] / 2
    fx = (xq - xmin) / CFG["SIZE"] * (n - 1); fy = (yq - xmin) / CFG["SIZE"] * (n - 1)
    fx = np.clip(fx, 0, n - 1.000001); fy = np.clip(fy, 0, n - 1.000001)
    i0 = fx.astype(np.int64); j0 = fy.astype(np.int64); tx = fx - i0; ty = fy - j0
    a = grid[j0, i0]; b = grid[j0, i0 + 1]; c = grid[j0 + 1, i0]; d = grid[j0 + 1, i0 + 1]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty

def sample_cells(grid, xq, yq):
    """grid 为 N x N 单元中心采样 (覆盖同一 300m 范围), 在任意点双线性取值"""
    n = grid.shape[0]; xmin = -CFG["SIZE"] / 2; cell = CFG["SIZE"] / n
    fx = (xq - xmin) / cell - 0.5; fy = (yq - xmin) / cell - 0.5
    fx = np.clip(fx, 0, n - 1.000001); fy = np.clip(fy, 0, n - 1.000001)
    i0 = fx.astype(np.int64); j0 = fy.astype(np.int64); tx = fx - i0; ty = fy - j0
    a = grid[j0, i0]; b = grid[j0, i0 + 1]; c = grid[j0 + 1, i0]; d = grid[j0 + 1, i0 + 1]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty

def nearest_on_samples(X, Y, px, py, pad=0.0):
    """返回网格附近各格点到采样折线的最近距离 d 与最近采样下标 idx (其余为 1e9/-1)"""
    from mathutils.kdtree import KDTree
    n = X.shape[0]; xmin = -CFG["SIZE"] / 2; dx = CFG["SIZE"] / (n - 1)
    i0 = max(0, int(math.floor((px.min() - pad - xmin) / dx))); i1 = min(n - 1, int(math.ceil((px.max() + pad - xmin) / dx)))
    j0 = max(0, int(math.floor((py.min() - pad - xmin) / dx))); j1 = min(n - 1, int(math.ceil((py.max() + pad - xmin) / dx)))
    d = np.full(X.shape, 1e9, dtype=np.float32); idx = np.full(X.shape, -1, dtype=np.int32)
    kd = KDTree(len(px))
    for k in range(len(px)):
        kd.insert((float(px[k]), float(py[k]), 0.0), k)
    kd.balance()
    find = kd.find
    ny, nx = j1 - j0 + 1, i1 - i0 + 1
    dd = np.empty((ny, nx), dtype=np.float32); ii = np.empty((ny, nx), dtype=np.int32)
    for a, j in enumerate(range(j0, j1 + 1)):
        Xr = X[j, i0:i1 + 1].tolist(); Yr = Y[j, i0:i1 + 1].tolist()
        for b in range(nx):
            co, k, dist = find((Xr[b], Yr[b], 0.0))
            dd[a, b] = dist; ii[a, b] = k
    d[j0:j1 + 1, i0:i1 + 1] = dd; idx[j0:j1 + 1, i0:i1 + 1] = ii
    return d, idx

# ----------------------------------------------------------------------------- terrain pieces
def base_shapes(X, Y):
    c = CFG
    R = np.hypot(X, Y)
    # 1) 底层 FBM (主波长 96m, 5 倍频): 村庄 ±1.3m, 草原 ±3.2m
    n1 = fbm(X, Y, c["SEED"] + 1, wavelength=96.0, octaves=5, gain=0.5)
    amp = 1.3 + (3.2 - 1.3) * S(R, 50.0, 110.0)
    H = c["VILLAGE_Z"] + amp * n1
    # 2) 大形: 北部山体 (向北升到 60~71m), 2~3 条起伏山脊
    P = np.clip((R - 30.0) / 88.0, 0.0, 1.0)
    P = P * P * (3 - 2 * P) * 0.35 + P * 0.65
    F = (1.0 - 0.47 * S(X, 22.0, 62.0)) * S(X, -85.0, -35.0)
    Ny = S(Y, 25.0, 60.0)
    massif = (50.6 * P + 10.0 * S(Y, 108.0, 150.0)) * F * Ny
    ridges = 3.2 * S(R, 55.0, 95.0) * F * Ny * np.sin(Y * 0.11 + X * 0.045 + 1.2 * np.sin(X * 0.05 + 1.0))
    H = H + massif + ridges
    # 3) 边缘山脊 (四周 20m 宽边缘带, 海拔 >= 45m)
    de = np.minimum(np.minimum(X + 150.0, 150.0 - X), np.minimum(Y + 150.0, 150.0 - Y))
    H_edge = 46.0 + 6.0 * S(14.0 - de, 0.0, 14.0) + 1.5 * np.sin(X * 0.09 + 0.5) * np.cos(Y * 0.07)
    w_edge = S(27.0 - de, 0.0, 7.0)
    H = H + (np.maximum(H_edge, H) - H) * w_edge
    # 4) 西北平顶高地 (顶面 32m, 半径 22m 内平整, 4.5m 内跌落到周围地形 => 悬崖)
    h = c["HIGHLAND"]; rw = np.hypot(X - h["cx"], Y - h["cy"])
    w_pl = 1.0 - S(rw, h["r_flat"], h["r_flat"] + h["r_cliff"])
    H = H * (1 - w_pl) + h["top"] * w_pl
    return H

def erode_thermal(H):
    c = CFG; n = H.shape[0]; cell = c["SIZE"] / (n - 1)
    T = c["ERODE_TALUS_TAN"] * cell; rate = c["ERODE_RATE"]
    H = H.copy()
    for _ in range(c["ERODE_ITERS"]):
        for dj, di in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            nb = np.roll(np.roll(H, dj, 0), di, 1)
            d = H - nb
            move = np.where(d > T, rate * 0.5 * (d - T), 0.0)
            move[0, :] = 0; move[-1, :] = 0; move[:, 0] = 0; move[:, -1] = 0
            H -= move
            H += np.roll(np.roll(move, -dj, 0), -di, 1)
    return H

def ember_terraces(H, X, Y):
    cx, cy = 55.0, 95.0
    r = np.hypot(X - cx, Y - cy)
    step = 4.0
    q = H / step; qf = np.floor(q); fr = q - qf
    Ht = (qf + S(fr, 0.30, 0.78)) * step
    w = S(r, 14.5, 19.0) * (1.0 - S(r, 30.0, 38.0))
    return H + (Ht - H) * w * 0.9

def platform_weights(X, Y, hard=False):
    ws = {}
    for l in CFG["LANDMARKS"]:
        r = np.hypot(X - l["x"], Y - l["y"])
        if hard:
            ws[l["id"]] = 1.0 - S(r, l["R"] + 0.02, l["R"] + 0.40)   # 台地内部完全平整
        else:
            ws[l["id"]] = 1.0 - S(r, l["R"], l["R"] + CFG["PLATFORM_BLEND"])
    return ws

def groove_factor(X, Y):
    """路槽 -0.05m 在台地边缘 1m 内渐隐"""
    g = np.ones(X.shape)
    for l in CFG["LANDMARKS"]:
        r = np.hypot(X - l["x"], Y - l["y"])
        g = np.minimum(g, S(r - l["R"], 0.6, 3.0))
    return g

def spur_raise(H, X, Y, rp, sd):
    """沿路径抬升成天然山嘴(山脊): 脊线高 z_line(s), 横向按 drop 放坡, w0..w1 与原地形衔接"""
    d, idx = nearest_on_samples(X, Y, rp["x"], rp["y"], pad=sd["w1"] + 3)
    v = idx >= 0
    z0 = sd["z0"]
    if z0 is None:
        z0 = float(bilinear(H, np.array([rp["x"][0]]), np.array([rp["y"][0]]))[0])
    L = rp["L"]; sx = rp["s_exit"]; z_end = rp["defn"]["z_end"]
    sl = (z_end - z0) / max(1e-6, L - sx)
    z_line = z0 + sl * np.maximum(0.0, rp["s"] - sx)
    zs = z_line[np.maximum(idx, 0)] - sd["drop"] * d
    w = np.where(v, 1.0 - S(d, sd["w0"], sd["w1"]), 0.0)
    if sd.get("village_mask"):
        w = w * S(np.hypot(X, Y), 30.0, 36.0)
    up = v & (zs > H)
    Hn = np.where(up, H + (zs - H) * w, H)
    rp["spur"] = dict(z0=z0, slope_tan=sl, slope_deg=math.degrees(math.atan(sl)), z_line=z_line)
    return Hn

# ----------------------------------------------------------------------------- main
def main():
    t0 = time.time()
    c = CFG
    base = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
    tdir = os.path.join(base, "terrain"); pdir = os.path.join(base, "previews"); edir = os.path.join(base, "export")
    for p in (tdir, pdir, edir): os.makedirs(p, exist_ok=True)
    paths = build_defs()

    n = c["N"]; xmin = -c["SIZE"] / 2; dx = c["SIZE"] / (n - 1)
    xs = xmin + np.arange(n) * dx; ys = xmin + np.arange(n) * dx
    X, Y = np.meshgrid(xs, ys)          # row j -> y, col i -> x
    print("[1] grid ready", round(time.time() - t0, 2))

    # ---------------- 1-2 基础大形 -> 6 热侵蚀
    H = base_shapes(X, Y)
    print("[2] base shapes", round(time.time() - t0, 2), "H range %.2f %.2f" % (H.min(), H.max()))
    H = erode_thermal(H)
    H = ember_terraces(H, X, Y)
    print("[3] erosion + EmberHold terraces", round(time.time() - t0, 2), "H range %.2f %.2f" % (H.min(), H.max()))

    # ---------------- 河流场
    rx, ry, rz, rarc = river_polyline()
    d_r, idx_r = nearest_on_samples(X, Y, rx, ry, pad=c["RIVER_VALLEY_OUT"] + 8.0)
    valid = idx_r >= 0
    zw = np.where(valid, rz[np.maximum(idx_r, 0)], 0.0)
    hw = np.where(valid, river_hw(rarc[np.maximum(idx_r, 0)]), 3.5)
    # 河谷影响: 靠近河处地形降到 水面+0.9
    wv = (1.0 - S(d_r, c["RIVER_VALLEY_IN"], c["RIVER_VALLEY_OUT"])) * valid
    H = H + ((zw + 0.9) - H) * wv
    print("[4] river field", round(time.time() - t0, 2))

    # ---------------- 5 压平地标平台 (软过渡)
    pw = platform_weights(X, Y)
    for l in c["LANDMARKS"]:
        w = pw[l["id"]]; H = H * (1 - w) + l["z"] * w

    # ---------------- 山嘴 (道路依托的天然山脊)
    for rid, sd in SPUR_DEFS.items():
        H = spur_raise(H, X, Y, paths[rid], sd)
        sp = paths[rid]["spur"]
        print("    spur %-18s z0=%.2f slope=%.2f deg  L=%.1f s_exit=%.1f" % (rid, sp["z0"], sp["slope_deg"], paths[rid]["L"], paths[rid]["s_exit"]))

    # ---------------- 3 开河槽
    nz = make_noise(c["SEED"] + 7)
    bed_noise = 0.15 * perlin(X / 6.0, Y / 6.0, nz)
    bed = zw - c["RIVER_DEPTH"] + bed_noise
    t2 = hw + c["RIVER_SWELL"]
    h_river = bed + (zw - 0.25 - bed) * S(d_r - hw, 0.0, c["RIVER_SWELL"])
    H = np.where(valid & (d_r <= t2), h_river, H)
    band = valid & (d_r > t2) & (d_r < t2 + c["RIVER_BANK"])
    if band.any():
        wb = 1.0 - S(d_r - t2, 0.0, c["RIVER_BANK"])
        hext = zw - 0.25 + 0.05 * (d_r - t2)
        H = np.where(band, H * (1 - wb) + hext * wb, H)
    print("[5] river carved", round(time.time() - t0, 2))

    # 台地内部硬平整 (河槽/山嘴不得破坏台地内部)
    pw_hard = platform_weights(X, Y, hard=True)
    for l in c["LANDMARKS"]:
        w = pw_hard[l["id"]]; H = H * (1 - w) + l["z"] * w

    # ---------------- 4 道路与坡道
    def profile(hn, s_arr, z_start, s_exit, z_end, slope_deg, clamp_min=None):
        """坡度受限的路面高程: env(natural 的上包络) 与 起/终锥 的组合"""
        L = s_arr[-1]; slope = math.tan(math.radians(slope_deg)); ds = s_arr[1] - s_arr[0]
        h = hn.copy()
        if clamp_min is not None: h = np.maximum(h, clamp_min)
        env = h.copy()
        for i in range(1, len(env)): env[i] = min(env[i], env[i - 1] + slope * ds)
        for i in range(len(env) - 2, -1, -1): env[i] = min(env[i], env[i + 1] + slope * ds)
        startcone = z_start + slope * np.maximum(0.0, s_arr - s_exit)
        endmin = z_end - slope * (L - s_arr)
        z = np.maximum(np.minimum(env, startcone), endmin)
        z[-1] = z_end
        return z

    d_road = np.full(X.shape, 1e9, dtype=np.float32)
    gf = groove_factor(X, Y)
    # 台地内部保护: 道路不刻入任何地标台地内部
    protect = np.ones(X.shape)
    for l in c["LANDMARKS"]:
        if l["id"] == "village": continue      # 村内道路可平铺(村广场本身为 10m 平面)
        protect *= S(np.hypot(X - l["x"], Y - l["y"]), l["R"] + 0.02, l["R"] + 0.35)

    # 先计算坡道剖面 (其起点高度 = 坡道入口道路的终点高度)
    rp_ramp = paths["ramp_windwatch"]
    hn_r = bilinear(H, rp_ramp["x"], rp_ramp["y"])
    z_r = profile(hn_r, rp_ramp["s"], float(hn_r[0]), 0.0, rp_ramp["defn"]["z_end"], rp_ramp["defn"]["slope"])
    rp_ramp["z"] = z_r
    paths["road_windwatch"]["end_z"] = float(z_r[0])

    order = [k for k in paths if k != "ramp_windwatch"] + ["ramp_windwatch"]
    for rid in order:
        rp = paths[rid]; d = rp["defn"]
        hn = bilinear(H, rp["x"], rp["y"])
        if d["kind"] == "ramp":
            z = rp["z"]; hw_full, vmax = 1.6, 12.0
        else:
            z_end = d.get("z_end")
            if rid == "road_windwatch":
                z_end = rp.get("end_z", float(hn[-1]))
            z = profile(hn, rp["s"], c["VILLAGE_Z"], rp["s_exit"], z_end, d["slope"],
                        clamp_min=c["VILLAGE_Z"] if d["kind"] == "path" else None)
            hw_full, vmax = 1.5, (12.0 if d["kind"] == "path" else 8.0)
        d2, idx = nearest_on_samples(X, Y, rp["x"], rp["y"], pad=16.0)
        v = idx >= 0
        idxs = np.maximum(idx, 0)
        zc = z[idxs]
        # 路槽 -0.05m, 台地边缘 3m 内渐隐
        zr = zc - c["ROAD_GROOVE"] * gf          # gf: 网格点上的路槽渐隐系数
        diff = np.abs(zr - H)
        feather = np.clip(diff / c["ROAD_SIDE_SLOPE_TAN"], 1.8 if d["kind"] != "ramp" else 2.2, vmax)
        w = np.where(v, 1.0 - S(d2, hw_full, hw_full + feather), 0.0) * protect
        H = H * (1 - w) + zr * w
        d_road = np.minimum(d_road, d2)
        rp["z"] = z
        print("    %-18s L=%5.1f  z %5.2f -> %5.2f  maxcut %.2f maxfill %.2f" %
              (rid, rp["L"], z[0], z[-1], float((hn - z).max()), float((z - hn).max())))
    print("[6] roads carved", round(time.time() - t0, 2))
    H = np.clip(H, -3.5, 75.0)
    print("    H range %.3f .. %.3f" % (H.min(), H.max()))

    # ---------------- 验证
    def sample_h(x, y): return bilinear(H, np.asarray(x, float), np.asarray(y, float))
    slope_deg_grid = np.degrees(np.arctan(np.hypot(*np.gradient(H, dx))))
    print("\n=== VALIDATION (最终地形) ===")
    print("H min/max: %.3f / %.3f m  (要求落在 -4..76)" % (H.min(), H.max()))
    imax = np.unravel_index(np.argmax(slope_deg_grid), H.shape)
    print("max slope: %.1f deg at (x=%.1f, y=%.1f, z=%.1f)" % (slope_deg_grid[imax], xs[imax[1]], ys[imax[0]], H[imax]))
    lm_report = []
    ok_all = True
    for l in c["LANDMARKS"]:
        rr = np.hypot(X - l["x"], Y - l["y"])
        inside = rr <= l["R"]
        hc = float(sample_h(np.array([l["x"]]), np.array([l["y"]]))[0])
        dcenter = float(np.min(np.hypot(rx - l["x"], ry - l["y"])))
        diff_in = float(H[inside].max() - H[inside].min())
        note = ""; diff_clean = diff_in
        for o in c["LANDMARKS"]:
            if o is l: continue
            ro = np.hypot(X - o["x"], Y - o["y"])
            lens = inside & (ro <= o["R"] + CFG["PLATFORM_BLEND"])
            if lens.any():
                clean = inside & (~lens)
                diff_clean = float(H[clean].max() - H[clean].min()) if clean.any() else 0.0
                ov = l["R"] + o["R"] - math.hypot(l["x"] - o["x"], l["y"] - o["y"])
                note = " | 与 %s 台地圆重叠 %.2fm (重叠区高差 %.2fm, 排除后 %.3fm)" % (o["id"], ov, diff_in, diff_clean)
                if diff_in > 0.3 and diff_clean <= 0.3:
                    note += " [规格冲突: 重叠区按较晚的台地 %.1fm 处理]" % max(l["z"], o["z"])
        k = int(np.argmin(np.hypot(rx - l["x"], ry - l["y"])))
        ok = abs(hc - l["z"]) <= 0.3 and min(diff_in, diff_clean) <= 0.3
        print("  %-10s spec z=%5.1f  actual z=%6.3f  in-radius height diff=%.3f m  dist to river=%.1f m  (nearest water z=%.2f, ground-water=%.2f)%s  %s" %
              (l["id"], l["z"], hc, diff_in, dcenter, float(rz[k]), hc - float(rz[k]), note, "OK" if ok else "FAIL"))
        if not ok: ok_all = False
        lm_report.append(dict(id=l["id"], name=l["name"], x=l["x"], y=l["y"], z_spec=l["z"], z_actual=round(hc, 3),
                              radius=l["R"], max_height_diff_in_radius=round(diff_in, 3),
                              max_height_diff_excluding_overlap=round(diff_clean, 3),
                              dist_to_river_centerline=round(dcenter, 2), note=note.strip(" |").strip()))
    print("Road slopes (final terrain along centerline; 以 2.0m 基线为准, 括号内为 1.0m / 0.5m 采样):")
    for rid, rp in paths.items():
        hz = sample_h(rp["x"], rp["y"])
        sl = np.degrees(np.arctan(np.abs((hz[4:] - hz[:-4]) / 2.0)))
        sl1 = np.degrees(np.arctan(np.abs((hz[2:] - hz[:-2]) / 1.0)))
        sl_raw = np.degrees(np.arctan(np.abs(np.diff(hz) / 0.5)))
        lim = ROAD_DEFS[rid]["spec_limit"]; dlim = ROAD_DEFS[rid]["slope"]
        flag = "OK" if sl.max() <= lim else "FAIL"
        if flag == "FAIL": ok_all = False
        k = int(sl.argmax())
        print("  %-18s max %.2f deg @s=%.1f(%.1f,%.1f)  (1m %.2f / 0.5m %.2f)  avg %.2f  design %.1f / spec %.1f  %s" %
              (rid, sl.max(), rp["s"][k], rp["x"][k], rp["y"][k], sl1.max(), sl_raw.max(), sl.mean(), dlim, lim, flag))
        rp["z_check_max_slope_deg"] = float(sl.max())

    globals()["TERRAIN_DEBUG"] = dict(H=H.copy(), paths=paths, X=X, Y=Y, d_r=d_r, zw=zw, hw=hw, d_road=d_road, rx=rx, ry=ry, rz=rz, xs=xs)
    # ---------------- 权重图 (1024)
    n2 = c["N_SPLAT"]; cell2 = c["SIZE"] / n2
    xc = xmin + (np.arange(n2) + 0.5) * cell2
    Xc, Yc = np.meshgrid(xc, xc)
    h2 = bilinear(H, Xc, Yc)
    gy, gx = np.gradient(h2, cell2)
    sl2 = np.degrees(np.arctan(np.hypot(gx, gy)))
    dr2 = bilinear(d_r, Xc, Yc); hw2 = bilinear(hw, Xc, Yc)
    droad2 = bilinear(d_road, Xc, Yc)
    de2 = np.minimum(np.minimum(Xc + 150.0, 150.0 - Xc), np.minimum(Yc + 150.0, 150.0 - Yc))
    r_ember = np.hypot(Xc - 55.0, Yc - 95.0)
    ember_rock = S(r_ember, 13.5, 16.5) * (1.0 - S(r_ember, 30.0, 38.0))
    roadB = 1.0 - S(droad2, c["ROAD_WIDTH"] / 2, c["ROAD_WIDTH"] / 2 + c["ROAD_FEATHER_SPLAT"])
    t2_2 = hw2 + c["RIVER_SWELL"]
    A = 1.0 - S(dr2, t2_2, t2_2 + 2.5)
    edge_rock = 1.0 - S(de2, 14.0, 22.0)
    alt_rock = S(h2, 42.0, 60.0) * 0.65
    rock = np.clip(np.maximum.reduce([S(sl2, 34.0, 44.0), ember_rock, edge_rock, alt_rock]), 0, 1)
    grass = (1.0 - S(sl2, 40.0, 48.0)) * (1.0 - S(h2, 52.0, 62.0)) * (1.0 - A) * (1.0 - roadB) * (1.0 - ember_rock * 0.95)
    grass = np.clip(grass, 0, 1)
    ssum = grass + rock + roadB + A
    bad = ssum < 0.02
    if bad.any():
        print("WARN: %d pixels with near-zero weight sum, fixed with grass" % int(bad.sum()))
        grass = np.where(bad, 0.05, grass)
    splat = np.stack([grass, rock, roadB, A], axis=-1)
    splat8 = np.round(np.clip(splat, 0, 1) * 255).astype(np.uint8)
    print("splat means: R(grass)=%.3f G(rock)=%.3f B(road)=%.3f A(river)=%.3f  min sum=%.3f" %
          (grass.mean(), rock.mean(), roadB.mean(), A.mean(), float((grass + rock + roadB + A).min())))

    # 草地密度图 (512)
    n3 = c["N_GRASS"]; cell3 = c["SIZE"] / n3
    xg = xmin + (np.arange(n3) + 0.5) * cell3
    Xg, Yg = np.meshgrid(xg, xg)
    Rg = sample_cells(grass, Xg, Yg); Gg = sample_cells(rock, Xg, Yg); slg = sample_cells(sl2, Xg, Yg)
    plaza = 1.0 - S(np.hypot(Xg, Yg), 14.0, 26.0)
    dens = Rg * (1.0 - S(slg, 25.0, 42.0)) * (1.0 - Gg) * (1.0 - plaza)
    dens8 = np.round(np.clip(dens, 0, 1) * 255).astype(np.uint8)

    # ---------------- 写文件 (行 0 = 北 y=+150)
    h16 = np.round(np.clip((H - c["ZMIN"]) / (c["ZMAX"] - c["ZMIN"]), 0, 1) * 65535).astype(np.uint16)[::-1, :]
    write_png(os.path.join(tdir, "terrain_height_1025.png"), h16)
    write_png(os.path.join(tdir, "terrain_splat_1024.png"), splat8[::-1, :, :])
    write_png(os.path.join(tdir, "terrain_grassmask_512.png"), dens8[::-1, :])
    print("[7] maps written", round(time.time() - t0, 2))

    river_pts = [[round(float(x), 3), round(float(y), 3), round(float(z), 3)] for x, y, z in zip(rx, ry, rz)]
    roads_meta = []
    for rid, rp in paths.items():
        k = int(max(2, round(rp["L"] / 2.0))) + 1
        sj = np.linspace(0, rp["L"], k)
        pts = [[round(float(px), 3), round(float(py), 3), round(float(pz), 3)]
               for px, py, pz in zip(np.interp(sj, rp["s"], rp["x"]), np.interp(sj, rp["s"], rp["y"]),
                                     np.interp(sj, rp["s"], rp.get("z", np.zeros_like(rp["s"]))))]
        roads_meta.append(dict(id=rid, name=ROAD_DEFS[rid]["name"], kind=ROAD_DEFS[rid]["kind"],
                               width=(round(c["ROAD_WIDTH"], 2) if ROAD_DEFS[rid]["kind"] != "ramp" else 3.2),
                               design_max_slope_deg=ROAD_DEFS[rid]["slope"], spec_max_slope_deg=ROAD_DEFS[rid]["spec_limit"], actual_max_slope_deg=round(rp.get("z_check_max_slope_deg", 0), 2),
                               length=round(float(rp["L"]), 2), points=pts))
    meta = dict(
        name="ThreeTowers terrain", version="0.1", seed=c["SEED"],
        bounds=dict(xmin=-150.0, xmax=150.0, ymin=-150.0, ymax=150.0, origin="center", size=c["SIZE"],
                    axes="X east, Y north, Z up (meters)"),
        height_map=dict(file="terrain_height_1025.png", width=1025, height=1025, bit_depth=16, format="PNG grayscale 16-bit",
                        zmin=c["ZMIN"], zmax=c["ZMAX"], height_min_actual=round(float(H.min()), 3), height_max_actual=round(float(H.max()), 3),
                        formula="z = zmin + (pixel/65535)*(zmax-zmin)", cell_size=round(dx, 6),
                        row_order="row 0 = north (y=+150), col 0 = west (x=-150)"),
        splat_map=dict(file="terrain_splat_1024.png", width=1024, height=1024, format="PNG RGBA 8-bit",
                       channels=dict(R="grass", G="rock", B="dirt_road", A="riverbed_beach"),
                       row_order="row 0 = north (y=+150), col 0 = west (x=-150), pixel centers"),
        grass_mask=dict(file="terrain_grassmask_512.png", width=512, height=512, format="PNG grayscale 8-bit",
                        note="density 0..1 = value/255", row_order="row 0 = north (y=+150), col 0 = west (x=-150)"),
        landmarks=lm_report,
        river=dict(centerline=river_pts, width_range=[round(float(2 * river_hw(rarc).min()), 2), round(float(2 * river_hw(rarc).max()), 2)],
                   depth_below_water=c["RIVER_DEPTH"], note="水面高度在相邻控制点之间线性插值 (见 river_control_points)"),
        river_control_points=[[p[0], p[1], p[2]] for p in c["RIVER_CTRL"]],
        roads=roads_meta,
        bridge_sites=[],
        bridge_note="所有道路均不跨河, 无需桥位",
        preview_glb="terrain_preview.glb",
    )
    with open(os.path.join(tdir, "terrain_meta.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, ensure_ascii=False, indent=1)

    # ---------------- 俯视高度伪彩色图 (1024)
    stops_z = np.array([-4, 2, 8, 14, 24, 36, 50, 62, 76], float)
    stops_c = np.array([[0.05, 0.16, 0.38], [0.09, 0.30, 0.52], [0.30, 0.56, 0.46], [0.52, 0.72, 0.40],
                        [0.82, 0.79, 0.45], [0.80, 0.60, 0.36], [0.64, 0.46, 0.38], [0.88, 0.86, 0.84], [1, 1, 1]])
    colmap = np.stack([np.interp(h2, stops_z, stops_c[:, k]) for k in range(3)], axis=-1)
    Lx, Ly, Lz = -0.55, 0.55, 0.63
    nx_, ny_, nz_ = -gx, -gy, np.ones_like(gx)
    ln = np.sqrt(nx_ * nx_ + ny_ * ny_ + nz_ * nz_)
    shade = np.clip((nx_ * -Lx + ny_ * Ly + nz_ * Lz) / ln, 0, 1)
    top = np.clip(colmap * (0.45 + 0.75 * shade[..., None]), 0, 1)
    zmask = A > 0.35
    top[zmask] = top[zmask] * 0.35 + np.array([0.16, 0.45, 0.85]) * 0.65
    rmask = (roadB > 0.5) & (~zmask)
    top[rmask] = top[rmask] * 0.3 + np.array([0.95, 0.80, 0.50]) * 0.7
    for l in c["LANDMARKS"]:
        dd = np.hypot(Xc - l["x"], Yc - l["y"])
        top[dd <= l["R"]] = top[dd <= l["R"]] * 0.55 + np.array([1.0, 0.25, 0.25]) * 0.45
        top[dd <= 1.6] = np.array([1.0, 1.0, 1.0])
    write_png(os.path.join(pdir, "terrain_top_heightmap.png"), np.round(top * 255).astype(np.uint8)[::-1, :, :])
    print("[8] topdown preview written", round(time.time() - t0, 2), "| platform validation:", "PASS" if ok_all else "FAIL")

    # ---------------- 预览网格 + GLB + 渲染
    build_preview_mesh(H, splat, pdir, edir)
    print("[9] done", round(time.time() - t0, 2))


def build_preview_mesh(H, splat, pdir, edir):
    c = CFG
    # --- 清理旧数据 (幂等)
    for cname in ("Terrain", "Terrain_Preview_Rig"):
        col = bpy.data.collections.get(cname)
        if col:
            for o in list(col.objects):
                bpy.data.objects.remove(o, do_unlink=True)
            bpy.data.collections.remove(col)
    cube = bpy.data.objects.get("Cube")
    if cube and cube.type == "MESH" and len(cube.data.vertices) == 8 and len(cube.data.polygons) == 6:
        for nm in ("Cube", "Light", "Camera"):
            o = bpy.data.objects.get(nm)
            if o: bpy.data.objects.remove(o, do_unlink=True)

    col = bpy.data.collections.new("Terrain"); bpy.context.scene.collection.children.link(col)
    col_rig = bpy.data.collections.new("Terrain_Preview_Rig"); bpy.context.scene.collection.children.link(col_rig)
    m = c["PREVIEW_SEG"] + 1
    gx = np.linspace(-150.0, 150.0, m)
    GX, GY = np.meshgrid(gx, gx)
    GZ = bilinear(H, GX, GY)
    # 顶点色
    wg = sample_cells(splat[..., 0], GX, GY); wk = sample_cells(splat[..., 1], GX, GY)
    wd = sample_cells(splat[..., 2], GX, GY); wa = sample_cells(splat[..., 3], GX, GY)
    tot = wg + wk + wd + wa; tot = np.where(tot < 1e-4, 1.0, tot)
    wg, wk, wd, wa = wg / tot, wk / tot, wd / tot, wa / tot
    nz = fbm(GX, GY, c["SEED"] + 11, wavelength=26.0, octaves=3, gain=0.55)
    c_grass = np.array(hex2lin(c["COLORS"]["moss"])); c_grass2 = np.array(hex2lin("#8DB36A")); c_grass3 = np.array(hex2lin("#5C8F63"))
    c_rock = np.array(hex2lin(c["COLORS"]["stone_shade"])); c_rock2 = np.array(hex2lin("#C4BCA6"))
    c_dirt = np.array(hex2lin("#A8835A")); c_water = np.array(hex2lin(c["COLORS"]["seal_water"]))
    nzc = np.clip(nz, 0, 1)[..., None]
    gc = np.where(nzc > 0, c_grass + (c_grass2 - c_grass) * nzc, c_grass + (c_grass3 - c_grass) * np.clip(-nz, 0, 1)[..., None])
    elev = S(GZ, 40.0, 70.0)[..., None]
    kc = c_rock + (c_rock2 - c_rock) * np.clip(0.5 + nz, 0, 1)[..., None] * (1 - 0.5 * elev) + elev * 0.18
    dc = c_dirt * (0.9 + 0.1 * nzc)
    colr = np.clip(gc * wg[..., None] + kc * wk[..., None] + dc * wd[..., None] + c_water * wa[..., None], 0, 1)
    rgba_v = np.concatenate([colr.reshape(-1, 3), np.ones((m * m, 1))], axis=1).astype(np.float32)

    verts = np.stack([GX.ravel(), GY.ravel(), GZ.ravel()], axis=1)
    ii = np.arange(m * m).reshape(m, m)
    quads = np.stack([ii[:-1, :-1].ravel(), ii[:-1, 1:].ravel(), ii[1:, 1:].ravel(), ii[1:, :-1].ravel()], axis=1)
    me = bpy.data.meshes.new("Terrain_Preview")
    me.from_pydata(verts.tolist(), [], quads.tolist())
    me.update()
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), dtype=bool))
    attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    lv = np.empty(len(me.loops), dtype=np.int32); me.loops.foreach_get("vertex_index", lv)
    attr.data.foreach_set("color", rgba_v[lv].ravel())
    me.color_attributes.active_color = attr
    try:
        me.color_attributes.render_color_index = 0
    except Exception as e:
        print("render_color_index:", e)
    uvl = me.uv_layers.new(name="UVMap")
    uvs = (verts[lv][:, :2] + 150.0) / 300.0
    uvl.data.foreach_set("uv", uvs.astype(np.float32).ravel())
    ob = bpy.data.objects.new("Terrain_Preview", me); col.objects.link(ob)

    mat = bpy.data.materials.get("M_Terrain") or bpy.data.materials.new("M_Terrain")
    mat.use_nodes = True
    nt = mat.node_tree
    for nd in list(nt.nodes): nt.nodes.remove(nd)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (400, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (80, 0)
    att = nt.nodes.new("ShaderNodeAttribute"); att.location = (-220, 0)
    att.attribute_name = "Col"
    nt.links.new(att.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.95
    bsdf.inputs["Metallic"].default_value = 0.0
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    me.materials.append(mat)

    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    from mathutils import Vector
    print("\n=== OBJECTS ===")
    for o in bpy.data.objects:
        if o.type == "MESH":
            bb = [o.matrix_world @ Vector(v) for v in o.bound_box]
            sz = [max(v[k] for v in bb) - min(v[k] for v in bb) for k in range(3)]
            print("  %-22s mesh  bbox %.1f x %.1f x %.1f m  tris=%d" % (o.name, sz[0], sz[1], sz[2], tris))
    print("total tris:", tris, "| materials:", [m.name for m in bpy.data.materials], "| collections:", [cl.name for cl in bpy.data.collections])

    # --- GLB 导出 (先查看可用参数)
    props = bpy.ops.export_scene.gltf.get_rna_type().properties.keys()
    for o in bpy.context.scene.objects:
        if o is not None:
            try: o.select_set(False)
            except Exception: pass
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    kw = dict(filepath=os.path.join(edir, "terrain_preview.glb"), export_format='GLB', use_selection=True)
    for k, v in (("export_apply", True), ("export_yup", True), ("export_texcoords", True), ("export_normals", True),
                 ("export_materials", 'EXPORT'), ("export_cameras", False), ("export_lights", False), ("export_animations", False)):
        if k in props: kw[k] = v
    if "export_vertex_color" in props:
        items = [i.identifier for i in bpy.ops.export_scene.gltf.get_rna_type().properties["export_vertex_color"].enum_items]
        print("export_vertex_color enum:", items)
        kw["export_vertex_color"] = 'ACTIVE' if 'ACTIVE' in items else ('MATERIAL' if 'MATERIAL' in items else items[0])
    if "export_all_vertex_colors" in props: kw["export_all_vertex_colors"] = False
    bpy.ops.export_scene.gltf(**kw)
    print("exported terrain_preview.glb", os.path.getsize(os.path.join(edir, "terrain_preview.glb")), "bytes")

    # --- 预览渲染: 从南向北斜视
    scn = bpy.context.scene
    try:
        scn.render.engine = 'BLENDER_EEVEE'
    except Exception as e:
        print("engine:", e, scn.render.engine)
    scn.render.resolution_x = 1280; scn.render.resolution_y = 720; scn.render.resolution_percentage = 100
    try:
        scn.view_settings.view_transform = 'Standard'
        scn.view_settings.look = 'None'
        scn.view_settings.exposure = 0.0
        scn.view_settings.gamma = 1.0
        print("view transform:", scn.view_settings.view_transform)
    except Exception as e:
        print("view_settings:", e)
    scn.render.image_settings.file_format = 'PNG'
    if scn.world is None:
        scn.world = bpy.data.worlds.new("World")
    scn.world.use_nodes = True
    bg = scn.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.50, 0.68, 0.90, 1.0); bg.inputs[1].default_value = 0.45
    cam_d = bpy.data.cameras.new("PreviewCam"); cam_d.lens = 22
    cam = bpy.data.objects.new("PreviewCam", cam_d); col_rig.objects.link(cam)
    cam.location = (2.0, -150.0, 122.0)
    target = Vector((2.0, 42.0, 24.0))
    cam.rotation_euler = (target - Vector(cam.location)).to_track_quat('-Z', 'Y').to_euler()
    cam_d.clip_end = 2000
    scn.camera = cam
    sun_d = bpy.data.lights.new("PreviewSun", 'SUN'); sun_d.energy = 3.0; sun_d.angle = math.radians(4)
    sun = bpy.data.objects.new("PreviewSun", sun_d); col_rig.objects.link(sun)
    sun.rotation_euler = (math.radians(52), 0.0, math.radians(-35))
    fill_d = bpy.data.lights.new("PreviewFill", 'SUN'); fill_d.energy = 0.7; fill_d.color = (0.75, 0.82, 1.0)
    fill = bpy.data.objects.new("PreviewFill", fill_d); col_rig.objects.link(fill)
    fill.rotation_euler = (math.radians(65), 0.0, math.radians(140))
    scn.render.filepath = os.path.join(pdir, "terrain_oblique_south.png")
    try:
        bpy.ops.render.render(write_still=True)
        print("rendered", scn.render.filepath, os.path.exists(scn.render.filepath))
    except Exception as e:
        print("RENDER FAIL:", repr(e))

    blend_path = os.path.join(os.path.dirname(pdir), "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend_path)
        print("saved blend:", blend_path)
    except Exception as e:
        print("SAVE FAIL:", repr(e))

if __name__ == "__main__":
    main()
