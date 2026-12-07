// Backrooms —— 计算机图形图像处理上机作业
// 所有几何与纹理均由代码生成；着色器放在 shaders/*.vert / *.frag，运行时从磁盘读取编译。
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <random>

#include "Shader.h"
#include "Camera.h"
#include "World.h"
#include "Maze.h"
#include "Texture.h"
#include "Geometry.h"

// ---------------- 全局状态 ----------------
static int   gWidth = 1280, gHeight = 720;
static Camera camera(glm::vec3(1.5f, 0.0f, 1.5f));
static float gLastX = 640.0f, gLastY = 360.0f;
static bool  gFirstMouse = true;
static float gDeltaTime = 0.0f;

static const int MAP_PIXELS = 210;   // 小地图像素尺寸

// ---------------- 回调 ----------------
static void framebuffer_size_callback(GLFWwindow* window, int w, int h)
{
    gWidth = w; gHeight = h;
    glViewport(0, 0, w, h);
}

static void mouse_callback(GLFWwindow* window, double xpos, double ypos)
{
    if (gFirstMouse) { gLastX = (float)xpos; gLastY = (float)ypos; gFirstMouse = false; }
    float xoffset = (float)xpos - gLastX;
    float yoffset = gLastY - (float)ypos;
    gLastX = (float)xpos; gLastY = (float)ypos;
    camera.ProcessMouseMovement(xoffset, yoffset);
}

// ---------------- 碰撞 ----------------
// 玩家是一个半径 r 的圆；只有“这个方向没有通路”时才会被墙挡住，
// 因此走廊之间可以自由穿行，撞墙时还能沿墙滑动。
static bool blocked(const Maze& maze, const glm::vec2& p)
{
    const float r = 0.35f;
    int cx = (int)std::floor(p.x / CELL_SIZE);
    int cz = (int)std::floor(p.y / CELL_SIZE);
    if (!maze.isInside(cx, cz)) return true;

    float u = p.x - cx * CELL_SIZE;
    float v = p.y - cz * CELL_SIZE;
    const MazeCell& c = maze.at(cx, cz);

    if (!c.open[0] && v < r)               return true;  // 北
    if (!c.open[2] && v > CELL_SIZE - r)   return true;  // 南
    if (!c.open[3] && u < r)               return true;  // 西
    if (!c.open[1] && u > CELL_SIZE - r)   return true;  // 东
    return false;
}

static void moveWithCollision(const Maze& maze, const glm::vec2& delta)
{
    glm::vec2 p(camera.Position.x, camera.Position.z);

    // 轴分离：先试 x，再试 z，这样贴墙时能滑动而不是卡死
    glm::vec2 tryX(p.x + delta.x, p.y);
    if (!blocked(maze, tryX)) p = tryX;

    glm::vec2 tryZ(p.x, p.y + delta.y);
    if (!blocked(maze, tryZ)) p = tryZ;

    camera.Position.x = p.x;
    camera.Position.z = p.y;
    camera.Position.y = terrainH(p.x, p.y) + EYE_H;   // 人始终站在地形上，不会掉出地面
}

// ---------------- 灯光闪烁 ----------------
static float flickerAt(int idx, float t)
{
    float ph   = lattice(idx, 7, 1000) * 6.2831853f;
    float base = 0.88f + 0.12f * std::sin(t * 1.7f + ph);   // 轻微呼吸
    float buzz = 0.5f + 0.5f * std::sin(t * 23.0f + ph * 3.0f);
    if (buzz > 0.992f) base *= 0.45f;                      // 极偶发的电流抖动
    return base;
}

// ---------------- 低恐元素：远处的黑影 ----------------
struct Ghost
{
    bool  active = false;
    glm::vec3 pos = glm::vec3(0.0f);
    float endTime = 0.0f;
    float nextTime = 0.0f;
};

