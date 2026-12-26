#include "trees.h"
#include "endless_terrain.h"
#include "funcs.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <random>

namespace {
    constexpr int SHADOW_RESOLUTION = 2048;
    constexpr int SHADOW_UNIT = 6; // texture unit
    constexpr float SPACING = 2.7f;

    // the red channel of the noise texture of the terrain, with the same filter as on the GPU
    float noiseAt(glm::vec2 uv){
        constexpr int SIZE = 256;
        static const std::vector<glm::u8vec4> noise = funcs::genNoise(SIZE);
        const glm::vec2 p = uv * (float)SIZE - 0.5f, base = glm::floor(p), f = p - base;
        const int x = (int)base.x, y = (int)base.y;
        auto texel = [&](int x, int y){ return noise[(y & (SIZE - 1)) * SIZE + (x & (SIZE - 1))].r / 255.0f; };
        return glm::mix(glm::mix(texel(x, y), texel(x + 1, y), f.x), glm::mix(texel(x, y + 1), texel(x + 1, y + 1), f.x), f.y);
    }

    void measureHorizons(Forest::Tree& tree){
        const glm::vec2 p(tree.position.x, tree.position.z);
        const float h = tree.position.y + tree.height * 0.6f;
        for (int k = 0; k < SunPath::HORIZONS; ++k){
            const glm::vec2 dir = SunPath::compassDirection(glm::pi<float>() * k / (SunPath::HORIZONS - 1));
            float slope = 0.0f;
            for (float t = 7.0f; t < 260.0f; t *= 1.42f)
                slope = std::max(slope, (Village::height(p + dir * t, 4) - h) / t);
            tree.horizons[k / 4][k % 4] = (glm::u8)(std::atan(slope) / glm::half_pi<float>() * 255.0f + 0.5f);
        }
        tree.horizons[2][3] = 255;
    }
}

float Forest::density(glm::vec2 p, float altitude){
    const float large = noiseAt(p / 310.0f), medium = noiseAt(glm::vec2(p.y, p.x) / 71.0f), fine = noiseAt(p / 13.0f);
    const float breakup = (medium - 0.5f) * 0.7f + (fine - 0.5f) * 0.35f;
    return glm::smoothstep(0.44f, 0.54f, large + breakup * 0.40f) * glm::smoothstep(52.0f, 28.0f, altitude);
}

