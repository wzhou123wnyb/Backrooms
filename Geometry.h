#pragma once
// 所有几何体都由代码生成：地面/天花板（高度场网格）、墙体（墙体四边面）、灯板、小地图、人影
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include "Maze.h"
#include "World.h"

struct Mesh
{
    GLuint vao = 0;
    GLsizei count = 0;
};

struct Vtx
{
    glm::vec3 p;
    glm::vec3 n;
    glm::vec2 uv;
};

inline Mesh uploadMesh(const std::vector<Vtx>& v)
{
    Mesh m;
    m.count = (GLsizei)v.size();
    GLuint vbo = 0;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(Vtx)), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)(sizeof(glm::vec3)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)(sizeof(glm::vec3) * 2));
    glBindVertexArray(0);
    return m;
}

// 地面 / 天花板：把整片区域按 0.5 米细分成网格，每个顶点取高度场
inline Mesh buildTerrainMesh(const Maze& maze, float yOffset, bool faceDown, float uvScale)
{
    std::vector<Vtx> v;
    glm::vec2 size = maze.worldSize();
    const float step = 0.5f;

    for (float z = 0.0f; z < size.y - 1e-3f; z += step)
    {
        for (float x = 0.0f; x < size.x - 1e-3f; x += step)
        {
            glm::vec3 p00(x,         terrainH(x,         z)         + yOffset, z);
            glm::vec3 p10(x + step,  terrainH(x + step,  z)         + yOffset, z);
            glm::vec3 p11(x + step,  terrainH(x + step,  z + step)  + yOffset, z + step);
            glm::vec3 p01(x,         terrainH(x,         z + step)  + yOffset, z + step);

            glm::vec3 n = faceDown ? glm::vec3(0.0f, -1.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            auto push = [&](const glm::vec3& p) { v.push_back({ p, n, glm::vec2(p.x, p.z) / uvScale }); };

            push(p00); push(p01); push(p11);
            push(p00); push(p11); push(p10);
        }
    }
    return uploadMesh(v);
}

// 墙体：按迷宫数据逐边生成竖面；底边跟着地形走，所以坡道上的墙不会漏缝
inline Mesh buildWallMesh(const Maze& maze, float uvScale)
{
    std::vector<Vtx> v;

    auto addQuad = [&](float ax, float az, float bx, float bz, const glm::vec3& n)
    {
        float ha = terrainH(ax, az);
        float hb = terrainH(bx, bz);
        float len = glm::length(glm::vec2(bx - ax, bz - az));
        float sink = 0.6f;                 // 往地下扎一点，避免坡地漏光
        float top = WALL_H + sink;

        Vtx A0{ {ax, ha - sink, az}, n, { 0.0f,            0.0f } };
        Vtx B0{ {bx, hb - sink, bz}, n, { len / uvScale,   0.0f } };
        Vtx B1{ {bx, hb + top,  bz}, n, { len / uvScale,   top / uvScale } };
        Vtx A1{ {ax, ha + top,  az}, n, { 0.0f,            top / uvScale } };

        v.push_back(A0); v.push_back(B0); v.push_back(B1);
        v.push_back(A0); v.push_back(B1); v.push_back(A1);
    };

    for (int z = 0; z < maze.H; ++z)
    {
        for (int x = 0; x < maze.W; ++x)
        {
            float x0 = x * CELL_SIZE, z0 = z * CELL_SIZE;
            float x1 = x0 + CELL_SIZE, z1 = z0 + CELL_SIZE;

            // 东墙（在 x1 这条边上）；相邻格会自己负责它那侧，这里只建东/南 + 边界
            if (maze.hasWall(x, z, 1)) addQuad(x1, z0, x1, z1, glm::vec3(1.0f, 0.0f, 0.0f));
            // 南墙（在 z1 这条边上）
            if (maze.hasWall(x, z, 2)) addQuad(x0, z1, x1, z1, glm::vec3(0.0f, 0.0f, 1.0f));
            // 左/上边界
            if (x == 0 && maze.hasWall(x, z, 3)) addQuad(x0, z1, x0, z0, glm::vec3(-1.0f, 0.0f, 0.0f));
            if (z == 0 && maze.hasWall(x, z, 0)) addQuad(x0, z0, x1, z0, glm::vec3(0.0f, 0.0f, -1.0f));
        }
    }
    return uploadMesh(v);
}

// 天花板荧光灯板（贴在天花板下方一点点）
inline Mesh buildPanelMesh(const Maze& maze)
{
    std::vector<Vtx> v;
    const float sx = 1.15f, sz = 0.55f;
    for (int z = 0; z < maze.H; ++z)
    {
        for (int x = 0; x < maze.W; ++x)
        {
            if (!maze.at(x, z).panel) continue;
            glm::vec2 c = maze.cellCenter(x, z);
            glm::vec3 n(0.0f, -1.0f, 0.0f);

            // 四个角各自贴合天花板的起伏，避免平直四边形穿出天花板
            const float drop = 0.06f;
            float yA = terrainH(c.x - sx, c.y - sz) + CEIL_H - drop;
            float yB = terrainH(c.x + sx, c.y - sz) + CEIL_H - drop;
            float yC = terrainH(c.x + sx, c.y + sz) + CEIL_H - drop;
            float yD = terrainH(c.x - sx, c.y + sz) + CEIL_H - drop;

            Vtx a{ {c.x - sx, yA, c.y - sz}, n, { 0.0f, 0.0f } };
            Vtx b{ {c.x + sx, yB, c.y - sz}, n, { 1.0f, 0.0f } };
            Vtx cc{ {c.x + sx, yC, c.y + sz}, n, { 1.0f, 1.0f } };
            Vtx d{ {c.x - sx, yD, c.y + sz}, n, { 0.0f, 1.0f } };

            v.push_back(a); v.push_back(b); v.push_back(cc);
            v.push_back(a); v.push_back(cc); v.push_back(d);
        }
    }
    return uploadMesh(v);
}

// 一直立矩形（人影用），原点在脚底，朝 -z
inline Mesh buildBillboardMesh()
{
    std::vector<Vtx> v;
    glm::vec3 n(0.0f, 0.0f, -1.0f);
    Vtx a{ {-0.5f, 0.0f, 0.0f}, n, { 0.0f, 1.0f } };
    Vtx b{ { 0.5f, 0.0f, 0.0f}, n, { 1.0f, 1.0f } };
    Vtx c{ { 0.5f, 1.0f, 0.0f}, n, { 1.0f, 0.0f } };
    Vtx d{ {-0.5f, 1.0f, 0.0f}, n, { 0.0f, 0.0f } };
    v.push_back(a); v.push_back(b); v.push_back(c);
    v.push_back(a); v.push_back(c); v.push_back(d);
    return uploadMesh(v);
}

// ---------- 小地图 ----------
struct MapVtx
{
    glm::vec2 p;
    glm::vec3 c;
};

inline Mesh uploadMapMesh(const std::vector<MapVtx>& v)
{
    Mesh m;
    m.count = (GLsizei)v.size();
    GLuint vbo = 0;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(MapVtx)), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(MapVtx), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(MapVtx), (void*)(sizeof(glm::vec2)));
    glBindVertexArray(0);
    return m;
}

