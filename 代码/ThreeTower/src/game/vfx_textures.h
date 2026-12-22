// P5：CPU 程序化高分辨率法阵纹理（4 层 512×512 RGBA8；纯几何符文，不使用字体 / GLB）。
// 与现有 20 张 256×256 VFX 贴图数组分离（独立 glyph 纹理数组与绘制通道）。
#pragma once

#include <vector>

namespace game {

constexpr int kGlyphTexSize = 512;
constexpr int kGlyphLayerCount = 4;

// 生成 4 层（RuneRing / StarPolygon / GlyphRing / CoreStarburst）RGBA8 像素数据：
// out.size() == kGlyphTexSize * kGlyphTexSize * 4 * kGlyphLayerCount；确定性（同输入同输出）。
void generateGlyphTextures(std::vector<unsigned char>& out);

} // namespace game