Forest Forest::plant(glm::ivec2 cell, float water, const Village& village){
    std::mt19937 generator((unsigned)cell.x * 83492791u ^ (unsigned)cell.y * 29986577u ^ 11u);
    auto random = [&](float from, float to){
        return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; // the same with every compiler
    };
    auto byte = [](float v){ return (glm::u8)(glm::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    const glm::vec2 corner = glm::vec2(cell) * Village::CELL;

    // 1e9 where no house is around, negative inside of one
    auto toHouse = [&](glm::vec2 p){
        float closest = 1e9f;
        if (!village.exists) return closest;
        for (int type : {Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE, Village::PIER}){
            for (const Village::Building& b : village.buildings[type]){
                const float r = 0.5f * (type == Village::PIER ? b.size.x : std::max(b.size.x, b.size.z));
                closest = std::min(closest, glm::distance(p, glm::vec2(b.position.x, b.position.z)) - r
                                            - (type == Village::LIGHTHOUSE ? 8.0f : 0.0f));
            }
        }
        return closest;
    };
    auto onPath = [&](glm::vec2 p){
        if (!village.exists) return false;
        const glm::vec2 uv = (p - glm::vec2(village.center.x, village.center.z)) / (2.0f * Village::EXTENT) + 0.5f;
        if (uv.x < 0.0f || uv.y < 0.0f || uv.x >= 1.0f || uv.y >= 1.0f) return false;
        const glm::ivec2 texel(uv * (float)Village::GROUND_SIZE);
        return village.ground[texel.y * Village::GROUND_SIZE + texel.x].b > 25;
    };

    // which trees are close is looked up in a grid
    const int n = (int)std::ceil(Village::CELL / SPACING);
    std::vector<glm::vec2> grid(n * n, glm::vec2(1e9f));

    std::vector<Tree> found[TILES * TILES][KINDS];
    for (int i = 0; i < 20000; ++i){
        const glm::vec2 local(random(0.0f, Village::CELL), random(0.0f, Village::CELL));
        const float dice = random(0, 1), size = random(0, 1), other = random(0, 1), color = random(0, 1), turn = random(0, 1);
        const glm::vec2 p = corner + local;

        // the cheap checks first
        const float altitude = Village::height(p, 5) - water;
        if (altitude < 2.0f || altitude > 48.0f) continue;
        const float house = toHouse(p);
        const float wood = density(p, altitude);
        float chance = glm::mix(0.016f, 0.80f, wood);
        if (house < 13.0f) chance = 0.022f; // gardens
        if (dice > chance || house < 2.2f || onPath(p)) continue;

        const glm::ivec2 g(glm::min(local / SPACING, (float)n - 1.0f));
        bool free = true;
        for (int y = std::max(g.y - 1, 0); y <= std::min(g.y + 1, n - 1); ++y)
            for (int x = std::max(g.x - 1, 0); x <= std::min(g.x + 1, n - 1); ++x)
                free = free && glm::distance(grid[y * n + x], local) > SPACING;
        if (!free) continue;

        const float r = 1.5f;
        const glm::vec2 slope = glm::vec2(Village::height({p.x + r, p.y}, 6) - Village::height({p.x - r, p.y}, 6),
                                          Village::height({p.x, p.y + r}, 6) - Village::height({p.x, p.y - r}, 6)) / (2.0f * r);
        const float steep = glm::length(slope);
        const float ground = Village::height(p);
        if (steep > 0.95f || ground < water + 2.0f) continue;

        // birches like the shore and the light, spruces the middle of the forest and the heights
        const float taste = noiseAt(p / 170.0f + 0.37f) * 1.1f - 0.05f + altitude * 0.012f + (wood - 0.6f) * 0.35f;
        const Kind kind = house > 13.0f && other < glm::smoothstep(0.30f, 0.75f, taste) ? SPRUCE : BIRCH;

        Tree tree;
        const float cold = 1.0f - 0.45f * glm::smoothstep(20.0f, 46.0f, altitude);
        tree.height = (kind == SPRUCE ? glm::mix(5.0f, 9.6f, size * size * 0.6f + size * 0.4f) : glm::mix(3.8f, 7.2f, size)) * cold;
        if (house < 13.0f) tree.height *= 0.8f;
        // the roots of the lower side are in the ground too
        tree.position = glm::vec3(p.x, ground - 0.12f - 0.18f * steep, p.y);
        tree.look = glm::u8vec4(byte(kind == SPRUCE ? 0.19f + 0.09f * other : 0.23f + 0.10f * turn), byte(color), byte(turn), byte(random(0, 1)));
        measureHorizons(tree);

        grid[g.y * n + g.x] = local;
        const glm::ivec2 t = glm::min(glm::ivec2(local / Village::CELL * (float)TILES), TILES - 1);
        found[t.y * TILES + t.x][kind].push_back(tree);
    }

    Forest forest;
    for (int i = 0; i < TILES * TILES; ++i){
        Tile& tile = forest.tiles[i];
        tile.lo = glm::vec3(1e9f);
        tile.hi = glm::vec3(-1e9f);
        for (int kind = 0; kind < KINDS; ++kind){
            tile.first[kind] = (int)forest.trees.size();
            tile.count[kind] = (int)found[i][kind].size();
            for (const Tree& tree : found[i][kind]){
                const float r = tree.height * 0.45f;
                tile.lo = glm::min(tile.lo, tree.position - glm::vec3(r, 0.0f, r));
                tile.hi = glm::max(tile.hi, tree.position + glm::vec3(r, tree.height, r));
                forest.trees.push_back(tree);
            }
        }
    }
    return forest;
}

// ---------------------------------------------------------------------------------------------

Trees::~Trees(){
    for (auto& [cell, entry] : entries) release(entry);
    if (!meshBuffer) return;
    glDeleteBuffers(1, &meshBuffer);
    glDeleteTextures(1, &shadowTexture);
    glDeleteFramebuffers(1, &shadowFBO);
}

void Trees::release(Entry& entry){
    if (!entry.VAO) return;
    glDeleteVertexArrays(1, &entry.VAO);
    glDeleteBuffers(1, &entry.buffer);
    entry.VAO = 0;
}

void Trees::update(glm::vec3 position, const Villages& villages){
    camera = position;
    const glm::vec2 here(camera.x, camera.z);
    auto middle = [](Cell c){ return (glm::vec2(c.first, c.second) + 0.5f) * Village::CELL; };

    for (auto it = pending.begin(); it != pending.end();){
        if (it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready){
            entries[it->first].forest = it->second.get();
            it = pending.erase(it);
        }
        else ++it;
    }

    // the nearest missing one first
    waiting = false;
    const int reach = (int)std::ceil(VIEW_DISTANCE / Village::CELL) + 1;
    const glm::ivec2 home(glm::floor(here / Village::CELL));
    while (pending.size() < 2){
        float closest = VIEW_DISTANCE + Village::CELL * 0.72f;
        Cell next;
        const Village* village = nullptr;
        for (int i = -reach; i <= reach; ++i){
            for (int j = -reach; j <= reach; ++j){
                const Cell c(home.x + i, home.y + j);
                const float d = glm::distance(middle(c), here);
                if (d >= closest || entries.count(c) || pending.count(c)) continue;
                if (const Village* v = villages.find({c.first, c.second})){ closest = d; next = c; village = v; }
                else waiting = true;
            }
        }
        if (!village) break;
        pending[next] = std::async(std::launch::async, [cell = glm::ivec2(next.first, next.second), water = waterHeight, v = *village]{
            return Forest::plant(cell, water, v);
        });
    }

    for (auto it = entries.begin(); it != entries.end();){
        if (glm::distance(middle(it->first), here) > 2.0f * VIEW_DISTANCE){
            release(it->second);
            it = entries.erase(it);
        }
        else ++it;
    }
}

/*
Every vertex is a position (the crown is one unit wide in each direction, the tree one unit high),
a normal, and how much light gets there. -1 is the trunk.
*/
void Trees::createMeshes(){
    struct Vertex{ glm::vec3 position, normal; float light; };
    std::vector<Vertex> mesh;
    auto quad = [&](const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d){
        for (const Vertex& v : {a, b, c, a, c, d}) mesh.push_back(v);
    };
    auto around = [](float i, int n){
        const float a = glm::two_pi<float>() * i / n;
        return glm::vec3(std::cos(a), 0.0f, std::sin(a));
    };
    auto trunk = [&](float top, float radius, int sides){
        for (int i = 0; i < sides; ++i){
            const glm::vec3 a = around((float)i, sides), b = around((float)i + 1, sides);
            quad({a * radius, a, -1}, {b * radius, b, -1}, {b * radius * 0.5f + Y_AXIS * top, b, -1}, {a * radius * 0.5f + Y_AXIS * top, a, -1});
        }
    };
    // branches that hang down, the ones of the next layer throw their shadow on the inner part
    auto branches = [&](float bottom, float top, float radius, int points, float turn, bool last){
        for (int i = 0; i < 2 * points; ++i){
            auto rim = [&](int k){
                const bool tip = k % 2 == 0;
                const glm::vec3 dir = around(k * 0.5f + turn, points);
                const float r = radius * (tip ? 1.0f : 0.66f);
                return Vertex{dir * r + Y_AXIS * (bottom + (tip ? -0.035f : 0.02f)), glm::normalize(dir + Y_AXIS * 0.55f), tip ? 1.0f : 0.62f};
            };
            const Vertex a = rim(i), b = rim(i + 1);
            mesh.push_back(a);
            mesh.push_back(b);
            mesh.push_back({Y_AXIS * top, glm::normalize(a.normal + b.normal + Y_AXIS * 0.4f), last ? 1.0f : 0.40f});
        }
    };
    // a bumpy ball of leaves
    auto leaves = [&](glm::vec3 center, glm::vec3 radius, int sides, int rings, float bumps){
        auto point = [&](int i, int j){
            i %= sides;
            const float up = glm::pi<float>() * ((float)j / rings - 0.5f);
            const glm::vec3 dir = around((float)i + 0.5f * (j % 2), sides) * std::cos(up) + Y_AXIS * std::sin(up);
            const float bump = 1.0f + (j == 0 || j == rings ? 0.0f : bumps * std::sin(i * 2.7f + j * 4.1f + center.x * 37.0f));
            const glm::vec3 p = center + dir * radius * bump;
            // more like one crown than like a few balls
            const glm::vec3 out = glm::normalize(dir + 0.55f * (p - glm::vec3(0.0f, 0.58f, 0.0f)) * glm::vec3(1.0f, 2.0f, 1.0f));
            return Vertex{p, out, glm::clamp(0.36f + 0.64f * glm::smoothstep(0.25f, 0.85f, p.y) + 0.12f * dir.y, 0.0f, 1.0f)};
        };
        for (int j = 0; j < rings; ++j)
            for (int i = 0; i < sides; ++i)
                quad(point(i, j), point(i + 1, j), point(i + 1, j + 1), point(i, j + 1));
    };
    auto begin = [&](int simple, int kind){ meshFirst[simple][kind] = (int)mesh.size(); };
    auto end = [&](int simple, int kind){ meshCount[simple][kind] = (int)mesh.size() - meshFirst[simple][kind]; };

    begin(0, Forest::SPRUCE);
    trunk(0.4f, 0.10f, 5);
    for (int i = 0; i < 5; ++i)
        branches(0.13f + 0.165f * i, std::min(0.13f + 0.165f * i + 0.34f, 1.0f), 1.0f - 0.18f * i, 7 - i / 2, i * 0.37f, i == 4);
    end(0, Forest::SPRUCE);

    begin(0, Forest::BIRCH);
    trunk(0.6f, 0.075f, 5);
    leaves({ 0.05f, 0.76f,  0.03f}, {0.52f, 0.24f, 0.50f}, 6, 4, 0.13f);
    leaves({ 0.34f, 0.57f, -0.20f}, {0.58f, 0.20f, 0.52f}, 6, 4, 0.15f);
    leaves({-0.36f, 0.52f,  0.22f}, {0.56f, 0.21f, 0.60f}, 6, 4, 0.15f);
    leaves({-0.05f, 0.40f, -0.32f}, {0.50f, 0.14f, 0.46f}, 5, 3, 0.15f);
    end(0, Forest::BIRCH);

    begin(1, Forest::SPRUCE);
    branches(0.12f, 0.70f, 0.95f, 3, 0.0f, false);
    branches(0.42f, 1.00f, 0.62f, 3, 0.5f, true);
    end(1, Forest::SPRUCE);

    begin(1, Forest::BIRCH);
    leaves({0.0f, 0.58f, 0.0f}, {0.80f, 0.42f, 0.80f}, 5, 4, 0.16f);
    end(1, Forest::BIRCH);

    glGenBuffers(1, &meshBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(Vertex), mesh.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Trees::createShadowMap(){
    glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    glGenTextures(1, &shadowTexture);
    glBindTexture(GL_TEXTURE_2D, shadowTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, SHADOW_RESOLUTION, SHADOW_RESOLUTION, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glActiveTexture(GL_TEXTURE0);

    glGenFramebuffers(1, &shadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "ERROR::FRAMEBUFFER:: Tree shadow framebuffer is not complete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Trees::upload(Entry& entry){
    glGenVertexArrays(1, &entry.VAO);
    glGenBuffers(1, &entry.buffer);
    glBindVertexArray(entry.VAO);
    auto attribute = [](int index, int size, GLenum type, size_t stride, size_t offset, int divisor){
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, type, GL_TRUE, (GLsizei)stride, (void*)offset);
        glVertexAttribDivisor(index, divisor);
    };
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    attribute(0, 3, GL_FLOAT, 7 * sizeof(float), 0, 0);
    attribute(1, 4, GL_FLOAT, 7 * sizeof(float), 3 * sizeof(float), 0);

    glBindBuffer(GL_ARRAY_BUFFER, entry.buffer);
    glBufferData(GL_ARRAY_BUFFER, entry.forest.trees.size() * sizeof(Forest::Tree), entry.forest.trees.data(), GL_STATIC_DRAW);
    attribute(2, 4, GL_FLOAT, sizeof(Forest::Tree), offsetof(Forest::Tree, position), 1);
    attribute(3, 4, GL_UNSIGNED_BYTE, sizeof(Forest::Tree), offsetof(Forest::Tree, look), 1);
    for (int i = 0; i < 3; ++i)
        attribute(4 + i, 4, GL_UNSIGNED_BYTE, sizeof(Forest::Tree), offsetof(Forest::Tree, horizons) + 4 * i, 1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Trees::drawShadows(Shader& shader, glm::vec3 viewDirection, glm::vec3 lightDirection){
    if (!meshBuffer){
        createMeshes();
        createShadowMap();
    }
    bool changed = false;
    for (auto& [cell, entry] : entries){
        if (entry.VAO || entry.forest.trees.empty()) continue;
        upload(entry);
        const glm::vec2 middle = (glm::vec2(cell.first, cell.second) + 0.5f) * Village::CELL;
        changed = glm::distance(middle, glm::vec2(shadowCenter.x, shadowCenter.z)) < SHADOW_RADIUS + Village::CELL * 0.75f;
        break; // one per frame is enough
    }
    if (!enabled) return;

    // most of it lies in front of the camera
    const glm::vec2 ahead(viewDirection.x, viewDirection.z);
    const glm::vec2 wanted = glm::vec2(camera.x, camera.z) + ahead / std::max(glm::length(ahead), 0.01f) * SHADOW_RADIUS * 0.72f;
    if (!changed && glm::distance(wanted, glm::vec2(shadowCenter.x, shadowCenter.z)) < 22.0f
        && glm::distance(shadowLight, lightDirection) < 0.0022f) return;
    shadowCenter = glm::vec3(wanted.x, waterHeight + 10.0f, wanted.y);
    shadowLight = lightDirection;

    // it moves in steps of whole texels, otherwise the edges of the shadows would flicker
    const float r = SHADOW_RADIUS, texel = 2.0f * r / SHADOW_RESOLUTION;
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), -lightDirection, Y_AXIS);
    glm::vec3 c = glm::vec3(view * glm::vec4(shadowCenter, 1.0f));
    c.x = std::floor(c.x / texel) * texel;
    c.y = std::floor(c.y / texel) * texel;
    shadowMatrix = glm::ortho(c.x - r, c.x + r, c.y - r, c.y + r, -c.z - 1.5f * r, -c.z + 1.5f * r) * view;

    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glViewport(0, 0, SHADOW_RESOLUTION, SHADOW_RESOLUTION);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glDisable(GL_CLIP_DISTANCE0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 3.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    shader.setMatrix("view", glm::mat4(1.0f));
    shader.setMatrix("proj", shadowMatrix);
    shader.setVec3("thinning", glm::vec3(0.0f));
    for (auto& [cell, entry] : entries){
        if (!entry.VAO) continue;
        glBindVertexArray(entry.VAO);
        for (const Forest::Tile& tile : entry.forest.tiles)
            for (int kind = 0; kind < Forest::KINDS; ++kind)
                if (tile.count[kind] && boxInFrustum(shadowMatrix, tile.lo, tile.hi))
                    glDrawArraysInstancedBaseInstance(GL_TRIANGLES, meshFirst[1][kind], meshCount[1][kind], tile.count[kind], tile.first[kind]);
    }
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void Trees::bind(Shader& shader, bool reflected) const{
    glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    glBindTexture(GL_TEXTURE_2D, shadowTexture);
    glActiveTexture(GL_TEXTURE0);
    shader.setInt("treeShadows", SHADOW_UNIT);
    shader.setMatrix("treeShadowMat", shadowMatrix);
    shader.setVec4("treeShadowArea", glm::vec4(shadowCenter, enabled && !reflected ? SHADOW_RADIUS : 0.0f));
}

void Trees::draw(Shader& shader, const glm::mat4& viewProj, bool reflected){
    if (!enabled) return;
    const float furthest = reflected ? REFLECTION_DISTANCE : VIEW_DISTANCE;
    // how much of the forest is left, tree_v.glsl does the same for every single tree
    const glm::vec3 thinning = reflected ? glm::vec3(120.0f, REFLECTION_DISTANCE, 0.0f) : glm::vec3(FULL_DISTANCE, VIEW_DISTANCE, 0.22f);
    auto left = [&](float distance){
        return 1.0f - (1.0f - thinning.z) * glm::clamp((distance - thinning.x) / (thinning.y - thinning.x), 0.0f, 1.0f);
    };
    shader.setVec3("thinning", thinning);

    for (auto& [cell, entry] : entries){
        if (!entry.VAO) continue;
        bool bound = false;
        for (const Forest::Tile& tile : entry.forest.tiles){
            if (tile.count[0] + tile.count[1] == 0) continue;
            const float distance = glm::distance(camera, glm::clamp(camera, tile.lo, tile.hi));
            if (distance > furthest || !boxInFrustum(viewProj, tile.lo, tile.hi)) continue;
            if (!bound) glBindVertexArray(entry.VAO);
            bound = true;
            const int simple = reflected || distance > DETAIL_DISTANCE;
            shader.setBool("detailed", !simple);
            for (int kind = 0; kind < Forest::KINDS; ++kind){
                const int count = std::min((int)std::ceil(tile.count[kind] * left(distance)), tile.count[kind]);
                if (!count) continue;
                shader.setInt("kind", kind);
                shader.setFloat("total", (float)tile.count[kind]);
                glDrawArraysInstancedBaseInstance(GL_TRIANGLES, meshFirst[simple][kind], meshCount[simple][kind], count, tile.first[kind]);
            }
        }
    }
    glBindVertexArray(0);
}
