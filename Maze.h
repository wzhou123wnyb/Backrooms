#pragma once
// 随机迷宫布局生成 + 查询
// 方向约定：0 = 北(-z)  1 = 东(+x)  2 = 南(+z)  3 = 西(-x)
#include <vector>
#include <random>
#include <algorithm>
#include <glm/glm.hpp>
#include "World.h"

struct MazeCell
{
    bool open[4] = { false, false, false, false }; // true = 该方向可以走通
    bool panel = false;                            // 天花板是否有荧光灯板
};

class Maze
{
public:
    int W = 0, H = 0;
    std::vector<MazeCell> cells;

    static const int DX[4];
    static const int DZ[4];

    Maze(int w, int h, unsigned seed) : W(w), H(h), cells((size_t)w * h)
    {
        std::mt19937 rng(seed);
        std::uniform_int_distribution<int> rx(0, w - 1), rz(0, h - 1);

        // ---- 1. 随机深度优先搜索，生成一棵“完美迷宫”（保证连通、无环）----
        std::vector<char> vis((size_t)w * h, 0);
        std::vector<glm::ivec2> stack;
        int sx = rx(rng), sz = rz(rng);
        vis[sz * w + sx] = 1;
        stack.push_back(glm::ivec2(sx, sz));

        int order[4] = { 0, 1, 2, 3 };
        while (!stack.empty())
        {
            glm::ivec2 cur = stack.back();
            std::shuffle(order, order + 4, rng);
            bool moved = false;
            for (int k = 0; k < 4; ++k)
            {
                int d = order[k];
                int nx = cur.x + DX[d], nz = cur.y + DZ[d];
                if (nx < 0 || nx >= w || nz < 0 || nz >= h) continue;
                if (vis[nz * w + nx]) continue;
                openPassage(cur.x, cur.y, d);
                vis[nz * w + nx] = 1;
                stack.push_back(glm::ivec2(nx, nz));
                moved = true;
                break;
            }
            if (!moved) stack.pop_back();
        }

        // ---- 2. 随机打掉一部分墙，形成回路和分支（否则只有一条路）----
        std::uniform_real_distribution<float> pick(0.0f, 1.0f);
        for (int z = 0; z < h; ++z)
            for (int x = 0; x < w; ++x)
            {
                if (x + 1 < w && pick(rng) < 0.18f) openPassage(x, z, 1);
                if (z + 1 < h && pick(rng) < 0.18f) openPassage(x, z, 2);
            }

        // ---- 3. 布置天花板灯板 ----
        for (int z = 0; z < h; ++z)
            for (int x = 0; x < w; ++x)
                if (((x * 2 + z * 3) % 7) == 0) cells[z * w + x].panel = true;
        cells[sz * w + sx].panel = true; // 出生点一定有灯
    }

    bool isInside(int x, int z) const { return x >= 0 && x < W && z >= 0 && z < H; }

    MazeCell& at(int x, int z) { return cells[z * W + x]; }
    const MazeCell& at(int x, int z) const { return cells[z * W + x]; }

    // dir 方向是否有墙（越界也算墙）
    bool hasWall(int x, int z, int dir) const
    {
        if (!isInside(x, z)) return true;
        return !at(x, z).open[dir];
    }

    glm::vec2 cellCenter(int x, int z) const
    {
        return glm::vec2((x + 0.5f) * CELL_SIZE, (z + 0.5f) * CELL_SIZE);
    }

    glm::vec2 worldSize() const { return glm::vec2(W * CELL_SIZE, H * CELL_SIZE); }

    // 统计信息（写报告时可用）
    int junctions() const
    {
        int n = 0;
        for (int z = 0; z < H; ++z) for (int x = 0; x < W; ++x)
        {
            int deg = 0;
            for (int d = 0; d < 4; ++d) if (at(x, z).open[d]) ++deg;
            if (deg >= 3) ++n;
        }
        return n;
    }
    int deadEnds() const
    {
        int n = 0;
        for (int z = 0; z < H; ++z) for (int x = 0; x < W; ++x)
        {
            int deg = 0;
            for (int d = 0; d < 4; ++d) if (at(x, z).open[d]) ++deg;
            if (deg == 1) ++n;
        }
        return n;
    }

private:
    void openPassage(int x, int z, int dir)
    {
        at(x, z).open[dir] = true;
        int nx = x + DX[dir], nz = z + DZ[dir];
        if (isInside(nx, nz)) at(nx, nz).open[(dir + 2) % 4] = true;
    }
};

const int Maze::DX[4] = { 0, 1, 0, -1 };
const int Maze::DZ[4] = { -1, 0, 1, 0 };