int main(int argc, char** argv)
{
    bool shotMode = (argc > 1 && std::string(argv[1]) == "--shot");   // 离屏截图模式（调试/文档用）
    int  scenario = (argc > 2) ? std::atoi(argv[2]) : 0;             // 1..6 机位类型

    // ---- 1. 窗口 & OpenGL 上下文 ----
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    if (shotMode) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(gWidth, gHeight, "Backrooms", nullptr, nullptr);
    if (!window) { std::cout << "[error] create window failed" << std::endl; glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    if (!shotMode) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);  // 鼠标锁定，第一人称
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "[error] glad init failed" << std::endl;
        return -1;
    }
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);   // 走廊内部要看墙的两面，直接关掉背面剔除

    // ---- 2. 每次启动随机生成布局 ----
    unsigned seed = (unsigned)std::chrono::high_resolution_clock::now().time_since_epoch().count();
    Maze maze(24, 24, seed);
    std::cout << "[maze] size " << maze.W << "x" << maze.H
              << "  cells " << maze.W * maze.H
              << "  junctions " << maze.junctions()
              << "  deadEnds " << maze.deadEnds() << std::endl;

    // ---- 3. 程序化几何 ----
    Mesh floorMesh = buildTerrainMesh(maze, 0.0f, false, 2.0f);
    Mesh ceilMesh  = buildTerrainMesh(maze, CEIL_H, true,  2.0f);
    Mesh wallMesh  = buildWallMesh(maze, 2.0f);
    Mesh panelMesh = buildPanelMesh(maze);
    Mesh mapMesh   = buildMinimapMesh(maze);
    Mesh marker    = buildMarkerMesh();
    Mesh ghostMesh = buildBillboardMesh();

    // ---- 4. 程序化纹理 ----
    GLuint texWall  = makeTexture(256, 0);
    GLuint texFloor = makeTexture(256, 1);
    GLuint texCeil  = makeTexture(256, 2);
    GLuint texPanel = makeTexture(64,  3);
    GLuint texGhost = makeSilhouetteTexture();   // 黑影剪影（带 alpha）

    // ---- 5. 着色器（从磁盘读取 .vert / .frag）----
    Shader sceneShader("shaders/scene.vert", "shaders/scene.frag");
    Shader mapShader("shaders/minimap.vert", "shaders/minimap.frag");
    if (sceneShader.ID == 0 || mapShader.ID == 0)
    {
        std::cout << "[error] shader program invalid, check shaders/ folder" << std::endl;
        return -1;
    }

    // ---- 6. 收集灯位（天花板灯板 = 点光源）----
    std::vector<glm::vec3> panelPos;
    for (int z = 0; z < maze.H; ++z)
        for (int x = 0; x < maze.W; ++x)
            if (maze.at(x, z).panel)
            {
                glm::vec2 c = maze.cellCenter(x, z);
                panelPos.push_back(glm::vec3(c.x, terrainH(c.x, c.y) + CEIL_H - 0.10f, c.y));
            }
    std::cout << "[light] panel lights: " << panelPos.size()
              << " (shader uses nearest 8)" << std::endl;

    // ---- 7. 出生点：随机格中心 ----
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> rx(1, maze.W - 2), rz(1, maze.H - 2);
    glm::vec2 startCell = maze.cellCenter(rx(rng), rz(rng));
    camera.Position = glm::vec3(startCell.x, terrainH(startCell.x, startCell.y) + EYE_H, startCell.y);
    camera.MovementSpeed = 3.2f;

    // ---- 8. 渲染状态 ----
    glm::vec3 fogColor(0.050f, 0.045f, 0.038f);
    float fogDensity = 0.055f;      // 指数平方雾浓度
    float ambient    = 0.10f;

    Ghost ghost;
    ghost.nextTime = 6.0f;

    if (shotMode)   // 调试/文档截图：按场景挑选机位（--shot N，N=1..6）
    {
        // 沿某方向能直着走多远（格数）
        auto straightLen = [&](int x, int z, int dir) {
            int n = 0;
            while (true) {
                if (!maze.isInside(x, z) || !maze.at(x, z).open[dir]) break;
                x += Maze::DX[dir]; z += Maze::DZ[dir];
                if (!maze.isInside(x, z)) break;
                ++n;
            }
            return n;
        };
        auto openCount = [&](int x, int z) {
            int c = 0; for (int d = 0; d < 4; ++d) if (maze.at(x, z).open[d]) ++c; return c;
        };
        auto yawOf = [](int dir) { return dir == 0 ? -90.0f : (dir == 1 ? 0.0f : (dir == 2 ? 90.0f : 180.0f)); };
        auto panelDist = [&](int x, int z) {
            int best = 999;
            for (int pz = 0; pz < maze.H; ++pz) for (int px = 0; px < maze.W; ++px)
                if (maze.at(px, pz).panel) best = std::min(best, std::abs(px - x) + std::abs(pz - z));
            return best;
        };

        int bx = -1, bz = -1, bd = 1; float bestScore = -1e9f;
        for (int z = 1; z < maze.H - 1; ++z) for (int x = 1; x < maze.W - 1; ++x)
        {
            for (int d = 0; d < 4; ++d)
            {
                if (!maze.at(x, z).open[d]) continue;
                int L = straightLen(x, z, d);
                if (L < 2) continue;
                glm::vec2 c0 = maze.cellCenter(x, z);
                glm::vec2 c2 = maze.cellCenter(x + Maze::DX[d] * 2, z + Maze::DZ[d] * 2);
                float slope = std::fabs(terrainH(c2.x, c2.y) - terrainH(c0.x, c0.y));
                float score = -1e9f;

                if (scenario == 1)        // 灯板正下方的亮走廊
                    score = (maze.at(x, z).panel && straightLen(x, z, (d + 2) % 4) >= 1)
                              ? (20.0f + L) : -1e9f;
                else if (scenario == 2)   // 两块灯板之间的暗段
                    score = -3.0f * panelDist(x, z) + L;
                else if (scenario == 3)   // 上坡 / 下坡
                    score = (slope > 0.45f) ? (slope * 8.0f + 0.3f * L) : -1e9f;
                else if (scenario == 4)   // 十字路口
                    score = (openCount(x, z) >= 3) ? (10.0f * openCount(x, z) + L) : -1e9f;
                else if (scenario == 5)   // 死路尽头（站在前两格，朝封闭的尽头看）
                {
                    int ex = x + Maze::DX[d] * 2, ez = z + Maze::DZ[d] * 2;
                    if (maze.isInside(ex, ez) && openCount(ex, ez) == 1 && L >= 2) score = 30.0f + L;
                }
                else                      // 默认：低头看走廊纵深
                    score = L;

                if (score > bestScore) { bestScore = score; bx = x; bz = z; bd = d; }
            }
        }
        if (bx < 0) { bx = (int)(camera.Position.x / CELL_SIZE); bz = (int)(camera.Position.z / CELL_SIZE); bd = 1; }

        if (scenario == 5)   // 死路：机位在尽头前两格，朝 2 格后的死端看
        {
            bx += Maze::DX[bd] * 2; bz += Maze::DZ[bd] * 2;
        }
        if (scenario == 1)   // 亮走廊：站到灯板前一格并略微抬头，让灯板进画
        {
            int backX = bx - Maze::DX[bd], backZ = bz - Maze::DZ[bd];
            if (maze.isInside(backX, backZ)) { bx = backX; bz = backZ; }
        }
        glm::vec2 cc = maze.cellCenter(bx, bz);
        camera.Position = glm::vec3(cc.x, terrainH(cc.x, cc.y) + EYE_H, cc.y);
        camera.Yaw = yawOf(scenario == 5 ? (bd + 2) % 4 : bd);
        camera.Pitch = (scenario == 1) ? 11.0f : 0.0f;   // 亮走廊略微抬头
        camera.ProcessMouseMovement(0.0f, 0.0f);

        if (scenario == 2 || scenario == 6)   // 暗段/黑影：把身子往前挪一点，画面以走廊为主
        {
            glm::vec2 t = glm::vec2(cc.x, cc.y) + glm::vec2(Maze::DX[bd], Maze::DZ[bd]) * (CELL_SIZE * 0.8f);
            camera.Position.x = t.x; camera.Position.z = t.y;
            camera.Position.y = terrainH(t.x, t.y) + EYE_H;
        }

        if (scenario == 6)   // 黑影：放在正前方第 3 格中心
        {
            int gx = bx + Maze::DX[bd] * 3, gz = bz + Maze::DZ[bd] * 3;
            if (maze.isInside(gx, gz))
            {
                glm::vec2 gc = maze.cellCenter(gx, gz);
                ghost.pos = glm::vec3(gc.x, terrainH(gc.x, gc.y), gc.y);
            }
            else
            {
                ghost.pos = camera.Position + glm::vec3(camera.Front.x, 0.0f, camera.Front.z) * 9.0f;
                ghost.pos.y = terrainH(ghost.pos.x, ghost.pos.z);
            }
            ghost.active = true;
            ghost.endTime = 1e9f;
        }
        else if (shotMode && scenario == 0)   // 老行为：正前方 11 m 放一个黑影
        {
            ghost.pos = camera.Position + glm::vec3(camera.Front.x, 0.0f, camera.Front.z) * 11.0f;
            ghost.pos.y = terrainH(ghost.pos.x, ghost.pos.z);
            ghost.active = true;
            ghost.endTime = 1e9f;
        }
    }

    // ---- 调试自检：不按键，直接模拟前进 3 秒，验证碰撞与移动逻辑 ----
    if (argc > 1 && std::string(argv[1]) == "--autotest")
    {
        glm::vec3 f = glm::normalize(glm::vec3(camera.Front.x, 0.0f, camera.Front.z));
        std::printf("[autotest] start pos (%.2f, %.2f, %.2f)\n", camera.Position.x, camera.Position.y, camera.Position.z);
        for (int i = 0; i < 180; ++i)
            moveWithCollision(maze, glm::vec2(f.x, f.z) * 3.2f * (1.0f / 60.0f));
        std::printf("[autotest] after 3s pos (%.2f, %.2f, %.2f)\n", camera.Position.x, camera.Position.y, camera.Position.z);
        glfwTerminate();
        return 0;
    }

    float lastFrame = 0.0f, fpsTimer = 0.0f, lastTitle = 0.0f;
    int   frames = 0;
    float fps = 0.0f;

    // ---- 9. 主循环 ----
    while (!glfwWindowShouldClose(window))
    {
        float now = (float)glfwGetTime();
        gDeltaTime = now - lastFrame;
        lastFrame = now;

        // 输入
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);

        bool sprint = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
        float vel = camera.MovementSpeed * gDeltaTime * (sprint ? 1.9f : 1.0f);

        glm::vec3 front = glm::normalize(glm::vec3(camera.Front.x, 0.0f, camera.Front.z));
        glm::vec3 right = glm::normalize(glm::cross(front, glm::vec3(0.0f, 1.0f, 0.0f)));

        glm::vec2 move(0.0f);
        // WASD 与方向键都支持（输入法占用字母键时可用方向键）
        bool kW = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_UP)    == GLFW_PRESS;
        bool kS = glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_DOWN)  == GLFW_PRESS;
        bool kA = glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_LEFT)  == GLFW_PRESS;
        bool kD = glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS;
        if (kW) move += glm::vec2(front.x, front.z);
        if (kS) move -= glm::vec2(front.x, front.z);
        if (kD) move += glm::vec2(right.x, right.z);
        if (kA) move -= glm::vec2(right.x, right.z);
        if (glm::length(move) > 1e-4f) moveWithCollision(maze, glm::normalize(move) * vel);

        // 调试：按 F1 打印一帧的位置与按键状态到控制台
        static bool f1Last = false;
        bool f1Now = glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS;
        if (f1Now && !f1Last)
            std::printf("[input] pos (%.2f, %.2f, %.2f)  W=%d A=%d S=%d D=%d  yaw=%.1f  dt=%.4f\n",
                        camera.Position.x, camera.Position.y, camera.Position.z,
                        (int)kW, (int)kA, (int)kS, (int)kD, camera.Yaw, gDeltaTime);
        f1Last = f1Now;

        // 黑影出现逻辑
        if (!ghost.active && now > ghost.nextTime)
        {
            std::uniform_real_distribution<float> ur(0.0f, 1.0f);
            for (int tries = 0; tries < 60; ++tries)
            {
                int gx = rx(rng), gz = rz(rng);
                glm::vec2 c = maze.cellCenter(gx, gz);
                glm::vec3 p(c.x, terrainH(c.x, c.y), c.y);
                float d = glm::length(glm::vec2(p.x - camera.Position.x, p.z - camera.Position.z));
                if (d > 9.0f && d < 26.0f) { ghost.pos = p; ghost.active = true; ghost.endTime = now + 2.2f; break; }
            }
            ghost.nextTime = now + 9.0f + 11.0f * ur(rng);
        }
        if (ghost.active && now > ghost.endTime) ghost.active = false;

        // 选取最近的 8 个灯
        struct Pick { float d2; int idx; };
        std::vector<Pick> picks;
        picks.reserve(panelPos.size());
        for (int i = 0; i < (int)panelPos.size(); ++i)
        {
            glm::vec3 d = panelPos[i] - camera.Position;
            picks.push_back({ glm::dot(d, d), i });
        }
        size_t nKeep = std::min<size_t>(8, picks.size());
        std::partial_sort(picks.begin(), picks.begin() + nKeep, picks.end(),
                          [](const Pick& a, const Pick& b) { return a.d2 < b.d2; });

        static glm::vec3 lightPos[8], lightCol[8];
        for (size_t i = 0; i < nKeep; ++i)
        {
            int idx = picks[i].idx;
            lightPos[i] = panelPos[idx];
            float f = flickerAt(idx, now);
            lightCol[i] = glm::vec3(1.00f, 0.97f, 0.88f) * (f * 1.15f);
        }

        // ---- 绘制场景 ----
        glViewport(0, 0, gWidth, gHeight);
        glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        sceneShader.use();
        glm::mat4 proj = glm::perspective(glm::radians(camera.Zoom),
                                          (float)gWidth / (float)std::max(1, gHeight), 0.05f, 120.0f);
        glm::mat4 view = camera.GetViewMatrix();
        glm::mat4 model(1.0f);

        sceneShader.setMat4("uModel", model);
        sceneShader.setMat4("uView", view);
        sceneShader.setMat4("uProj", proj);
        sceneShader.setVec3("uViewPos", camera.Position);
        sceneShader.setVec3("uFogColor", fogColor);
        sceneShader.setFloat("uFogDensity", fogDensity);
        sceneShader.setFloat("uAmbient", ambient);
        sceneShader.setInt("uUnlit", 0);
        sceneShader.setInt("uEmissive", 0);

        glUniform1i(glGetUniformLocation(sceneShader.ID, "uLightCount"), (int)nKeep);
        glUniform3fv(glGetUniformLocation(sceneShader.ID, "uLightPos"), 8, &lightPos[0][0]);
        glUniform3fv(glGetUniformLocation(sceneShader.ID, "uLightColor"), 8, &lightCol[0][0]);
        glUniform1i(glGetUniformLocation(sceneShader.ID, "uTex"), 0);

        glActiveTexture(GL_TEXTURE0);

        glBindTexture(GL_TEXTURE_2D, texFloor);
        glBindVertexArray(floorMesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, floorMesh.count);

        glBindTexture(GL_TEXTURE_2D, texCeil);
        glBindVertexArray(ceilMesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, ceilMesh.count);

        glBindTexture(GL_TEXTURE_2D, texWall);
        glBindVertexArray(wallMesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, wallMesh.count);

        // 灯板：自发光
        sceneShader.setInt("uEmissive", 1);
        glBindTexture(GL_TEXTURE_2D, texPanel);
        glBindVertexArray(panelMesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, panelMesh.count);
        sceneShader.setInt("uEmissive", 0);

        // 黑影：不受光照的纯黑立牌，朝着相机
        if (ghost.active)
        {
            glm::vec3 toCam = camera.Position - ghost.pos;
            float ang = std::atan2(toCam.x, toCam.z);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), ghost.pos);
            m = glm::rotate(m, ang, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(0.62f, 1.92f, 1.0f));

            sceneShader.setInt("uUnlit", 2);            // 剪影模式：alpha test
            sceneShader.setMat4("uModel", m);
            glBindTexture(GL_TEXTURE_2D, texGhost);
            glBindVertexArray(ghostMesh.vao);
            glDrawArrays(GL_TRIANGLES, 0, ghostMesh.count);
            sceneShader.setInt("uUnlit", 0);
            sceneShader.setMat4("uModel", model);
        }

        // ---- 小地图（右上角）----
        int mx = gWidth - MAP_PIXELS - 12;
        int my = gHeight - MAP_PIXELS - 12;
        glViewport(mx, my, MAP_PIXELS, MAP_PIXELS);
        glEnable(GL_SCISSOR_TEST);
        glScissor(mx, my, MAP_PIXELS, MAP_PIXELS);
        glClearColor(0.02f, 0.02f, 0.02f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);

        glm::vec2 ws = maze.worldSize();
        glm::mat4 ortho = glm::ortho(0.0f, ws.x, ws.y, 0.0f);

        mapShader.use();
        mapShader.setMat4("uMVP", ortho);
        glBindVertexArray(mapMesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, mapMesh.count);

        // 玩家箭头：位置 + 朝向
        {
            glm::vec3 f = glm::normalize(glm::vec3(camera.Front.x, 0.0f, camera.Front.z));
            float ang = std::atan2(-f.x, f.z);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(camera.Position.x, camera.Position.z, 0.0f));
            m = glm::rotate(m, ang, glm::vec3(0.0f, 0.0f, 1.0f));
            m = glm::scale(m, glm::vec3(CELL_SIZE * 0.85f, CELL_SIZE * 0.85f, 1.0f));
            mapShader.setMat4("uMVP", ortho * m);
            glBindVertexArray(marker.vao);
            glDrawArrays(GL_TRIANGLES, 0, marker.count);
        }

        glEnable(GL_DEPTH_TEST);

        // ---- 标题栏：FPS 与坐标 ----
        frames++;
        fpsTimer += gDeltaTime;
        if (fpsTimer >= 0.5f) { fps = frames / fpsTimer; frames = 0; fpsTimer = 0.0f; }
        if (now - lastTitle > 0.25f)
        {
            char buf[192];
            std::snprintf(buf, sizeof(buf), "Backrooms  FPS %.0f   pos (%.2f, %.2f, %.2f)",
                          fps, camera.Position.x, camera.Position.y, camera.Position.z);
            glfwSetWindowTitle(window, buf);
            lastTitle = now;
        }

        if (shotMode)
        {
            std::vector<unsigned char> px((size_t)gWidth * gHeight * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, gWidth, gHeight, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            std::ofstream f("shot.ppm", std::ios::binary);
            f << "P6\n" << gWidth << " " << gHeight << "\n255\n";
            for (int y = gHeight - 1; y >= 0; --y)
                f.write((const char*)&px[(size_t)y * gWidth * 3], (std::streamsize)gWidth * 3);
            std::cout << "[shot] written shot.ppm" << std::endl;
            break;
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}
