#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成 majo 三系特效补充贴图（256×256 RGBA，白色 RGB + Alpha 遮罩）。

用法（开发期一次性运行，PNG 提交仓库）：
  python 资源/特效/scripts/make_majo_fx_sprites.py

形状参考 majo-no-tabitabi `src/fx/atlas.js` 的 drawDrop / drawBubble / drawLeaf /
drawSpiral / drawSlash / drawFlame / drawSmoke（MIT，仅参考轮廓与透明度分布，本脚本用 Pillow 重绘）。
输出（资源/特效/）：
  tex_fx_drop.png          水滴 / 雨滴
  tex_fx_bubble.png        气泡
  tex_fx_leaf.png          叶片
  tex_fx_spiral.png        风螺旋
  tex_fx_slash_b.png       风弧光变体 B
  tex_fx_slash_c.png       风弧光变体 C
  tex_fx_flame_lick_b.png  火舌变体 B
  tex_fx_smoke_puff_b.png  烟团 / 云团变体 B
依赖：Pillow（仅开发期）。
"""
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

SIZE = 256
SS = 2                      # 超采样倍率
N = SIZE * SS
R = N * 0.5 - 10 * SS
OUT = Path(__file__).resolve().parents[1]


def canvas():
    return Image.new("L", (N, N), 0)


def finish(layer, halo=None, halo_blur=6.0, halo_gain=0.45):
    """合并光晕层 + 主体层 → 256 级灰度 alpha → 白 RGB RGBA。"""
    if halo is not None:
        import PIL.ImageChops as chops
        blurred = halo.filter(ImageFilter.GaussianBlur(halo_blur * SS))
        blurred = blurred.point(lambda v: int(min(255, v * halo_gain)))
        layer = chops.add(layer, blurred)
    small = layer.resize((SIZE, SIZE), Image.LANCZOS)
    rgba = Image.merge("RGBA", (Image.new("L", (SIZE, SIZE), 255),
                                Image.new("L", (SIZE, SIZE), 255),
                                Image.new("L", (SIZE, SIZE), 255), small))
    return rgba


def P(x, y):
    return (N * 0.5 + x, N * 0.5 + y)


def blob(draw, x, y, r, a):
    """软边圆形（大半径多层叠加模拟渐变）。"""
    steps = max(1, int(r * 0.25))
    for i in range(steps):
        rr = r * (1.0 - i / steps * 0.75)
        aa = int(255 * a * (0.25 + 0.75 * (i + 1) / steps))
        draw.ellipse([x - rr, y - rr, x + rr, y + rr], fill=aa)


def draw_drop():
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)
    # 水滴轮廓：圆底 + 尖顶
    pts = []
    tip = (0.0, -0.95)
    circ_c = (0.0, 0.35)
    rad = 0.60
    pts.append(P(tip[0] * R, tip[1] * R))
    for i in range(1, 12):
        t = i / 12.0
        x = 0.60 * R * (t ** 0.8)
        y = -0.95 * R + (0.35 + 0.95) * R * (t ** 0.65)
        pts.append(P(x, y))
    for i in range(0, 41):
        a = math.pi * i / 40.0
        pts.append(P(circ_c[0] * R + math.cos(a) * rad * R, circ_c[1] * R + math.sin(a) * rad * R))
    for i in range(11, 0, -1):
        t = i / 12.0
        x = -0.60 * R * (t ** 0.8)
        y = -0.95 * R + (0.35 + 0.95) * R * (t ** 0.65)
        pts.append(P(x, y))
    d.polygon(pts, fill=255)
    h.polygon(pts, fill=255)
    # 内部高光（左上）
    blob(ImageDraw.Draw(layer), *P(-0.22 * R, 0.12 * R), r=0.30 * R, a=0.35)
    return finish(layer, halo, 4.5, 0.38)


def draw_bubble():
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)
    r = 0.80 * R
    # 薄壁圆环
    d.ellipse([N / 2 - r, N / 2 - r, N / 2 + r, N / 2 + r], outline=245, width=int(0.055 * R))
    h.ellipse([N / 2 - r, N / 2 - r, N / 2 + r, N / 2 + r], outline=255, width=int(0.09 * R))
    # 内部淡填充
    blob(d, N / 2, N / 2, r * 0.96, 0.10)
    # 左上高光弧
    pts = []
    for i in range(0, 22):
        a = math.radians(198 + i * 4.6)
        pts.append(P(math.cos(a) * r * 0.70, math.sin(a) * r * 0.70))
    d.line(pts, fill=255, width=int(0.07 * R), joint="curve")
    return finish(layer, halo, 5.0, 0.35)


def draw_leaf():
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)
    # 叶形：两条贝塞尔曲线围成
    def bez(p0, p1, p2, p3, n=24):
        out = []
        for i in range(n + 1):
            t = i / n
            mt = 1 - t
            x = mt ** 3 * p0[0] + 3 * mt * mt * t * p1[0] + 3 * mt * t * t * p2[0] + t ** 3 * p3[0]
            y = mt ** 3 * p0[1] + 3 * mt * mt * t * p1[1] + 3 * mt * t * t * p2[1] + t ** 3 * p3[1]
            out.append((x * R, y * R))
        return out
    top = (0.0, -1.0)
    bottom = (0.0, 0.92)
    right = bez(top, (0.62, -0.45), (0.56, 0.40), bottom)
    left = bez(bottom, (-0.56, 0.40), (-0.62, -0.45), top)
    pts = [P(*p) for p in right + left[1:-1]]
    d.polygon(pts, fill=245)
    h.polygon(pts, fill=255)
    # 叶脉（alpha 稍暗以留出层次）
    vein = ImageDraw.Draw(layer)
    vein.line([P(0, -0.85 * R), P(0, 0.9 * R)], fill=120, width=max(2, int(0.03 * R)))
    for i in range(-2, 3):
        y = i * 0.26 * R
        vein.line([P(0, y), P(0.34 * R, y - 0.20 * R)], fill=150, width=max(1, int(0.018 * R)))
        vein.line([P(0, y), P(-0.34 * R, y - 0.20 * R)], fill=150, width=max(1, int(0.018 * R)))
    return finish(layer, halo, 4.0, 0.30)


def draw_spiral():
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)

    def arm(draw, k, lw_scale, alpha):
        px, py = 0.0, 0.0
        count = 64
        for i in range(count + 1):
            s = i / count
            ang = k * math.pi + s * 5.4
            rad = R * (0.08 + 0.84 * s)
            x, y = P(math.cos(ang) * rad, math.sin(ang) * rad)
            if i > 0:
                lw = max(1, int((0.03 + 0.06 * math.sin(s * math.pi)) * R * lw_scale))
                a = int(255 * alpha * math.sin(s * math.pi))
                draw.line([px, py, x, y], fill=a, width=lw)
            px, py = x, y

    for k in range(2):
        arm(d, k, 1.0, 1.0)
        arm(h, k, 1.6, 1.0)
    return finish(layer, halo, 4.5, 0.55)


def draw_slash(variant):
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)
    # 一段细长的弧光（薄刃）；B 与 C 为不同扫掠角与弯折
    if variant == "b":
        a0, a1 = 0.62 * math.pi, 1.58 * math.pi
        radius = 0.92 * R
        cy = 0.40 * R
    else:
        a0, a1 = 0.46 * math.pi, 1.36 * math.pi
        radius = 1.00 * R
        cy = 0.28 * R

    def arc(draw, lw_scale, alpha):
        px, py = 0.0, 0.0
        count = 48
        for i in range(count + 1):
            s = i / count
            ang = a0 + (a1 - a0) * s
            x, y = P(math.cos(ang) * radius, math.sin(ang) * radius + cy)
            if i > 0:
                taper = max(0.0, math.sin(s * math.pi)) ** 0.7
                lw = max(1, int((0.018 + 0.07 * taper) * R * lw_scale))
                a = int(255 * alpha * (0.25 + 0.75 * taper))
                draw.line([px, py, x, y], fill=a, width=lw)
            px, py = x, y

    arc(d, 1.0, 1.0)
    arc(h, 1.8, 1.0)
    layer = layer.transpose(Image.FLIP_LEFT_RIGHT) if variant == "c" else layer
    halo = halo.transpose(Image.FLIP_LEFT_RIGHT) if variant == "c" else halo
    if variant == "c":
        layer = layer.rotate(-14, resample=Image.BICUBIC, center=(N / 2, N / 2))
        halo = halo.rotate(-14, resample=Image.BICUBIC, center=(N / 2, N / 2))
    return finish(layer, halo, 5.5, 0.50)


def draw_flame():
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)

    def lick(draw, scale, alpha, lean, dx=0.0, dy=0.0):
        def bez(p0, p1, p2, p3, n=26):
            out = []
            for i in range(n + 1):
                t = i / n
                mt = 1 - t
                x = mt ** 3 * p0[0] + 3 * mt * mt * t * p1[0] + 3 * mt * t * t * p2[0] + t ** 3 * p3[0]
                y = mt ** 3 * p0[1] + 3 * mt * mt * t * p1[1] + 3 * mt * t * t * p2[1] + t ** 3 * p3[1]
                out.append(((x + dx / R) * R, (y + dy / R) * R))
            return out
        s = scale
        top = (lean * 0.5 * s, -1.0 * s)
        right = bez(top, (0.10 * s, -0.55 * s), (0.62 * s, -0.15 * s), (0.50 * s, 0.38 * s))
        bottom = bez((0.50 * s, 0.38 * s), (0.42 * s, 0.86 * s), (-0.42 * s, 0.86 * s), (-0.50 * s, 0.38 * s))
        left = bez((-0.50 * s, 0.38 * s), (-0.62 * s, -0.10 * s), (-0.20 * s, -0.35 * s), top)
        pts = [P(*p) for p in right + bottom[1:] + left[1:]]
        draw.polygon(pts, fill=int(255 * alpha))

    # 外层暗底（halo）
    lick(h, 0.98, 0.9, -0.5)
    lick(d, 0.96, 0.55, -0.5)
    lick(d, 0.86, 0.85, -0.45)
    # 内芯（亮白）
    inner = canvas()
    di = ImageDraw.Draw(inner)
    lick(di, 0.58, 1.0, -0.35, 0.0, 0.16 * R)
    # 变体 B 的侧舌
    side = canvas()
    ds = ImageDraw.Draw(side)
    lick(ds, 0.36, 0.9, 0.5, 0.42 * R, 0.1 * R)
    import PIL.ImageChops as chops
    core = chops.add(layer, inner)
    core = chops.add(core, side)
    halo = chops.add(core, halo)
    return finish(core, halo, 6.0, 0.40)


def draw_smoke():
    layer = canvas()
    halo = canvas()
    d = ImageDraw.Draw(layer)
    h = ImageDraw.Draw(halo)
    rng = random.Random(29)

    def blobs(draw, gain):
        blob(draw, N / 2, N / 2, R * 0.62, 0.95 * gain)
        for i in range(7):
            a = (i / 7.0) * math.tau + rng.uniform(0, 0.6)
            dist = R * (0.40 + rng.uniform(0, 0.16))
            r = R * (0.30 + rng.uniform(0, 0.16))
            blob(draw, N / 2 + math.cos(a) * dist, N / 2 + math.sin(a) * dist * 0.92, r, 0.9 * gain)

    blobs(d, 1.0)
    blobs(h, 0.8)
    # 右下暗部：用线性渐变压暗（保持 cumulus 体积感）
    import PIL.ImageChops as chops
    shade = Image.linear_gradient("L").rotate(45, expand=False).resize((N, N))
    shade = shade.point(lambda v: int(v * 0.45))
    layer = chops.subtract(layer, shade)
    return finish(layer, halo, 5.0, 0.35)


def main():
    jobs = {
        "tex_fx_drop.png": draw_drop,
        "tex_fx_bubble.png": draw_bubble,
        "tex_fx_leaf.png": draw_leaf,
        "tex_fx_spiral.png": draw_spiral,
        "tex_fx_slash_b.png": lambda: draw_slash("b"),
        "tex_fx_slash_c.png": lambda: draw_slash("c"),
        "tex_fx_flame_lick_b.png": draw_flame,
        "tex_fx_smoke_puff_b.png": draw_smoke,
    }
    for name, fn in jobs.items():
        img = fn()
        path = OUT / name
        img.save(path)
        print(f"wrote {name} ({path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
