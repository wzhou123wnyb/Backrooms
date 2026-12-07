#pragma once
// 世界常量与地形高度场
// 地形是连续的“高度场”，所以既有平地也有上下坡，而且相机永远不会掉出地面。
#include <cmath>
#include <algorithm>

const float CELL_SIZE = 3.0f;   // 每格边长（米）
const float WALL_H    = 2.7f;   // 墙高
const float CEIL_H    = 3.0f;   // 天花板相对地面的高度
const float EYE_H     = 1.62f;  // 人眼高度

// 连续高度场：几个不同周期的正弦/余弦叠加，制造起伏；接近 0 的区域被平滑压平 -> 平地
inline float terrainH(float x, float z)
{
    float h = 0.55f * std::sin(x * 0.16f + 1.3f)
            + 0.45f * std::cos(z * 0.13f - 0.7f)
            + 0.35f * std::sin((x + z) * 0.09f);

    // 平滑压平：|h| < 0.35 时逐渐衰减到 0，形成真正的平地
    float t = std::min(1.0f, std::max(0.0f, std::fabs(h) / 0.35f));
    return h * (t * t * (3.0f - 2.0f * t));
}
