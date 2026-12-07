#pragma once
// 纹理运行时生成：没有任何外部图片，全部由噪声与周期函数算出
#include <glad/glad.h>
#include <cstdint>
#include <cmath>
#include <vector>

// ---------- 可平铺的值噪声 ----------
inline uint32_t hashU(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// 周期为 period 的格点随机值（保证纹理四边无缝）
inline float lattice(int x, int y, int period)
{
    x = ((x % period) + period) % period;
    y = ((y % period) + period) % period;
    return (hashU((uint32_t)(x * 374761393 + y * 668265263)) & 0xFFFFFFu) / 16777215.0f;
}

inline float smooth01(float t)
{
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

inline float valNoise(float x, float y, int period)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float xf = x - xi, yf = y - yi;
    float v00 = lattice(xi, yi, period), v10 = lattice(xi + 1, yi, period);
    float v01 = lattice(xi, yi + 1, period), v11 = lattice(xi + 1, yi + 1, period);
    float u = smooth01(xf), v = smooth01(yf);
    return (v00 * (1 - u) + v10 * u) * (1 - v) + (v01 * (1 - u) + v11 * u) * v;
}

// 分形叠加（x,y 以格点为单位，period 为基准周期）
inline float fbm(float x, float y, int octaves, int period)
{
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < octaves; ++i)
    {
        float f = (float)(1 << i);
        sum += amp * valNoise(x * f, y * f, period * (1 << i));
        amp *= 0.5f;
    }
    return sum;
}

// ---------- 生成一张纹理 ----------
// kind: 0 墙纸  1 地毯  2 天花板吸音板  3 荧光灯板
inline GLuint makeTexture(int size, int kind)
{
    std::vector<unsigned char> px((size_t)size * size * 3);
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float u = (float)x / size, v = (float)y / size;
            float r, g, b;

            if (kind == 0) // 淡黄墙纸：细竖条纹 + 污渍
            {
                float stripe = 0.5f + 0.5f * std::sin(u * 6.2831853f * 12.0f);
                float n      = fbm(u * 16.0f, v * 16.0f, 4, 16);
                float grime  = fbm(u * 3.0f + 11.0f, v * 3.0f + 7.0f, 3, 3);
                r = 0.74f - 0.05f * stripe;
                g = 0.68f - 0.05f * stripe;
                b = 0.50f - 0.04f * stripe;
                float k = 0.78f + 0.24f * n - 0.22f * grime;
                r *= k; g *= k; b *= k;
            }
            else if (kind == 1) // 潮湿的地毯
            {
                float n  = fbm(u * 32.0f, v * 32.0f, 3, 32);
                float n2 = fbm(u * 6.0f + 3.0f, v * 6.0f + 5.0f, 4, 6);
                float damp = smooth01((n2 - 0.45f) * 3.0f); // 深色水渍
                r = 0.38f + 0.18f * n;
                g = 0.36f + 0.17f * n;
                b = 0.24f + 0.12f * n;
                r *= (1.0f - 0.45f * damp); g *= (1.0f - 0.45f * damp); b *= (1.0f - 0.35f * damp);
            }
            else if (kind == 2) // 天花板吸音板：8x8 网格线 + 噪点
            {
                float n = fbm(u * 24.0f, v * 24.0f, 3, 24);
                float gx = std::fabs(std::fmod(u * 8.0f, 1.0f) - 0.5f);
                float gy = std::fabs(std::fmod(v * 8.0f, 1.0f) - 0.5f);
                float line = (gx > 0.46f || gy > 0.46f) ? 0.55f : 1.0f;
                float dirt = 1.0f - 0.35f * smooth01((fbm(u * 4.0f + 9.0f, v * 4.0f + 2.0f, 3, 4) - 0.5f) * 3.0f);
                r = 0.62f * n * 0.6f + 0.50f;
                g = 0.61f * n * 0.6f + 0.49f;
                b = 0.56f * n * 0.6f + 0.45f;
                r *= line * dirt; g *= line * dirt; b *= line * dirt;
            }
            else // 荧光灯板：亮白 + 细微网格 + 老化发黄
            {
                float n = fbm(u * 16.0f, v * 16.0f, 3, 16);
                float gx = std::fabs(std::fmod(u * 4.0f, 1.0f) - 0.5f);
                float frame = (gx > 0.44f) ? 0.45f : 1.0f;
                float age = 0.85f + 0.15f * fbm(u * 5.0f + 21.0f, v * 5.0f + 13.0f, 3, 5);
                r = (0.95f + 0.05f * n) * frame * age;
                g = (0.97f + 0.03f * n) * frame * age;
                b = (0.88f + 0.05f * n) * frame * age;
            }

            size_t i = ((size_t)y * size + x) * 3;
            px[i + 0] = (unsigned char)(255.0f * std::min(1.0f, std::max(0.0f, r)));
            px[i + 1] = (unsigned char)(255.0f * std::min(1.0f, std::max(0.0f, g)));
            px[i + 2] = (unsigned char)(255.0f * std::min(1.0f, std::max(0.0f, b)));
        }
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return tex;
}

// ---------- 黑影剪影贴图（带 alpha，用于 alpha test）----------
inline GLuint makeSilhouetteTexture(int w = 96, int h = 192)
{
    std::vector<unsigned char> px((size_t)w * h * 4);
    // 椭圆的隐式距离（<0 在内部）
    auto ellipse = [](float px_, float py_, float cx, float cy, float rx, float ry) {
        float dx = (px_ - cx) / rx, dy = (py_ - cy) / ry;
        return std::sqrt(dx * dx + dy * dy) - 1.0f;
    };
    auto box = [](float px_, float py_, float x0, float x1, float y0, float y1) {
        float dx = std::max(std::max(x0 - px_, px_ - x1), 0.0f);
        float dy = std::max(std::max(y0 - py_, py_ - y1), 0.0f);
        return std::sqrt(dx * dx + dy * dy) - 0.02f;
    };

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            float u = (x + 0.5f) / w;
            float v = 1.0f - (y + 0.5f) / h;      // v: 0 脚底，1 头顶

            // 头 + 肩 + 躯干 + 双臂 + 双腿的并集
            float d = 1e9f;
            d = std::min(d, ellipse(u, v, 0.50f, 0.925f, 0.105f, 0.072f));            // 头
            d = std::min(d, ellipse(u, v, 0.50f, 0.845f, 0.115f, 0.045f));            // 脖子/肩
            d = std::min(d, box(u, v, 0.365f, 0.635f, 0.455f, 0.845f));               // 躯干
            d = std::min(d, box(u, v, 0.255f, 0.365f, 0.400f, 0.835f));               // 左臂
            d = std::min(d, box(u, v, 0.635f, 0.745f, 0.400f, 0.835f));               // 右臂
            d = std::min(d, box(u, v, 0.375f, 0.487f, 0.020f, 0.470f));               // 左腿
            d = std::min(d, box(u, v, 0.513f, 0.625f, 0.020f, 0.470f));               // 右腿

            // 边缘做一点噪声，剪影不至于太“干净”
            d += 0.012f * (valNoise(u * 12.0f, v * 12.0f, 12) - 0.5f);
            float a = 1.0f - smooth01(d / 0.02f);      // 2% 宽度的柔边

            size_t i = ((size_t)y * w + x) * 4;
            px[i + 0] = 10; px[i + 1] = 10; px[i + 2] = 12;
            px[i + 3] = (unsigned char)(255.0f * std::min(1.0f, std::max(0.0f, a)));
        }
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return tex;
}