inline void pushRect(std::vector<MapVtx>& v, float x0, float z0, float x1, float z1, glm::vec3 col)
{
    v.push_back({ {x0, z0}, col }); v.push_back({ {x1, z0}, col }); v.push_back({ {x1, z1}, col });
    v.push_back({ {x0, z0}, col }); v.push_back({ {x1, z1}, col }); v.push_back({ {x0, z1}, col });
}

inline Mesh buildMinimapMesh(const Maze& maze)
{
    std::vector<MapVtx> v;
    const float pad = 0.25f;
    const float t = 0.12f;   // 墙线粗细

    for (int z = 0; z < maze.H; ++z)
    {
        for (int x = 0; x < maze.W; ++x)
        {
            float x0 = x * CELL_SIZE, z0 = z * CELL_SIZE;
            float x1 = x0 + CELL_SIZE, z1 = z0 + CELL_SIZE;

            glm::vec3 floorCol = maze.at(x, z).panel ? glm::vec3(0.30f, 0.30f, 0.22f)
                                                    : glm::vec3(0.20f, 0.20f, 0.17f);
            pushRect(v, x0 + pad, z0 + pad, x1 - pad, z1 - pad, floorCol);

            glm::vec3 wallCol(0.05f, 0.05f, 0.05f);
            if (maze.hasWall(x, z, 1)) pushRect(v, x1 - t, z0, x1 + t, z1, wallCol);   // 东
            if (maze.hasWall(x, z, 2)) pushRect(v, x0, z1 - t, x1, z1 + t, wallCol);   // 南
            if (x == 0 && maze.hasWall(x, z, 3)) pushRect(v, x0 - t, z0, x0 + t, z1, wallCol);
            if (z == 0 && maze.hasWall(x, z, 0)) pushRect(v, x0, z0 - t, x1, z0 + t, wallCol);
        }
    }
    return uploadMapMesh(v);
}

// 玩家箭头：以原点为中心、朝 +y 的三角形
inline Mesh buildMarkerMesh()
{
    std::vector<MapVtx> v;
    glm::vec3 col(1.0f, 0.35f, 0.15f);
    v.push_back({ { 0.0f,  0.5f }, col });
    v.push_back({ {-0.35f, -0.35f}, col });
    v.push_back({ { 0.35f, -0.35f}, col });
    return uploadMapMesh(v);
}
